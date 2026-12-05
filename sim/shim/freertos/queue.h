#pragma once
// 固定項目大小的佇列(照 FreeRTOS 的複製語意)
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>
#include "FreeRTOS.h"

struct SimQueue {
  size_t item, cap;
  std::deque<std::vector<uint8_t>> q;
  std::mutex m;
  std::condition_variable cv;
};
typedef SimQueue *QueueHandle_t;

inline QueueHandle_t xQueueCreate(UBaseType_t len, UBaseType_t item) {
  auto *q = new SimQueue();
  q->item = item;
  q->cap = len;
  return q;
}
inline BaseType_t sim_queue_put(QueueHandle_t q, const void *it, bool front) {
  {
    std::lock_guard<std::mutex> lk(q->m);
    if (q->q.size() >= q->cap) return pdFALSE;   // 呼叫端都用 0 等待:滿了就失敗
    std::vector<uint8_t> v((const uint8_t *) it, (const uint8_t *) it + q->item);
    if (front) q->q.push_front(std::move(v));
    else q->q.push_back(std::move(v));
  }
  q->cv.notify_one();
  return pdTRUE;
}
inline BaseType_t xQueueSend(QueueHandle_t q, const void *it, TickType_t) { return sim_queue_put(q, it, false); }
inline BaseType_t xQueueSendToBack(QueueHandle_t q, const void *it, TickType_t) { return sim_queue_put(q, it, false); }
inline BaseType_t xQueueSendToFront(QueueHandle_t q, const void *it, TickType_t) { return sim_queue_put(q, it, true); }
inline BaseType_t xQueueReceive(QueueHandle_t q, void *out, TickType_t ticks) {
  std::unique_lock<std::mutex> lk(q->m);
  auto ready = [q] { return !q->q.empty(); };
  if (ticks == portMAX_DELAY) q->cv.wait(lk, ready);
  else if (!q->cv.wait_for(lk, std::chrono::milliseconds(ticks), ready)) return pdFALSE;
  memcpy(out, q->q.front().data(), q->item);
  q->q.pop_front();
  return pdTRUE;
}
inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) {
  std::lock_guard<std::mutex> lk(q->m);
  return (UBaseType_t) q->q.size();
}
