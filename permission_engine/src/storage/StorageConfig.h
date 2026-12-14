#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace proxlox {

// Caminhos no LittleFS (alinhados com a arquitetura ProxLox-Full)
inline constexpr const char* kPreferencesPath = "/preferences.json";
inline constexpr const char* kGroupsPath      = "/groups.json";
inline constexpr const char* kUsersPath       = "/users.json";
inline constexpr const char* kLogsPath        = "/logs.ndjson";
inline constexpr const char* kLogsPrevPath    = "/logs.prev.ndjson";

// Ajustes de redução de desgaste da flash e fila em RAM
inline constexpr size_t   kLogMaxBytes         = 16384;   // Limite de rotação de 16 KB
inline constexpr size_t   kLogQueueCapacity    = 32;      // Máximo de eventos em RAM
inline constexpr size_t   kLogHighWaterCount   = 24;      // Descarrega ao atingir 75% da fila
inline constexpr uint32_t kLogFlushIntervalMs  = 60000;   // Descarrega ao menos a cada 60 s
inline constexpr uint32_t kConfigDebounceMs    = 5000;    // Agrupa edições de config (5 s ocioso)
inline constexpr uint32_t kMinFreeHeapBytes    = 40960;   // Flush emergencial abaixo de 40 KB livres

// Padrões de rede e horário
inline constexpr const char* kDefaultNtpServer = "pool.ntp.br";
inline constexpr const char* kDefaultTimezone  = "America/Sao_Paulo";
inline constexpr uint32_t kDefaultNtpSyncMin   = 30;

/**
 * @brief Preferências persistentes do dispositivo em cache na RAM (/preferences.json).
 */
struct SystemPreferences {
    bool sWebConnection        = false;
    String networkSsid;
    String networkPassword;

    // Configuração de IP estático para endereçamento previsível em IoT
    bool useStaticIp           = false;
    String staticIp;
    String gateway;
    String subnet              = "255.255.255.0";
    String dns1                = "1.1.1.1";

    // Configuração de NTP e correção de drift do relógio interno
    String ntpServer           = kDefaultNtpServer;
    uint32_t ntpSyncIntervalMin = kDefaultNtpSyncMin;
    String timezone            = kDefaultTimezone;

    // Estado operacional da fechadura ("lock mode", "peace mode", "custom")
    String currentMode         = "lock mode";
    bool setupCompleted        = false;
};

/**
 * @brief Evento imutável de auditoria enfileirado em RAM antes de gravar em lote no /logs.ndjson.
 */
struct LogEntry {
    uint32_t timestamp = 0;     // Epoch Unix em segundos (0 se RTC ainda sem hora)
    String event;               // Ex.: "AUTH_GRANTED", "TAMPER_LOCKOUT", "API_CALL"
    String actorUuid;           // u-UUID ou "system"
    String groupUuid;           // g-UUID correspondente ou alvo (opcional)
    String source;              // "rfid", "api", "web", "physical", "system"
    String srcIp;               // IPv4 de origem para requisições API/Web (opcional)
    String detail;              // Contexto adicional (opcional)
    bool critical = false;      // True força gravação imediata na flash
};

}  // namespace proxlox
