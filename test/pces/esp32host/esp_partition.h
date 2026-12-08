// Host stand-in for ESP-IDF's partition API: one OTA slot held in RAM with NOR flash rules
// (erase sets 0xFF in whole 4 KB sectors; a write can only clear bits). See test_pcesota_esp32store.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef int esp_err_t;
static const esp_err_t ESP_OK = 0;
static const esp_err_t ESP_FAIL = -1;

typedef struct {
  uint32_t address;
  uint32_t size;
} esp_partition_t;

esp_err_t esp_partition_read(const esp_partition_t* part, size_t offset, void* dst, size_t len);
esp_err_t esp_partition_write(const esp_partition_t* part, size_t offset, const void* src, size_t len);
esp_err_t esp_partition_erase_range(const esp_partition_t* part, size_t offset, size_t len);
