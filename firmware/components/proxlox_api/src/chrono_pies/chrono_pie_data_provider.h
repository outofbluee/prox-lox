#pragma once

#include <stddef.h>

#include "esp_err.h"

/** Allocates a JSON response; the caller releases *out_json with free(). */
esp_err_t chrono_pie_data_provider_get_json(char **out_json, size_t *out_length);
