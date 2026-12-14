#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <time.h>
#include <vector>
#include "Permissions.h"

namespace proxlox {

/**
 * @brief Bitmask dos dias da semana (bit 0 = Domingo .. bit 6 = Sábado),
 *        alinhado diretamente ao campo tm_wday da struct tm padrão.
 */
enum WeekdayFlag : uint8_t {
    DAY_NONE     = 0,
    DAY_SUN      = 1U << 0,
    DAY_MON      = 1U << 1,
    DAY_TUE      = 1U << 2,
    DAY_WED      = 1U << 3,
    DAY_THU      = 1U << 4,
    DAY_FRI      = 1U << 5,
    DAY_SAT      = 1U << 6,
    DAY_WEEKDAYS = DAY_MON | DAY_TUE | DAY_WED | DAY_THU | DAY_FRI,
    DAY_WEEKEND  = DAY_SUN | DAY_SAT,
    DAY_ALL      = 0x7FU
};

/**
 * @brief Instante local desacoplado do relógio de sistema para avaliação determinística do Chrono-Pie.
 */
struct ChronoPoint {
    bool valid = false;         // Falso até o RTC/SNTP estar sincronizado (fail-safe de cold boot)
    uint8_t weekday = 0;        // 0 = Domingo .. 6 = Sábado (tm_wday)
    uint16_t minuteOfDay = 0;   // 0 .. 1439 (hora * 60 + minuto)
};

/**
 * @brief Janela temporal ativa dentro de um Chrono-Pie.
 *        Fica ativa quando o dia bate com daysMask e startMinute <= agora < endMinute.
 */
struct ChronoPeriod {
    String id;
    uint8_t daysMask = DAY_NONE;
    uint16_t startMinute = 0;               // Início inclusivo [0..1439]
    uint16_t endMinute = 0;                 // Fim exclusivo [1..1440]
    PermissionMask permissions = PERM_NONE; // Zero-Trust: tudo desabilitado fora da lista

    bool isActiveAt(const ChronoPoint& now) const;
};

/**
 * @brief Agenda temporal Zero-Trust vinculada a um Grupo, Cargo ou Associação de Usuário.
 *        Um id vazio ou "default" delega a resolução para a camada superior na hierarquia.
 */
struct ChronoPie {
    String id = "default";
    String timezone = "America/Sao_Paulo";
    std::vector<ChronoPeriod> periods;

    bool isDefined() const { return !id.isEmpty() && id != "default"; }
    PermissionMask getActivePermissions(const ChronoPoint& now) const;
};

/**
 * @brief Converte texto de dia da semana ("mon", "monday", "sun", etc.) para WeekdayFlag.
 */
WeekdayFlag parseWeekday(const char* dayName);

/**
 * @brief Converte horário "HH:MM" (24h) em minutos desde a meia-noite (0..1440).
 * @return Minutos desde 00:00, ou -1 se o formato for inválido.
 */
int16_t parseHHMM(const char* hhmm);

/**
 * @brief Cria um ChronoPoint a partir de uma struct tm do ESP32 (ou marca valid=false se RTC sem hora).
 */
ChronoPoint chronoPointFromTm(const struct tm& timeinfo, bool rtcValid = true);

/**
 * @brief Constrói um ChronoPeriod a partir de strings "HH:MM"; horários inválidos geram período vazio.
 */
ChronoPeriod makeChronoPeriod(const char* id,
                              uint8_t daysMask,
                              const char* startHHMM,
                              const char* endHHMM,
                              PermissionMask permissions);

/**
 * @brief Constrói um ChronoPoint diretamente para testes ou avaliações fixas.
 */
inline ChronoPoint makeChronoPoint(uint8_t weekday, uint8_t hour, uint8_t minute, bool valid = true) {
    ChronoPoint pt;
    pt.valid = valid && (weekday <= 6) && (hour <= 23) && (minute <= 59);
    pt.weekday = weekday;
    pt.minuteOfDay = static_cast<uint16_t>(hour) * 60U + minute;
    return pt;
}

}  // namespace proxlox
