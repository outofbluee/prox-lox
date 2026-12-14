#pragma once

#include <Arduino.h>
#include <vector>
#include "ChronoPie.h"
#include "Permissions.h"

namespace proxlox {

/**
 * @brief Definição de cargo dentro de um único Grupo (ex.: "manager", "member").
 */
struct RoleDef {
    String name;
    uint8_t rank = 255;                // Rank interno (0 = maior autoridade dentro do grupo)
    PermissionMask permissions = PERM_NONE;
    ChronoPie chronoPie;               // Camada 2: sobrescrita do cargo (id="default" herda do grupo)
};

/**
 * @brief Grupo organizacional com rank global, cargos internos e Chrono-Pie padrão.
 */
struct Group {
    String uuid;                       // g-UUID
    String name;                       // g-name
    uint8_t rank = 255;                // Rank global (0 = Administrador/root)
    ChronoPie defaultChronoPie;        // Camada 3: agenda temporal padrão do grupo
    std::vector<RoleDef> roles;

    const RoleDef* findRole(const String& roleName) const {
        for (const auto& r : roles) {
            if (r.name == roleName) return &r;
        }
        return nullptr;
    }

    RoleDef* findRole(const String& roleName) {
        for (auto& r : roles) {
            if (r.name == roleName) return &r;
        }
        return nullptr;
    }

    PermissionMask getRolePermissions(const String& roleName) const {
        const RoleDef* r = findRole(roleName);
        return r ? r->permissions : PERM_NONE;
    }
};

/**
 * @brief Associação de um Usuário a um Grupo específico, com sobrescritas locais
 *        (grant/deny) e Chrono-Pie individual opcional.
 */
struct GroupMembership {
    String groupUuid;                  // g-UUID
    String roleName;                   // Cargo exercido neste grupo
    PermissionMask grantMask = PERM_NONE;
    PermissionMask denyMask  = PERM_NONE;
    ChronoPie chronoPie;               // Camada 1: sobrescrita individual (id="default" herda cargo/grupo)
};

/**
 * @brief Identidade do usuário com flag global de suspensão e vínculos por grupo.
 */
struct User {
    String uuid;                       // u-UUID
    String name;                       // u-name
    bool suspended = false;            // Bloqueio global (sobrepõe todos os grupos)
    std::vector<GroupMembership> memberships;

    const GroupMembership* findMembership(const String& groupUuid) const {
        for (const auto& m : memberships) {
            if (m.groupUuid == groupUuid) return &m;
        }
        return nullptr;
    }

    GroupMembership* findMembership(const String& groupUuid) {
        for (auto& m : memberships) {
            if (m.groupUuid == groupUuid) return &m;
        }
        return nullptr;
    }
};

}  // namespace proxlox
