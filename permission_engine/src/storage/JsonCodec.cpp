#include "JsonCodec.h"
#include <ArduinoJson.h>
#include <cstdio>
#include <string>

namespace proxlox {
namespace JsonCodec {

namespace {

struct WeekdayEntry {
    WeekdayFlag flag;
    const char* shortName;
};

constexpr WeekdayEntry kWeekdays[7] = {
    { DAY_SUN, "sun" },
    { DAY_MON, "mon" },
    { DAY_TUE, "tue" },
    { DAY_WED, "wed" },
    { DAY_THU, "thu" },
    { DAY_FRI, "fri" },
    { DAY_SAT, "sat" },
};

void formatHHMM(uint16_t minuteOfDay, char* buf, size_t bufLen) {
    const uint16_t clamped = (minuteOfDay > 1440) ? 1440 : minuteOfDay;
    const unsigned int hh = clamped / 60U;
    const unsigned int mm = clamped % 60U;
    std::snprintf(buf, bufLen, "%02u:%02u", hh, mm);
}

void writePermissionArray(JsonArray arr, PermissionMask mask) {
    if (mask == PERM_ALL) {
        arr.add("*");
        return;
    }
    for (const auto& entry : kPermissionTable) {
        if ((mask & entry.bit) == entry.bit) {
            arr.add(entry.name);
        }
    }
}

PermissionMask readPermissionArray(JsonArrayConst arr) {
    PermissionMask mask = PERM_NONE;
    for (JsonVariantConst v : arr) {
        const char* name = v.as<const char*>();
        if (!name) continue;
        if (strcmp(name, "*") == 0) {
            return PERM_ALL;
        }
        mask |= parsePermission(name);
    }
    return mask;
}

void writeChronoPieField(JsonObject parent, const char* key, const ChronoPie& pie) {
    if (!pie.isDefined()) {
        parent[key] = "default";
        return;
    }

    JsonObject pieObj = parent[key].to<JsonObject>();
    pieObj["id"] = pie.id.c_str();
    pieObj["timezone"] = pie.timezone.c_str();

    JsonArray periodsArr = pieObj["periods"].to<JsonArray>();
    char timeBuf[6];
    for (const auto& period : pie.periods) {
        JsonObject pObj = periodsArr.add<JsonObject>();
        pObj["id"] = period.id.c_str();

        JsonArray daysArr = pObj["days"].to<JsonArray>();
        for (const auto& wd : kWeekdays) {
            if ((period.daysMask & wd.flag) != 0) {
                daysArr.add(wd.shortName);
            }
        }

        formatHHMM(period.startMinute, timeBuf, sizeof(timeBuf));
        pObj["start"] = timeBuf;

        formatHHMM(period.endMinute, timeBuf, sizeof(timeBuf));
        pObj["end"] = timeBuf;

        writePermissionArray(pObj["permissions"].to<JsonArray>(), period.permissions);
    }
}

ChronoPie readChronoPieField(JsonVariantConst val) {
    ChronoPie pie;
    if (val.is<const char*>() || !val.is<JsonObjectConst>()) {
        return pie;  // Padrão: id = "default" (herda da camada superior)
    }

    JsonObjectConst obj = val.as<JsonObjectConst>();
    const char* id = obj["id"] | "default";
    const char* tz = obj["timezone"] | kDefaultTimezone;
    pie.id = id;
    pie.timezone = tz;

    JsonArrayConst periodsArr = obj["periods"].as<JsonArrayConst>();
    if (!periodsArr.isNull()) {
        for (JsonObjectConst pObj : periodsArr) {
            uint8_t daysMask = DAY_NONE;
            JsonArrayConst daysArr = pObj["days"].as<JsonArrayConst>();
            if (!daysArr.isNull()) {
                for (JsonVariantConst d : daysArr) {
                    daysMask |= parseWeekday(d.as<const char*>());
                }
            }

            const char* pId = pObj["id"] | "";
            const char* startStr = pObj["start"] | "";
            const char* endStr = pObj["end"] | "";
            const PermissionMask perms =
                readPermissionArray(pObj["permissions"].as<JsonArrayConst>());

            ChronoPeriod period = makeChronoPeriod(pId, daysMask, startStr, endStr, perms);
            if (period.daysMask != DAY_NONE) {
                pie.periods.push_back(period);
            }
        }
    }
    return pie;
}

}  // namespace

bool serializePreferences(const SystemPreferences& prefs, String& outJson) {
    JsonDocument doc;
    doc["s_web_connection"]      = prefs.sWebConnection;
    doc["network-ssid"]          = prefs.networkSsid.c_str();
    doc["network-password"]      = prefs.networkPassword.c_str();
    doc["use_static_ip"]         = prefs.useStaticIp;
    doc["static_ip"]             = prefs.staticIp.c_str();
    doc["gateway"]               = prefs.gateway.c_str();
    doc["subnet"]                = prefs.subnet.c_str();
    doc["dns1"]                  = prefs.dns1.c_str();
    doc["ntp_server"]            = prefs.ntpServer.c_str();
    doc["ntp_sync_interval_min"] = prefs.ntpSyncIntervalMin;
    doc["timezone"]              = prefs.timezone.c_str();
    doc["current-mode"]          = prefs.currentMode.c_str();
    doc["setup_completed"]       = prefs.setupCompleted;

    std::string buf;
    serializeJsonPretty(doc, buf);
    outJson = buf.c_str();
    return true;
}

bool deserializePreferences(const char* json, SystemPreferences& outPrefs) {
    if (!json) return false;
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) {
        return false;
    }

    SystemPreferences parsed;
    parsed.sWebConnection     = doc["s_web_connection"] | false;
    parsed.networkSsid        = doc["network-ssid"] | "";
    parsed.networkPassword    = doc["network-password"] | "";
    parsed.useStaticIp        = doc["use_static_ip"] | false;
    parsed.staticIp           = doc["static_ip"] | "";
    parsed.gateway            = doc["gateway"] | "";
    parsed.subnet             = doc["subnet"] | "255.255.255.0";
    parsed.dns1               = doc["dns1"] | "1.1.1.1";
    parsed.ntpServer          = doc["ntp_server"] | kDefaultNtpServer;
    parsed.ntpSyncIntervalMin = doc["ntp_sync_interval_min"] | kDefaultNtpSyncMin;
    parsed.timezone           = doc["timezone"] | kDefaultTimezone;
    parsed.currentMode        = doc["current-mode"] | "lock mode";
    parsed.setupCompleted     = doc["setup_completed"] | false;

    if (parsed.ntpServer.isEmpty()) parsed.ntpServer = kDefaultNtpServer;
    if (parsed.ntpSyncIntervalMin == 0) parsed.ntpSyncIntervalMin = kDefaultNtpSyncMin;

    outPrefs = parsed;
    return true;
}

bool serializeGroups(const PermissionEngine& engine, String& outJson) {
    JsonDocument doc;
    JsonArray groupsArr = doc["groups"].to<JsonArray>();

    for (const auto& grp : engine.groups()) {
        JsonObject gObj = groupsArr.add<JsonObject>();
        gObj["g-UUID"] = grp.uuid.c_str();
        gObj["g-name"] = grp.name.c_str();
        gObj["rank"]   = grp.rank;
        writeChronoPieField(gObj, "chrono_pie", grp.defaultChronoPie);

        JsonObject rolesObj = gObj["roles"].to<JsonObject>();
        for (const auto& role : grp.roles) {
            JsonObject rObj = rolesObj[role.name.c_str()].to<JsonObject>();
            rObj["rank"] = role.rank;
            writeChronoPieField(rObj, "chrono_pie", role.chronoPie);
            writePermissionArray(rObj["permissions"].to<JsonArray>(), role.permissions);
        }
    }

    std::string buf;
    serializeJsonPretty(doc, buf);
    outJson = buf.c_str();
    return true;
}

bool deserializeGroups(const char* json, PermissionEngine& engine) {
    if (!json) return false;
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) {
        return false;
    }

    JsonArrayConst groupsArr = doc["groups"].as<JsonArrayConst>();
    if (groupsArr.isNull()) return false;

    for (JsonObjectConst gObj : groupsArr) {
        if (gObj.isNull()) return false;
        Group grp;
        grp.uuid = gObj["g-UUID"] | "";
        grp.name = gObj["g-name"] | "";
        grp.rank = gObj["rank"] | static_cast<uint8_t>(255);
        grp.defaultChronoPie = readChronoPieField(gObj["chrono_pie"]);

        JsonObjectConst rolesObj = gObj["roles"].as<JsonObjectConst>();
        if (!rolesObj.isNull()) {
            for (JsonPairConst kv : rolesObj) {
                JsonObjectConst rObj = kv.value().as<JsonObjectConst>();
                RoleDef role;
                role.name = kv.key().c_str();
                role.rank = rObj["rank"] | static_cast<uint8_t>(255);
                role.chronoPie = readChronoPieField(rObj["chrono_pie"]);
                role.permissions =
                    readPermissionArray(rObj["permissions"].as<JsonArrayConst>());
                grp.roles.push_back(role);
            }
        }

        if (grp.uuid.isEmpty() || !engine.addGroup(grp)) return false;
    }
    return true;
}

bool serializeUsers(const PermissionEngine& engine, String& outJson) {
    JsonDocument doc;
    JsonArray usersArr = doc["users"].to<JsonArray>();

    for (const auto& usr : engine.users()) {
        JsonObject uObj = usersArr.add<JsonObject>();
        uObj["u-UUID"]    = usr.uuid.c_str();
        uObj["u-name"]    = usr.name.c_str();
        uObj["suspended"] = usr.suspended;

        JsonArray memsArr = uObj["groups"].to<JsonArray>();
        for (const auto& mem : usr.memberships) {
            JsonObject mObj = memsArr.add<JsonObject>();
            mObj["g-UUID"] = mem.groupUuid.c_str();
            mObj["role"]   = mem.roleName.c_str();
            writeChronoPieField(mObj, "chrono_pie", mem.chronoPie);

            JsonObject ovObj = mObj["permission_overrides"].to<JsonObject>();
            writePermissionArray(ovObj["grant"].to<JsonArray>(), mem.grantMask);
            writePermissionArray(ovObj["deny"].to<JsonArray>(), mem.denyMask);
        }
    }

    std::string buf;
    serializeJsonPretty(doc, buf);
    outJson = buf.c_str();
    return true;
}

bool deserializeUsers(const char* json, PermissionEngine& engine) {
    if (!json) return false;
    JsonDocument doc;
    if (deserializeJson(doc, json) != DeserializationError::Ok) {
        return false;
    }

    JsonArrayConst usersArr = doc["users"].as<JsonArrayConst>();
    if (usersArr.isNull()) return false;

    for (JsonObjectConst uObj : usersArr) {
        if (uObj.isNull()) return false;
        User usr;
        usr.uuid      = uObj["u-UUID"] | "";
        usr.name      = uObj["u-name"] | "";
        usr.suspended = uObj["suspended"] | false;
        if (usr.uuid.isEmpty() || !engine.addUser(usr)) return false;

        JsonArrayConst memsArr = uObj["groups"].as<JsonArrayConst>();
        if (memsArr.isNull()) return false;

        for (JsonObjectConst mObj : memsArr) {
            const char* gUuid = mObj["g-UUID"] | "";
            const char* role  = mObj["role"] | "";
            if (!engine.assignUserToGroup(usr.uuid, gUuid, role)) return false;

            const ChronoPie pie = readChronoPieField(mObj["chrono_pie"]);
            if (pie.isDefined()) {
                if (!engine.setMembershipChronoPie(usr.uuid, gUuid, pie)) return false;
            }

            JsonObjectConst ovObj = mObj["permission_overrides"].as<JsonObjectConst>();
            if (!ovObj.isNull()) {
                const PermissionMask denyMask =
                    readPermissionArray(ovObj["deny"].as<JsonArrayConst>());
                const PermissionMask grantMask =
                    readPermissionArray(ovObj["grant"].as<JsonArrayConst>());
                // Aplica deny antes do grant para que um grant explícito limpe um deny antigo nos mesmos bits.
                if (denyMask != PERM_NONE) {
                    if (!engine.denyInGroup(usr.uuid, gUuid, denyMask)) return false;
                }
                if (grantMask != PERM_NONE) {
                    if (!engine.grantInGroup(usr.uuid, gUuid, grantMask)) return false;
                }
            }
        }
    }
    return true;
}

bool serializeLogEntryLine(const LogEntry& entry, String& outLine) {
    JsonDocument doc;
    doc["ts"]     = entry.timestamp;
    doc["event"]  = entry.event.c_str();
    doc["actor"]  = entry.actorUuid.c_str();
    if (!entry.groupUuid.isEmpty()) doc["group"] = entry.groupUuid.c_str();
    doc["source"] = entry.source.c_str();
    if (!entry.srcIp.isEmpty())     doc["src_ip"] = entry.srcIp.c_str();
    if (!entry.detail.isEmpty())    doc["detail"] = entry.detail.c_str();
    if (entry.critical)             doc["critical"] = true;

    std::string buf;
    serializeJson(doc, buf);
    outLine = buf.c_str();
    return true;
}

bool deserializeLogEntryLine(const char* line, LogEntry& outEntry) {
    if (!line) return false;
    JsonDocument doc;
    if (deserializeJson(doc, line) != DeserializationError::Ok) {
        return false;
    }

    LogEntry parsed;
    parsed.timestamp = doc["ts"] | 0U;
    parsed.event     = doc["event"] | "";
    parsed.actorUuid = doc["actor"] | "";
    parsed.groupUuid = doc["group"] | "";
    parsed.source    = doc["source"] | "";
    parsed.srcIp     = doc["src_ip"] | "";
    parsed.detail    = doc["detail"] | "";
    parsed.critical  = doc["critical"] | false;

    outEntry = parsed;
    return !parsed.event.isEmpty();
}

}  // namespace JsonCodec
}  // namespace proxlox
