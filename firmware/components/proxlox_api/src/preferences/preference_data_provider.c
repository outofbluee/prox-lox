#include "preference_data_provider.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "json_writer.h"
#include "permission_engine_adapter.h"

static const char *normalized_mode(const char *mode)
{
    if (strcmp(mode, "lock mode") == 0) {
        return "lock_mode";
    }
    if (strcmp(mode, "peace mode") == 0) {
        return "peace_mode";
    }
    return mode;
}

esp_err_t preference_data_provider_get_json(char **out_json, size_t *out_length)
{
    if (out_json == NULL || out_length == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_json = NULL;
    *out_length = 0;

    size_t capacity = 32U;
    char *mode = NULL;
    bool web_connection = false;
    proxlox_permission_engine_status_t status;
    for (;;) {
        char *next_mode = realloc(mode, capacity);
        if (next_mode == NULL) {
            free(mode);
            return ESP_ERR_NO_MEM;
        }
        mode = next_mode;
        status = proxlox_permission_engine_get_public_preferences(
            &web_connection, mode, capacity);
        if (status != PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL) {
            break;
        }
        if (capacity > SIZE_MAX / 2U) {
            free(mode);
            return ESP_ERR_INVALID_SIZE;
        }
        capacity *= 2U;
    }

    if (status != PROXLOX_PERMISSION_ENGINE_OK) {
        free(mode);
        return (status == PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED ||
                status == PROXLOX_PERMISSION_ENGINE_ERR_STORAGE_INIT)
                   ? ESP_ERR_INVALID_STATE : ESP_FAIL;
    }

    proxlox_json_writer_t writer;
    proxlox_json_writer_init(&writer);
    if (proxlox_json_writer_append(&writer,
            "{\"success\":true,\"data\":{\"preferences\":{\"s_web_connection\":") &&
        proxlox_json_writer_append(&writer, web_connection ? "true" : "false") &&
        proxlox_json_writer_append(&writer,
            ",\"network_ssid\":null,\"network_password_configured\":null,\"current_mode\":") &&
        proxlox_json_writer_append_string(&writer, normalized_mode(mode)) &&
        proxlox_json_writer_append(&writer, "}},\"error\":null}")) {
        *out_json = proxlox_json_writer_take(&writer, out_length);
    }
    const esp_err_t err = proxlox_json_writer_error(&writer);
    proxlox_json_writer_destroy(&writer);
    free(mode);
    return err;
}
