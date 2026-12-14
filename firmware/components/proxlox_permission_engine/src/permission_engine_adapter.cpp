#include "permission_engine_adapter.h"

#include <Arduino.h>

#include <atomic>
#include <new>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "permission_engine/PermissionEngine.h"

namespace {

SemaphoreHandle_t initializationMutex()
{
    static SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
    return mutex;
}

class MutexGuard {
public:
    explicit MutexGuard(SemaphoreHandle_t mutex)
        : mutex_(mutex), locked_(mutex_ != nullptr &&
                                 xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE)
    {
    }

    ~MutexGuard()
    {
        if (locked_) {
            xSemaphoreGive(mutex_);
        }
    }

    bool isLocked() const
    {
        return locked_;
    }

    MutexGuard(const MutexGuard&) = delete;
    MutexGuard& operator=(const MutexGuard&) = delete;

private:
    SemaphoreHandle_t mutex_;
    bool locked_;
};

proxlox::PermissionEngine* engineInstance = nullptr;
bool arduinoInitialized = false;
std::atomic<bool> engineInitialized{false};

}  // namespace

extern "C" proxlox_permission_engine_status_t proxlox_permission_engine_init(void)
{
    const SemaphoreHandle_t mutex = initializationMutex();
    if (mutex == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_CREATE;
    }

    MutexGuard lock(mutex);
    if (!lock.isLocked()) {
        return PROXLOX_PERMISSION_ENGINE_ERR_MUTEX_LOCK;
    }

    if (engineInitialized.load(std::memory_order_acquire)) {
        return PROXLOX_PERMISSION_ENGINE_OK;
    }

    if (!arduinoInitialized) {
        initArduino();
        arduinoInitialized = true;
    }

#if defined(__cpp_exceptions)
    try {
#endif
        engineInstance = new (std::nothrow) proxlox::PermissionEngine(nullptr);
#if defined(__cpp_exceptions)
    } catch (...) {
        return PROXLOX_PERMISSION_ENGINE_ERR_CONSTRUCTION;
    }
#endif

    if (engineInstance == nullptr) {
        return PROXLOX_PERMISSION_ENGINE_ERR_NO_MEMORY;
    }

    engineInitialized.store(true, std::memory_order_release);
    return PROXLOX_PERMISSION_ENGINE_OK;
}

extern "C" bool proxlox_permission_engine_is_initialized(void)
{
    return engineInitialized.load(std::memory_order_acquire);
}
