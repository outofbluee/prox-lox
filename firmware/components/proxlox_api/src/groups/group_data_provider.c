#include "group_data_provider.h"

#include <stdint.h>
#include <stdlib.h>

#include "json_writer.h"
#include "permission_engine_adapter.h"

typedef struct {
    char *data;
    size_t capacity;
} dynamic_text_t;

typedef struct {
    uint32_t bit;
    const char *api_name;
} permission_name_t;

static const permission_name_t permission_names[] = {
    {1UL << 0, "open"},
    {1UL << 1, "lock"},
    {1UL << 2, "configure"},
    {1UL << 3, "users.view"},
    {1UL << 4, "users.edit"},
    {1UL << 5, "users.create"},
    {1UL << 6, "credentials.create"},
    {1UL << 7, "groups.manage"},
    {1UL << 8, "logs.view"},
};

static const uint32_t known_permission_mask = (1UL << 9) - 1UL;

static esp_err_t status_from_engine(proxlox_permission_engine_status_t status)
{
    switch (status) {
    case PROXLOX_PERMISSION_ENGINE_OK:
        return ESP_OK;
    case PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE:
    case PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK:
    case PROXLOX_PERMISSION_ENGINE_ERR_CONSTRUCTION:
    case PROXLOX_PERMISSION_ENGINE_ERR_INTERNAL:
        return ESP_FAIL;
    case PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY:
        return ESP_ERR_NO_MEM;
    case PROXLOX_PERMISSION_ENGINE_ERR_INVALID_ARGUMENT:
    case PROXLOX_PERMISSION_ENGINE_ERR_INVALID_INDEX:
        return ESP_ERR_INVALID_ARG;
    case PROXLOX_PERMISSION_ENGINE_ERR_NOT_INITIALIZED:
        return ESP_ERR_INVALID_STATE;
    case PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL:
    case PROXLOX_PERMISSION_ENGINE_ERR_SIZE_OVERFLOW:
        return ESP_ERR_INVALID_SIZE;
    case PROXLOX_PERMISSION_ENGINE_ERR_CHRONO_PIE_CONFLICT:
        return ESP_ERR_INVALID_RESPONSE;
    default:
        return ESP_FAIL;
    }
}

static esp_err_t dynamic_texts_init(dynamic_text_t *texts, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        texts[i].capacity = 32U;
        texts[i].data = malloc(texts[i].capacity);
        if (texts[i].data == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

static void dynamic_texts_destroy(dynamic_text_t *texts, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        free(texts[i].data);
        texts[i].data = NULL;
        texts[i].capacity = 0;
    }
}

static esp_err_t dynamic_texts_grow(dynamic_text_t *texts, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (texts[i].capacity > SIZE_MAX / 2U) {
            return ESP_ERR_INVALID_SIZE;
        }
        const size_t new_capacity = texts[i].capacity * 2U;
        char *data = realloc(texts[i].data, new_capacity);
        if (data == NULL) {
            return ESP_ERR_NO_MEM;
        }
        texts[i].data = data;
        texts[i].capacity = new_capacity;
    }
    return ESP_OK;
}

static esp_err_t append_text(proxlox_json_writer_t *writer, const char *text)
{
    return proxlox_json_writer_append_string(writer, text)
        ? ESP_OK : proxlox_json_writer_error(writer);
}

static esp_err_t append_chrono_pie_reference(proxlox_json_writer_t *writer,
                                             const char *chrono_pie_id)
{
    if (chrono_pie_id[0] == '\0') {
        return proxlox_json_writer_append(writer, "null")
            ? ESP_OK : proxlox_json_writer_error(writer);
    }
    return append_text(writer, chrono_pie_id);
}

static esp_err_t append_permissions(proxlox_json_writer_t *writer, uint32_t mask)
{
    if (mask == UINT32_MAX) {
        return proxlox_json_writer_append(writer, "[\"*\"]")
            ? ESP_OK : proxlox_json_writer_error(writer);
    }
    if ((mask & ~known_permission_mask) != 0U) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    if (!proxlox_json_writer_append_char(writer, '[')) {
        return proxlox_json_writer_error(writer);
    }
    bool first = true;
    for (size_t i = 0; i < sizeof(permission_names) / sizeof(permission_names[0]); ++i) {
        if ((mask & permission_names[i].bit) == 0U) {
            continue;
        }
        if (!first && !proxlox_json_writer_append_char(writer, ',')) {
            return proxlox_json_writer_error(writer);
        }
        const esp_err_t err = append_text(writer, permission_names[i].api_name);
        if (err != ESP_OK) {
            return err;
        }
        first = false;
    }
    return proxlox_json_writer_append_char(writer, ']')
        ? ESP_OK : proxlox_json_writer_error(writer);
}

static esp_err_t append_group(proxlox_json_writer_t *writer,
                              const proxlox_permission_engine_snapshot_t *snapshot,
                              size_t group_index)
{
    dynamic_text_t text[3] = {{0}};
    esp_err_t err = dynamic_texts_init(text, 3U);
    if (err != ESP_OK) {
        dynamic_texts_destroy(text, 3U);
        return err;
    }

    uint8_t rank = 0;
    size_t role_count = 0;
    proxlox_permission_engine_status_t status;
    do {
        status = proxlox_permission_engine_snapshot_group_get(
            snapshot, group_index,
            text[0].data, text[0].capacity,
            text[1].data, text[1].capacity,
            &rank,
            text[2].data, text[2].capacity,
            &role_count);
        if (status == PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL) {
            err = dynamic_texts_grow(text, 3U);
            if (err != ESP_OK) {
                dynamic_texts_destroy(text, 3U);
                return err;
            }
        }
    } while (status == PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL);

    err = status_from_engine(status);
    if (err != ESP_OK) {
        dynamic_texts_destroy(text, 3U);
        return err;
    }

    if (!proxlox_json_writer_append(writer, "{\"id\":")) {
        err = proxlox_json_writer_error(writer);
        goto done;
    }
    if ((err = append_text(writer, text[0].data)) != ESP_OK ||
        !proxlox_json_writer_append(writer, ",\"name\":")) {
        if (err == ESP_OK) err = proxlox_json_writer_error(writer);
        goto done;
    }
    if ((err = append_text(writer, text[1].data)) != ESP_OK ||
        !proxlox_json_writer_append(writer, ",\"rank\":")) {
        if (err == ESP_OK) err = proxlox_json_writer_error(writer);
        goto done;
    }
    if (!proxlox_json_writer_append_uint(writer, rank) ||
        !proxlox_json_writer_append(writer, ",\"chrono_pie\":")) {
        err = proxlox_json_writer_error(writer);
        goto done;
    }
    if ((err = append_chrono_pie_reference(writer, text[2].data)) != ESP_OK ||
        !proxlox_json_writer_append(writer, ",\"roles\":{")) {
        if (err == ESP_OK) err = proxlox_json_writer_error(writer);
        goto done;
    }

    for (size_t role_index = 0; role_index < role_count; ++role_index) {
        dynamic_text_t role_text[2] = {{0}};
        err = dynamic_texts_init(role_text, 2U);
        if (err != ESP_OK) {
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }

        uint8_t role_rank = 0;
        uint32_t permissions = 0;
        do {
            status = proxlox_permission_engine_snapshot_role_get(
                snapshot, group_index, role_index,
                role_text[0].data, role_text[0].capacity,
                &role_rank, &permissions,
                role_text[1].data, role_text[1].capacity);
            if (status == PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL) {
                err = dynamic_texts_grow(role_text, 2U);
                if (err != ESP_OK) {
                    dynamic_texts_destroy(role_text, 2U);
                    goto done;
                }
            }
        } while (status == PROXLOX_PERMISSION_ENGINE_ERR_BUFFER_TOO_SMALL);

        err = status_from_engine(status);
        if (err != ESP_OK) {
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }

        if (role_index != 0U && !proxlox_json_writer_append_char(writer, ',')) {
            err = proxlox_json_writer_error(writer);
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }
        if ((err = append_text(writer, role_text[0].data)) != ESP_OK ||
            !proxlox_json_writer_append(writer, ":{\"rank\":")) {
            if (err == ESP_OK) err = proxlox_json_writer_error(writer);
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }
        if (!proxlox_json_writer_append_uint(writer, role_rank) ||
            !proxlox_json_writer_append(writer, ",\"chrono_pie\":")) {
            err = proxlox_json_writer_error(writer);
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }
        if ((err = append_chrono_pie_reference(writer, role_text[1].data)) != ESP_OK ||
            !proxlox_json_writer_append(writer, ",\"permissions\":")) {
            if (err == ESP_OK) err = proxlox_json_writer_error(writer);
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }
        err = append_permissions(writer, permissions);
        if (err != ESP_OK || !proxlox_json_writer_append_char(writer, '}')) {
            if (err == ESP_OK) err = proxlox_json_writer_error(writer);
            dynamic_texts_destroy(role_text, 2U);
            goto done;
        }
        dynamic_texts_destroy(role_text, 2U);
    }

    err = proxlox_json_writer_append(writer, "}}")
        ? ESP_OK : proxlox_json_writer_error(writer);

done:
    dynamic_texts_destroy(text, 3U);
    return err;
}

esp_err_t group_data_provider_get_groups_json(char **out_json, size_t *out_length)
{
    if (out_json == NULL || out_length == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_json = NULL;
    *out_length = 0;

    if (!proxlox_permission_engine_is_initialized()) {
        return ESP_ERR_INVALID_STATE;
    }

    proxlox_permission_engine_snapshot_t *snapshot = NULL;
    proxlox_permission_engine_status_t status =
        proxlox_permission_engine_snapshot_create(&snapshot);
    if (status != PROXLOX_PERMISSION_ENGINE_OK) {
        return status_from_engine(status);
    }

    size_t group_count = 0;
    status = proxlox_permission_engine_snapshot_group_count(snapshot, &group_count);
    if (status != PROXLOX_PERMISSION_ENGINE_OK) {
        proxlox_permission_engine_snapshot_destroy(snapshot);
        return status_from_engine(status);
    }

    proxlox_json_writer_t writer;
    proxlox_json_writer_init(&writer);
    esp_err_t err = proxlox_json_writer_append(
        &writer, "{\"success\":true,\"data\":{\"groups\":[")
            ? ESP_OK : proxlox_json_writer_error(&writer);
    for (size_t i = 0; err == ESP_OK && i < group_count; ++i) {
        if (i != 0U && !proxlox_json_writer_append_char(&writer, ',')) {
            err = proxlox_json_writer_error(&writer);
            break;
        }
        err = append_group(&writer, snapshot, i);
    }
    if (err == ESP_OK &&
        !proxlox_json_writer_append(&writer, "]},\"error\":null}")) {
        err = proxlox_json_writer_error(&writer);
    }

    proxlox_permission_engine_snapshot_destroy(snapshot);
    if (err != ESP_OK) {
        proxlox_json_writer_destroy(&writer);
        return err;
    }

    *out_json = proxlox_json_writer_take(&writer, out_length);
    if (*out_json == NULL) {
        err = proxlox_json_writer_error(&writer);
    }
    proxlox_json_writer_destroy(&writer);
    return err;
}
