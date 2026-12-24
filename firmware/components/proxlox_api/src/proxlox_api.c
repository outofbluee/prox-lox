#include "proxlox_api.h"

#include "esp_http_server.h"
#include "routes/chrono_pie_routes.h"
#include "routes/device_routes.h"
#include "routes/group_routes.h"
#include "routes/log_routes.h"
#include "routes/preference_routes.h"
#include "routes/user_routes.h"
#include "routes/web_panel_routes.h"

static httpd_handle_t server_handle;

esp_err_t proxlox_api_start(proxlox_device_status_snapshot_callback_t status_callback,
                            void *status_context)
{
    if (status_callback == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (server_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    // Six REST handlers, one for the panel and one for its static assets.
    config.max_uri_handlers = 8;
    config.uri_match_fn = httpd_uri_match_wildcard;
    esp_err_t err = httpd_start(&server_handle, &config);
    if (err != ESP_OK) {
        server_handle = NULL;
        return err;
    }

    err = device_routes_register(server_handle, status_callback, status_context);
    if (err == ESP_OK) {
        err = user_routes_register(server_handle);
    }
    if (err == ESP_OK) {
        err = group_routes_register(server_handle);
    }
    if (err == ESP_OK) {
        err = chrono_pie_routes_register(server_handle);
    }
    if (err == ESP_OK) {
        err = preference_routes_register(server_handle);
    }
    if (err == ESP_OK) {
        err = log_routes_register(server_handle);
    }
    if (err == ESP_OK) {
        err = web_panel_routes_register(server_handle);
    }

    if (err != ESP_OK) {
        esp_err_t stop_err = httpd_stop(server_handle);
        if (stop_err == ESP_OK) {
            server_handle = NULL;
            return err;
        }

        return stop_err;
    }

    return ESP_OK;
}

esp_err_t proxlox_api_stop(void)
{
    if (server_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = httpd_stop(server_handle);
    if (err == ESP_OK) {
        server_handle = NULL;
    }

    return err;
}
