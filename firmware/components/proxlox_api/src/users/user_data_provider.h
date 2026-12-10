#pragma once

/**
 * Returns the mock users JSON as a static string whose lifetime does not
 * depend on the caller.
 */
const char *user_data_provider_get_users_json(void);
