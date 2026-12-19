idf_component_register(
    SRCS "src/proxlox_app.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_event
        esp_netif
        esp_system
        esp_timer
        esp_wifi
        freertos
        log
        nvs_flash
        proxlox_api
        proxlox_permission_engine
)
