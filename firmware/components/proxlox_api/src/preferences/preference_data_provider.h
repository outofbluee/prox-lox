#pragma once

/**
 * Returns the mock preferences JSON as a static string whose lifetime does
 * not depend on the caller.
 */
const char *preference_data_provider_get_json(void);
