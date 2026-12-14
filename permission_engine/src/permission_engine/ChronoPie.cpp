#include "ChronoPie.h"
#include <ctype.h>
#include <string.h>

namespace proxlox {

namespace {

bool equalsIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower(static_cast<unsigned char>(*a)) !=
            tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

}  // namespace

bool ChronoPeriod::isActiveAt(const ChronoPoint& now) const {
    if (!now.valid || now.weekday > 6 || now.minuteOfDay >= 1440) {
        return false;
    }
    const uint8_t dayBit = static_cast<uint8_t>(1U << now.weekday);
    if ((daysMask & dayBit) == 0) {
        return false;
    }
    return (now.minuteOfDay >= startMinute) && (now.minuteOfDay < endMinute);
}

PermissionMask ChronoPie::getActivePermissions(const ChronoPoint& now) const {
    if (!now.valid || !isDefined()) {
        return PERM_NONE;
    }

    PermissionMask active = PERM_NONE;
    for (const auto& period : periods) {
        if (period.isActiveAt(now)) {
            active |= period.permissions;
        }
    }
    return active;
}

WeekdayFlag parseWeekday(const char* dayName) {
    if (!dayName) return DAY_NONE;

    if (equalsIgnoreCase(dayName, "sun") || equalsIgnoreCase(dayName, "sunday"))    return DAY_SUN;
    if (equalsIgnoreCase(dayName, "mon") || equalsIgnoreCase(dayName, "monday"))    return DAY_MON;
    if (equalsIgnoreCase(dayName, "tue") || equalsIgnoreCase(dayName, "tuesday"))   return DAY_TUE;
    if (equalsIgnoreCase(dayName, "wed") || equalsIgnoreCase(dayName, "wednesday")) return DAY_WED;
    if (equalsIgnoreCase(dayName, "thu") || equalsIgnoreCase(dayName, "thursday"))  return DAY_THU;
    if (equalsIgnoreCase(dayName, "fri") || equalsIgnoreCase(dayName, "friday"))    return DAY_FRI;
    if (equalsIgnoreCase(dayName, "sat") || equalsIgnoreCase(dayName, "saturday"))  return DAY_SAT;
    return DAY_NONE;
}

int16_t parseHHMM(const char* hhmm) {
    if (!hhmm || strlen(hhmm) != 5 || hhmm[2] != ':') {
        return -1;
    }
    const int digitIndices[4] = {0, 1, 3, 4};
    for (int i : digitIndices) {
        if (!isdigit(static_cast<unsigned char>(hhmm[i]))) {
            return -1;
        }
    }

    const int hour = (hhmm[0] - '0') * 10 + (hhmm[1] - '0');
    const int min  = (hhmm[3] - '0') * 10 + (hhmm[4] - '0');

    // Aceita "24:00" como limite exclusivo de fim de dia (1440); caso contrário 00:00..23:59.
    if (hour == 24 && min == 0) {
        return 1440;
    }
    if (hour < 0 || hour > 23 || min < 0 || min > 59) {
        return -1;
    }
    return static_cast<int16_t>(hour * 60 + min);
}

ChronoPoint chronoPointFromTm(const struct tm& timeinfo, bool rtcValid) {
    ChronoPoint pt;
    if (!rtcValid || timeinfo.tm_wday < 0 || timeinfo.tm_wday > 6 ||
        timeinfo.tm_hour < 0 || timeinfo.tm_hour > 23 ||
        timeinfo.tm_min < 0 || timeinfo.tm_min > 59) {
        pt.valid = false;
        return pt;
    }
    pt.valid = true;
    pt.weekday = static_cast<uint8_t>(timeinfo.tm_wday);
    pt.minuteOfDay = static_cast<uint16_t>(timeinfo.tm_hour) * 60U +
                     static_cast<uint16_t>(timeinfo.tm_min);
    return pt;
}

ChronoPeriod makeChronoPeriod(const char* id,
                              uint8_t daysMask,
                              const char* startHHMM,
                              const char* endHHMM,
                              PermissionMask permissions) {
    ChronoPeriod period;
    period.id = id ? id : "";
    const int16_t startMin = parseHHMM(startHHMM);
    const int16_t endMin = parseHHMM(endHHMM);
    if (startMin < 0 || endMin <= startMin) {
        return period;  // Mantém daysMask = DAY_NONE e permissions = PERM_NONE se inválido
    }
    period.daysMask = daysMask;
    period.startMinute = static_cast<uint16_t>(startMin);
    period.endMinute = static_cast<uint16_t>(endMin);
    period.permissions = permissions;
    return period;
}

}  // namespace proxlox
