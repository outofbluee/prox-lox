#pragma once

#include <Arduino.h>
#include "StorageConfig.h"
#include "permission_engine/PermissionEngine.h"

namespace proxlox {

/**
 * @brief Serializador/desserializador JSON sem estado (ArduinoJson v7) integrando os modelos
 *        em RAM com /preferences.json, /groups.json, /users.json e /logs.ndjson.
 */
namespace JsonCodec {

bool serializePreferences(const SystemPreferences& prefs, String& outJson);
bool deserializePreferences(const char* json, SystemPreferences& outPrefs);

bool serializeGroups(const PermissionEngine& engine, String& outJson);
bool deserializeGroups(const char* json, PermissionEngine& engine);

bool serializeUsers(const PermissionEngine& engine, String& outJson);
bool deserializeUsers(const char* json, PermissionEngine& engine);

bool serializeLogEntryLine(const LogEntry& entry, String& outLine);
bool deserializeLogEntryLine(const char* line, LogEntry& outEntry);

}  // namespace JsonCodec
}  // namespace proxlox
