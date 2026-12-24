#pragma once

#include <stdbool.h>

#include "esp_err.h"

#define PROXLOX_DEVICE_IP_ADDRESS_LENGTH 16U

typedef struct {
    bool wifi_connected;
    char ip_address[PROXLOX_DEVICE_IP_ADDRESS_LENGTH];
    bool storage_ready;
    bool http_server_started;
} proxlox_device_status_snapshot_t;

typedef esp_err_t (*proxlox_device_status_snapshot_callback_t)(
    proxlox_device_status_snapshot_t *out_snapshot,
    void *context);

esp_err_t proxlox_api_start(proxlox_device_status_snapshot_callback_t status_callback,
                            void *status_context);
esp_err_t proxlox_api_stop(void);
