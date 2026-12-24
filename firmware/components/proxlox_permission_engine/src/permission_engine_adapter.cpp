#include "permission_engine_adapter.h"

#include <Arduino.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <type_traits>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "sdkconfig.h"
#include "permission_engine/PermissionEngine.h"
#include "storage/LittleFsBackend.h"
#include "storage/JsonCodec.h"
#include "storage/ProvisioningIdAuthorization.h"

namespace {

struct SnapshotGroup {
    const char *uuid;
    const char *name;
    const char *chronoPieId;
    uint8_t rank;
    size_t firstRole;
    size_t roleCount;
};

struct SnapshotRole {
    const char *name;
    const char *chronoPieId;
    uint8_t rank;
    uint32_t permissions;
};

struct SnapshotChronoPie {
    const char *id;
    const char *timezone;
    size_t firstPeriod;
    size_t periodCount;
};

struct SnapshotPeriod {
    const char *id;
    uint8_t daysMask;
    uint16_t startMinute;
    uint16_t endMinute;
    uint32_t permissions;
};

struct SnapshotUser {
    const char *uuid;
    const char *name;
    bool suspended;
    size_t firstMembership;
    size_t membershipCount;
};

struct SnapshotMembership {
    const char *groupUuid;
    const char *roleName;
    const char *chronoPieId;
    uint32_t grantMask;
    uint32_t denyMask;
};

struct SnapshotLog {
    uint32_t timestamp;
    const char *event;
    const char *actorUuid;
    const char *groupUuid;
    const char *source;
    const char *srcIp;
    const char *detail;
    bool critical;
};

SemaphoreHandle_t initializationMutex()
{
    static SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
    return mutex;
}

class MutexGuard {
public:
    explicit MutexGuard(SemaphoreHandle_t mutex)
        : mutex_(mutex), locked_(mutex_ != nullptr &&
                                 xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE)
    {
    }

    ~MutexGuard()
    {
        if (locked_) {
            xSemaphoreGive(mutex_);
        }
    }

    bool isLocked() const
    {
        return locked_;
    }

    MutexGuard(const MutexGuard&) = delete;
    MutexGuard& operator=(const MutexGuard&) = delete;

private:
    SemaphoreHandle_t mutex_;
    bool locked_;
};

template <typename T>
class MallocArray {
public:
    explicit MallocArray(size_t count)
        : data_(nullptr), count_(count),
          overflow_(count > std::numeric_limits<size_t>::max() / sizeof(T))
    {
        static_assert(std::is_trivially_default_constructible<T>::value,
                      "snapshot array elements must be trivially constructible");
        static_assert(std::is_trivially_destructible<T>::value,
                      "snapshot array elements must be trivially destructible");
        if (count != 0 && !overflow_) {
            data_ = static_cast<T *>(std::calloc(count, sizeof(T)));
            if (data_ != nullptr) {
                for (size_t i = 0; i < count; ++i) {
                    ::new (static_cast<void *>(data_ + i)) T{};
                }
            }
        }
    }

    ~MallocArray()
    {
        std::free(data_);
    }

    bool allocationFailed() const
    {
        return count_ != 0 && data_ == nullptr && !overflow_;
    }

    bool overflowed() const
    {
        return overflow_;
    }

    T *get() const
    {
        return data_;
    }

    T *release()
    {
        T *released = data_;
        data_ = nullptr;
        return released;
    }

    MallocArray(const MallocArray&) = delete;
    MallocArray& operator=(const MallocArray&) = delete;

private:
    T *data_;
    size_t count_;
    bool overflow_;
};

bool addSize(size_t *total, size_t addition)
{
    if (total == nullptr || addition > std::numeric_limits<size_t>::max() - *total) {
        return false;
    }
    *total += addition;
    return true;
}

bool addTextSize(size_t *total, const String& text)
{
    const size_t length = static_cast<size_t>(text.length());
    if (length == std::numeric_limits<size_t>::max()) {
        return false;
    }
    return addSize(total, length + 1U);
}

bool stringsEqual(const String& left, const String& right)
{
    const size_t leftLength = static_cast<size_t>(left.length());
    const size_t rightLength = static_cast<size_t>(right.length());
    return leftLength == rightLength &&
           (leftLength == 0 ||
            std::memcmp(left.c_str(), right.c_str(), leftLength) == 0);
}

bool chronoPieContentsEqual(const proxlox::ChronoPie& left,
                            const proxlox::ChronoPie& right)
{
    if (!stringsEqual(left.timezone, right.timezone) ||
        left.periods.size() != right.periods.size()) {
        return false;
    }

    for (size_t i = 0; i < left.periods.size(); ++i) {
        const proxlox::ChronoPeriod& leftPeriod = left.periods[i];
        const proxlox::ChronoPeriod& rightPeriod = right.periods[i];
        if (!stringsEqual(leftPeriod.id, rightPeriod.id) ||
            leftPeriod.daysMask != rightPeriod.daysMask ||
            leftPeriod.startMinute != rightPeriod.startMinute ||
            leftPeriod.endMinute != rightPeriod.endMinute ||
            leftPeriod.permissions != rightPeriod.permissions) {
            return false;
        }
    }
    return true;
}

bool countDefinedChronoPies(const proxlox::PermissionEngine& engine,
                            size_t *outCount)
{
    if (outCount == nullptr) {
        return false;
    }

    size_t count = 0;
    for (const proxlox::Group& group : engine.groups()) {
        if (group.defaultChronoPie.isDefined() && !addSize(&count, 1U)) {
            return false;
        }
        for (const proxlox::RoleDef& role : group.roles) {
            if (role.chronoPie.isDefined() && !addSize(&count, 1U)) {
                return false;
            }
        }
    }

    for (const proxlox::User& user : engine.users()) {
        for (const proxlox::GroupMembership& membership : user.memberships) {
            if (membership.chronoPie.isDefined() && !addSize(&count, 1U)) {
                return false;
            }
        }
    }

    *outCount = count;
    return true;
}

bool appendChronoPie(const proxlox::ChronoPie& chronoPie,
                     const proxlox::ChronoPie **items,
                     size_t capacity,
                     size_t *count)
{
    if (!chronoPie.isDefined()) {
        return true;
    }
    if (items == nullptr || count == nullptr || *count >= capacity) {
        return false;
    }
    items[*count] = &chronoPie;
    ++(*count);
    return true;
}

bool collectChronoPies(const proxlox::PermissionEngine& engine,
                       const proxlox::ChronoPie **items,
                       size_t capacity,
                       size_t *outCount)
{
    if (outCount == nullptr) {
        return false;
    }

    size_t count = 0;
    for (const proxlox::Group& group : engine.groups()) {
        if (!appendChronoPie(group.defaultChronoPie, items, capacity, &count)) {
            return false;
        }
        for (const proxlox::RoleDef& role : group.roles) {
            if (!appendChronoPie(role.chronoPie, items, capacity, &count)) {
                return false;
            }
        }
    }

    for (const proxlox::User& user : engine.users()) {
        for (const proxlox::GroupMembership& membership : user.memberships) {
            if (!appendChronoPie(membership.chronoPie, items, capacity, &count)) {
                return false;
            }
        }
    }

    *outCount = count;
    return true;
}

bool textFits(const char *source, const char *destination, size_t capacity)
{
    return source != nullptr && destination != nullptr &&
           std::strlen(source) < capacity;
}

void copyText(const char *source, char *destination)
{
    const size_t length = std::strlen(source);
    std::memcpy(destination, source, length + 1U);
}

const char *copyStringToStorage(const String& source, char **cursor)
{
    char *start = *cursor;
    const size_t length = static_cast<size_t>(source.length());
    if (length != 0) {
        std::memcpy(start, source.c_str(), length);
    }
    start[length] = '\0';
    *cursor = start + length + 1U;
    return start;
}

}  // namespace

struct proxlox_permission_engine_snapshot {
    size_t groupCount;
    size_t roleCount;
    size_t userCount;
    size_t membershipCount;
    size_t chronoPieCount;
    size_t periodCount;
    SnapshotGroup *groups;
    SnapshotRole *roles;
    SnapshotUser *users;
    SnapshotMembership *memberships;
    SnapshotChronoPie *chronoPies;
    SnapshotPeriod *periods;
    char *stringStorage;
};

struct proxlox_permission_engine_log_snapshot {
    size_t count;
    SnapshotLog *logs;
    char *stringStorage;
};

namespace {

proxlox::PermissionEngine *engineInstance = nullptr;
proxlox::LittleFsBackend storageBackend;
bool arduinoInitialized = false;
std::atomic<bool> engineInitialized{false};
#if defined(CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID) && \
    CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID > 0
constexpr const char *kProvisionNvsNamespace = "proxlox_lfs";
constexpr const char *kProvisionHighWaterKey = "prov_high";
constexpr const char *kLegacyProvisionIdKey = "prov_id";
constexpr const char *kAdapterTag = "proxlox_engine";

class NvsProvisioningIdStore : public proxlox::IProvisioningIdStore {
public:
    proxlox::ProvisioningStoreRead readHighWater(uint32_t& outId) override
    {
        return readValue(kProvisionHighWaterKey, outId);
    }

    proxlox::ProvisioningStoreRead readLegacyId(uint32_t& outId) override
    {
        return readValue(kLegacyProvisionIdKey, outId);
    }

    proxlox::ProvisioningStoreWrite writeHighWater(uint32_t id) override
    {
        nvs_handle_t handle;
        esp_err_t err = nvs_open(kProvisionNvsNamespace, NVS_READWRITE, &handle);
        if (err != ESP_OK) {
            return mapWriteError(err);
        }

        err = nvs_set_u32(handle, kProvisionHighWaterKey, id);
        if (err == ESP_OK) {
            err = nvs_commit(handle);
        }
        nvs_close(handle);
        return mapWriteError(err);
    }

    proxlox::ProvisioningStoreRead confirmHighWater(uint32_t& outId) override
    {
        return readHighWater(outId);
    }

private:
    static proxlox::ProvisioningStoreRead readValue(const char *key, uint32_t& outValue)
{
        nvs_handle_t handle;
        esp_err_t err = nvs_open(kProvisionNvsNamespace, NVS_READONLY, &handle);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            return proxlox::ProvisioningStoreRead::NotFound;
        }
        if (err != ESP_OK) {
            return proxlox::ProvisioningStoreRead::Error;
        }

        err = nvs_get_u32(handle, key, &outValue);
        nvs_close(handle);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            return proxlox::ProvisioningStoreRead::NotFound;
        }
        return err == ESP_OK ? proxlox::ProvisioningStoreRead::Ok
                             : proxlox::ProvisioningStoreRead::Error;
    }

    static proxlox::ProvisioningStoreWrite mapWriteError(esp_err_t err)
    {
        if (err == ESP_OK) {
            return proxlox::ProvisioningStoreWrite::Ok;
        }
        if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
            return proxlox::ProvisioningStoreWrite::NoSpace;
        }
        return proxlox::ProvisioningStoreWrite::Error;
    }
};
#endif

proxlox_permission_engine_status_t provisionLittleFsIfExplicitlyAuthorized()
{
#if defined(CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID) && \
    CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID > 0
    constexpr uint32_t provisioningId =
        static_cast<uint32_t>(CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID);
    NvsProvisioningIdStore store;
    const proxlox::ProvisioningFlowResult result =
        proxlox::ProvisioningIdAuthorization::run(
            provisioningId,
            store,
            []() { return storageBackend.begin(); },
            []() { return storageBackend.formatPartition(); });
    switch (result) {
    case proxlox::ProvisioningFlowResult::MountedWithoutFormat:
        ESP_LOGI(kAdapterTag, "LittleFS mounted; no format performed (provision ID=%u)",
                 static_cast<unsigned int>(provisioningId));
        return PROXLOX_PERMISSION_ENGINE_OK;
    case proxlox::ProvisioningFlowResult::FormattedAndMounted:
        ESP_LOGI(kAdapterTag,
                 "LittleFS partition spiffs formatted and remounted (provision ID=%u)",
                 static_cast<unsigned int>(provisioningId));
        return PROXLOX_PERMISSION_ENGINE_OK;
    case proxlox::ProvisioningFlowResult::Disabled:
        return PROXLOX_PERMISSION_ENGINE_OK;
    case proxlox::ProvisioningFlowResult::Blocked:
        ESP_LOGE(kAdapterTag,
                 "Provisioning authorization unavailable or consumed; LittleFS not formatted");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_PROVISION;
    case proxlox::ProvisioningFlowResult::FormatFailed:
        ESP_LOGE(kAdapterTag, "Explicit LittleFS partition format failed");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_PROVISION;
    case proxlox::ProvisioningFlowResult::RemountFailed:
        ESP_LOGE(kAdapterTag, "LittleFS remount failed after explicit format");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_PROVISION;
    }
#endif
    return PROXLOX_PERMISSION_ENGINE_OK;
}

void freeSnapshot(proxlox_permission_engine_snapshot_t *snapshot)
{
    if (snapshot == nullptr) {
        return;
    }
    std::free(snapshot->groups);
    std::free(snapshot->roles);
    std::free(snapshot->users);
    std::free(snapshot->memberships);
    std::free(snapshot->chronoPies);
    std::free(snapshot->periods);
    std::free(snapshot->stringStorage);
    std::free(snapshot);
}

void freeLogSnapshot(proxlox_permission_engine_log_snapshot_t *snapshot)
{
    if (snapshot == nullptr) {
        return;
    }
    std::free(snapshot->logs);
    std::free(snapshot->stringStorage);
    std::free(snapshot);
}

bool convertPreferencesInput(
    const proxlox_permission_engine_preferences_input_t *source,
    proxlox::SystemPreferences *outPreferences)
{
    if (source == nullptr || outPreferences == nullptr ||
        source->network_ssid == nullptr || source->network_password == nullptr ||
        source->static_ip == nullptr || source->gateway == nullptr ||
        source->subnet == nullptr || source->dns1 == nullptr ||
        source->ntp_server == nullptr || source->timezone == nullptr ||
        source->current_mode == nullptr) {
        return false;
    }
    outPreferences->sWebConnection = source->s_web_connection;
    outPreferences->networkSsid = source->network_ssid;
    outPreferences->networkPassword = source->network_password;
    outPreferences->useStaticIp = source->use_static_ip;
    outPreferences->staticIp = source->static_ip;
    outPreferences->gateway = source->gateway;
    outPreferences->subnet = source->subnet;
    outPreferences->dns1 = source->dns1;
    outPreferences->ntpServer = source->ntp_server;
    outPreferences->ntpSyncIntervalMin = source->ntp_sync_interval_min;
    outPreferences->timezone = source->timezone;
    outPreferences->currentMode = source->current_mode;
    outPreferences->setupCompleted = source->setup_completed;
    return true;
}

proxlox_permission_engine_status_t engineReadyStatus()
{
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }
    const proxlox::StorageInitializationState state =
        engineInstance->storageInitializationState();
    if (state != proxlox::StorageInitializationState::FirstBoot &&
        state != proxlox::StorageInitializationState::Loaded) {
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }
    return PROXLOX_PERMISSION_ENGINE_OK;
}

bool convertChronoPieInput(
    const proxlox_permission_engine_chrono_pie_input_t *source,
    proxlox::ChronoPie *outPie)
{
    if (outPie == nullptr) {
        return false;
    }
    if (source == nullptr) {
        *outPie = proxlox::ChronoPie{};
        return true;
    }
    if (source->id == nullptr || source->timezone == nullptr ||
        (source->period_count != 0U && source->periods == nullptr)) {
        return false;
    }

    proxlox::ChronoPie converted;
    converted.id = source->id;
    converted.timezone = source->timezone;
    converted.periods.reserve(source->period_count);
    for (size_t i = 0; i < source->period_count; ++i) {
        const proxlox_permission_engine_chrono_period_input_t& period =
            source->periods[i];
        if (period.id == nullptr) {
            return false;
        }
        proxlox::ChronoPeriod convertedPeriod;
        convertedPeriod.id = period.id;
        convertedPeriod.daysMask = period.days_mask;
        convertedPeriod.startMinute = period.start_minute;
        convertedPeriod.endMinute = period.end_minute;
        convertedPeriod.permissions = period.permissions;
        converted.periods.push_back(convertedPeriod);
    }
    *outPie = converted;
    return true;
}

bool convertGroupInput(const proxlox_permission_engine_group_input_t *source,
                       proxlox::Group *outGroup)
{
    if (source == nullptr || outGroup == nullptr || source->uuid == nullptr ||
        source->name == nullptr ||
        (source->role_count != 0U && source->roles == nullptr)) {
        return false;
    }

    proxlox::Group converted;
    converted.uuid = source->uuid;
    converted.name = source->name;
    converted.rank = source->rank;
    if (!convertChronoPieInput(source->default_chrono_pie,
                               &converted.defaultChronoPie)) {
        return false;
    }
    converted.roles.reserve(source->role_count);
    for (size_t i = 0; i < source->role_count; ++i) {
        const proxlox_permission_engine_role_input_t& sourceRole = source->roles[i];
        if (sourceRole.name == nullptr) {
            return false;
        }
        proxlox::RoleDef role;
        role.name = sourceRole.name;
        role.rank = sourceRole.rank;
        role.permissions = sourceRole.permissions;
        if (!convertChronoPieInput(sourceRole.chrono_pie, &role.chronoPie)) {
            return false;
        }
        converted.roles.push_back(role);
    }
    *outGroup = converted;
    return true;
}

}  // namespace

extern "C" proxlox_permission_engine_status_t proxlox_permission_engine_init(void)
{
    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }

    if (engineInitialized.load(std::memory_order_acquire)) {
        const proxlox::StorageInitializationState storageState =
            engineInstance->storageInitializationState();
        return (storageState == proxlox::StorageInitializationState::FirstBoot ||
                storageState == proxlox::StorageInitializationState::Loaded)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    if (!arduinoInitialized) {
        initArduino();
        arduinoInitialized = true;
    }

    const proxlox_permission_engine_status_t provisioningStatus =
        provisionLittleFsIfExplicitlyAuthorized();
    if (provisioningStatus != PROXLOX_PERMISSION_ENGINE_OK) {
        return provisioningStatus;
    }

#if defined(__cpp_exceptions)
    try {
#endif
        engineInstance = new (std::nothrow) proxlox::PermissionEngine(storageBackend);
        if (engineInstance == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
        }

        if (!engineInstance->beginStorage(millis())) {
            engineInitialized.store(true, std::memory_order_release);
            return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
        }
#if defined(__cpp_exceptions)
    } catch (...) {
        delete engineInstance;
        engineInstance = nullptr;
        return PROXLOX_PERMISSION_ENGINE_ERR_CONSTRUCTION;
    }
#endif

    engineInitialized.store(true, std::memory_order_release);
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" bool proxlox_permission_engine_is_initialized(void)
{
    return engineInitialized.load(std::memory_order_acquire);
}

extern "C" proxlox_permission_engine_storage_state_t
proxlox_permission_engine_get_storage_state(void)
{
    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_STORAGE_FAILED;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_STORAGE_FAILED;
    }
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_STORAGE_NOT_STARTED;
    }

    switch (engineInstance->storageInitializationState()) {
    case proxlox::StorageInitializationState::FirstBoot:
        return PROXLOX_PERMISSION_ENGINE_STORAGE_FIRST_BOOT;
    case proxlox::StorageInitializationState::Loaded:
        return PROXLOX_PERMISSION_ENGINE_STORAGE_LOADED;
    case proxlox::StorageInitializationState::Failed:
        return PROXLOX_PERMISSION_ENGINE_STORAGE_FAILED;
    case proxlox::StorageInitializationState::NotStarted:
    default:
        return PROXLOX_PERMISSION_ENGINE_STORAGE_NOT_STARTED;
    }
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_tick_storage(uint32_t nowMs, uint32_t freeHeapBytes)
{
    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }

    const proxlox::StorageInitializationState state =
        engineInstance->storageInitializationState();
    if (state != proxlox::StorageInitializationState::FirstBoot &&
        state != proxlox::StorageInitializationState::Loaded) {
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    return engineInstance->tickStorage(nowMs, freeHeapBytes)
               ? PROXLOX_PERMISSION_ENGINE_OK
               : PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_MAINTENANCE;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_get_public_preferences(
    bool *outWebConnection,
    char *outCurrentMode,
    size_t currentModeCapacity)
{
    if (outWebConnection == nullptr || outCurrentMode == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }

    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }
    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }
    const auto state = engineInstance->storageInitializationState();
    if (state != proxlox::StorageInitializationState::FirstBoot &&
        state != proxlox::StorageInitializationState::Loaded) {
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    const auto& storedMode = engineInstance->currentMode();
    const char *mode = storedMode.isEmpty() ? "" : storedMode.c_str();
    if (mode == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
    if (!textFits(mode, outCurrentMode, currentModeCapacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }
    copyText(mode, outCurrentMode);
    *outWebConnection = engineInstance->isWebConnectionEnabled();
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_get_preferences_authorized(
    const char *actorUuid,
    proxlox_permission_engine_chrono_point_t now,
    proxlox_permission_engine_preferences_t *outPreferences)
{
    if (actorUuid == nullptr || outPreferences == nullptr ||
        outPreferences->network_ssid == nullptr || outPreferences->static_ip == nullptr ||
        outPreferences->gateway == nullptr || outPreferences->subnet == nullptr ||
        outPreferences->dns1 == nullptr || outPreferences->ntp_server == nullptr ||
        outPreferences->timezone == nullptr || outPreferences->current_mode == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }

    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }
    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }
    const proxlox::StorageInitializationState storageState =
        engineInstance->storageInitializationState();
    if (storageState != proxlox::StorageInitializationState::FirstBoot &&
        storageState != proxlox::StorageInitializationState::Loaded) {
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
    proxlox::SystemPreferences preferences;
    if (!engineInstance->getPreferencesAuthorized(actorUuid, engineNow, preferences)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_AUTHORIZED;
    }

    if (!textFits(preferences.networkSsid.c_str(), outPreferences->network_ssid,
                  outPreferences->network_ssid_capacity) ||
        !textFits(preferences.staticIp.c_str(), outPreferences->static_ip,
                  outPreferences->static_ip_capacity) ||
        !textFits(preferences.gateway.c_str(), outPreferences->gateway,
                  outPreferences->gateway_capacity) ||
        !textFits(preferences.subnet.c_str(), outPreferences->subnet,
                  outPreferences->subnet_capacity) ||
        !textFits(preferences.dns1.c_str(), outPreferences->dns1,
                  outPreferences->dns1_capacity) ||
        !textFits(preferences.ntpServer.c_str(), outPreferences->ntp_server,
                  outPreferences->ntp_server_capacity) ||
        !textFits(preferences.timezone.c_str(), outPreferences->timezone,
                  outPreferences->timezone_capacity) ||
        !textFits(preferences.currentMode.c_str(), outPreferences->current_mode,
                  outPreferences->current_mode_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(preferences.networkSsid.c_str(), outPreferences->network_ssid);
    copyText(preferences.staticIp.c_str(), outPreferences->static_ip);
    copyText(preferences.gateway.c_str(), outPreferences->gateway);
    copyText(preferences.subnet.c_str(), outPreferences->subnet);
    copyText(preferences.dns1.c_str(), outPreferences->dns1);
    copyText(preferences.ntpServer.c_str(), outPreferences->ntp_server);
    copyText(preferences.timezone.c_str(), outPreferences->timezone);
    copyText(preferences.currentMode.c_str(), outPreferences->current_mode);
    outPreferences->s_web_connection = preferences.sWebConnection;
    outPreferences->network_password_configured = !preferences.networkPassword.isEmpty();
    outPreferences->use_static_ip = preferences.useStaticIp;
    outPreferences->ntp_sync_interval_min = preferences.ntpSyncIntervalMin;
    outPreferences->setup_completed = preferences.setupCompleted;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_read_logs_authorized(
    const char *actorUuid,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    size_t maxEntries,
    const char *srcIp,
    proxlox_permission_engine_log_snapshot_t **outSnapshot)
{
    if (actorUuid == nullptr || outSnapshot == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *outSnapshot = nullptr;

    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }
    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) || engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }
    const proxlox::StorageInitializationState storageState =
        engineInstance->storageInitializationState();
    if (storageState != proxlox::StorageInitializationState::FirstBoot &&
        storageState != proxlox::StorageInitializationState::Loaded) {
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
    std::vector<proxlox::LogEntry> entries;
    if (!engineInstance->readLogsAuthorized(actorUuid, engineNow, nowMs, epochSec,
                                            entries, maxEntries,
                                            srcIp == nullptr ? "" : srcIp)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_AUTHORIZATION_OR_READ;
    }

    size_t stringStorageSize = 0;
    for (const proxlox::LogEntry& entry : entries) {
        if (!addTextSize(&stringStorageSize, entry.event) ||
            !addTextSize(&stringStorageSize, entry.actorUuid) ||
            !addTextSize(&stringStorageSize, entry.groupUuid) ||
            !addTextSize(&stringStorageSize, entry.source) ||
            !addTextSize(&stringStorageSize, entry.srcIp) ||
            !addTextSize(&stringStorageSize, entry.detail)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
    }

    MallocArray<proxlox_permission_engine_log_snapshot> snapshotMemory(1U);
    MallocArray<SnapshotLog> logs(entries.size());
    MallocArray<char> stringStorage(stringStorageSize);
    if (snapshotMemory.overflowed() || logs.overflowed() || stringStorage.overflowed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
    }
    if (snapshotMemory.allocationFailed() || logs.allocationFailed() ||
        stringStorage.allocationFailed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    }

    proxlox_permission_engine_log_snapshot_t *snapshot = snapshotMemory.get();
    snapshot->count = entries.size();
    snapshot->logs = logs.release();
    snapshot->stringStorage = stringStorage.release();
    char *stringCursor = snapshot->stringStorage;
    for (size_t i = 0; i < entries.size(); ++i) {
        const proxlox::LogEntry& source = entries[i];
        SnapshotLog& target = snapshot->logs[i];
        target.timestamp = source.timestamp;
        target.event = copyStringToStorage(source.event, &stringCursor);
        target.actorUuid = copyStringToStorage(source.actorUuid, &stringCursor);
        target.groupUuid = copyStringToStorage(source.groupUuid, &stringCursor);
        target.source = copyStringToStorage(source.source, &stringCursor);
        target.srcIp = copyStringToStorage(source.srcIp, &stringCursor);
        target.detail = copyStringToStorage(source.detail, &stringCursor);
        target.critical = source.critical;
    }

    *outSnapshot = snapshotMemory.release();
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_log_snapshot_count(
    const proxlox_permission_engine_log_snapshot_t *snapshot,
    size_t *outCount)
{
    if (snapshot == nullptr || outCount == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *outCount = snapshot->count;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_log_snapshot_get(
    const proxlox_permission_engine_log_snapshot_t *snapshot,
    size_t index,
    uint32_t *outTimestamp,
    char *event,
    size_t eventCapacity,
    char *actorUuid,
    size_t actorUuidCapacity,
    char *groupUuid,
    size_t groupUuidCapacity,
    char *source,
    size_t sourceCapacity,
    char *srcIp,
    size_t srcIpCapacity,
    char *detail,
    size_t detailCapacity,
    bool *outCritical)
{
    if (snapshot == nullptr || outTimestamp == nullptr || event == nullptr ||
        actorUuid == nullptr || groupUuid == nullptr || source == nullptr ||
        srcIp == nullptr || detail == nullptr || outCritical == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (index >= snapshot->count) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotLog& log = snapshot->logs[index];
    if (!textFits(log.event, event, eventCapacity) ||
        !textFits(log.actorUuid, actorUuid, actorUuidCapacity) ||
        !textFits(log.groupUuid, groupUuid, groupUuidCapacity) ||
        !textFits(log.source, source, sourceCapacity) ||
        !textFits(log.srcIp, srcIp, srcIpCapacity) ||
        !textFits(log.detail, detail, detailCapacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(log.event, event);
    copyText(log.actorUuid, actorUuid);
    copyText(log.groupUuid, groupUuid);
    copyText(log.source, source);
    copyText(log.srcIp, srcIp);
    copyText(log.detail, detail);
    *outTimestamp = log.timestamp;
    *outCritical = log.critical;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" void proxlox_permission_engine_log_snapshot_destroy(
    proxlox_permission_engine_log_snapshot_t *snapshot)
{
    freeLogSnapshot(snapshot);
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_create_group_authorized(
    const char *actorUuid,
    const proxlox_permission_engine_group_input_t *groupInput,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        proxlox::Group group;
        if (!convertGroupInput(groupInput, &group)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
        }

        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->createGroupAuthorized(
                   actorUuid, group, engineNow, nowMs, epochSec,
                   srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_create_user_authorized(
    const char *actorUuid,
    const proxlox_permission_engine_user_input_t *userInput,
    const char *targetGroupUuid,
    const char *roleName,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || userInput == nullptr || userInput->uuid == nullptr ||
        userInput->name == nullptr || targetGroupUuid == nullptr || roleName == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        proxlox::User user;
        user.uuid = userInput->uuid;
        user.name = userInput->name;

        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->createUserAuthorized(
                   actorUuid, user, targetGroupUuid, roleName, engineNow,
                   nowMs, epochSec, srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_set_user_suspended_authorized(
    const char *actorUuid,
    const char *targetUserUuid,
    bool suspended,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || targetUserUuid == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->setUserSuspendedAuthorized(
                   actorUuid, targetUserUuid, suspended, engineNow, nowMs,
                   epochSec, srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_grant_permission_authorized(
    const char *actorUuid,
    const char *targetUserUuid,
    const char *groupUuid,
    uint32_t permissions,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || targetUserUuid == nullptr || groupUuid == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->grantPermissionAuthorized(
                   actorUuid, targetUserUuid, groupUuid, permissions, engineNow,
                   nowMs, epochSec, srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_deny_permission_authorized(
    const char *actorUuid,
    const char *targetUserUuid,
    const char *groupUuid,
    uint32_t permissions,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || targetUserUuid == nullptr || groupUuid == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->denyPermissionAuthorized(
                   actorUuid, targetUserUuid, groupUuid, permissions, engineNow,
                   nowMs, epochSec, srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_set_chrono_pie_authorized(
    const char *actorUuid,
    const char *groupUuid,
    const char *roleName,
    const char *targetUserUuid,
    const proxlox_permission_engine_chrono_pie_input_t *chronoPieInput,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || groupUuid == nullptr || chronoPieInput == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        proxlox::ChronoPie chronoPie;
        if (!convertChronoPieInput(chronoPieInput, &chronoPie)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
        }

        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->setChronoPieAuthorized(
                   actorUuid, groupUuid, roleName == nullptr ? "" : roleName,
                   targetUserUuid == nullptr ? "" : targetUserUuid,
                   chronoPie, engineNow, nowMs, epochSec,
                   srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_update_preferences_authorized(
    const char *actorUuid,
    const proxlox_permission_engine_preferences_input_t *preferencesInput,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t nowMs,
    uint32_t epochSec,
    const char *srcIp)
{
    if (actorUuid == nullptr || preferencesInput == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
#if defined(__cpp_exceptions)
    try {
#endif
        proxlox::SystemPreferences preferences;
        if (!convertPreferencesInput(preferencesInput, &preferences)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
        }

        const SemaphoreHandle_t mutex = initializationMutex();
        if (mutex == nullptr) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
        }
        MutexGuard lock(mutex);
        if (!lock.isLocked()) {
            return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
        }
        const proxlox_permission_engine_status_t ready = engineReadyStatus();
        if (ready != PROXLOX_PERMISSION_ENGINE_OK) {
            return ready;
        }

        const proxlox::ChronoPoint engineNow{now.valid, now.weekday, now.minute_of_day};
        return engineInstance->updatePreferencesAuthorized(
                   actorUuid, preferences, engineNow, nowMs, epochSec,
                   srcIp == nullptr ? "" : srcIp)
                   ? PROXLOX_PERMISSION_ENGINE_OK
                   : PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED;
#if defined(__cpp_exceptions)
    } catch (const std::bad_alloc&) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_run_persistence_test(void)
{
#if defined(CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST) && \
    CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST
    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) ||
        engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }
    if (engineInstance->storageInitializationState() !=
        proxlox::StorageInitializationState::FirstBoot) {
        ESP_LOGW("proxlox_engine",
                 "Persistence test skipped: storage is not FirstBoot");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
    }

    proxlox::SystemPreferences demoPreferences;
    const uint32_t nowMs = millis();
    if (!engineInstance->bootstrapInitialSetup(
            "u-littlefs-demo", "LittleFS Demo Admin", demoPreferences,
            nowMs, 0U)) {
        ESP_LOGE("proxlox_engine", "Persistence test bootstrap failed");
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }

    if (!engineInstance->flushStorage(nowMs)) {
        ESP_LOGE("proxlox_engine",
                 "Persistence test flush failed; do not reboot for Loaded validation");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_MAINTENANCE;
    }

    String preferencesJson;
    String groupsJson;
    String usersJson;
    proxlox::SystemPreferences persistedPreferences;
    proxlox::PermissionEngine persistedEngine;
    const bool filesReadable =
        storageBackend.exists(proxlox::kPreferencesPath) &&
        storageBackend.exists(proxlox::kGroupsPath) &&
        storageBackend.exists(proxlox::kUsersPath) &&
        storageBackend.readFile(proxlox::kPreferencesPath, preferencesJson) &&
        storageBackend.readFile(proxlox::kGroupsPath, groupsJson) &&
        storageBackend.readFile(proxlox::kUsersPath, usersJson);
    const bool filesValid = filesReadable &&
        proxlox::JsonCodec::deserializePreferences(preferencesJson.c_str(),
                                                   persistedPreferences) &&
        proxlox::JsonCodec::deserializeGroups(groupsJson.c_str(), persistedEngine) &&
        proxlox::JsonCodec::deserializeUsers(usersJson.c_str(), persistedEngine);
    if (!filesValid || !persistedPreferences.setupCompleted ||
        persistedEngine.groupCount() != 1U || persistedEngine.userCount() != 1U ||
        !persistedEngine.hasPermissionInGroup(
            "u-littlefs-demo", "g-admin-000", proxlox::PERM_ALL)) {
        ESP_LOGE("proxlox_engine",
                 "Persistence test read-back validation failed; do not reboot");
        return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_MAINTENANCE;
    }

    ESP_LOGI("proxlox_engine",
             "Persistence test passed: preferences.json, groups.json, users.json "
             "written and read back; manually reboot to verify Loaded");
    return PROXLOX_PERMISSION_ENGINE_OK;
#else
    return PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT;
#endif
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_create(
    proxlox_permission_engine_snapshot_t **out_snapshot)
{
    if (out_snapshot == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *out_snapshot = nullptr;

    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }
    if (!engineInitialized.load(std::memory_order_acquire) ||
        engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED;
    }

    const std::vector<proxlox::Group>& engineGroups = engineInstance->groups();
    const std::vector<proxlox::User>& engineUsers = engineInstance->users();
    size_t roleCount = 0;
    for (const proxlox::Group& group : engineGroups) {
        if (!addSize(&roleCount, group.roles.size())) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
    }

    size_t membershipCount = 0;
    for (const proxlox::User& user : engineUsers) {
        if (!addSize(&membershipCount, user.memberships.size())) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
    }

    size_t candidateCount = 0;
    if (!countDefinedChronoPies(*engineInstance, &candidateCount)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
    }

    MallocArray<const proxlox::ChronoPie *> candidates(candidateCount);
    if (candidates.overflowed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
    }
    if (candidates.allocationFailed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    }

    size_t collectedCandidateCount = 0;
    if (!collectChronoPies(*engineInstance,
                           candidates.get(),
                           candidateCount,
                           &collectedCandidateCount) ||
        collectedCandidateCount != candidateCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL;
    }

    size_t uniqueChronoPieCount = 0;
    for (size_t i = 0; i < candidateCount; ++i) {
        const proxlox::ChronoPie *candidate = candidates.get()[i];
        bool duplicate = false;
        for (size_t j = 0; j < uniqueChronoPieCount; ++j) {
            const proxlox::ChronoPie *existing = candidates.get()[j];
            if (!stringsEqual(existing->id, candidate->id)) {
                continue;
            }
            if (!chronoPieContentsEqual(*existing, *candidate)) {
                return PROXLOX_PERMISSION_ENGINE_ERR_CHRONO_PIE_CONFLICT;
            }
            duplicate = true;
            break;
        }
        if (!duplicate) {
            candidates.get()[uniqueChronoPieCount] = candidate;
            ++uniqueChronoPieCount;
        }
    }

    size_t periodCount = 0;
    for (size_t i = 0; i < uniqueChronoPieCount; ++i) {
        if (!addSize(&periodCount, candidates.get()[i]->periods.size())) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
    }

    size_t stringStorageSize = 0;
    for (const proxlox::Group& group : engineGroups) {
        if (!addTextSize(&stringStorageSize, group.uuid) ||
            !addTextSize(&stringStorageSize, group.name) ||
            !addTextSize(&stringStorageSize, group.defaultChronoPie.id)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
        for (const proxlox::RoleDef& role : group.roles) {
            if (!addTextSize(&stringStorageSize, role.name) ||
                !addTextSize(&stringStorageSize, role.chronoPie.id)) {
                return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
            }
        }
    }
    for (const proxlox::User& user : engineUsers) {
        if (!addTextSize(&stringStorageSize, user.uuid) ||
            !addTextSize(&stringStorageSize, user.name)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
        for (const proxlox::GroupMembership& membership : user.memberships) {
            if (!addTextSize(&stringStorageSize, membership.groupUuid) ||
                !addTextSize(&stringStorageSize, membership.roleName) ||
                !addTextSize(&stringStorageSize, membership.chronoPie.id)) {
                return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
            }
        }
    }
    for (size_t i = 0; i < uniqueChronoPieCount; ++i) {
        const proxlox::ChronoPie& chronoPie = *candidates.get()[i];
        if (!addTextSize(&stringStorageSize, chronoPie.id) ||
            !addTextSize(&stringStorageSize, chronoPie.timezone)) {
            return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
        }
        for (const proxlox::ChronoPeriod& period : chronoPie.periods) {
            if (!addTextSize(&stringStorageSize, period.id)) {
                return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
            }
        }
    }

    MallocArray<proxlox_permission_engine_snapshot> snapshotMemory(1U);
    MallocArray<SnapshotGroup> groups(engineGroups.size());
    MallocArray<SnapshotRole> roles(roleCount);
    MallocArray<SnapshotUser> users(engineUsers.size());
    MallocArray<SnapshotMembership> memberships(membershipCount);
    MallocArray<SnapshotChronoPie> chronoPies(uniqueChronoPieCount);
    MallocArray<SnapshotPeriod> periods(periodCount);
    MallocArray<char> stringStorage(stringStorageSize);

    if (snapshotMemory.overflowed() || groups.overflowed() || roles.overflowed() ||
        users.overflowed() || memberships.overflowed() ||
        chronoPies.overflowed() || periods.overflowed() || stringStorage.overflowed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW;
    }
    if (snapshotMemory.allocationFailed() || groups.allocationFailed() ||
        roles.allocationFailed() || users.allocationFailed() ||
        memberships.allocationFailed() || chronoPies.allocationFailed() ||
        periods.allocationFailed() || stringStorage.allocationFailed()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    }

    proxlox_permission_engine_snapshot_t *snapshot = snapshotMemory.get();
    snapshot->groupCount = engineGroups.size();
    snapshot->roleCount = roleCount;
    snapshot->userCount = engineUsers.size();
    snapshot->membershipCount = membershipCount;
    snapshot->chronoPieCount = uniqueChronoPieCount;
    snapshot->periodCount = periodCount;
    snapshot->groups = groups.release();
    snapshot->roles = roles.release();
    snapshot->users = users.release();
    snapshot->memberships = memberships.release();
    snapshot->chronoPies = chronoPies.release();
    snapshot->periods = periods.release();
    snapshot->stringStorage = stringStorage.release();

    char *stringCursor = snapshot->stringStorage;
    size_t roleCursor = 0;
    for (size_t groupIndex = 0; groupIndex < engineGroups.size(); ++groupIndex) {
        const proxlox::Group& sourceGroup = engineGroups[groupIndex];
        SnapshotGroup& targetGroup = snapshot->groups[groupIndex];
        targetGroup.uuid = copyStringToStorage(sourceGroup.uuid, &stringCursor);
        targetGroup.name = copyStringToStorage(sourceGroup.name, &stringCursor);
        targetGroup.chronoPieId =
            copyStringToStorage(sourceGroup.defaultChronoPie.id, &stringCursor);
        targetGroup.rank = sourceGroup.rank;
        targetGroup.firstRole = roleCursor;
        targetGroup.roleCount = sourceGroup.roles.size();

        for (const proxlox::RoleDef& sourceRole : sourceGroup.roles) {
            SnapshotRole& targetRole = snapshot->roles[roleCursor++];
            targetRole.name = copyStringToStorage(sourceRole.name, &stringCursor);
            targetRole.chronoPieId =
                copyStringToStorage(sourceRole.chronoPie.id, &stringCursor);
            targetRole.rank = sourceRole.rank;
            targetRole.permissions = sourceRole.permissions;
        }
    }

    size_t membershipCursor = 0;
    for (size_t userIndex = 0; userIndex < engineUsers.size(); ++userIndex) {
        const proxlox::User& sourceUser = engineUsers[userIndex];
        SnapshotUser& targetUser = snapshot->users[userIndex];
        targetUser.uuid = copyStringToStorage(sourceUser.uuid, &stringCursor);
        targetUser.name = copyStringToStorage(sourceUser.name, &stringCursor);
        targetUser.suspended = sourceUser.suspended;
        targetUser.firstMembership = membershipCursor;
        targetUser.membershipCount = sourceUser.memberships.size();

        for (const proxlox::GroupMembership& sourceMembership : sourceUser.memberships) {
            SnapshotMembership& targetMembership =
                snapshot->memberships[membershipCursor++];
            targetMembership.groupUuid =
                copyStringToStorage(sourceMembership.groupUuid, &stringCursor);
            targetMembership.roleName =
                copyStringToStorage(sourceMembership.roleName, &stringCursor);
            targetMembership.chronoPieId =
                copyStringToStorage(sourceMembership.chronoPie.id, &stringCursor);
            targetMembership.grantMask = sourceMembership.grantMask;
            targetMembership.denyMask = sourceMembership.denyMask;
        }
    }

    size_t periodCursor = 0;
    for (size_t pieIndex = 0; pieIndex < uniqueChronoPieCount; ++pieIndex) {
        const proxlox::ChronoPie& sourcePie = *candidates.get()[pieIndex];
        SnapshotChronoPie& targetPie = snapshot->chronoPies[pieIndex];
        targetPie.id = copyStringToStorage(sourcePie.id, &stringCursor);
        targetPie.timezone = copyStringToStorage(sourcePie.timezone, &stringCursor);
        targetPie.firstPeriod = periodCursor;
        targetPie.periodCount = sourcePie.periods.size();

        for (const proxlox::ChronoPeriod& sourcePeriod : sourcePie.periods) {
            SnapshotPeriod& targetPeriod = snapshot->periods[periodCursor++];
            targetPeriod.id = copyStringToStorage(sourcePeriod.id, &stringCursor);
            targetPeriod.daysMask = sourcePeriod.daysMask;
            targetPeriod.startMinute = sourcePeriod.startMinute;
            targetPeriod.endMinute = sourcePeriod.endMinute;
            targetPeriod.permissions = sourcePeriod.permissions;
        }
    }

    *out_snapshot = snapshotMemory.release();
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" void proxlox_permission_engine_snapshot_destroy(
    proxlox_permission_engine_snapshot_t *snapshot)
{
    freeSnapshot(snapshot);
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_group_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count)
{
    if (snapshot == nullptr || out_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *out_count = snapshot->groupCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_user_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count)
{
    if (snapshot == nullptr || out_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *out_count = snapshot->userCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_user_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t user_index,
    char *uuid,
    size_t uuid_capacity,
    char *name,
    size_t name_capacity,
    bool *out_suspended,
    size_t *out_membership_count)
{
    if (snapshot == nullptr || uuid == nullptr || name == nullptr ||
        out_suspended == nullptr || out_membership_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (user_index >= snapshot->userCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotUser& user = snapshot->users[user_index];
    if (!textFits(user.uuid, uuid, uuid_capacity) ||
        !textFits(user.name, name, name_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }
    copyText(user.uuid, uuid);
    copyText(user.name, name);
    *out_suspended = user.suspended;
    *out_membership_count = user.membershipCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_membership_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t user_index,
    size_t membership_index,
    char *group_uuid,
    size_t group_uuid_capacity,
    char *role_name,
    size_t role_name_capacity,
    uint32_t *out_grant_mask,
    uint32_t *out_deny_mask,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity)
{
    if (snapshot == nullptr || group_uuid == nullptr || role_name == nullptr ||
        out_grant_mask == nullptr || out_deny_mask == nullptr ||
        chrono_pie_id == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (user_index >= snapshot->userCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotUser& user = snapshot->users[user_index];
    if (membership_index >= user.membershipCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }
    const SnapshotMembership& membership =
        snapshot->memberships[user.firstMembership + membership_index];
    if (!textFits(membership.groupUuid, group_uuid, group_uuid_capacity) ||
        !textFits(membership.roleName, role_name, role_name_capacity) ||
        !textFits(membership.chronoPieId, chrono_pie_id, chrono_pie_id_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(membership.groupUuid, group_uuid);
    copyText(membership.roleName, role_name);
    copyText(membership.chronoPieId, chrono_pie_id);
    *out_grant_mask = membership.grantMask;
    *out_deny_mask = membership.denyMask;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_group_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t group_index,
    char *uuid,
    size_t uuid_capacity,
    char *name,
    size_t name_capacity,
    uint8_t *out_rank,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity,
    size_t *out_role_count)
{
    if (snapshot == nullptr || uuid == nullptr || name == nullptr ||
        out_rank == nullptr || chrono_pie_id == nullptr || out_role_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (group_index >= snapshot->groupCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotGroup& group = snapshot->groups[group_index];
    if (!textFits(group.uuid, uuid, uuid_capacity) ||
        !textFits(group.name, name, name_capacity) ||
        !textFits(group.chronoPieId, chrono_pie_id, chrono_pie_id_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(group.uuid, uuid);
    copyText(group.name, name);
    copyText(group.chronoPieId, chrono_pie_id);
    *out_rank = group.rank;
    *out_role_count = group.roleCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_role_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t group_index,
    size_t role_index,
    char *name,
    size_t name_capacity,
    uint8_t *out_rank,
    uint32_t *out_permissions,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity)
{
    if (snapshot == nullptr || name == nullptr || out_rank == nullptr ||
        out_permissions == nullptr || chrono_pie_id == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (group_index >= snapshot->groupCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotGroup& group = snapshot->groups[group_index];
    if (role_index >= group.roleCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotRole& role = snapshot->roles[group.firstRole + role_index];
    if (!textFits(role.name, name, name_capacity) ||
        !textFits(role.chronoPieId, chrono_pie_id, chrono_pie_id_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(role.name, name);
    copyText(role.chronoPieId, chrono_pie_id);
    *out_rank = role.rank;
    *out_permissions = role.permissions;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_chrono_pie_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count)
{
    if (snapshot == nullptr || out_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    *out_count = snapshot->chronoPieCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_chrono_pie_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t chrono_pie_index,
    char *id,
    size_t id_capacity,
    char *timezone,
    size_t timezone_capacity,
    size_t *out_period_count)
{
    if (snapshot == nullptr || id == nullptr || timezone == nullptr ||
        out_period_count == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (chrono_pie_index >= snapshot->chronoPieCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotChronoPie& chronoPie = snapshot->chronoPies[chrono_pie_index];
    if (!textFits(chronoPie.id, id, id_capacity) ||
        !textFits(chronoPie.timezone, timezone, timezone_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(chronoPie.id, id);
    copyText(chronoPie.timezone, timezone);
    *out_period_count = chronoPie.periodCount;
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" proxlox_permission_engine_status_t
proxlox_permission_engine_snapshot_period_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t chrono_pie_index,
    size_t period_index,
    char *id,
    size_t id_capacity,
    uint8_t *out_days_mask,
    uint16_t *out_start_minute,
    uint16_t *out_end_minute,
    uint32_t *out_permissions)
{
    if (snapshot == nullptr || id == nullptr || out_days_mask == nullptr ||
        out_start_minute == nullptr || out_end_minute == nullptr ||
        out_permissions == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT;
    }
    if (chrono_pie_index >= snapshot->chronoPieCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotChronoPie& chronoPie = snapshot->chronoPies[chrono_pie_index];
    if (period_index >= chronoPie.periodCount) {
        return PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX;
    }

    const SnapshotPeriod& period =
        snapshot->periods[chronoPie.firstPeriod + period_index];
    if (!textFits(period.id, id, id_capacity)) {
        return PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL;
    }

    copyText(period.id, id);
    *out_days_mask = period.daysMask;
    *out_start_minute = period.startMinute;
    *out_end_minute = period.endMinute;
    *out_permissions = period.permissions;
    return PROXLOX_PERMISSION_ENGINE_OK;
}
