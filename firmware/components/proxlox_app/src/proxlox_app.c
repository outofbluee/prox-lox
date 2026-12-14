#include "proxlox_app.h"

#include "esp_log.h"
#include "permission_engine_adapter.h"

static const char *TAG = "proxlox_app";

void proxlox_app_start(void)
{
    const proxlox_permission_engine_status_t status =
        proxlox_permission_engine_init();
    if (status != PROXLOX_PERMISSION_ENGINE_OK) {
        ESP_LOGE(TAG, "Permission Engine initialization failed: %d", (int)status);
        return;
    }

    if (!proxlox_permission_engine_is_initialized()) {
        ESP_LOGE(TAG, "Permission Engine initialization did not complete");
        return;
    }

    ESP_LOGI(TAG, "Permission Engine initialized");
}
