#pragma once

#include <Arduino.h>
#include <stddef.h>

namespace proxlox {

/**
 * @brief Abstração mínima de sistema de arquivos que desacopla o StorageManager do LittleFS,
 *        permitindo testar rotação de logs, debounce e fila em RAM nativamente no host.
 */
class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;

    virtual bool begin() = 0;
    virtual bool exists(const char* path) = 0;
    virtual bool readFile(const char* path, String& outContent) = 0;
    virtual bool writeFileAtomic(const char* path, const char* content) = 0;
    virtual bool appendFile(const char* path, const char* content) = 0;
    virtual size_t fileSize(const char* path) = 0;
    virtual bool renameFile(const char* fromPath, const char* toPath) = 0;
    virtual bool removeFile(const char* path) = 0;
};

}  // namespace proxlox
