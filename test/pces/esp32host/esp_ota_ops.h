// Host stand-in for ESP-IDF's OTA API: only what OtaStoreFlashEsp32 calls.
#pragma once
#include "esp_partition.h"

const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t* start_from);
