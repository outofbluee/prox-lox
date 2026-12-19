#include <map>
#include <string>
#include <unity.h>
#include "storage/IStorageBackend.h"
#include "storage/JsonCodec.h"
#include "storage/ProvisioningIdAuthorization.h"
#include "storage/StorageManager.h"

using namespace proxlox;

namespace {

class InMemoryStorageBackend : public IStorageBackend {
public:
    std::map<std::string, std::string> files;
    bool failAtomicWrites = false;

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
        if (failAtomicWrites) return false;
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

struct FakeProvisioningNvs {
    bool hasHighWater = false;
    uint32_t highWater = 0;
    bool hasLegacyId = false;
    uint32_t legacyId = 0;
    ProvisioningStoreWrite writeResult = ProvisioningStoreWrite::Ok;
    bool failConfirmation = false;
};

class FakeProvisioningIdStore : public IProvisioningIdStore {
public:
    explicit FakeProvisioningIdStore(FakeProvisioningNvs& nvs) : nvs_(nvs) {}

    ProvisioningStoreRead readHighWater(uint32_t& outId) override {
        if (!nvs_.hasHighWater) return ProvisioningStoreRead::NotFound;
        outId = nvs_.highWater;
        return ProvisioningStoreRead::Ok;
    }

    ProvisioningStoreRead readLegacyId(uint32_t& outId) override {
        if (!nvs_.hasLegacyId) return ProvisioningStoreRead::NotFound;
        outId = nvs_.legacyId;
        return ProvisioningStoreRead::Ok;
    }

    ProvisioningStoreWrite writeHighWater(uint32_t id) override {
        if (nvs_.writeResult != ProvisioningStoreWrite::Ok) return nvs_.writeResult;
        nvs_.hasHighWater = true;
        nvs_.highWater = id;
        return ProvisioningStoreWrite::Ok;
    }

    ProvisioningStoreRead confirmHighWater(uint32_t& outId) override {
        if (nvs_.failConfirmation) return ProvisioningStoreRead::Error;
        return readHighWater(outId);
    }

private:
    FakeProvisioningNvs& nvs_;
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

static void test_storage_begin_first_boot_classification() {
    InMemoryStorageBackend backend;
    PermissionEngine engine(backend);
    Group stale;
    stale.uuid = "stale";
    TEST_ASSERT_TRUE(engine.addGroup(stale));

    TEST_ASSERT_TRUE(engine.beginStorage(100));
    TEST_ASSERT_TRUE(engine.storageInitializationState() == StorageInitializationState::FirstBoot);
    TEST_ASSERT_EQUAL_UINT32(0, engine.groupCount());
    TEST_ASSERT_EQUAL_UINT32(0, engine.userCount());
}

static void test_storage_begin_loads_complete_set() {
    InMemoryStorageBackend backend;
    backend.files[kPreferencesPath] = R"({"setup_completed":true,"current-mode":"peace mode"})";
    backend.files[kGroupsPath] = R"({"groups":[{"g-UUID":"g1","g-name":"Group","rank":1,"roles":{"member":{"rank":1,"permissions":["open"]}}}]})";
    backend.files[kUsersPath] = R"({"users":[{"u-UUID":"u1","u-name":"User","suspended":false,"groups":[{"g-UUID":"g1","role":"member"}]}]})";

    PermissionEngine engine(backend);
    TEST_ASSERT_TRUE(engine.beginStorage(200));
    TEST_ASSERT_TRUE(engine.storageInitializationState() == StorageInitializationState::Loaded);
    TEST_ASSERT_EQUAL_UINT32(1, engine.groupCount());
    TEST_ASSERT_EQUAL_UINT32(1, engine.userCount());
    TEST_ASSERT_TRUE(engine.isSetupCompleted());
    TEST_ASSERT_EQUAL_STRING("peace mode", engine.currentMode().c_str());
}

static void test_storage_begin_rejects_partial_file_set() {
    InMemoryStorageBackend backend;
    backend.files[kPreferencesPath] = R"({})";
    backend.files[kGroupsPath] = R"({"groups":[]})";

    PermissionEngine engine(backend);
    Group sentinel;
    sentinel.uuid = "sentinel";
    TEST_ASSERT_TRUE(engine.addGroup(sentinel));
    TEST_ASSERT_FALSE(engine.beginStorage(300));
    TEST_ASSERT_TRUE(engine.storageInitializationState() == StorageInitializationState::Failed);
    TEST_ASSERT_EQUAL_UINT32(1, engine.groupCount());
    TEST_ASSERT_EQUAL_STRING("sentinel", engine.groups()[0].uuid.c_str());
}

static void test_storage_begin_rejects_invalid_json_without_partial_commit() {
    InMemoryStorageBackend backend;
    backend.files[kPreferencesPath] = R"({})";
    backend.files[kGroupsPath] = R"({"groups":[{"g-UUID":"loaded-too-early","g-name":"Group"}]})";
    backend.files[kUsersPath] = R"({invalid json)";

    PermissionEngine engine(backend);
    Group sentinel;
    sentinel.uuid = "sentinel";
    TEST_ASSERT_TRUE(engine.addGroup(sentinel));
    TEST_ASSERT_FALSE(engine.beginStorage(400));
    TEST_ASSERT_TRUE(engine.storageInitializationState() == StorageInitializationState::Failed);
    TEST_ASSERT_EQUAL_UINT32(1, engine.groupCount());
    TEST_ASSERT_EQUAL_STRING("sentinel", engine.groups()[0].uuid.c_str());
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
    storage.markUsersDirty(3200);

    storage.tick(5000, engine);  // Only 1800ms since last dirty mark (3200)
    TEST_ASSERT_EQUAL_UINT32(0, storage.flashWriteCount());
    TEST_ASSERT_TRUE(storage.hasPendingConfigWrites());

    storage.tick(8200, engine);  // 5000ms idle reached -> 3 atomic writes (prefs + groups + users)
    TEST_ASSERT_EQUAL_UINT32(3, storage.flashWriteCount());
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

static void test_tick_reports_flush_failure_without_losing_readiness() {
    InMemoryStorageBackend backend;
    backend.files[kPreferencesPath] = R"({})";
    backend.files[kGroupsPath] = R"({"groups":[]})";
    backend.files[kUsersPath] = R"({"users":[]})";

    PermissionEngine engine;
    StorageManager storage(backend);
    TEST_ASSERT_TRUE(storage.begin(engine, 0));
    TEST_ASSERT_TRUE(storage.initializationState() == StorageInitializationState::Loaded);

    SystemPreferences updated = storage.preferences();
    updated.currentMode = "peace mode";
    storage.updatePreferences(updated, 100);
    backend.failAtomicWrites = true;
    TEST_ASSERT_FALSE(storage.tick(100 + kConfigDebounceMs, engine));
    TEST_ASSERT_TRUE(storage.initializationState() == StorageInitializationState::Loaded);
    TEST_ASSERT_TRUE(storage.hasPendingConfigWrites());

    backend.failAtomicWrites = false;
    TEST_ASSERT_TRUE(storage.tick(101 + kConfigDebounceMs, engine));
    TEST_ASSERT_TRUE(storage.initializationState() == StorageInitializationState::Loaded);
    TEST_ASSERT_FALSE(storage.hasPendingConfigWrites());
}

static void test_provisioning_ids_are_monotonic_and_persistent() {
    FakeProvisioningNvs nvs;
    FakeProvisioningIdStore firstBootStore(nvs);
    constexpr uint32_t idA = 0x80000001U;
    constexpr uint32_t idB = 0x80000002U;

    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(idA, firstBootStore) ==
                     ProvisioningIdResult::Authorized);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(idB, firstBootStore) ==
                     ProvisioningIdResult::Authorized);
    TEST_ASSERT_TRUE(nvs.hasHighWater);
    TEST_ASSERT_EQUAL_UINT32(idB, nvs.highWater);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(idA, firstBootStore) ==
                     ProvisioningIdResult::AlreadyConsumed);

    // A new store object models a reboot while the NVS contents persist.
    FakeProvisioningIdStore afterReboot(nvs);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(idA, afterReboot) ==
                     ProvisioningIdResult::AlreadyConsumed);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(idB, afterReboot) ==
                     ProvisioningIdResult::AlreadyConsumed);
}

static void test_provisioning_migrates_legacy_ids_and_reserves_old_range() {
    FakeProvisioningNvs nvs;
    nvs.hasLegacyId = true;
    nvs.legacyId = 77;
    FakeProvisioningIdStore store(nvs);

    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(77, store) ==
                     ProvisioningIdResult::AlreadyConsumed);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(0x7fffffffU, store) ==
                     ProvisioningIdResult::AlreadyConsumed);
    TEST_ASSERT_TRUE(ProvisioningIdAuthorization::consume(0x80000000U, store) ==
                     ProvisioningIdResult::Authorized);
}

static void test_provisioning_persistence_failures_never_format() {
    for (ProvisioningStoreWrite failure : {ProvisioningStoreWrite::Error,
                                           ProvisioningStoreWrite::NoSpace}) {
        FakeProvisioningNvs nvs;
        nvs.writeResult = failure;
        FakeProvisioningIdStore store(nvs);
        unsigned int formatCalls = 0;

        const ProvisioningFlowResult result = ProvisioningIdAuthorization::run(
            0x80000010U,
            store,
            []() { return false; },
            [&formatCalls]() {
                ++formatCalls;
                return true;
            });

        TEST_ASSERT_TRUE(result == ProvisioningFlowResult::Blocked);
        TEST_ASSERT_EQUAL_UINT32(0, formatCalls);
        TEST_ASSERT_FALSE(nvs.hasHighWater);
    }
}

static void test_provisioning_confirmation_failure_never_formats() {
    FakeProvisioningNvs nvs;
    nvs.failConfirmation = true;
    FakeProvisioningIdStore store(nvs);
    unsigned int formatCalls = 0;

    const ProvisioningFlowResult result = ProvisioningIdAuthorization::run(
        0x80000020U,
        store,
        []() { return false; },
        [&formatCalls]() {
            ++formatCalls;
            return true;
        });

    TEST_ASSERT_TRUE(result == ProvisioningFlowResult::Blocked);
    TEST_ASSERT_EQUAL_UINT32(0, formatCalls);
}

static void test_provisioning_persists_id_before_format_callback() {
    FakeProvisioningNvs nvs;
    FakeProvisioningIdStore store(nvs);
    bool formatSawCommittedId = false;
    unsigned int mountCalls = 0;

    const ProvisioningFlowResult result = ProvisioningIdAuthorization::run(
        0x80000030U,
        store,
        [&mountCalls]() { return ++mountCalls > 1; },
        [&nvs, &formatSawCommittedId]() {
            formatSawCommittedId = nvs.hasHighWater &&
                                   nvs.highWater == 0x80000030U;
            return true;
        });

    TEST_ASSERT_TRUE(result == ProvisioningFlowResult::FormattedAndMounted);
    TEST_ASSERT_EQUAL_UINT32(2, mountCalls);
    TEST_ASSERT_TRUE(formatSawCommittedId);
}

static void test_zero_provisioning_id_never_formats() {
    FakeProvisioningNvs nvs;
    FakeProvisioningIdStore store(nvs);
    unsigned int mountCalls = 0;
    unsigned int formatCalls = 0;

    const ProvisioningFlowResult result = ProvisioningIdAuthorization::run(
        0,
        store,
        [&mountCalls]() {
            ++mountCalls;
            return false;
        },
        [&formatCalls]() {
            ++formatCalls;
            return true;
        });

    TEST_ASSERT_TRUE(result == ProvisioningFlowResult::Disabled);
    TEST_ASSERT_EQUAL_UINT32(0, mountCalls);
    TEST_ASSERT_EQUAL_UINT32(0, formatCalls);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_preferences_json_roundtrip);
    RUN_TEST(test_groups_and_users_roundtrip);
    RUN_TEST(test_storage_begin_first_boot_classification);
    RUN_TEST(test_storage_begin_loads_complete_set);
    RUN_TEST(test_storage_begin_rejects_partial_file_set);
    RUN_TEST(test_storage_begin_rejects_invalid_json_without_partial_commit);
    RUN_TEST(test_ram_debounce_and_reload);
    RUN_TEST(test_log_queue_triggers_and_16kb_rotation);
    RUN_TEST(test_tick_reports_flush_failure_without_losing_readiness);
    RUN_TEST(test_provisioning_ids_are_monotonic_and_persistent);
    RUN_TEST(test_provisioning_migrates_legacy_ids_and_reserves_old_range);
    RUN_TEST(test_provisioning_persistence_failures_never_format);
    RUN_TEST(test_provisioning_confirmation_failure_never_formats);
    RUN_TEST(test_provisioning_persists_id_before_format_callback);
    RUN_TEST(test_zero_provisioning_id_never_formats);
    return UNITY_END();
}
