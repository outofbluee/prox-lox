#include "device_routes.h"

static esp_err_t device_status_handler(httpd_req_t *request)
{
    static const char response[] =
        "{\"success\":true,\"data\":{\"device\":\"Prox-Lox\",\"status\":\"online\"}}";

    esp_err_t err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        return err;
    }

    return httpd_resp_sendstr(request, response);
}

esp_err_t device_routes_register(httpd_handle_t server)
{
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const httpd_uri_t device_status_uri = {
        .uri = "/api/device/status",
        .method = HTTP_GET,
        .handler = device_status_handler,
        .user_ctx = NULL,
    };

    return httpd_register_uri_handler(server, &device_status_uri);
}
