#pragma once
// 電腦上沒有內部 SRAM / PSRAM 之分:全部走 malloc。剩餘量回報成 S3 + 8MB PSRAM 的樣子,
// 讓 http_req 的「最大可用區塊」檢查與 SYS 資訊頁都照常運作。
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#define MALLOC_CAP_EXEC (1 << 0)
#define MALLOC_CAP_32BIT (1 << 1)
#define MALLOC_CAP_8BIT (1 << 2)
#define MALLOC_CAP_DMA (1 << 3)
#define MALLOC_CAP_SPIRAM (1 << 10)
#define MALLOC_CAP_INTERNAL (1 << 11)
#define MALLOC_CAP_DEFAULT (1 << 12)

inline void *heap_caps_malloc(size_t n, uint32_t) { return malloc(n); }
inline void *heap_caps_calloc(size_t n, size_t s, uint32_t) { return calloc(n, s); }
inline void *heap_caps_realloc(void *p, size_t n, uint32_t) { return realloc(p, n); }
inline void heap_caps_free(void *p) { free(p); }
inline size_t heap_caps_get_total_size(uint32_t caps) {
  return (caps & MALLOC_CAP_SPIRAM) ? (8u << 20) : (320u << 10);
}
inline size_t heap_caps_get_free_size(uint32_t caps) {
  return (caps & MALLOC_CAP_SPIRAM) ? (6u << 20) : (160u << 10);
}
inline size_t heap_caps_get_minimum_free_size(uint32_t caps) { return heap_caps_get_free_size(caps); }
inline size_t heap_caps_get_largest_free_block(uint32_t) { return 4u << 20; }
