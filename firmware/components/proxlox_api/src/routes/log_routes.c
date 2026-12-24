#include "log_routes.h"

#include "esp_log.h"

static const char *TAG = "proxlox_logs";

static esp_err_t logs_handler(httpd_req_t *request)
{
    static const char response[] =
        "{\"success\":false,\"data\":null,\"error\":{"
        "\"code\":\"LOGS_AUTHENTICATION_UNAVAILABLE\","
        "\"message\":\"Log access requires administrative authentication, which is not yet available\"}}";

    esp_err_t err = httpd_resp_set_status(request, "503 Service Unavailable");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set logs response status: %s", esp_err_to_name(err));
        return err;
    }

    err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set logs response content type: %s", esp_err_to_name(err));
        return err;
    }

    err = httpd_resp_sendstr(request, response);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send logs response: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t log_routes_register(httpd_handle_t server)
{
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const httpd_uri_t logs_uri = {
        .uri = "/api/logs",
        .method = HTTP_GET,
        .handler = logs_handler,
        .user_ctx = NULL,
    };

    return httpd_register_uri_handler(server, &logs_uri);
}
