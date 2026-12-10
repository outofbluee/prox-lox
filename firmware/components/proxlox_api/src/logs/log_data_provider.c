#include "log_data_provider.h"

const char *log_data_provider_get_json(void)
{
    static const char logs_json[] =
        "{\"success\":true,\"data\":{\"logs\":["
        "{\"id\":\"log-001\","
        "\"timestamp\":\"2026-12-10T13:45:00-03:00\","
        "\"event\":\"door_open\","
        "\"user_id\":\"550e8400-e29b-41d4-a716-446655440001\","
        "\"credential_type\":\"rfid\","
        "\"source_ipv4\":null},"
        "{\"id\":\"log-002\","
        "\"timestamp\":\"2026-12-10T14:00:00-03:00\","
        "\"event\":\"api_action\","
        "\"user_id\":\"550e8400-e29b-41d4-a716-446655440001\","
        "\"credential_type\":null,"
        "\"source_ipv4\":\"192.168.1.105\"},"
        "{\"id\":\"log-003\","
        "\"timestamp\":\"2026-12-10T14:15:00-03:00\","
        "\"event\":\"door_lock\","
        "\"user_id\":\"550e8400-e29b-41d4-a716-446655440002\","
        "\"credential_type\":\"nft\","
        "\"source_ipv4\":null},"
        "{\"id\":\"log-004\","
        "\"timestamp\":\"2026-12-10T14:30:00-03:00\","
        "\"event\":\"config_access\","
        "\"user_id\":null,"
        "\"credential_type\":null,"
        "\"source_ipv4\":\"192.168.1.105\"}"
        "]},\"error\":null}";

    return logs_json;
}
