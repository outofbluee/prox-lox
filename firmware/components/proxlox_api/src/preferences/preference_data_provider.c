#include "preference_data_provider.h"

const char *preference_data_provider_get_json(void)
{
    static const char preferences_json[] =
        "{\"success\":true,\"data\":{\"preferences\":{"
        "\"s_web_connection\":true,"
        "\"network_ssid\":\"ProxLox-Network\","
        "\"network_password_configured\":true,"
        "\"current_mode\":\"lock_mode\""
        "}},\"error\":null}";

    return preferences_json;
}
