#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <vector>
#include "IStorageBackend.h"
#include "StorageConfig.h"

namespace proxlox {

class PermissionEngine;

enum class StorageInitializationState : uint8_t {
    NotStarted,
    FirstBoot,
    Loaded,
    Failed,
};

/**
 * @brief Motor interno de persistência que gerencia cache em RAM e fila de logs amigável à flash.
 *
 * Encapsulado dentro da PermissionEngine para que a camada HTTP/API nunca burle
 * autorizações nem acesse o LittleFS diretamente.
 */
class StorageManager {
public:
    explicit StorageManager(IStorageBackend* backend = nullptr);
    explicit StorageManager(IStorageBackend& backend);

    bool hasBackend() const { return backend_ != nullptr; }

    StorageInitializationState initializationState() const { return initializationState_; }

    /**
     * @brief Monta o armazenamento e carrega preferences, groups e users existentes para a RAM.
     */
    bool begin(PermissionEngine& engine, uint32_t nowMs = 0);

    // --- Preferências em cache na RAM ---
    const SystemPreferences& preferences() const { return prefs_; }
    void updatePreferences(const SystemPreferences& prefs, uint32_t nowMs);

    // --- Controle de alterações (dirty flags) para gravação com debounce ---
    void markPreferencesDirty(uint32_t nowMs);
    void markGroupsDirty(uint32_t nowMs);
    void markUsersDirty(uint32_t nowMs);
    bool hasPendingConfigWrites() const {
        return prefsDirty_ || groupsDirty_ || usersDirty_;
    }

    // --- Fila de logs em RAM e leitura ---
    bool enqueueLog(const LogEntry& entry,
                    uint32_t nowMs,
                    uint32_t freeHeapBytes = 100000);
    size_t queuedLogCount() const { return logQueue_.size(); }
    bool readRecentLogs(std::vector<LogEntry>& outEntries, size_t maxEntries = 50);

    /**
     * @brief Ciclo periódico de manutenção: grava configs após debounce e descarrega logs por tempo/heap.
     */
    bool tick(uint32_t nowMs,
              PermissionEngine& engine,
              uint32_t freeHeapBytes = 100000);

    /**
     * @brief Força persistência imediata da fila de logs (com rotação em 16 KB).
     */
    bool flushLogs(uint32_t nowMs);

    /**
     * @brief Força persistência imediata de todas as configs alteradas e logs na fila
     *        (chamar antes de deep-sleep, reinicialização ou queda de energia).
     */
    bool flushAll(uint32_t nowMs, PermissionEngine& engine);

    // --- Diagnóstico ---
    uint32_t flashWriteCount() const { return flashWriteCount_; }

private:
    bool flushDirtyConfigs(PermissionEngine& engine);
    bool rotateLogsIfNeeded(size_t incomingBytes);

    IStorageBackend* backend_ = nullptr;
    SystemPreferences prefs_;
    StorageInitializationState initializationState_ = StorageInitializationState::NotStarted;

    bool prefsDirty_          = false;
    bool groupsDirty_         = false;
    bool usersDirty_          = false;
    uint32_t lastDirtyMs_     = 0;

    std::vector<LogEntry> logQueue_;
    uint32_t lastLogFlushMs_  = 0;
    uint32_t flashWriteCount_ = 0;
};

}  // namespace proxlox
