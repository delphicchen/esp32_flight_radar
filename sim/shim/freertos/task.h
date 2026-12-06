#pragma once
// 背景 task → std::thread(core 綁定與優先權在電腦上沒有意義)
#include <chrono>
#include <thread>
#include "FreeRTOS.h"

typedef void (*TaskFunction_t)(void *);
typedef void *TaskHandle_t;

inline BaseType_t xTaskCreatePinnedToCore(TaskFunction_t fn, const char *, uint32_t, void *arg, UBaseType_t,
                                          TaskHandle_t *handle, BaseType_t) {
  std::thread(fn, arg).detach();
  if (handle) *handle = nullptr;
  return pdPASS;
}
inline BaseType_t xTaskCreatePinnedToCoreWithCaps(TaskFunction_t fn, const char *name, uint32_t stack, void *arg,
                                                  UBaseType_t prio, TaskHandle_t *handle, BaseType_t core, uint32_t) {
  return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, handle, core);
}
inline BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack, void *arg, UBaseType_t prio,
                              TaskHandle_t *handle) {
  return xTaskCreatePinnedToCore(fn, name, stack, arg, prio, handle, 0);
}
inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 0; }   // 電腦上沒有意義
inline void vTaskDelay(TickType_t ticks) { std::this_thread::sleep_for(std::chrono::milliseconds(ticks)); }
inline TickType_t xTaskGetTickCount() {
  using namespace std::chrono;
  static const auto t0 = steady_clock::now();
  return (TickType_t) duration_cast<milliseconds>(steady_clock::now() - t0).count();
}
