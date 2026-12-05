#pragma once
#include "esp_partition.h"
inline const esp_partition_t *esp_ota_get_running_partition() {
  static esp_partition_t p = {ESP_PARTITION_TYPE_APP, (esp_partition_subtype_t) 0x10, 0x10000, 0x600000, "app0", false};
  return &p;
}
