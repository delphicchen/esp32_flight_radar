#pragma once
#include <cstdint>
#include "esp_err.h"
typedef struct esp_flash_t esp_flash_t;
inline esp_err_t esp_flash_get_size(esp_flash_t *, uint32_t *size) {
  if (size) *size = 16u << 20;
  return ESP_OK;
}
