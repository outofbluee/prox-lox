#include "device_routes.h"

#include <stdio.h>

typedef struct {
    proxlox_device_status_snapshot_callback_t callback;
    void *context;
} device_status_source_t;

static device_status_source_t s_status_source;

static esp_err_t device_status_handler(httpd_req_t *request)
{
    if (request == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (request->user_ctx == NULL) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Device status source unavailable");
    }

    const device_status_source_t *source = request->user_ctx;
    if (source->callback == NULL) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Device status source unavailable");
    }

    proxlox_device_status_snapshot_t snapshot = {0};
    esp_err_t err = source->callback(&snapshot, source->context);
    if (err != ESP_OK) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Device status snapshot unavailable");
    }

    snapshot.ip_address[sizeof(snapshot.ip_address) - 1U] = '\0';
    const bool has_ip = snapshot.ip_address[0] != '\0';
    const bool online = snapshot.wifi_connected && has_ip &&
                        snapshot.storage_ready && snapshot.http_server_started;

    char response[256];
    const int response_length = snprintf(
        response, sizeof(response),
        "{\"success\":true,\"data\":{\"device\":\"Prox-Lox\",\"status\":\"%s\","
        "\"wifiConnected\":%s,\"ipAddress\":\"%s\",\"storageReady\":%s,"
        "\"httpServerStarted\":%s}}",
        online ? "online" : "offline",
        snapshot.wifi_connected ? "true" : "false",
        snapshot.ip_address,
        snapshot.storage_ready ? "true" : "false",
        snapshot.http_server_started ? "true" : "false");
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Device status response could not be serialized");
    }

    err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        return err;
    }

    return httpd_resp_send(request, response, (ssize_t)response_length);
}

esp_err_t device_routes_register(
    httpd_handle_t server,
    proxlox_device_status_snapshot_callback_t status_callback,
    void *status_context)
{
    if (server == NULL || status_callback == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_status_source.callback = status_callback;
    s_status_source.context = status_context;

    const httpd_uri_t device_status_uri = {
        .uri = "/api/device/status",
        .method = HTTP_GET,
        .handler = device_status_handler,
        .user_ctx = &s_status_source,
    };

    return httpd_register_uri_handler(server, &device_status_uri);
}
