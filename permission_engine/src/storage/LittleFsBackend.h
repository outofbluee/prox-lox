#pragma once

#ifndef PROXLOX_NATIVE_TEST

#include <LittleFS.h>
#include "esp_partition.h"
#include "esp_littlefs.h"
#include "IStorageBackend.h"

namespace proxlox {

/**
 * @brief Implementação ESP32 LittleFS de IStorageBackend com escrita atômica via arquivo .tmp.
 */
class LittleFsBackend : public IStorageBackend {
public:
    bool begin() override {
        return LittleFS.begin(false, "/littlefs", 10, kPartitionLabel);
    }

    /** Formats only kPartitionLabel. Call only from explicit provisioning flow. */
    bool formatPartition() {
        const esp_partition_t* partition = esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA,
            ESP_PARTITION_SUBTYPE_DATA_LITTLEFS,
            kPartitionLabel);
        if (partition == nullptr) return false;
        return esp_littlefs_format(kPartitionLabel) == ESP_OK;
    }

    bool exists(const char* path) override {
        return path && LittleFS.exists(path);
    }

    bool readFile(const char* path, String& outContent) override {
        if (!path || !LittleFS.exists(path)) return false;
        File f = LittleFS.open(path, FILE_READ);
        if (!f) return false;
        outContent = f.readString();
        f.close();
        return true;
    }

    bool writeFileAtomic(const char* path, const char* content) override {
        if (!path || !content) return false;

        String tmpPath(path);
        tmpPath += ".tmp";

        File f = LittleFS.open(tmpPath.c_str(), FILE_WRITE);
        if (!f) return false;
        const size_t len = strlen(content);
        const size_t written = f.print(content);
        f.close();

        if (written != len) {
            LittleFS.remove(tmpPath.c_str());
            return false;
        }
        if (LittleFS.exists(path)) {
            LittleFS.remove(path);
        }
        return LittleFS.rename(tmpPath.c_str(), path);
    }

    bool appendFile(const char* path, const char* content) override {
        if (!path || !content) return false;
        File f = LittleFS.open(path, FILE_APPEND);
        if (!f) return false;
        const size_t len = strlen(content);
        const size_t written = f.print(content);
        f.close();
        return written == len;
    }

    size_t fileSize(const char* path) override {
        if (!path || !LittleFS.exists(path)) return 0;
        File f = LittleFS.open(path, FILE_READ);
        if (!f) return 0;
        const size_t sz = f.size();
        f.close();
        return sz;
    }

    bool renameFile(const char* fromPath, const char* toPath) override {
        if (!fromPath || !toPath) return false;
        if (LittleFS.exists(toPath)) {
            LittleFS.remove(toPath);
        }
        return LittleFS.rename(fromPath, toPath);
    }

    bool removeFile(const char* path) override {
        if (!path || !LittleFS.exists(path)) return false;
        return LittleFS.remove(path);
    }

private:
    static constexpr const char* kPartitionLabel = "spiffs";
};

}  // namespace proxlox

#endif  // PROXLOX_NATIVE_TEST
