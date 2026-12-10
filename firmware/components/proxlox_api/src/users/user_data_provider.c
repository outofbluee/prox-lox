#include "user_data_provider.h"

const char *user_data_provider_get_users_json(void)
{
    static const char users_json[] =
        "{\"success\":true,\"data\":{\"users\":["
        "{\"id\":\"550e8400-e29b-41d4-a716-446655440001\","
        "\"name\":\"João Silva\",\"status\":\"active\","
        "\"groups\":[{\"group_id\":\"660e8400-e29b-41d4-a716-446655440001\","
        "\"role\":\"member\","
        "\"permission_overrides\":{\"grant\":[],\"deny\":[]},"
        "\"chrono_pie\":null}],"
        "\"credentials\":[{\"id\":\"550e8400-e29b-41d4-a716-446655440201\","
        "\"type\":\"rfid\",\"identifier\":\"04:A1:B2:C3:D4:E5\","
        "\"status\":\"active\",\"expires_at\":null}]},"
        "{\"id\":\"550e8400-e29b-41d4-a716-446655440002\","
        "\"name\":\"Maria Oliveira\",\"status\":\"active\","
        "\"groups\":[{\"group_id\":\"660e8400-e29b-41d4-a716-446655440002\","
        "\"role\":\"manager\","
        "\"permission_overrides\":{\"grant\":[],\"deny\":[]},"
        "\"chrono_pie\":null}],"
        "\"credentials\":[{\"id\":\"550e8400-e29b-41d4-a716-446655440202\","
        "\"type\":\"rfid\",\"identifier\":\"04:F6:E7:D8:C9:B0\","
        "\"status\":\"active\",\"expires_at\":null},"
        "{\"id\":\"550e8400-e29b-41d4-a716-446655440203\","
        "\"type\":\"nft\",\"identifier\":\"nft:proxlox:8f3a2c1d\","
        "\"status\":\"active\",\"expires_at\":null}]},"
        "{\"id\":\"550e8400-e29b-41d4-a716-446655440003\","
        "\"name\":\"Carlos Souza\",\"status\":\"suspended\","
        "\"groups\":[],"
        "\"credentials\":[{\"id\":\"550e8400-e29b-41d4-a716-446655440204\","
        "\"type\":\"rfid\",\"identifier\":\"04:12:34:56:78:9A\","
        "\"status\":\"revoked\",\"expires_at\":null}]}"
        "]},\"error\":null}";

    return users_json;
}
