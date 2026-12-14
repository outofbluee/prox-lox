#include "StorageManager.h"
#include <cstring>
#include <string>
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
    lastDirtyMs_ = nowMs;
    lastLogFlushMs_ = nowMs;

    if (!backend_) {
        return false;
    }
    if (!backend_->begin()) {
        return false;
    }

    bool allOk = true;
    String content;

    if (backend_->exists(kPreferencesPath)) {
        if (backend_->readFile(kPreferencesPath, content)) {
            if (!JsonCodec::deserializePreferences(content.c_str(), prefs_)) {
                allOk = false;
            }
        } else {
            allOk = false;
        }
    }

    if (backend_->exists(kGroupsPath)) {
        content = "";
        if (backend_->readFile(kGroupsPath, content)) {
            if (!JsonCodec::deserializeGroups(content.c_str(), engine)) {
                allOk = false;
            }
        } else {
            allOk = false;
        }
    }

    if (backend_->exists(kUsersPath)) {
        content = "";
        if (backend_->readFile(kUsersPath, content)) {
            if (!JsonCodec::deserializeUsers(content.c_str(), engine)) {
                allOk = false;
            }
        } else {
            allOk = false;
        }
    }

    return allOk;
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

void StorageManager::tick(uint32_t nowMs,
                          PermissionEngine& engine,
                          uint32_t freeHeapBytes) {
    if (!backend_) return;

    if (hasPendingConfigWrites() &&
        static_cast<uint32_t>(nowMs - lastDirtyMs_) >= kConfigDebounceMs) {
        flushDirtyConfigs(engine);
    }

    const bool timeElapsed =
        static_cast<uint32_t>(nowMs - lastLogFlushMs_) >= kLogFlushIntervalMs;
    const bool lowHeap = freeHeapBytes < kMinFreeHeapBytes;

    if (!logQueue_.empty() && (timeElapsed || lowHeap)) {
        flushLogs(nowMs);
    }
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
        if (JsonCodec::serializeLogEntryLine(entry, line)) {
            batch += line;
            batch += "\n";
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
