#include "group_routes.h"

#include "../groups/group_data_provider.h"
#include "esp_log.h"

static const char *TAG = "proxlox_groups";

static esp_err_t send_internal_server_error(httpd_req_t *request)
{
    static const char response[] =
        "{\"success\":false,\"data\":null,\"error\":{"
        "\"code\":\"INTERNAL_SERVER_ERROR\","
        "\"message\":\"Internal server error\"}}";

    esp_err_t err = httpd_resp_set_status(request, "500 Internal Server Error");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set internal server error status: %s", esp_err_to_name(err));
        return err;
    }

    err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set error response content type: %s", esp_err_to_name(err));
        return err;
    }

    err = httpd_resp_sendstr(request, response);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send internal server error response: %s", esp_err_to_name(err));
    }

    return err;
}

static esp_err_t groups_handler(httpd_req_t *request)
{
    const char *response = group_data_provider_get_groups_json();
    if (response == NULL) {
        ESP_LOGE(TAG, "Group data provider returned no response");
        return send_internal_server_error(request);
    }

    esp_err_t err = httpd_resp_set_status(request, "200 OK");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set success response status: %s", esp_err_to_name(err));
        return send_internal_server_error(request);
    }

    err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set success response content type: %s", esp_err_to_name(err));
        return send_internal_server_error(request);
    }

    err = httpd_resp_sendstr(request, response);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send groups response: %s", esp_err_to_name(err));
    }

    return err;
}

esp_err_t group_routes_register(httpd_handle_t server)
{
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const httpd_uri_t groups_uri = {
        .uri = "/api/groups",
        .method = HTTP_GET,
        .handler = groups_handler,
        .user_ctx = NULL,
    };

    return httpd_register_uri_handler(server, &groups_uri);
}
