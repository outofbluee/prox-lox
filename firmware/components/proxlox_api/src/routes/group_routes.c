#include "group_routes.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "../groups/group_data_provider.h"
#include "esp_log.h"

static const char *TAG = "proxlox_groups";

static esp_err_t send_provider_error(httpd_req_t *request, esp_err_t cause)
{
    const bool engine_not_ready = cause == ESP_ERR_INVALID_STATE;
    const char *status = engine_not_ready ? "503 Service Unavailable"
                                          : "500 Internal Server Error";
    const char *response = engine_not_ready
        ? "{\"success\":false,\"data\":null,\"error\":{"
          "\"code\":\"ENGINE_NOT_INITIALIZED\","
          "\"message\":\"Permission Engine is not initialized\"}}"
        : "{\"success\":false,\"data\":null,\"error\":{"
          "\"code\":\"INTERNAL_SERVER_ERROR\","
          "\"message\":\"Internal server error\"}}";

    esp_err_t err = httpd_resp_set_status(request, status);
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
    char *response = NULL;
    size_t response_length = 0;
    esp_err_t err = group_data_provider_get_groups_json(&response, &response_length);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Group data provider failed: %s", esp_err_to_name(err));
        return send_provider_error(request, err);
    }

#ifdef SSIZE_MAX
    const size_t max_response_length = (size_t)SSIZE_MAX;
#else
    /* ESP-IDF targets used here define ssize_t with the width of size_t. */
    const size_t max_response_length = SIZE_MAX >> 1U;
#endif
    if (response_length > max_response_length) {
        ESP_LOGE(TAG, "Groups JSON response exceeds httpd_resp_send length range");
        free(response);
        return send_provider_error(request, ESP_ERR_INVALID_SIZE);
    }

    err = httpd_resp_set_status(request, "200 OK");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set success response status: %s", esp_err_to_name(err));
        free(response);
        return err;
    }

    err = httpd_resp_set_type(request, "application/json");
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set success response content type: %s", esp_err_to_name(err));
        free(response);
        return err;
    }

    err = httpd_resp_send(request, response, (ssize_t)response_length);
    free(response);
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
