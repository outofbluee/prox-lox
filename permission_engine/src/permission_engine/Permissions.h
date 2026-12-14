#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace proxlox {

/**
 * @brief Flags em bitmask (uint32_t) representando cada permissão atômica do sistema.
 *
 * Cada permissão ocupa um único bit (1 << N) para evitar colisões ao somar (|),
 * remover (& ~) ou verificar (&) permissões em tempo O(1) sem alocar Strings na heap.
 * Os nomes textuais correspondem às chaves usadas em groups.json e users.json.
 */
enum Permission : uint32_t {
    PERM_NONE          = 0,
    PERM_DOOR_OPEN     = 1UL << 0,  // "door.open"
    PERM_DOOR_LOCK     = 1UL << 1,  // "door.lock"
    PERM_SYS_CONFIG    = 1UL << 2,  // "system.configure"
    PERM_USERS_VIEW    = 1UL << 3,  // "users.view"
    PERM_USERS_EDIT    = 1UL << 4,  // "users.edit"
    PERM_USERS_CREATE  = 1UL << 5,  // "users.create"
    PERM_CREDS_CREATE  = 1UL << 6,  // "credentials.create"
    PERM_GROUPS_MANAGE = 1UL << 7,  // "groups.manage"
    PERM_LOGS_VIEW     = 1UL << 8,  // "logs.view"
    PERM_ALL           = 0xFFFFFFFFUL
};

using PermissionMask = uint32_t;

struct PermissionMapping {
    Permission bit;
    const char* name;
};

inline constexpr PermissionMapping kPermissionTable[] = {
    { PERM_DOOR_OPEN,     "door.open" },
    { PERM_DOOR_LOCK,     "door.lock" },
    { PERM_SYS_CONFIG,    "system.configure" },
    { PERM_USERS_VIEW,    "users.view" },
    { PERM_USERS_EDIT,    "users.edit" },
    { PERM_USERS_CREATE,  "users.create" },
    { PERM_CREDS_CREATE,  "credentials.create" },
    { PERM_GROUPS_MANAGE, "groups.manage" },
    { PERM_LOGS_VIEW,     "logs.view" },
};

/**
 * @brief Converte o nome textual da permissão (ex.: "door.open") para seu bit correspondente.
 * @return Bit da permissão ou PERM_NONE caso seja desconhecida.
 */
inline Permission parsePermission(const char* name) {
    if (!name) return PERM_NONE;
    for (const auto& entry : kPermissionTable) {
        if (strcmp(name, entry.name) == 0) {
            return entry.bit;
        }
    }
    return PERM_NONE;
}

/**
 * @brief Converte um único bit de permissão para seu nome textual canônico.
 */
inline const char* permissionToString(Permission perm) {
    for (const auto& entry : kPermissionTable) {
        if (entry.bit == perm) {
            return entry.name;
        }
    }
    return (perm == PERM_ALL) ? "*" : "unknown";
}

/**
 * @brief Formata uma PermissionMask como lista separada por vírgulas para depuração na Serial.
 */
inline String maskToString(PermissionMask mask) {
    if (mask == PERM_NONE) return "none";
    if (mask == PERM_ALL)  return "all (*)";

    String out;
    for (const auto& entry : kPermissionTable) {
        if ((mask & entry.bit) == entry.bit) {
            if (out.length() > 0) out += ", ";
            out += entry.name;
        }
    }
    return out.length() > 0 ? out : "none";
}

}  // namespace proxlox
