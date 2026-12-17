#pragma once
#include "ff.h"

namespace esphome::sd_storage {

// FATFS::ssize only exists when FatFs is built for variable sector sizes. ESPHome 2026.12
// sets the wear-levelling sector to 512 as well, so FF_MIN_SS == FF_MAX_SS and it is gone.
inline uint32_t fatfs_sector_size(const FATFS *fs) {
#if FF_MAX_SS != FF_MIN_SS
  return fs->ssize;
#else
  (void) fs;
  return FF_MAX_SS;
#endif
}

}  // namespace esphome::sd_storage
