#pragma once

#include <stddef.h>

#include "esp_err.h"

/**
 * On success, returns the complete JSON and its byte length excluding the NUL.
 * The caller releases *out_json with free(). If both output arguments are
 * supplied, a failure leaves them set to NULL and zero.
 */
esp_err_t user_data_provider_get_users_json(char **out_json, size_t *out_length);
