#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct proxlox_permission_engine_snapshot proxlox_permission_engine_snapshot_t;
typedef struct proxlox_permission_engine_log_snapshot
    proxlox_permission_engine_log_snapshot_t;

typedef struct {
    bool valid;
    uint8_t weekday;       /**< 0 = domingo ... 6 = sábado. */
    uint16_t minute_of_day;/**< Minutos desde meia-noite; usado pelo Engine se valid=true. */
} proxlox_permission_engine_chrono_point_t;

/** Buffers de texto são fornecidos pelo chamador e não recebem senha bruta. */
typedef struct {
    bool s_web_connection;
    bool network_password_configured;
    bool use_static_ip;
    uint32_t ntp_sync_interval_min;
    bool setup_completed;
    char *network_ssid;
    size_t network_ssid_capacity;
    char *static_ip;
    size_t static_ip_capacity;
    char *gateway;
    size_t gateway_capacity;
    char *subnet;
    size_t subnet_capacity;
    char *dns1;
    size_t dns1_capacity;
    char *ntp_server;
    size_t ntp_server_capacity;
    char *timezone;
    size_t timezone_capacity;
    char *current_mode;
    size_t current_mode_capacity;
} proxlox_permission_engine_preferences_t;

typedef struct {
    const char *id;
    uint8_t days_mask;
    uint16_t start_minute;
    uint16_t end_minute;
    uint32_t permissions;
} proxlox_permission_engine_chrono_period_input_t;

typedef struct {
    const char *id;
    const char *timezone;
    const proxlox_permission_engine_chrono_period_input_t *periods;
    size_t period_count;
} proxlox_permission_engine_chrono_pie_input_t;

typedef struct {
    const char *name;
    uint8_t rank;
    uint32_t permissions;
    /** NULL means the Engine model's default Chrono-Pie. */
    const proxlox_permission_engine_chrono_pie_input_t *chrono_pie;
} proxlox_permission_engine_role_input_t;

typedef struct {
    const char *uuid;
    const char *name;
    uint8_t rank;
    /** NULL means the Engine model's default Chrono-Pie. */
    const proxlox_permission_engine_chrono_pie_input_t *default_chrono_pie;
    const proxlox_permission_engine_role_input_t *roles;
    size_t role_count;
} proxlox_permission_engine_group_input_t;

/** createUserAuthorized accepts identity fields; target membership is separate. */
typedef struct {
    const char *uuid;
    const char *name;
} proxlox_permission_engine_user_input_t;

/** Full input for updatePreferencesAuthorized; password is write-only here. */
typedef struct {
    bool s_web_connection;
    const char *network_ssid;
    const char *network_password;
    bool use_static_ip;
    const char *static_ip;
    const char *gateway;
    const char *subnet;
    const char *dns1;
    const char *ntp_server;
    uint32_t ntp_sync_interval_min;
    const char *timezone;
    const char *current_mode;
    bool setup_completed;
} proxlox_permission_engine_preferences_input_t;

typedef enum {
    PROXLOX_PERMISSION_ENGINE_STORAGE_NOT_STARTED = 0,
    PROXLOX_PERMISSION_ENGINE_STORAGE_FIRST_BOOT,
    PROXLOX_PERMISSION_ENGINE_STORAGE_LOADED,
    PROXLOX_PERMISSION_ENGINE_STORAGE_FAILED,
} proxlox_permission_engine_storage_state_t;

typedef enum {
    PROXLOX_PERMISSION_ENGINE_OK = 0, /**< Operação concluída. */
    PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE, /**< Não foi possível criar o mutex. */
    PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK, /**< Não foi possível adquirir o mutex. */
    PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY, /**< Falha em uma alocação verificável. */
    PROXLOX_PERMISSION_ENGINE_ERR_CONSTRUCTION, /**< Falha na construção do Engine. */
    PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT, /**< Ponteiro obrigatório nulo. */
    PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED, /**< Engine ainda não inicializado. */
    PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX, /**< Índice fora do snapshot. */
    PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL, /**< Buffer de texto insuficiente. */
    PROXLOX_PERMISSION_ENGINE_ERR_CHRONO_PIE_CONFLICT, /**< Mesmo ID com conteúdo divergente. */
    PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW, /**< Cálculo de tamanho excederia size_t. */
    PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL, /**< Inconsistência interna durante a cópia. */
    PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT, /**< Falha ao montar ou carregar o armazenamento. */
    PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_MAINTENANCE, /**< Falha em flush acionado pelo ciclo periódico. */
    PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_PROVISION, /**< Falha no provisionamento LittleFS explicitamente autorizado. */
    PROXLOX_PERMISSION_ENGINE_ERR_NOT_AUTHORIZED, /**< Método autorizado recusou o ator/contexto. */
    PROXLOX_PERMISSION_ENGINE_ERR_AUTHORIZATION_OR_READ, /**< readLogsAuthorized retorna false sem distinguir autorização/leitura. */
    PROXLOX_PERMISSION_ENGINE_ERR_OPERATION_REJECTED, /**< Método autorizado retornou false; motivo específico não é exposto pelo Engine. */
} proxlox_permission_engine_status_t;

proxlox_permission_engine_status_t proxlox_permission_engine_init(void);
bool proxlox_permission_engine_is_initialized(void);
proxlox_permission_engine_storage_state_t proxlox_permission_engine_get_storage_state(void);

/** Executa a manutenção sob o mesmo mutex usado pelos snapshots do Engine. */
proxlox_permission_engine_status_t proxlox_permission_engine_tick_storage(
    uint32_t now_ms,
    uint32_t free_heap_bytes);

/**
 * Test-only: creates and verifies demo persistent data, only while FirstBoot.
 * The call uses the adapter mutex and never reboots or formats the filesystem.
 * Returns ERR_STORAGE_INIT when the test option is disabled or state is not
 * FirstBoot.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_run_persistence_test(void);

/**
 * Cria uma cópia imutável dos grupos, cargos e Chrono-Pies do Engine.
 * O mutex é liberado antes do retorno. O chamador deve destruir o snapshot.
 * Em falha, *out_snapshot é definido como NULL.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_create(
    proxlox_permission_engine_snapshot_t **out_snapshot);

/** Libera todas as alocações do snapshot; NULL é aceito. */
void proxlox_permission_engine_snapshot_destroy(
    proxlox_permission_engine_snapshot_t *snapshot);

/** Retorna a quantidade de grupos do snapshot em out_count. */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_group_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count);

/** Contagem de usuários incluídos no mesmo snapshot de grupos/Chrono-Pies. */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_user_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count);

/** Copia UUID, nome, suspensão e quantidade de memberships do usuário. */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_user_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t user_index,
    char *uuid,
    size_t uuid_capacity,
    char *name,
    size_t name_capacity,
    bool *out_suspended,
    size_t *out_membership_count);

/** Copia os campos do membership, incluindo máscaras grant/deny sem conversão. */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_membership_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t user_index,
    size_t membership_index,
    char *group_uuid,
    size_t group_uuid_capacity,
    char *role_name,
    size_t role_name_capacity,
    uint32_t *out_grant_mask,
    uint32_t *out_deny_mask,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity);

/**
 * Copia apenas a preferência de conexão e o modo armazenado, sob o mutex.
 * out_current_mode deve comportar a string com NUL. Em caso de falha,
 * inclusive ERR_BUFFER_TOO_SMALL, as duas saídas ficam intactas.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_get_public_preferences(
    bool *out_web_connection,
    char *out_current_mode,
    size_t current_mode_capacity);

/** Leitura autorizada; contexto temporal e ator são encaminhados ao Engine. */
proxlox_permission_engine_status_t proxlox_permission_engine_get_preferences_authorized(
    const char *actor_uuid,
    proxlox_permission_engine_chrono_point_t now,
    proxlox_permission_engine_preferences_t *out_preferences);

/** Lê logs pela operação autorizada do Engine e devolve um snapshot próprio. */
proxlox_permission_engine_status_t proxlox_permission_engine_read_logs_authorized(
    const char *actor_uuid,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    size_t max_entries,
    const char *src_ip,
    proxlox_permission_engine_log_snapshot_t **out_snapshot);

proxlox_permission_engine_status_t proxlox_permission_engine_log_snapshot_count(
    const proxlox_permission_engine_log_snapshot_t *snapshot,
    size_t *out_count);

/** Copia os campos reais de LogEntry; nenhum ID/tipo de credencial é fabricado. */
proxlox_permission_engine_status_t proxlox_permission_engine_log_snapshot_get(
    const proxlox_permission_engine_log_snapshot_t *snapshot,
    size_t index,
    uint32_t *out_timestamp,
    char *event,
    size_t event_capacity,
    char *actor_uuid,
    size_t actor_uuid_capacity,
    char *group_uuid,
    size_t group_uuid_capacity,
    char *source,
    size_t source_capacity,
    char *src_ip,
    size_t src_ip_capacity,
    char *detail,
    size_t detail_capacity,
    bool *out_critical);

void proxlox_permission_engine_log_snapshot_destroy(
    proxlox_permission_engine_log_snapshot_t *snapshot);

/** Wrappers de escrita; cada um encaminha ao método *Authorized correspondente. */
proxlox_permission_engine_status_t proxlox_permission_engine_create_group_authorized(
    const char *actor_uuid,
    const proxlox_permission_engine_group_input_t *group,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

proxlox_permission_engine_status_t proxlox_permission_engine_create_user_authorized(
    const char *actor_uuid,
    const proxlox_permission_engine_user_input_t *user,
    const char *target_group_uuid,
    const char *role_name,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

proxlox_permission_engine_status_t proxlox_permission_engine_set_user_suspended_authorized(
    const char *actor_uuid,
    const char *target_user_uuid,
    bool suspended,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

proxlox_permission_engine_status_t proxlox_permission_engine_grant_permission_authorized(
    const char *actor_uuid,
    const char *target_user_uuid,
    const char *group_uuid,
    uint32_t permissions,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

proxlox_permission_engine_status_t proxlox_permission_engine_deny_permission_authorized(
    const char *actor_uuid,
    const char *target_user_uuid,
    const char *group_uuid,
    uint32_t permissions,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

/** role_name and target_user_uuid may be NULL/empty; Engine selects the target layer. */
proxlox_permission_engine_status_t proxlox_permission_engine_set_chrono_pie_authorized(
    const char *actor_uuid,
    const char *group_uuid,
    const char *role_name,
    const char *target_user_uuid,
    const proxlox_permission_engine_chrono_pie_input_t *chrono_pie,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

proxlox_permission_engine_status_t proxlox_permission_engine_update_preferences_authorized(
    const char *actor_uuid,
    const proxlox_permission_engine_preferences_input_t *preferences,
    proxlox_permission_engine_chrono_point_t now,
    uint32_t now_ms,
    uint32_t epoch_sec,
    const char *src_ip);

/**
 * Copia os dados do grupo no índice informado.
 * Todos os buffers de texto devem ser não nulos e ter capacidade suficiente
 * para o texto e o terminador NUL. Em caso de capacidade insuficiente, retorna
 * PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL, sem truncar os valores.
 * chrono_pie_id contém o ID armazenado, inclusive "default" ou string vazia.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_group_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t group_index,
    char *uuid,
    size_t uuid_capacity,
    char *name,
    size_t name_capacity,
    uint8_t *out_rank,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity,
    size_t *out_role_count);

/**
 * Copia os dados do cargo. permissions mantém a máscara uint32_t original,
 * sem conversão, filtragem de bits ou tratamento especial de PERM_ALL.
 * chrono_pie_id contém o ID armazenado, inclusive "default" ou string vazia.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_role_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t group_index,
    size_t role_index,
    char *name,
    size_t name_capacity,
    uint8_t *out_rank,
    uint32_t *out_permissions,
    char *chrono_pie_id,
    size_t chrono_pie_id_capacity);

/** Retorna a quantidade de Chrono-Pies definidas e deduplicadas. */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_chrono_pie_count(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t *out_count);

/**
 * Copia os dados da Chrono-Pie. Em caso de IDs iguais com conteúdo diferente,
 * a criação do snapshot falha com PROXLOX_PERMISSION_ENGINE_ERR_CHRONO_PIE_CONFLICT.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_chrono_pie_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t chrono_pie_index,
    char *id,
    size_t id_capacity,
    char *timezone,
    size_t timezone_capacity,
    size_t *out_period_count);

/**
 * Copia um período. days_mask usa bit 0 = domingo até bit 6 = sábado;
 * start_minute/end_minute são minutos desde meia-noite. permissions preserva
 * a máscara uint32_t original.
 */
proxlox_permission_engine_status_t proxlox_permission_engine_snapshot_period_get(
    const proxlox_permission_engine_snapshot_t *snapshot,
    size_t chrono_pie_index,
    size_t period_index,
    char *id,
    size_t id_capacity,
    uint8_t *out_days_mask,
    uint16_t *out_start_minute,
    uint16_t *out_end_minute,
    uint32_t *out_permissions);

#ifdef __cplusplus
}
#endif
