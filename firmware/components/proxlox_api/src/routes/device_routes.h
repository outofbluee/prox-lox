#pragma once

#include "esp_err.h"
#include "esp_http_server.h"
#include "proxlox_api.h"

esp_err_t device_routes_register(
    httpd_handle_t server,
    proxlox_device_status_snapshot_callback_t status_callback,
    void *status_context);
