#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    esp_err_t error;
} proxlox_json_writer_t;

void proxlox_json_writer_init(proxlox_json_writer_t *writer);
void proxlox_json_writer_destroy(proxlox_json_writer_t *writer);
bool proxlox_json_writer_append(proxlox_json_writer_t *writer, const char *text);
bool proxlox_json_writer_append_char(proxlox_json_writer_t *writer, char value);
bool proxlox_json_writer_append_string(proxlox_json_writer_t *writer, const char *value);
bool proxlox_json_writer_append_uint(proxlox_json_writer_t *writer, unsigned int value);
char *proxlox_json_writer_take(proxlox_json_writer_t *writer, size_t *out_length);
esp_err_t proxlox_json_writer_error(const proxlox_json_writer_t *writer);
void proxlox_json_writer_fail(proxlox_json_writer_t *writer, esp_err_t error);
