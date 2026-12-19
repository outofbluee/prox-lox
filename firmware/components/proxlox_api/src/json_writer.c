#include "json_writer.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void proxlox_json_writer_fail(proxlox_json_writer_t *writer, esp_err_t error)
{
    if (writer != NULL && writer->error == ESP_OK) {
        writer->error = error;
    }
}

static bool reserve(proxlox_json_writer_t *writer, size_t additional)
{
    if (writer == NULL) {
        return false;
    }
    if (writer->error != ESP_OK) {
        return false;
    }
    if (writer->length == SIZE_MAX ||
        additional > SIZE_MAX - writer->length - 1U) {
        proxlox_json_writer_fail(writer, ESP_ERR_INVALID_SIZE);
        return false;
    }

    const size_t required = writer->length + additional + 1U;
    if (required <= writer->capacity) {
        return true;
    }

    size_t capacity = writer->capacity == 0 ? 128U : writer->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2U) {
            capacity = required;
            break;
        }
        capacity *= 2U;
    }

    char *data = realloc(writer->data, capacity);
    if (data == NULL) {
        proxlox_json_writer_fail(writer, ESP_ERR_NO_MEM);
        return false;
    }
    writer->data = data;
    writer->capacity = capacity;
    return true;
}

void proxlox_json_writer_init(proxlox_json_writer_t *writer)
{
    if (writer != NULL) {
        writer->data = NULL;
        writer->length = 0;
        writer->capacity = 0;
        writer->error = ESP_OK;
    }
}

void proxlox_json_writer_destroy(proxlox_json_writer_t *writer)
{
    if (writer != NULL) {
        free(writer->data);
        proxlox_json_writer_init(writer);
    }
}

bool proxlox_json_writer_append(proxlox_json_writer_t *writer, const char *text)
{
    if (writer == NULL || text == NULL) {
        proxlox_json_writer_fail(writer, ESP_ERR_INVALID_ARG);
        return false;
    }
    const size_t length = strlen(text);
    if (!reserve(writer, length)) {
        return false;
    }
    memcpy(writer->data + writer->length, text, length);
    writer->length += length;
    writer->data[writer->length] = '\0';
    return true;
}

bool proxlox_json_writer_append_char(proxlox_json_writer_t *writer, char value)
{
    if (!reserve(writer, 1U)) {
        return false;
    }
    writer->data[writer->length++] = value;
    writer->data[writer->length] = '\0';
    return true;
}

bool proxlox_json_writer_append_string(proxlox_json_writer_t *writer, const char *value)
{
    static const char hex[] = "0123456789abcdef";
    if (value == NULL || !proxlox_json_writer_append_char(writer, '"')) {
        proxlox_json_writer_fail(writer, ESP_ERR_INVALID_ARG);
        return false;
    }

    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor != '\0'; ++cursor) {
        const unsigned char ch = *cursor;
        if (ch == '"' || ch == '\\') {
            if (!proxlox_json_writer_append_char(writer, '\\') ||
                !proxlox_json_writer_append_char(writer, (char)ch)) {
                return false;
            }
        } else if (ch < 0x20U) {
            const char escaped[] = {'\\', 'u', '0', '0', hex[ch >> 4], hex[ch & 0x0fU]};
            for (size_t i = 0; i < sizeof(escaped); ++i) {
                if (!proxlox_json_writer_append_char(writer, escaped[i])) {
                    return false;
                }
            }
        } else if (!proxlox_json_writer_append_char(writer, (char)ch)) {
            return false;
        }
    }

    return proxlox_json_writer_append_char(writer, '"');
}

bool proxlox_json_writer_append_uint(proxlox_json_writer_t *writer, unsigned int value)
{
    char buffer[11];
    const int length = snprintf(buffer, sizeof(buffer), "%u", value);
    if (length <= 0 || (size_t)length >= sizeof(buffer)) {
        proxlox_json_writer_fail(writer, ESP_FAIL);
        return false;
    }
    return proxlox_json_writer_append(writer, buffer);
}

char *proxlox_json_writer_take(proxlox_json_writer_t *writer, size_t *out_length)
{
    if (writer == NULL || out_length == NULL || writer->data == NULL) {
        proxlox_json_writer_fail(writer, ESP_ERR_INVALID_ARG);
        return NULL;
    }
    *out_length = writer->length;
    char *data = writer->data;
    proxlox_json_writer_init(writer);
    return data;
}

esp_err_t proxlox_json_writer_error(const proxlox_json_writer_t *writer)
{
    return writer != NULL ? writer->error : ESP_ERR_INVALID_ARG;
}
