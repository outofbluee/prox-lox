idf_component_register(
    SRCS
        "src/proxlox_api.c"
        "src/json_writer.c"
        "src/routes/chrono_pie_routes.c"
        "src/routes/device_routes.c"
        "src/routes/group_routes.c"
        "src/routes/log_routes.c"
        "src/routes/preference_routes.c"
        "src/routes/user_routes.c"
        "src/chrono_pies/chrono_pie_data_provider.c"
        "src/groups/group_data_provider.c"
        "src/logs/log_data_provider.c"
        "src/preferences/preference_data_provider.c"
        "src/users/user_data_provider.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    REQUIRES esp_common
    PRIV_REQUIRES esp_http_server log proxlox_permission_engine
)
