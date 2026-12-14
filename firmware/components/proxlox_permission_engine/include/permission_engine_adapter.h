#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PROXLOX_PERMISSION_ENGINE_OK = 0,
    PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE,
    PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK,
    PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY,
    PROXLOX_PERMISSION_ENGINE_ERR_CONSTRUCTION,
} proxlox_permission_engine_status_t;

proxlox_permission_engine_status_t proxlox_permission_engine_init(void);
bool proxlox_permission_engine_is_initialized(void);

#ifdef __cplusplus
}
#endif
