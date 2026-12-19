#pragma once

#include <Arduino.h>
#include <vector>
#include "AuthModels.h"
#include "storage/StorageManager.h"

namespace proxlox {

/**
 * @brief Resultado retornado pelas verificações Gatekeeper de abertura/travamento da porta.
 */
struct AuthDecision {
    bool allowed = false;
    String matchedGroupUuid;
    String reason;
};

/**
 * @brief Autoridade lógica e Gatekeeper único do ProxLox.
 *
 * Encapsula o StorageManager (e o LittleFS) de forma privada para que o back-end
 * HTTP/Web nunca acesse arquivos na flash diretamente nem burle hierarquia,
 * Chrono-Pie, princípio do menor privilégio ou registro de auditoria.
 */
class PermissionEngine {
public:
    explicit PermissionEngine(IStorageBackend* backend = nullptr);
    explicit PermissionEngine(IStorageBackend& backend);

    // --- Ciclo de vida e manutenção da persistência (Uso exclusivo do Orquestrador/Sistema) ---
    bool beginStorage(uint32_t nowMs = 0);
    bool tickStorage(uint32_t nowMs, uint32_t freeHeapBytes = 100000);
    bool flushStorage(uint32_t nowMs);
    StorageInitializationState storageInitializationState() const {
        return storage_.initializationState();
    }

    bool isSetupCompleted() const { return storage_.preferences().setupCompleted; }
    const String& currentMode() const { return storage_.preferences().currentMode; }
    bool isWebConnectionEnabled() const { return storage_.preferences().sWebConnection; }
    bool hasPendingStorageWrites() const { return storage_.hasPendingConfigWrites(); }
    size_t queuedLogCount() const { return storage_.queuedLogCount(); }
    uint32_t storageFlashWriteCount() const { return storage_.flashWriteCount(); }

    /**
     * @brief Configuração inicial única: cria o grupo Administrador (rank 0) e o primeiro usuário root.
     *        Fica bloqueada permanentemente assim que setupCompleted == true.
     */
    bool bootstrapInitialSetup(const String& adminUuid,
                               const String& adminName,
                               const SystemPreferences& initialPrefs,
                               uint32_t nowMs,
                               uint32_t epochSec = 0);

    // --- API Gatekeeper (Usada pelo Back-end, Web Panel e Interface Física) ---
    AuthDecision authorizeDoorAction(const String& actorUuid,
                                     PermissionMask requiredPerm,
                                     const ChronoPoint& now,
                                     uint32_t nowMs,
                                     uint32_t epochSec = 0,
                                     const String& source = "rfid",
                                     const String& srcIp = "");

    bool createGroupAuthorized(const String& actorUuid,
                               const Group& newGroup,
                               const ChronoPoint& now,
                               uint32_t nowMs,
                               uint32_t epochSec = 0,
                               const String& srcIp = "");

    bool createUserAuthorized(const String& actorUuid,
                              const User& newUser,
                              const String& targetGroupUuid,
                              const String& roleName,
                              const ChronoPoint& now,
                              uint32_t nowMs,
                              uint32_t epochSec = 0,
                              const String& srcIp = "");

    bool grantPermissionAuthorized(const String& actorUuid,
                                   const String& targetUserUuid,
                                   const String& groupUuid,
                                   PermissionMask perms,
                                   const ChronoPoint& now,
                                   uint32_t nowMs,
                                   uint32_t epochSec = 0,
                                   const String& srcIp = "");

    bool denyPermissionAuthorized(const String& actorUuid,
                                  const String& targetUserUuid,
                                  const String& groupUuid,
                                  PermissionMask perms,
                                  const ChronoPoint& now,
                                  uint32_t nowMs,
                                  uint32_t epochSec = 0,
                                  const String& srcIp = "");

    bool setUserSuspendedAuthorized(const String& actorUuid,
                                    const String& targetUserUuid,
                                    bool suspended,
                                    const ChronoPoint& now,
                                    uint32_t nowMs,
                                    uint32_t epochSec = 0,
                                    const String& srcIp = "");

    bool setChronoPieAuthorized(const String& actorUuid,
                                const String& groupUuid,
                                const String& roleName,
                                const String& targetUserUuid,
                                const ChronoPie& pie,
                                const ChronoPoint& now,
                                uint32_t nowMs,
                                uint32_t epochSec = 0,
                                const String& srcIp = "");

    bool updatePreferencesAuthorized(const String& actorUuid,
                                     const SystemPreferences& newPrefs,
                                     const ChronoPoint& now,
                                     uint32_t nowMs,
                                     uint32_t epochSec = 0,
                                     const String& srcIp = "");

    bool getPreferencesAuthorized(const String& actorUuid,
                                  const ChronoPoint& now,
                                  SystemPreferences& outPrefs) const;

    bool readLogsAuthorized(const String& actorUuid,
                            const ChronoPoint& now,
                            uint32_t nowMs,
                            uint32_t epochSec,
                            std::vector<LogEntry>& outEntries,
                            size_t maxEntries = 50,
                            const String& srcIp = "");

    bool recordSystemEvent(const String& event,
                           const String& detail,
                           uint32_t nowMs,
                           uint32_t epochSec = 0,
                           bool critical = false);

    // --- Gestão de grupos (primitivas internas / uso do codec) ---
    bool addGroup(const Group& group);
    bool addRoleToGroup(const String& groupUuid, const RoleDef& role);
    const Group* findGroup(const String& groupUuid) const;
    Group* findGroup(const String& groupUuid);

    // --- Gestão de usuários ---
    bool addUser(const User& user);
    bool setUserSuspended(const String& userUuid, bool suspended);
    const User* findUser(const String& userUuid) const;
    User* findUser(const String& userUuid);

    // --- Vínculos e atribuição de permissões com escopo por grupo ---
    bool assignUserToGroup(const String& userUuid,
                           const String& groupUuid,
                           const String& roleName);
    bool grantInGroup(const String& userUuid,
                      const String& groupUuid,
                      PermissionMask perms);
    bool denyInGroup(const String& userUuid,
                     const String& groupUuid,
                     PermissionMask perms);
    bool clearOverridesInGroup(const String& userUuid,
                               const String& groupUuid);

    // --- Avaliação estática por escopo (cargo + grant/deny) ---
    bool isRootUser(const User& user) const;
    PermissionMask getEffectivePermissionsInGroup(const User& user,
                                                  const String& groupUuid) const;
    bool hasPermissionInGroup(const User& user,
                              const String& groupUuid,
                              PermissionMask required) const;
    bool hasPermissionInGroup(const String& userUuid,
                              const String& groupUuid,
                              PermissionMask required) const;

    // --- Gestão de Chrono-Pie e avaliação temporal Zero-Trust ---
    bool setGroupDefaultChronoPie(const String& groupUuid, const ChronoPie& pie);
    bool setRoleChronoPie(const String& groupUuid,
                          const String& roleName,
                          const ChronoPie& pie);
    bool setMembershipChronoPie(const String& userUuid,
                                const String& groupUuid,
                                const ChronoPie& pie);

    const ChronoPie* resolveChronoPie(const Group& group,
                                      const RoleDef* role,
                                      const GroupMembership& membership) const;
    PermissionMask getEffectivePermissionsInGroupAt(const User& user,
                                                    const String& groupUuid,
                                                    const ChronoPoint& now) const;
    bool hasPermissionInGroupAt(const User& user,
                                const String& groupUuid,
                                PermissionMask required,
                                const ChronoPoint& now) const;
    bool hasPermissionInGroupAt(const String& userUuid,
                                const String& groupUuid,
                                PermissionMask required,
                                const ChronoPoint& now) const;
    bool hasPermissionAnyGroupAt(const User& user,
                                 PermissionMask required,
                                 const ChronoPoint& now,
                                 String* outMatchedGroupUuid = nullptr) const;
    bool hasPermissionAnyGroupAt(const String& userUuid,
                                 PermissionMask required,
                                 const ChronoPoint& now,
                                 String* outMatchedGroupUuid = nullptr) const;

    // --- Introspecção e ciclo de vida em RAM ---
    void clear();
    size_t groupCount() const { return groups_.size(); }
    size_t userCount() const { return users_.size(); }
    const std::vector<Group>& groups() const { return groups_; }
    const std::vector<User>& users() const { return users_; }

private:
    friend class StorageManager;
    void swapLoadedData(PermissionEngine& other);

    uint8_t bestGroupRank(const User& user) const;
    bool canModifyMemberInGroup(const User& actor,
                                const User& target,
                                const String& groupUuid,
                                PermissionMask requiredPerm,
                                const ChronoPoint& now) const;
    void logAuditEvent(uint32_t epochSec,
                       const String& event,
                       const String& actorUuid,
                       const String& groupUuid,
                       const String& source,
                       const String& srcIp,
                       const String& detail,
                       bool critical,
                       uint32_t nowMs);

    std::vector<Group> groups_;
    std::vector<User> users_;
    StorageManager storage_;
};

}  // namespace proxlox
