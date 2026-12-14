#include <map>
#include <string>
#include <unity.h>
#include "storage/IStorageBackend.h"
#include "storage/JsonCodec.h"
#include "storage/StorageManager.h"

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

}  // namespace

void setUp() {}
void tearDown() {}

static void test_preferences_json_roundtrip() {
    SystemPreferences prefs;
    prefs.sWebConnection     = true;
    prefs.networkSsid        = "Lab-Secure";
    prefs.networkPassword    = "s3cr3t";
    prefs.useStaticIp        = true;
    prefs.staticIp           = "192.168.10.50";
    prefs.gateway            = "192.168.10.1";
    prefs.subnet             = "255.255.255.0";
    prefs.dns1               = "1.1.1.1";
    prefs.ntpServer          = "pool.ntp.br";
    prefs.ntpSyncIntervalMin = 30;
    prefs.timezone           = "America/Sao_Paulo";
    prefs.currentMode        = "peace mode";
    prefs.setupCompleted     = true;

    String json;
    TEST_ASSERT_TRUE(JsonCodec::serializePreferences(prefs, json));

    SystemPreferences decoded;
    TEST_ASSERT_TRUE(JsonCodec::deserializePreferences(json.c_str(), decoded));
    TEST_ASSERT_TRUE(decoded.sWebConnection);
    TEST_ASSERT_EQUAL_STRING("Lab-Secure", decoded.networkSsid.c_str());
    TEST_ASSERT_TRUE(decoded.useStaticIp);
    TEST_ASSERT_EQUAL_STRING("192.168.10.50", decoded.staticIp.c_str());
    TEST_ASSERT_EQUAL_STRING("pool.ntp.br", decoded.ntpServer.c_str());
    TEST_ASSERT_EQUAL_UINT32(30, decoded.ntpSyncIntervalMin);
    TEST_ASSERT_EQUAL_STRING("peace mode", decoded.currentMode.c_str());
    TEST_ASSERT_TRUE(decoded.setupCompleted);
}

static void test_groups_and_users_roundtrip() {
    PermissionEngine src;

    Group lab;
    lab.uuid = "g-lab-002";
    lab.name = "Laboratory";
    lab.rank = 2;
    lab.defaultChronoPie = {
        "chrono-lab-default",
        "America/Sao_Paulo",
        { makeChronoPeriod("wk", DAY_WEEKDAYS, "08:00", "18:00", PERM_DOOR_OPEN) }
    };
    lab.roles.push_back({ "manager", 0, PERM_DOOR_OPEN | PERM_DOOR_LOCK, {} });
    lab.roles.push_back({ "member", 2, PERM_DOOR_OPEN, {} });
    src.addGroup(lab);

    User jao{ "u-jao-002", "jao.silva", false, {} };
    src.addUser(jao);
    src.assignUserToGroup("u-jao-002", "g-lab-002", "member");
    src.grantInGroup("u-jao-002", "g-lab-002", PERM_DOOR_LOCK);

    String groupsJson;
    String usersJson;
    TEST_ASSERT_TRUE(JsonCodec::serializeGroups(src, groupsJson));
    TEST_ASSERT_TRUE(JsonCodec::serializeUsers(src, usersJson));

    PermissionEngine dst;
    TEST_ASSERT_TRUE(JsonCodec::deserializeGroups(groupsJson.c_str(), dst));
    TEST_ASSERT_TRUE(JsonCodec::deserializeUsers(usersJson.c_str(), dst));

    const ChronoPoint mon1000 = makeChronoPoint(1, 10, 0);
    const ChronoPoint mon2000 = makeChronoPoint(1, 20, 0);
    TEST_ASSERT_TRUE(dst.hasPermissionInGroup("u-jao-002", "g-lab-002", PERM_DOOR_LOCK));
    TEST_ASSERT_TRUE(dst.hasPermissionInGroupAt("u-jao-002", "g-lab-002", PERM_DOOR_OPEN, mon1000));
    TEST_ASSERT_FALSE(dst.hasPermissionInGroupAt("u-jao-002", "g-lab-002", PERM_DOOR_OPEN, mon2000));
}

static void test_ram_debounce_and_reload() {
    InMemoryStorageBackend backend;
    PermissionEngine engine;
    StorageManager storage(backend);
    TEST_ASSERT_TRUE(storage.begin(engine, 1000));

    // Multiple rapid edits within 5s debounce should result in 0 immediate flash writes
    SystemPreferences p = storage.preferences();
    p.networkSsid = "Net-1";
    storage.updatePreferences(p, 1500);
    p.networkSsid = "Net-2";
    p.staticIp = "10.0.0.50";
    p.useStaticIp = true;
    storage.updatePreferences(p, 3000);
    storage.markGroupsDirty(3200);

    storage.tick(5000, engine);  // Only 1800ms since last dirty mark (3200)
    TEST_ASSERT_EQUAL_UINT32(0, storage.flashWriteCount());
    TEST_ASSERT_TRUE(storage.hasPendingConfigWrites());

    storage.tick(8200, engine);  // 5000ms idle reached -> 2 atomic writes (prefs + groups)
    TEST_ASSERT_EQUAL_UINT32(2, storage.flashWriteCount());
    TEST_ASSERT_FALSE(storage.hasPendingConfigWrites());

    // Verify persisted preferences reload cleanly
    PermissionEngine reloadedEngine;
    StorageManager reloaded(backend);
    TEST_ASSERT_TRUE(reloaded.begin(reloadedEngine, 9000));
    TEST_ASSERT_EQUAL_STRING("Net-2", reloaded.preferences().networkSsid.c_str());
    TEST_ASSERT_EQUAL_STRING("10.0.0.50", reloaded.preferences().staticIp.c_str());
    TEST_ASSERT_EQUAL_STRING(kDefaultNtpServer, reloaded.preferences().ntpServer.c_str());
}

static void test_log_queue_triggers_and_16kb_rotation() {
    InMemoryStorageBackend backend;
    PermissionEngine engine;
    StorageManager storage(backend);
    TEST_ASSERT_TRUE(storage.begin(engine, 0));

    // 1. Non-critical logs stay buffered in RAM until 75% (kLogHighWaterCount = 24)
    for (size_t i = 0; i < kLogHighWaterCount - 1; ++i) {
        LogEntry e{ 1700000000U + static_cast<uint32_t>(i), "AUTH_GRANTED",
                    "u-jao-002", "g-lab-002", "rfid", "", "ok", false };
        TEST_ASSERT_TRUE(storage.enqueueLog(e, 1000 + static_cast<uint32_t>(i)));
    }
    TEST_ASSERT_EQUAL_UINT32(kLogHighWaterCount - 1, storage.queuedLogCount());
    TEST_ASSERT_EQUAL_UINT32(0, storage.flashWriteCount());

    // 2. Pushing the 24th item hits 75% high-water mark -> batch flush!
    LogEntry trigger{ 1700000024U, "AUTH_GRANTED", "u-jao-002", "g-lab-002", "rfid", "", "hw", false };
    TEST_ASSERT_TRUE(storage.enqueueLog(trigger, 2000));
    TEST_ASSERT_EQUAL_UINT32(0, storage.queuedLogCount());
    TEST_ASSERT_EQUAL_UINT32(1, storage.flashWriteCount());
    TEST_ASSERT_TRUE(backend.exists(kLogsPath));

    // 3. Critical security event flushes immediately even with 1 entry
    LogEntry crit{ 1700000030U, "TAMPER_LOCKOUT", "unknown", "", "rfid", "", "5 fails", true };
    TEST_ASSERT_TRUE(storage.enqueueLog(crit, 3000));
    TEST_ASSERT_EQUAL_UINT32(0, storage.queuedLogCount());
    TEST_ASSERT_EQUAL_UINT32(2, storage.flashWriteCount());

    // 4. Low heap flushes immediately
    LogEntry lowHeapEntry{ 1700000040U, "AUTH_DENIED", "u-guest", "", "rfid", "", "mem", false };
    TEST_ASSERT_TRUE(storage.enqueueLog(lowHeapEntry, 4000, kMinFreeHeapBytes - 1024));
    TEST_ASSERT_EQUAL_UINT32(0, storage.queuedLogCount());
    TEST_ASSERT_EQUAL_UINT32(3, storage.flashWriteCount());

    // 5. Time-based tick flush (60s)
    LogEntry timed{ 1700000050U, "MODE_CHANGED", "u-root-001", "", "web", "192.168.1.5", "peace", false };
    TEST_ASSERT_TRUE(storage.enqueueLog(timed, 5000));
    TEST_ASSERT_EQUAL_UINT32(1, storage.queuedLogCount());
    storage.tick(4000 + kLogFlushIntervalMs, engine);
    TEST_ASSERT_EQUAL_UINT32(0, storage.queuedLogCount());
    TEST_ASSERT_EQUAL_UINT32(4, storage.flashWriteCount());

    // 6. Rotation at 16 KB (kLogMaxBytes = 16384)
    for (int batch = 0; batch < 10 && !backend.exists(kLogsPrevPath); ++batch) {
        for (size_t i = 0; i < kLogHighWaterCount; ++i) {
            LogEntry filler{ 1700001000U + static_cast<uint32_t>(i),
                             "API_CALL", "u-jao-002", "g-lab-002", "api",
                             "192.168.1.44", "status check payload for rotation test", false };
            TEST_ASSERT_TRUE(storage.enqueueLog(filler, 70000 + static_cast<uint32_t>(batch * 100 + i)));
        }
    }
    TEST_ASSERT_TRUE(backend.exists(kLogsPrevPath));
    TEST_ASSERT_TRUE(backend.fileSize(kLogsPrevPath) > 0);
    TEST_ASSERT_TRUE(backend.fileSize(kLogsPath) < kLogMaxBytes);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_preferences_json_roundtrip);
    RUN_TEST(test_groups_and_users_roundtrip);
    RUN_TEST(test_ram_debounce_and_reload);
    RUN_TEST(test_log_queue_triggers_and_16kb_rotation);
    return UNITY_END();
}
