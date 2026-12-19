#include "StorageManager.h"
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include "JsonCodec.h"
#include "permission_engine/PermissionEngine.h"

namespace proxlox {

namespace {

void appendParsedNdjsonLines(const String& content, std::vector<LogEntry>& target) {
    const char* ptr = content.c_str();
    if (!ptr) return;

    while (*ptr != '\0') {
        const char* nl = strchr(ptr, '\n');
        size_t len = nl ? static_cast<size_t>(nl - ptr) : strlen(ptr);
        while (len > 0 && ptr[len - 1] == '\r') {
            --len;
        }
        if (len > 0) {
            std::string lineStr(ptr, len);
            LogEntry entry;
            if (JsonCodec::deserializeLogEntryLine(lineStr.c_str(), entry)) {
                target.push_back(entry);
            }
        }
        if (!nl) break;
        ptr = nl + 1;
    }
}

}  // namespace

StorageManager::StorageManager(IStorageBackend* backend) : backend_(backend) {
    logQueue_.reserve(kLogQueueCapacity);
}

StorageManager::StorageManager(IStorageBackend& backend) : StorageManager(&backend) {}

bool StorageManager::begin(PermissionEngine& engine, uint32_t nowMs) {
    initializationState_ = StorageInitializationState::Failed;
    lastDirtyMs_ = nowMs;
    lastLogFlushMs_ = nowMs;

    if (!backend_) {
        return false;
    }
    if (!backend_->begin()) {
        return false;
    }

    const bool hasPreferences = backend_->exists(kPreferencesPath);
    const bool hasGroups = backend_->exists(kGroupsPath);
    const bool hasUsers = backend_->exists(kUsersPath);
    const unsigned int presentCount = static_cast<unsigned int>(hasPreferences) +
                                      static_cast<unsigned int>(hasGroups) +
                                      static_cast<unsigned int>(hasUsers);

    if (presentCount == 0U) {
        PermissionEngine emptyEngine;
        SystemPreferences defaults;
        engine.swapLoadedData(emptyEngine);
        using std::swap;
        swap(prefs_, defaults);
        prefsDirty_ = false;
        groupsDirty_ = false;
        usersDirty_ = false;
        initializationState_ = StorageInitializationState::FirstBoot;
        return true;
    }
    if (presentCount != 3U) {
        return false;
    }

    String preferencesJson;
    String groupsJson;
    String usersJson;
    if (!backend_->readFile(kPreferencesPath, preferencesJson) ||
        !backend_->readFile(kGroupsPath, groupsJson) ||
        !backend_->readFile(kUsersPath, usersJson)) {
        return false;
    }

    // Decode into isolated temporary state. The live Engine and preferences are
    // untouched unless all three files have been read and decoded successfully.
    PermissionEngine stagedEngine;
    SystemPreferences stagedPreferences;
    if (!JsonCodec::deserializePreferences(preferencesJson.c_str(), stagedPreferences) ||
        !JsonCodec::deserializeGroups(groupsJson.c_str(), stagedEngine) ||
        !JsonCodec::deserializeUsers(usersJson.c_str(), stagedEngine)) {
        return false;
    }

    // Both Engine collections are transferred by vector swap, avoiding an
    // allocation-prone partial copy during commit. Preferences are swapped too.
    engine.swapLoadedData(stagedEngine);
    using std::swap;
    swap(prefs_, stagedPreferences);
    prefsDirty_ = false;
    groupsDirty_ = false;
    usersDirty_ = false;
    initializationState_ = StorageInitializationState::Loaded;
    return true;
}

void StorageManager::updatePreferences(const SystemPreferences& prefs, uint32_t nowMs) {
    prefs_ = prefs;
    markPreferencesDirty(nowMs);
}

void StorageManager::markPreferencesDirty(uint32_t nowMs) {
    prefsDirty_ = true;
    lastDirtyMs_ = nowMs;
}

void StorageManager::markGroupsDirty(uint32_t nowMs) {
    groupsDirty_ = true;
    lastDirtyMs_ = nowMs;
}

void StorageManager::markUsersDirty(uint32_t nowMs) {
    usersDirty_ = true;
    lastDirtyMs_ = nowMs;
}

bool StorageManager::enqueueLog(const LogEntry& entry,
                                uint32_t nowMs,
                                uint32_t freeHeapBytes) {
    if (logQueue_.size() >= kLogQueueCapacity) {
        if (!flushLogs(nowMs)) {
            // Mantém a RAM limitada caso a gravação na flash falhe ou esteja indisponível.
            logQueue_.erase(logQueue_.begin());
        }
    }

    logQueue_.push_back(entry);

    if (!backend_) {
        return true;
    }

    const bool highWater = logQueue_.size() >= kLogHighWaterCount;
    const bool lowHeap   = freeHeapBytes < kMinFreeHeapBytes;
    if (entry.critical || highWater || lowHeap) {
        return flushLogs(nowMs);
    }
    return true;
}

bool StorageManager::readRecentLogs(std::vector<LogEntry>& outEntries, size_t maxEntries) {
    outEntries.clear();
    if (maxEntries == 0) return true;

    std::vector<LogEntry> combined;
    String content;
    if (backend_ && backend_->exists(kLogsPath)) {
        if (backend_->readFile(kLogsPath, content)) {
            appendParsedNdjsonLines(content, combined);
        }
    }
    for (const auto& queued : logQueue_) {
        combined.push_back(queued);
    }

    const size_t startIdx = (combined.size() > maxEntries)
                                ? (combined.size() - maxEntries)
                                : 0;
    for (size_t i = startIdx; i < combined.size(); ++i) {
        outEntries.push_back(combined[i]);
    }
    return true;
}

bool StorageManager::tick(uint32_t nowMs,
                          PermissionEngine& engine,
                          uint32_t freeHeapBytes) {
    if (!backend_) return false;

    bool maintenanceOk = true;

    if (hasPendingConfigWrites() &&
        static_cast<uint32_t>(nowMs - lastDirtyMs_) >= kConfigDebounceMs) {
        if (!flushDirtyConfigs(engine)) {
            maintenanceOk = false;
        }
    }

    const bool timeElapsed =
        static_cast<uint32_t>(nowMs - lastLogFlushMs_) >= kLogFlushIntervalMs;
    const bool lowHeap = freeHeapBytes < kMinFreeHeapBytes;

    if (!logQueue_.empty() && (timeElapsed || lowHeap)) {
        if (!flushLogs(nowMs)) {
            maintenanceOk = false;
        }
    }

    return maintenanceOk;
}

bool StorageManager::flushDirtyConfigs(PermissionEngine& engine) {
    if (!backend_) return false;

    bool ok = true;
    String json;

    if (prefsDirty_) {
        if (JsonCodec::serializePreferences(prefs_, json) &&
            backend_->writeFileAtomic(kPreferencesPath, json.c_str())) {
            prefsDirty_ = false;
            flashWriteCount_++;
        } else {
            ok = false;
        }
    }

    if (groupsDirty_) {
        json = "";
        if (JsonCodec::serializeGroups(engine, json) &&
            backend_->writeFileAtomic(kGroupsPath, json.c_str())) {
            groupsDirty_ = false;
            flashWriteCount_++;
        } else {
            ok = false;
        }
    }

    if (usersDirty_) {
        json = "";
        if (JsonCodec::serializeUsers(engine, json) &&
            backend_->writeFileAtomic(kUsersPath, json.c_str())) {
            usersDirty_ = false;
            flashWriteCount_++;
        } else {
            ok = false;
        }
    }

    return ok;
}

bool StorageManager::rotateLogsIfNeeded(size_t incomingBytes) {
    if (!backend_) return false;

    const size_t currentSize = backend_->fileSize(kLogsPath);
    if (currentSize == 0 || (currentSize + incomingBytes) < kLogMaxBytes) {
        return true;
    }
    return backend_->renameFile(kLogsPath, kLogsPrevPath);
}

bool StorageManager::flushLogs(uint32_t nowMs) {
    if (!backend_) {
        return false;
    }
    if (logQueue_.empty()) {
        lastLogFlushMs_ = nowMs;
        return true;
    }

    String batch;
    String line;
    for (const auto& entry : logQueue_) {
        line = "";
        if (!JsonCodec::serializeLogEntryLine(entry, line)) {
            return false;
        }
        const size_t previousLength = batch.length();
        const size_t maxLength = std::numeric_limits<size_t>::max();
        if (previousLength == maxLength ||
            line.length() > maxLength - previousLength - 1U) {
            return false;
        }
        batch += line;
        batch += "\n";
        if (batch.length() != previousLength + line.length() + 1U) {
            return false;
        }
    }

    if (batch.isEmpty()) {
        logQueue_.clear();
        lastLogFlushMs_ = nowMs;
        return true;
    }

    if (!rotateLogsIfNeeded(batch.length())) {
        return false;
    }

    if (!backend_->appendFile(kLogsPath, batch.c_str())) {
        return false;
    }

    logQueue_.clear();
    lastLogFlushMs_ = nowMs;
    flashWriteCount_++;
    return true;
}

bool StorageManager::flushAll(uint32_t nowMs, PermissionEngine& engine) {
    if (!backend_) return false;
    const bool cfgOk = flushDirtyConfigs(engine);
    const bool logOk = flushLogs(nowMs);
    return cfgOk && logOk;
}

}  // namespace proxlox
