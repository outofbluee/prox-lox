#pragma once

#include <stddef.h>

#include "esp_err.h"

/** Allocates the complete JSON response on success. The caller frees it. */
esp_err_t preference_data_provider_get_json(char **out_json, size_t *out_length);
