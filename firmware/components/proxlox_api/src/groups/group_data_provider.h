#pragma once

#include <stddef.h>

#include "esp_err.h"

/** Allocates a JSON response; the caller releases *out_json with free(). */
esp_err_t group_data_provider_get_groups_json(char **out_json, size_t *out_length);
