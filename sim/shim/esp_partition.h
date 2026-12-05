#pragma once
// 分割區 → 檔案。只有 maps(data, 0x82, 512KB,見 partitions.csv)會被用到:
// 地圖下載寫進 $SIM_STATE/maps.bin,下次開模擬器直接讀,跟實機一樣不用重抓。
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include "esp_err.h"
#include "sim_env.h"

typedef enum { ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_TYPE_ANY = 0xff } esp_partition_type_t;
typedef enum { ESP_PARTITION_SUBTYPE_ANY = 0xff } esp_partition_subtype_t;
typedef struct {
  esp_partition_type_t type;
  esp_partition_subtype_t subtype;
  uint32_t address;
  uint32_t size;
  char label[17];
  bool encrypted;
} esp_partition_t;

namespace simpart {
inline std::mutex &lock() {
  static std::mutex m;
  return m;
}
inline std::string path(const esp_partition_t *p) { return sim_dir("SIM_STATE", "sim/state") + "/" + p->label + ".bin"; }
// 檔案不在或大小不對就建一個全 0xFF 的(= 剛抹除的 flash)
inline FILE *open(const esp_partition_t *p) {
  std::string f = path(p);
  FILE *fp = fopen(f.c_str(), "r+b");
  if (fp) {
    fseek(fp, 0, SEEK_END);
    if ((uint32_t) ftell(fp) == p->size) return fp;
    fclose(fp);
  }
  fp = fopen(f.c_str(), "w+b");
  if (!fp) return nullptr;
  static char ff[4096];
  memset(ff, 0xFF, sizeof(ff));
  for (uint32_t at = 0; at < p->size; at += sizeof(ff)) fwrite(ff, 1, sizeof(ff), fp);
  return fp;
}
}  // namespace simpart

inline const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype,
                                                       const char *label) {
  static esp_partition_t maps = {ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t) 0x82, 0xA00000, 0x80000, "maps",
                                 false};
  if (type == ESP_PARTITION_TYPE_DATA && (label == nullptr || strcmp(label, "maps") == 0) &&
      (subtype == ESP_PARTITION_SUBTYPE_ANY || subtype == maps.subtype))
    return &maps;
  return nullptr;
}
inline esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *dst, size_t len) {
  if (!p || off + len > p->size) return ESP_ERR_INVALID_SIZE;
  std::lock_guard<std::mutex> lk(simpart::lock());
  FILE *fp = simpart::open(p);
  if (!fp) return ESP_FAIL;
  fseek(fp, (long) off, SEEK_SET);
  size_t n = fread(dst, 1, len, fp);
  fclose(fp);
  return n == len ? ESP_OK : ESP_FAIL;
}
inline esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *src, size_t len) {
  if (!p || off + len > p->size) return ESP_ERR_INVALID_SIZE;
  std::lock_guard<std::mutex> lk(simpart::lock());
  FILE *fp = simpart::open(p);
  if (!fp) return ESP_FAIL;
  fseek(fp, (long) off, SEEK_SET);
  size_t n = fwrite(src, 1, len, fp);
  fclose(fp);
  return n == len ? ESP_OK : ESP_FAIL;
}
inline esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t len) {
  if (!p || off + len > p->size) return ESP_ERR_INVALID_SIZE;
  std::lock_guard<std::mutex> lk(simpart::lock());
  FILE *fp = simpart::open(p);
  if (!fp) return ESP_FAIL;
  fseek(fp, (long) off, SEEK_SET);
  static char ff[4096];
  memset(ff, 0xFF, sizeof(ff));
  for (size_t done = 0; done < len;) {
    size_t n = std::min(sizeof(ff), len - done);
    fwrite(ff, 1, n, fp);
    done += n;
  }
  fclose(fp);
  return ESP_OK;
}
