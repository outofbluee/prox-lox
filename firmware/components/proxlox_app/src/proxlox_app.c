#include "proxlox_app.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "proxlox_api.h"
#include "permission_engine_adapter.h"
#include "sdkconfig.h"

static const char *TAG = "proxlox_app";
static esp_event_handler_instance_t s_wifi_event_handler_instance;
static esp_event_handler_instance_t s_ip_event_handler_instance;
static portMUX_TYPE s_status_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_storage_ready;
static bool s_wifi_connected;
static bool s_ip_ready;
static bool s_http_server_started;
static bool s_storage_maintenance_started;
static esp_ip4_addr_t s_station_ip;

#define STORAGE_MAINTENANCE_INTERVAL_MS 1000U
#define STORAGE_MAINTENANCE_STACK_BYTES 4096U

static void storage_maintenance_task(void *arg)
{
    (void)arg;
    TickType_t lastWakeTime = xTaskGetTickCount();
    TickType_t intervalTicks = pdMS_TO_TICKS(STORAGE_MAINTENANCE_INTERVAL_MS);
    if (intervalTicks == 0) {
        intervalTicks = 1;
    }
    bool previousCallFailed = false;

    for (;;) {
        vTaskDelayUntil(&lastWakeTime, intervalTicks);
        const uint32_t nowMs = (uint32_t)(esp_timer_get_time() / 1000);
        const uint32_t freeHeapBytes = (uint32_t)esp_get_free_heap_size();
        const proxlox_permission_engine_status_t status =
            proxlox_permission_engine_tick_storage(nowMs, freeHeapBytes);

        if (status != PROXLOX_PERMISSION_ENGINE_OK) {
            if (!previousCallFailed) {
                ESP_LOGE(TAG, "Storage maintenance failed: status=%d; will retry",
                         (int)status);
            }
            previousCallFailed = true;
        } else {
            if (previousCallFailed) {
                ESP_LOGI(TAG, "Storage maintenance recovered");
            }
            previousCallFailed = false;
        }
    }
}

static esp_err_t start_storage_maintenance(void)
{
    if (s_storage_maintenance_started) {
        return ESP_OK;
    }

    // app_main returns after startup, and synchronous LittleFS work should not
    // run in HTTP or event callbacks. Use a 1-second worker at IDLE+1 (HTTPD is
    // IDLE+5) with a 4-KiB stack so debounce/flush work stays off request paths.
    const BaseType_t result = xTaskCreate(storage_maintenance_task,
                                          "proxlox_storage",
                                          STORAGE_MAINTENANCE_STACK_BYTES,
                                          NULL,
                                          tskIDLE_PRIORITY + 1,
                                          NULL);
    if (result != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    s_storage_maintenance_started = true;
    return ESP_OK;
}

static esp_err_t get_device_status_snapshot(
    proxlox_device_status_snapshot_t *out_snapshot,
    void *context)
{
    (void)context;
    if (out_snapshot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    bool wifi_connected;
    bool storage_ready;
    bool http_server_started;
    bool ip_ready;
    esp_ip4_addr_t station_ip;

    portENTER_CRITICAL(&s_status_lock);
    wifi_connected = s_wifi_connected;
    storage_ready = s_storage_ready;
    http_server_started = s_http_server_started;
    ip_ready = s_ip_ready;
    station_ip = s_station_ip;
    portEXIT_CRITICAL(&s_status_lock);

    memset(out_snapshot, 0, sizeof(*out_snapshot));
    out_snapshot->wifi_connected = wifi_connected;
    out_snapshot->storage_ready = storage_ready;
    out_snapshot->http_server_started = http_server_started;
    if (ip_ready && esp_ip4addr_ntoa(&station_ip, out_snapshot->ip_address,
                                     (int)sizeof(out_snapshot->ip_address)) == NULL) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

static void start_api_if_ready(void)
{
    bool ready;
    esp_ip4_addr_t station_ip;
    portENTER_CRITICAL(&s_status_lock);
    ready = s_storage_ready && s_wifi_connected && s_ip_ready &&
            !s_http_server_started;
    station_ip = s_station_ip;
    portEXIT_CRITICAL(&s_status_lock);
    if (!ready) {
        return;
    }

    const esp_err_t err = proxlox_api_start(get_device_status_snapshot, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG,
                 "HTTP server failed to start: %s; REST API is unavailable",
                 esp_err_to_name(err));
        return;
    }

    portENTER_CRITICAL(&s_status_lock);
    s_http_server_started = true;
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGI(TAG, "HTTP server started; REST API available at http://" IPSTR,
             IP2STR(&station_ip));
}

static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        const esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to start Wi-Fi connection: %s", esp_err_to_name(err));
        }
        return;
    }

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        portENTER_CRITICAL(&s_status_lock);
        s_wifi_connected = true;
        portEXIT_CRITICAL(&s_status_lock);
        return;
    }

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = event_data;
        const int reason = event != NULL ? event->reason : -1;
        ESP_LOGW(TAG,
                 "Wi-Fi disconnected (reason=%d); API is unreachable until reconnection",
                 reason);

        portENTER_CRITICAL(&s_status_lock);
        s_wifi_connected = false;
        s_ip_ready = false;
        memset(&s_station_ip, 0, sizeof(s_station_ip));
        portEXIT_CRITICAL(&s_status_lock);

        const esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to retry Wi-Fi connection: %s", esp_err_to_name(err));
        }
    }
}

static void ip_event_handler(void *arg,
                             esp_event_base_t event_base,
                             int32_t event_id,
                             void *event_data)
{
    (void)arg;

    if (event_base != IP_EVENT) {
        return;
    }

    if (event_id == IP_EVENT_STA_LOST_IP) {
        portENTER_CRITICAL(&s_status_lock);
        s_ip_ready = false;
        memset(&s_station_ip, 0, sizeof(s_station_ip));
        portEXIT_CRITICAL(&s_status_lock);
        ESP_LOGW(TAG, "Wi-Fi lost its IP address");
        return;
    }

    if (event_id != IP_EVENT_STA_GOT_IP || event_data == NULL) {
        return;
    }

    const ip_event_got_ip_t *event = event_data;
    const esp_ip4_addr_t station_ip = event->ip_info.ip;
    portENTER_CRITICAL(&s_status_lock);
    s_wifi_connected = true;
    s_station_ip = station_ip;
    s_ip_ready = station_ip.addr != 0;
    portEXIT_CRITICAL(&s_status_lock);
    ESP_LOGI(TAG, "Wi-Fi connected; IP address: " IPSTR, IP2STR(&station_ip));
    start_api_if_ready();
}

static esp_err_t start_wifi_station(void)
{
    const size_t ssid_length = strlen(CONFIG_PROXLOX_WIFI_SSID);
    const size_t password_length = strlen(CONFIG_PROXLOX_WIFI_PASSWORD);

    wifi_config_t wifi_config = {0};
    if (ssid_length == 0 || ssid_length > sizeof(wifi_config.sta.ssid) ||
        password_length > sizeof(wifi_config.sta.password)) {
        ESP_LOGE(TAG, "Wi-Fi credentials are missing or exceed ESP-IDF limits");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize network interface: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create default event loop: %s", esp_err_to_name(err));
        return err;
    }

    if (esp_netif_create_default_wifi_sta() == NULL) {
        ESP_LOGE(TAG, "Failed to create default Wi-Fi station interface");
        return ESP_FAIL;
    }

    const wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize Wi-Fi: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              wifi_event_handler,
                                              NULL,
                                              &s_wifi_event_handler_instance);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register Wi-Fi event handler: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_handler_instance_register(IP_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              ip_event_handler,
                                              NULL,
                                              &s_ip_event_handler_instance);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP event handler: %s", esp_err_to_name(err));
        return err;
    }

    memcpy(wifi_config.sta.ssid, CONFIG_PROXLOX_WIFI_SSID, ssid_length);
    memcpy(wifi_config.sta.password, CONFIG_PROXLOX_WIFI_PASSWORD, password_length);

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to select Wi-Fi station mode: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure Wi-Fi station: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start Wi-Fi station: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Wi-Fi station started; connecting to configured network");
    return ESP_OK;
}

void proxlox_app_start(void)
{
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize NVS: %s; application startup stopped",
                 esp_err_to_name(err));
        return;
    }

    const proxlox_permission_engine_status_t status =
        proxlox_permission_engine_init();
    if (status != PROXLOX_PERMISSION_ENGINE_OK) {
        const proxlox_permission_engine_storage_state_t storage_state =
            proxlox_permission_engine_get_storage_state();
        ESP_LOGE(TAG,
                 "Permission Engine/storage initialization failed: status=%d storage_state=%d",
                 (int)status, (int)storage_state);
        return;
    }

    if (!proxlox_permission_engine_is_initialized()) {
        ESP_LOGE(TAG, "Permission Engine initialization did not complete");
        return;
    }

    const proxlox_permission_engine_storage_state_t storage_state =
        proxlox_permission_engine_get_storage_state();
    if (storage_state != PROXLOX_PERMISSION_ENGINE_STORAGE_FIRST_BOOT &&
        storage_state != PROXLOX_PERMISSION_ENGINE_STORAGE_LOADED) {
        ESP_LOGE(TAG, "Storage is not ready (state=%d); Wi-Fi/API startup stopped",
                 (int)storage_state);
        return;
    }
    portENTER_CRITICAL(&s_status_lock);
    s_storage_ready = true;
    portEXIT_CRITICAL(&s_status_lock);

    ESP_LOGI(TAG, "Permission Engine initialized; storage state=%d", (int)storage_state);

#if defined(CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST) && \
    CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST
    if (storage_state == PROXLOX_PERMISSION_ENGINE_STORAGE_FIRST_BOOT) {
        ESP_LOGW(TAG,
                 "Temporary LittleFS persistence test enabled; creating demo data");
        const proxlox_permission_engine_status_t test_status =
            proxlox_permission_engine_run_persistence_test();
        if (test_status != PROXLOX_PERMISSION_ENGINE_OK) {
            ESP_LOGE(TAG,
                     "LittleFS persistence test failed: status=%d; Wi-Fi/API startup stopped",
                     (int)test_status);
            return;
        }
        ESP_LOGW(TAG,
                 "Persistence test succeeded. Reboot manually after reviewing logs; "
                 "disable the test option before normal use.");
    } else {
        ESP_LOGI(TAG,
                 "Temporary LittleFS persistence test skipped: storage is already Loaded");
    }
#endif

    err = start_storage_maintenance();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not start storage maintenance; Wi-Fi/API startup stopped");
        return;
    }

    err = start_wifi_station();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi startup failed; REST API was not started");
        return;
    }

}
