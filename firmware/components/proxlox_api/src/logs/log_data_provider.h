#pragma once

/**
 * Returns the mock logs JSON as a static string whose lifetime does not
 * depend on the caller.
 */
const char *log_data_provider_get_json(void);
