#include "PermissionEngine.h"
#include <utility>

namespace proxlox {

PermissionEngine::PermissionEngine(IStorageBackend* backend)
    : storage_(backend) {}

PermissionEngine::PermissionEngine(IStorageBackend& backend)
    : storage_(&backend) {}

void PermissionEngine::swapLoadedData(PermissionEngine& other) {
    groups_.swap(other.groups_);
    users_.swap(other.users_);
}

bool PermissionEngine::beginStorage(uint32_t nowMs) {
    return storage_.begin(*this, nowMs);
}

bool PermissionEngine::tickStorage(uint32_t nowMs, uint32_t freeHeapBytes) {
    return storage_.tick(nowMs, *this, freeHeapBytes);
}

bool PermissionEngine::flushStorage(uint32_t nowMs) {
    return storage_.flushAll(nowMs, *this);
}

bool PermissionEngine::bootstrapInitialSetup(const String& adminUuid,
                                             const String& adminName,
                                             const SystemPreferences& initialPrefs,
                                             uint32_t nowMs,
                                             uint32_t epochSec) {
    if (storage_.preferences().setupCompleted || !groups_.empty() ||
        adminUuid.isEmpty() || adminName.isEmpty()) {
        return false;
    }

    Group adminGrp;
    adminGrp.uuid = "g-admin-000";
    adminGrp.name = "Administrador";
    adminGrp.rank = 0;
    adminGrp.roles.push_back({ "root", 0, PERM_ALL, {} });
    if (!addGroup(adminGrp)) {
        return false;
    }

    User rootUser;
    rootUser.uuid = adminUuid;
    rootUser.name = adminName;
    rootUser.suspended = false;
    if (!addUser(rootUser) ||
        !assignUserToGroup(adminUuid, "g-admin-000", "root")) {
        return false;
    }

    SystemPreferences finalPrefs = initialPrefs;
    finalPrefs.setupCompleted = true;
    storage_.updatePreferences(finalPrefs, nowMs);
    storage_.markGroupsDirty(nowMs);
    storage_.markUsersDirty(nowMs);

    logAuditEvent(epochSec, "SYSTEM_BOOTSTRAPPED", adminUuid, "g-admin-000",
                  "setup", "", "initial root setup", true, nowMs);
    return true;
}

AuthDecision PermissionEngine::authorizeDoorAction(const String& actorUuid,
                                                   PermissionMask requiredPerm,
                                                   const ChronoPoint& now,
                                                   uint32_t nowMs,
                                                   uint32_t epochSec,
                                                   const String& source,
                                                   const String& srcIp) {
    AuthDecision decision;
    const User* actor = findUser(actorUuid);
    if (!actor) {
        decision.reason = "unknown_actor";
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", source, srcIp,
                      decision.reason, false, nowMs);
        return decision;
    }

    if (actor->suspended) {
        decision.reason = "user_suspended";
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", source, srcIp,
                      decision.reason, true, nowMs);
        return decision;
    }

    String matchedGroup;
    if (!hasPermissionAnyGroupAt(*actor, requiredPerm, now, &matchedGroup)) {
        decision.reason = now.valid ? "permission_or_chrono_denied" : "rtc_unsynced";
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", source, srcIp,
                      decision.reason, false, nowMs);
        return decision;
    }

    decision.allowed = true;
    decision.matchedGroupUuid = matchedGroup;
    decision.reason = "ok";

    const char* eventName = ((requiredPerm & PERM_DOOR_LOCK) == PERM_DOOR_LOCK &&
                             (requiredPerm & PERM_DOOR_OPEN) == 0)
                                ? "DOOR_LOCKED"
                                : "AUTH_GRANTED";
    logAuditEvent(epochSec, eventName, actorUuid, matchedGroup, source, srcIp,
                  maskToString(requiredPerm), false, nowMs);
    return decision;
}

bool PermissionEngine::createGroupAuthorized(const String& actorUuid,
                                             const Group& newGroup,
                                             const ChronoPoint& now,
                                             uint32_t nowMs,
                                             uint32_t epochSec,
                                             const String& srcIp) {
    const User* actor = findUser(actorUuid);
    String matchedGroup;
    if (!actor || !hasPermissionAnyGroupAt(*actor, PERM_GROUPS_MANAGE, now, &matchedGroup)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", "api", srcIp,
                      "createGroup:forbidden", false, nowMs);
        return false;
    }

    const bool root = isRootUser(*actor);
    if (!root && (newGroup.rank == 0 || newGroup.rank < bestGroupRank(*actor))) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, matchedGroup, "api", srcIp,
                      "createGroup:rank_escalation", true, nowMs);
        return false;
    }

    if (!addGroup(newGroup)) {
        return false;
    }

    storage_.markGroupsDirty(nowMs);
    logAuditEvent(epochSec, "GROUP_CREATED", actorUuid, newGroup.uuid, "api", srcIp,
                  newGroup.name, true, nowMs);
    return true;
}

bool PermissionEngine::createUserAuthorized(const String& actorUuid,
                                            const User& newUser,
                                            const String& targetGroupUuid,
                                            const String& roleName,
                                            const ChronoPoint& now,
                                            uint32_t nowMs,
                                            uint32_t epochSec,
                                            const String& srcIp) {
    const User* actor = findUser(actorUuid);
    const Group* grp = findGroup(targetGroupUuid);
    const RoleDef* targetRole = grp ? grp->findRole(roleName) : nullptr;
    if (!actor || !grp || !targetRole) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, targetGroupUuid, "api", srcIp,
                      "createUser:invalid_target", false, nowMs);
        return false;
    }

    const bool root = isRootUser(*actor);
    if (!root) {
        if (!hasPermissionInGroupAt(*actor, targetGroupUuid, PERM_USERS_CREATE, now)) {
            logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, targetGroupUuid, "api", srcIp,
                          "createUser:forbidden", false, nowMs);
            return false;
        }
        const GroupMembership* actorMem = actor->findMembership(targetGroupUuid);
        const RoleDef* actorRole = actorMem ? grp->findRole(actorMem->roleName) : nullptr;
        if (!actorRole || targetRole->rank < actorRole->rank || grp->rank == 0) {
            logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, targetGroupUuid, "api", srcIp,
                          "createUser:role_escalation", true, nowMs);
            return false;
        }
    }

    // Menor privilégio: descarta quaisquer sobrescritas ou vínculos extras pré-preenchidos.
    User cleanUser;
    cleanUser.uuid = newUser.uuid;
    cleanUser.name = newUser.name;
    cleanUser.suspended = false;
    if (!addUser(cleanUser) || !assignUserToGroup(cleanUser.uuid, targetGroupUuid, roleName)) {
        return false;
    }

    storage_.markUsersDirty(nowMs);
    logAuditEvent(epochSec, "USER_CREATED", actorUuid, targetGroupUuid, "api", srcIp,
                  cleanUser.uuid, true, nowMs);
    return true;
}

bool PermissionEngine::grantPermissionAuthorized(const String& actorUuid,
                                                 const String& targetUserUuid,
                                                 const String& groupUuid,
                                                 PermissionMask perms,
                                                 const ChronoPoint& now,
                                                 uint32_t nowMs,
                                                 uint32_t epochSec,
                                                 const String& srcIp) {
    const User* actor = findUser(actorUuid);
    const User* target = findUser(targetUserUuid);
    if (!actor || !target || !canModifyMemberInGroup(*actor, *target, groupUuid, PERM_USERS_EDIT, now)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                      "grantPermission:forbidden", false, nowMs);
        return false;
    }

    // Não-escalação: ator não-root só pode conceder bits que ele mesmo possui neste grupo no momento.
    if (!isRootUser(*actor) && !hasPermissionInGroupAt(*actor, groupUuid, perms, now)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                      "grantPermission:escalation_blocked", true, nowMs);
        return false;
    }

    if (!grantInGroup(targetUserUuid, groupUuid, perms)) {
        return false;
    }

    storage_.markUsersDirty(nowMs);
    logAuditEvent(epochSec, "PERMISSION_GRANTED", actorUuid, groupUuid, "api", srcIp,
                  targetUserUuid + ":" + maskToString(perms), true, nowMs);
    return true;
}

bool PermissionEngine::denyPermissionAuthorized(const String& actorUuid,
                                                const String& targetUserUuid,
                                                const String& groupUuid,
                                                PermissionMask perms,
                                                const ChronoPoint& now,
                                                uint32_t nowMs,
                                                uint32_t epochSec,
                                                const String& srcIp) {
    const User* actor = findUser(actorUuid);
    const User* target = findUser(targetUserUuid);
    if (!actor || !target || !canModifyMemberInGroup(*actor, *target, groupUuid, PERM_USERS_EDIT, now)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                      "denyPermission:forbidden", false, nowMs);
        return false;
    }

    if (!denyInGroup(targetUserUuid, groupUuid, perms)) {
        return false;
    }

    storage_.markUsersDirty(nowMs);
    logAuditEvent(epochSec, "PERMISSION_DENIED_OVERRIDE", actorUuid, groupUuid, "api", srcIp,
                  targetUserUuid + ":" + maskToString(perms), true, nowMs);
    return true;
}

bool PermissionEngine::setUserSuspendedAuthorized(const String& actorUuid,
                                                  const String& targetUserUuid,
                                                  bool suspended,
                                                  const ChronoPoint& now,
                                                  uint32_t nowMs,
                                                  uint32_t epochSec,
                                                  const String& srcIp) {
    const User* actor = findUser(actorUuid);
    const User* target = findUser(targetUserUuid);
    if (!actor || !target || actorUuid == targetUserUuid) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", "api", srcIp,
                      "suspendUser:invalid", false, nowMs);
        return false;
    }

    const bool actorIsRoot = isRootUser(*actor);
    if (!actorIsRoot) {
        if (isRootUser(*target) ||
            !hasPermissionAnyGroupAt(*actor, PERM_USERS_EDIT, now) ||
            bestGroupRank(*actor) >= bestGroupRank(*target)) {
            logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", "api", srcIp,
                          "suspendUser:forbidden", true, nowMs);
            return false;
        }
    }

    if (!setUserSuspended(targetUserUuid, suspended)) {
        return false;
    }

    storage_.markUsersDirty(nowMs);
    logAuditEvent(epochSec, suspended ? "USER_SUSPENDED" : "USER_UNSUSPENDED",
                  actorUuid, "", "api", srcIp, targetUserUuid, true, nowMs);
    return true;
}

bool PermissionEngine::setChronoPieAuthorized(const String& actorUuid,
                                              const String& groupUuid,
                                              const String& roleName,
                                              const String& targetUserUuid,
                                              const ChronoPie& pie,
                                              const ChronoPoint& now,
                                              uint32_t nowMs,
                                              uint32_t epochSec,
                                              const String& srcIp) {
    const User* actor = findUser(actorUuid);
    if (!actor) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                      "setChronoPie:unknown_actor", false, nowMs);
        return false;
    }

    const bool root = isRootUser(*actor);
    if (!root && !hasPermissionInGroupAt(*actor, groupUuid, PERM_SYS_CONFIG, now)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                      "setChronoPie:forbidden", false, nowMs);
        return false;
    }

    bool updated = false;
    if (!targetUserUuid.isEmpty()) {
        const User* target = findUser(targetUserUuid);
        if (!target || (!root && !canModifyMemberInGroup(*actor, *target, groupUuid, PERM_SYS_CONFIG, now))) {
            logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, groupUuid, "api", srcIp,
                          "setChronoPie:member_rank_denied", true, nowMs);
            return false;
        }
        updated = setMembershipChronoPie(targetUserUuid, groupUuid, pie);
        if (updated) storage_.markUsersDirty(nowMs);
    } else if (!roleName.isEmpty()) {
        updated = setRoleChronoPie(groupUuid, roleName, pie);
        if (updated) storage_.markGroupsDirty(nowMs);
    } else {
        updated = setGroupDefaultChronoPie(groupUuid, pie);
        if (updated) storage_.markGroupsDirty(nowMs);
    }

    if (!updated) return false;
    logAuditEvent(epochSec, "CHRONO_UPDATED", actorUuid, groupUuid, "api", srcIp,
                  pie.id, true, nowMs);
    return true;
}

bool PermissionEngine::updatePreferencesAuthorized(const String& actorUuid,
                                                   const SystemPreferences& newPrefs,
                                                   const ChronoPoint& now,
                                                   uint32_t nowMs,
                                                   uint32_t epochSec,
                                                   const String& srcIp) {
    const User* actor = findUser(actorUuid);
    String matchedGroup;
    if (!actor || !hasPermissionAnyGroupAt(*actor, PERM_SYS_CONFIG, now, &matchedGroup)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", "api", srcIp,
                      "updatePrefs:forbidden", false, nowMs);
        return false;
    }

    SystemPreferences sanitized = newPrefs;
    // Impede que chamadas à API revertam setupCompleted para false após a inicialização.
    if (storage_.preferences().setupCompleted) {
        sanitized.setupCompleted = true;
    }

    storage_.updatePreferences(sanitized, nowMs);
    logAuditEvent(epochSec, "PREFS_UPDATED", actorUuid, matchedGroup, "api", srcIp,
                  sanitized.currentMode, true, nowMs);
    return true;
}

bool PermissionEngine::getPreferencesAuthorized(const String& actorUuid,
                                                const ChronoPoint& now,
                                                SystemPreferences& outPrefs) const {
    const User* actor = findUser(actorUuid);
    if (!actor || !hasPermissionAnyGroupAt(*actor, PERM_SYS_CONFIG, now)) {
        return false;
    }

    outPrefs = storage_.preferences();
    if (!isRootUser(*actor) && !outPrefs.networkPassword.isEmpty()) {
        outPrefs.networkPassword = "********";
    }
    return true;
}

bool PermissionEngine::readLogsAuthorized(const String& actorUuid,
                                          const ChronoPoint& now,
                                          uint32_t nowMs,
                                          uint32_t epochSec,
                                          std::vector<LogEntry>& outEntries,
                                          size_t maxEntries,
                                          const String& srcIp) {
    const User* actor = findUser(actorUuid);
    String matchedGroup;
    if (!actor || !hasPermissionAnyGroupAt(*actor, PERM_LOGS_VIEW, now, &matchedGroup)) {
        logAuditEvent(epochSec, "AUTH_DENIED", actorUuid, "", "api", srcIp,
                      "readLogs:forbidden", false, nowMs);
        return false;
    }

    if (!storage_.readRecentLogs(outEntries, maxEntries)) {
        return false;
    }
    logAuditEvent(epochSec, "LOGS_ACCESSED", actorUuid, matchedGroup, "api", srcIp,
                  "", false, nowMs);
    return true;
}

bool PermissionEngine::recordSystemEvent(const String& event,
                                           const String& detail,
                                           uint32_t nowMs,
                                           uint32_t epochSec,
                                           bool critical) {
    LogEntry entry;
    entry.timestamp = epochSec;
    entry.event = event;
    entry.actorUuid = "system";
    entry.source = "system";
    entry.detail = detail;
    entry.critical = critical;
    return storage_.enqueueLog(entry, nowMs);
}

void PermissionEngine::clear() {
    groups_.clear();
    users_.clear();
}

bool PermissionEngine::addGroup(const Group& group) {
    if (group.uuid.isEmpty() || findGroup(group.uuid) != nullptr) {
        return false;
    }
    groups_.push_back(group);
    return true;
}

bool PermissionEngine::addRoleToGroup(const String& groupUuid, const RoleDef& role) {
    Group* grp = findGroup(groupUuid);
    if (!grp || role.name.isEmpty()) {
        return false;
    }
    if (grp->findRole(role.name) != nullptr) {
        return false;
    }
    grp->roles.push_back(role);
    return true;
}

const Group* PermissionEngine::findGroup(const String& groupUuid) const {
    for (const auto& g : groups_) {
        if (g.uuid == groupUuid) return &g;
    }
    return nullptr;
}

Group* PermissionEngine::findGroup(const String& groupUuid) {
    for (auto& g : groups_) {
        if (g.uuid == groupUuid) return &g;
    }
    return nullptr;
}

bool PermissionEngine::addUser(const User& user) {
    if (user.uuid.isEmpty() || findUser(user.uuid) != nullptr) {
        return false;
    }
    users_.push_back(user);
    return true;
}

bool PermissionEngine::setUserSuspended(const String& userUuid, bool suspended) {
    User* usr = findUser(userUuid);
    if (!usr) return false;
    usr->suspended = suspended;
    return true;
}

const User* PermissionEngine::findUser(const String& userUuid) const {
    for (const auto& u : users_) {
        if (u.uuid == userUuid) return &u;
    }
    return nullptr;
}

User* PermissionEngine::findUser(const String& userUuid) {
    for (auto& u : users_) {
        if (u.uuid == userUuid) return &u;
    }
    return nullptr;
}

bool PermissionEngine::assignUserToGroup(const String& userUuid,
                                         const String& groupUuid,
                                         const String& roleName) {
    User* usr = findUser(userUuid);
    const Group* grp = findGroup(groupUuid);
    if (!usr || !grp || grp->findRole(roleName) == nullptr) {
        return false;
    }

    if (GroupMembership* existing = usr->findMembership(groupUuid)) {
        existing->roleName = roleName;
        return true;
    }

    GroupMembership mem;
    mem.groupUuid = groupUuid;
    mem.roleName = roleName;
    usr->memberships.push_back(mem);
    return true;
}

bool PermissionEngine::grantInGroup(const String& userUuid,
                                    const String& groupUuid,
                                    PermissionMask perms) {
    User* usr = findUser(userUuid);
    if (!usr) return false;

    GroupMembership* mem = usr->findMembership(groupUuid);
    if (!mem) return false;

    mem->grantMask |= perms;
    mem->denyMask &= ~perms;
    return true;
}

bool PermissionEngine::denyInGroup(const String& userUuid,
                                   const String& groupUuid,
                                   PermissionMask perms) {
    User* usr = findUser(userUuid);
    if (!usr) return false;

    GroupMembership* mem = usr->findMembership(groupUuid);
    if (!mem) return false;

    mem->denyMask |= perms;
    return true;
}

bool PermissionEngine::clearOverridesInGroup(const String& userUuid,
                                             const String& groupUuid) {
    User* usr = findUser(userUuid);
    if (!usr) return false;

    GroupMembership* mem = usr->findMembership(groupUuid);
    if (!mem) return false;

    mem->grantMask = PERM_NONE;
    mem->denyMask = PERM_NONE;
    return true;
}

bool PermissionEngine::isRootUser(const User& user) const {
    for (const auto& mem : user.memberships) {
        const Group* grp = findGroup(mem.groupUuid);
        if (grp && grp->rank == 0) {
            return true;
        }
    }
    return false;
}

PermissionMask PermissionEngine::getEffectivePermissionsInGroup(
    const User& user,
    const String& groupUuid) const {
    if (user.suspended) {
        return PERM_NONE;
    }
    if (isRootUser(user)) {
        return PERM_ALL;
    }

    const GroupMembership* mem = user.findMembership(groupUuid);
    if (!mem) {
        return PERM_NONE;
    }

    const Group* grp = findGroup(groupUuid);
    if (!grp) {
        return PERM_NONE;
    }

    const PermissionMask basePerms = grp->getRolePermissions(mem->roleName);
    return (basePerms | mem->grantMask) & ~mem->denyMask;
}

bool PermissionEngine::hasPermissionInGroup(const User& user,
                                            const String& groupUuid,
                                            PermissionMask required) const {
    if (user.suspended) return false;
    if (required == PERM_NONE) return true;
    const PermissionMask effective = getEffectivePermissionsInGroup(user, groupUuid);
    return (effective & required) == required;
}

bool PermissionEngine::hasPermissionInGroup(const String& userUuid,
                                            const String& groupUuid,
                                            PermissionMask required) const {
    const User* usr = findUser(userUuid);
    if (!usr) return false;
    return hasPermissionInGroup(*usr, groupUuid, required);
}

bool PermissionEngine::setGroupDefaultChronoPie(const String& groupUuid,
                                               const ChronoPie& pie) {
    Group* grp = findGroup(groupUuid);
    if (!grp) return false;
    grp->defaultChronoPie = pie;
    return true;
}

bool PermissionEngine::setRoleChronoPie(const String& groupUuid,
                                        const String& roleName,
                                        const ChronoPie& pie) {
    Group* grp = findGroup(groupUuid);
    if (!grp) return false;
    RoleDef* role = grp->findRole(roleName);
    if (!role) return false;
    role->chronoPie = pie;
    return true;
}

bool PermissionEngine::setMembershipChronoPie(const String& userUuid,
                                              const String& groupUuid,
                                              const ChronoPie& pie) {
    User* usr = findUser(userUuid);
    if (!usr) return false;
    GroupMembership* mem = usr->findMembership(groupUuid);
    if (!mem) return false;
    mem->chronoPie = pie;
    return true;
}

const ChronoPie* PermissionEngine::resolveChronoPie(
    const Group& group,
    const RoleDef* role,
    const GroupMembership& membership) const {
    if (membership.chronoPie.isDefined()) {
        return &membership.chronoPie;
    }
    if (role && role->chronoPie.isDefined()) {
        return &role->chronoPie;
    }
    if (group.defaultChronoPie.isDefined()) {
        return &group.defaultChronoPie;
    }
    return nullptr;
}

PermissionMask PermissionEngine::getEffectivePermissionsInGroupAt(
    const User& user,
    const String& groupUuid,
    const ChronoPoint& now) const {
    if (user.suspended) {
        return PERM_NONE;
    }
    if (isRootUser(user)) {
        return PERM_ALL;
    }
    if (!now.valid) {
        return PERM_NONE;
    }

    const GroupMembership* mem = user.findMembership(groupUuid);
    if (!mem) {
        return PERM_NONE;
    }

    const Group* grp = findGroup(groupUuid);
    if (!grp) {
        return PERM_NONE;
    }

    const RoleDef* role = grp->findRole(mem->roleName);
    const PermissionMask basePerms = role ? role->permissions : PERM_NONE;
    const PermissionMask staticEffective = (basePerms | mem->grantMask) & ~mem->denyMask;

    const ChronoPie* activePie = resolveChronoPie(*grp, role, *mem);
    if (!activePie) {
        return PERM_NONE;
    }

    return staticEffective & activePie->getActivePermissions(now);
}

bool PermissionEngine::hasPermissionInGroupAt(const User& user,
                                              const String& groupUuid,
                                              PermissionMask required,
                                              const ChronoPoint& now) const {
    if (user.suspended) return false;
    if (required == PERM_NONE) return true;
    const PermissionMask effective = getEffectivePermissionsInGroupAt(user, groupUuid, now);
    return (effective & required) == required;
}

bool PermissionEngine::hasPermissionInGroupAt(const String& userUuid,
                                              const String& groupUuid,
                                              PermissionMask required,
                                              const ChronoPoint& now) const {
    const User* usr = findUser(userUuid);
    if (!usr) return false;
    return hasPermissionInGroupAt(*usr, groupUuid, required, now);
}

bool PermissionEngine::hasPermissionAnyGroupAt(const User& user,
                                              PermissionMask required,
                                              const ChronoPoint& now,
                                              String* outMatchedGroupUuid) const {
    if (user.suspended) {
        return false;
    }

    for (const auto& mem : user.memberships) {
        const Group* grp = findGroup(mem.groupUuid);
        if (grp && grp->rank == 0) {
            if (outMatchedGroupUuid) *outMatchedGroupUuid = grp->uuid;
            return true;
        }
    }

    if (required == PERM_NONE) {
        return true;
    }

    for (const auto& mem : user.memberships) {
        if (hasPermissionInGroupAt(user, mem.groupUuid, required, now)) {
            if (outMatchedGroupUuid) *outMatchedGroupUuid = mem.groupUuid;
            return true;
        }
    }
    return false;
}

bool PermissionEngine::hasPermissionAnyGroupAt(const String& userUuid,
                                              PermissionMask required,
                                              const ChronoPoint& now,
                                              String* outMatchedGroupUuid) const {
    const User* usr = findUser(userUuid);
    if (!usr) return false;
    return hasPermissionAnyGroupAt(*usr, required, now, outMatchedGroupUuid);
}

uint8_t PermissionEngine::bestGroupRank(const User& user) const {
    uint8_t best = 255;
    for (const auto& mem : user.memberships) {
        const Group* grp = findGroup(mem.groupUuid);
        if (grp && grp->rank < best) {
            best = grp->rank;
        }
    }
    return best;
}

bool PermissionEngine::canModifyMemberInGroup(const User& actor,
                                              const User& target,
                                              const String& groupUuid,
                                              PermissionMask requiredPerm,
                                              const ChronoPoint& now) const {
    if (actor.suspended) return false;
    if (isRootUser(actor)) return true;
    if (actor.uuid == target.uuid || isRootUser(target)) return false;

    const Group* grp = findGroup(groupUuid);
    const GroupMembership* actorMem = actor.findMembership(groupUuid);
    const GroupMembership* targetMem = target.findMembership(groupUuid);
    if (!grp || !actorMem || !targetMem) return false;

    if (!hasPermissionInGroupAt(actor, groupUuid, requiredPerm, now)) {
        return false;
    }

    const RoleDef* actorRole = grp->findRole(actorMem->roleName);
    const RoleDef* targetRole = grp->findRole(targetMem->roleName);
    if (!actorRole || !targetRole) return false;

    // Autoridade estrita dentro do grupo: ator precisa ter rank de cargo menor (maior autoridade) que o alvo.
    return actorRole->rank < targetRole->rank;
}

void PermissionEngine::logAuditEvent(uint32_t epochSec,
                                     const String& event,
                                     const String& actorUuid,
                                     const String& groupUuid,
                                     const String& source,
                                     const String& srcIp,
                                     const String& detail,
                                     bool critical,
                                     uint32_t nowMs) {
    LogEntry entry;
    entry.timestamp = epochSec;
    entry.event = event;
    entry.actorUuid = actorUuid;
    entry.groupUuid = groupUuid;
    entry.source = source;
    entry.srcIp = srcIp;
    entry.detail = detail;
    entry.critical = critical;
    storage_.enqueueLog(entry, nowMs);
}

}  // namespace proxlox
