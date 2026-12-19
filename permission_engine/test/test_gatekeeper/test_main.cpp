#include <map>
#include <string>
#include <vector>
#include <unity.h>
#include "permission_engine/PermissionEngine.h"

using namespace proxlox;

namespace {

class InMemoryStorageBackend : public IStorageBackend {
public:
    std::map<std::string, std::string> files;

    bool begin() override { return true; }

    bool exists(const char* path) override {
        return path && files.find(path) != files.end();
    }

    bool readFile(const char* path, String& outContent) override {
        if (!path) return false;
        auto it = files.find(path);
        if (it == files.end()) return false;
        outContent = it->second.c_str();
        return true;
    }

    bool writeFileAtomic(const char* path, const char* content) override {
        if (!path || !content) return false;
        files[path] = content;
        return true;
    }

    bool appendFile(const char* path, const char* content) override {
        if (!path || !content) return false;
        files[path] += content;
        return true;
    }

    size_t fileSize(const char* path) override {
        if (!path) return 0;
        auto it = files.find(path);
        return (it == files.end()) ? 0 : it->second.size();
    }

    bool renameFile(const char* fromPath, const char* toPath) override {
        if (!fromPath || !toPath) return false;
        auto it = files.find(fromPath);
        if (it == files.end()) return false;
        files[toPath] = it->second;
        files.erase(it);
        return true;
    }

    bool removeFile(const char* path) override {
        if (!path) return false;
        return files.erase(path) > 0;
    }
};

SystemPreferences makeInitialPrefs() {
    SystemPreferences p;
    p.sWebConnection = true;
    p.networkSsid = "ProxLox-Test";
    p.networkPassword = "super-secret-wifi-pass";
    p.useStaticIp = true;
    p.staticIp = "192.168.1.120";
    p.gateway = "192.168.1.1";
    p.currentMode = "lock mode";
    return p;
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_bootstrap_once_and_persist() {
    InMemoryStorageBackend backend;
    PermissionEngine engine(backend);
    TEST_ASSERT_TRUE(engine.beginStorage(100));
    TEST_ASSERT_FALSE(engine.isSetupCompleted());

    // First-time setup creates Administrador (rank 0) + root user
    TEST_ASSERT_TRUE(engine.bootstrapInitialSetup(
        "u-root-001", "root.admin", makeInitialPrefs(), 200, 1700000000));
    TEST_ASSERT_TRUE(engine.isSetupCompleted());
    TEST_ASSERT_EQUAL_STRING("lock mode", engine.currentMode().c_str());

    // Second bootstrap attempt must be permanently rejected
    TEST_ASSERT_FALSE(engine.bootstrapInitialSetup(
        "u-evil-999", "attacker", makeInitialPrefs(), 300, 1700000010));

    // Debounce tick persists preferences, groups, and users without caller touching StorageManager
    engine.tickStorage(200 + kConfigDebounceMs);
    TEST_ASSERT_TRUE(backend.exists(kPreferencesPath));
    TEST_ASSERT_TRUE(backend.exists(kGroupsPath));
    TEST_ASSERT_TRUE(backend.exists(kUsersPath));
    TEST_ASSERT_TRUE(backend.exists(kLogsPath));  // SYSTEM_BOOTSTRAPPED was critical

    // Reload into a fresh PermissionEngine instance
    PermissionEngine reloaded(backend);
    TEST_ASSERT_TRUE(reloaded.beginStorage(6000));
    TEST_ASSERT_TRUE(reloaded.isSetupCompleted());
    TEST_ASSERT_TRUE(reloaded.hasPermissionInGroup("u-root-001", "g-admin-000", PERM_ALL));
}

static void test_bootstrap_explicit_flush_reloads_as_loaded() {
    InMemoryStorageBackend backend;
    PermissionEngine engine(backend);
    TEST_ASSERT_TRUE(engine.beginStorage(10));
    TEST_ASSERT_TRUE(engine.storageInitializationState() ==
                     StorageInitializationState::FirstBoot);

    TEST_ASSERT_TRUE(engine.bootstrapInitialSetup(
        "u-littlefs-demo", "LittleFS Demo Admin", SystemPreferences{}, 20, 0));
    TEST_ASSERT_TRUE(engine.flushStorage(21));
    TEST_ASSERT_TRUE(backend.exists(kPreferencesPath));
    TEST_ASSERT_TRUE(backend.exists(kGroupsPath));
    TEST_ASSERT_TRUE(backend.exists(kUsersPath));

    PermissionEngine reloaded(backend);
    TEST_ASSERT_TRUE(reloaded.beginStorage(30));
    TEST_ASSERT_TRUE(reloaded.storageInitializationState() ==
                     StorageInitializationState::Loaded);
    TEST_ASSERT_TRUE(reloaded.isSetupCompleted());
    TEST_ASSERT_EQUAL_UINT32(1, reloaded.groupCount());
    TEST_ASSERT_EQUAL_UINT32(1, reloaded.userCount());
    TEST_ASSERT_TRUE(reloaded.hasPermissionInGroup(
        "u-littlefs-demo", "g-admin-000", PERM_ALL));
}

static void test_gatekeeper_hierarchy_and_non_escalation() {
    InMemoryStorageBackend backend;
    PermissionEngine engine(backend);
    TEST_ASSERT_TRUE(engine.beginStorage(0));
    TEST_ASSERT_TRUE(engine.bootstrapInitialSetup(
        "u-root-001", "root.admin", makeInitialPrefs(), 100, 1700000000));

    const ChronoPoint mon1000 = makeChronoPoint(1, 10, 0);
    const ChronoPoint mon2000 = makeChronoPoint(1, 20, 0);

    // Root creates Laboratory group (rank 2) with manager and member roles
    Group lab;
    lab.uuid = "g-lab-002";
    lab.name = "Laboratory";
    lab.rank = 2;
    lab.defaultChronoPie = {
        "chrono-lab-default",
        "America/Sao_Paulo",
        { makeChronoPeriod("wk", DAY_WEEKDAYS, "08:00", "18:00",
                           PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_USERS_CREATE |
                           PERM_USERS_EDIT | PERM_SYS_CONFIG | PERM_LOGS_VIEW) }
    };
    lab.roles.push_back({
        "manager", 0,
        PERM_DOOR_OPEN | PERM_DOOR_LOCK | PERM_USERS_CREATE |
        PERM_USERS_EDIT | PERM_SYS_CONFIG, {}
    });
    lab.roles.push_back({ "member", 2, PERM_DOOR_OPEN, {} });

    TEST_ASSERT_TRUE(engine.createGroupAuthorized(
        "u-root-001", lab, mon1000, 200, 1700000005, "192.168.1.10"));

    // Root creates Maria as Lab manager and Jao as Lab member (with pre-filled grant attempt stripped!)
    User mariaInput{ "u-maria-002", "maria.mgr", false, {} };
    TEST_ASSERT_TRUE(engine.createUserAuthorized(
        "u-root-001", mariaInput, "g-lab-002", "manager", mon1000, 300, 1700000010, "192.168.1.10"));

    User dirtyCandidate;
    dirtyCandidate.uuid = "u-jao-003";
    dirtyCandidate.name = "jao.member";
    dirtyCandidate.memberships.push_back({ "g-admin-000", "root", PERM_ALL, PERM_NONE, {} });
    TEST_ASSERT_TRUE(engine.createUserAuthorized(
        "u-maria-002", dirtyCandidate, "g-lab-002", "member", mon1000, 400, 1700000015, "192.168.1.20"));
    TEST_ASSERT_FALSE(engine.isRootUser(*engine.findUser("u-jao-003")));

    // Non-escalation: Maria lacks PERM_LOGS_VIEW, so she cannot grant PERM_LOGS_VIEW to Jao
    TEST_ASSERT_FALSE(engine.grantPermissionAuthorized(
        "u-maria-002", "u-jao-003", "g-lab-002", PERM_LOGS_VIEW, mon1000, 500, 1700000020));

    // Maria DOES hold PERM_DOOR_LOCK at 10:00, so she CAN grant it to Jao
    TEST_ASSERT_TRUE(engine.grantPermissionAuthorized(
        "u-maria-002", "u-jao-003", "g-lab-002", PERM_DOOR_LOCK, mon1000, 600, 1700000025));

    // Member Jao cannot suspend Maria (higher rank) or create groups/users
    TEST_ASSERT_FALSE(engine.setUserSuspendedAuthorized(
        "u-jao-003", "u-maria-002", true, mon1000, 700, 1700000030));
    TEST_ASSERT_FALSE(engine.createGroupAuthorized(
        "u-jao-003", Group{ "g-evil", "Evil", 1, {}, {} }, mon1000, 800, 1700000035));

    // Maria cannot create a rank-0 or rank-1 group (outranks Lab rank 2)
    TEST_ASSERT_FALSE(engine.createGroupAuthorized(
        "u-maria-002", Group{ "g-higher", "Higher", 1, {}, {} }, mon1000, 850, 1700000038));

    // Door authorization respects Chrono-Pie & logs outcome
    AuthDecision dAllow = engine.authorizeDoorAction(
        "u-jao-003", PERM_DOOR_OPEN, mon1000, 900, 1700000040, "rfid");
    TEST_ASSERT_TRUE(dAllow.allowed);
    TEST_ASSERT_EQUAL_STRING("g-lab-002", dAllow.matchedGroupUuid.c_str());

    AuthDecision dDeny = engine.authorizeDoorAction(
        "u-jao-003", PERM_DOOR_OPEN, mon2000, 950, 1700000045, "rfid");
    TEST_ASSERT_FALSE(dDeny.allowed);
}

static void test_gatekeeper_preferences_redaction_and_logs() {
    InMemoryStorageBackend backend;
    PermissionEngine engine(backend);
    TEST_ASSERT_TRUE(engine.beginStorage(0));
    TEST_ASSERT_TRUE(engine.bootstrapInitialSetup(
        "u-root-001", "root.admin", makeInitialPrefs(), 100, 1700000000));

    const ChronoPoint mon1000 = makeChronoPoint(1, 10, 0);

    Group lab;
    lab.uuid = "g-lab-002";
    lab.name = "Laboratory";
    lab.rank = 2;
    lab.defaultChronoPie = {
        "chrono-lab", "America/Sao_Paulo",
        { makeChronoPeriod("wk", DAY_WEEKDAYS, "08:00", "18:00", PERM_SYS_CONFIG | PERM_LOGS_VIEW) }
    };
    lab.roles.push_back({ "cfg", 1, PERM_SYS_CONFIG, {} });
    TEST_ASSERT_TRUE(engine.createGroupAuthorized("u-root-001", lab, mon1000, 200));

    User cfgUser{ "u-cfg-002", "cfg.user", false, {} };
    TEST_ASSERT_TRUE(engine.createUserAuthorized(
        "u-root-001", cfgUser, "g-lab-002", "cfg", mon1000, 300));

    // Non-root with system.configure reads preferences with Wi-Fi password redacted
    SystemPreferences cfgRead;
    TEST_ASSERT_TRUE(engine.getPreferencesAuthorized("u-cfg-002", mon1000, cfgRead));
    TEST_ASSERT_EQUAL_STRING("********", cfgRead.networkPassword.c_str());

    // Root reads unredacted Wi-Fi password
    SystemPreferences rootRead;
    TEST_ASSERT_TRUE(engine.getPreferencesAuthorized("u-root-001", mon1000, rootRead));
    TEST_ASSERT_EQUAL_STRING("super-secret-wifi-pass", rootRead.networkPassword.c_str());

    // Attempting to reset setupCompleted via updatePreferencesAuthorized is ignored
    SystemPreferences attempt = cfgRead;
    attempt.setupCompleted = false;
    attempt.currentMode = "peace mode";
    TEST_ASSERT_TRUE(engine.updatePreferencesAuthorized(
        "u-cfg-002", attempt, mon1000, 400, 1700000050, "192.168.1.33"));
    TEST_ASSERT_TRUE(engine.isSetupCompleted());
    TEST_ASSERT_EQUAL_STRING("peace mode", engine.currentMode().c_str());

    // cfgUser lacks PERM_LOGS_VIEW -> readLogsAuthorized must fail and record denial
    std::vector<LogEntry> deniedLogs;
    TEST_ASSERT_FALSE(engine.readLogsAuthorized(
        "u-cfg-002", mon1000, 500, 1700000060, deniedLogs, 50, "192.168.1.33"));

    // Root reads combined (flushed + queued) audit logs through Gatekeeper
    std::vector<LogEntry> rootLogs;
    TEST_ASSERT_TRUE(engine.readLogsAuthorized(
        "u-root-001", mon1000, 600, 1700000070, rootLogs, 50, "192.168.1.10"));
    TEST_ASSERT_TRUE(rootLogs.size() >= 4);
    TEST_ASSERT_TRUE(engine.flushStorage(700));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_bootstrap_once_and_persist);
    RUN_TEST(test_bootstrap_explicit_flush_reloads_as_loaded);
    RUN_TEST(test_gatekeeper_hierarchy_and_non_escalation);
    RUN_TEST(test_gatekeeper_preferences_redaction_and_logs);
    return UNITY_END();
}
