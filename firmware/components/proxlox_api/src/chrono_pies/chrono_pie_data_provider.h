#pragma once

/**
 * Returns the mock Chrono-Pie JSON as a static string whose lifetime does not
 * depend on the caller.
 */
const char *chrono_pie_data_provider_get_json(void);
