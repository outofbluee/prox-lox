#pragma once

/**
 * Returns the mock groups JSON as a static string whose lifetime does not
 * depend on the caller.
 */
const char *group_data_provider_get_groups_json(void);
