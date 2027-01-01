// USB 音效卡鬧鈴(discussion #18:Panda Touch 的 USB-A 直接接在 ESP32-S3 的 USB host 腳 GPIO19/20)。
//
// 只做一件事:響鈴時在音效卡上放內建鈴聲(與 P4 7B 的 rtttl 同一個節奏)。直接用 Espressif 的
// usb_host_uac 驅動,不經過 ESPHome 的 speaker:官方 usb_audio 要 2026.11 以上(這個分支是 2026.3.3),
// 而且 rtttl 是 16 kHz 單聲道,還要再疊 resampler + mixer 才符合一般音效卡的 48 kHz 立體聲。
//
// 記憶體:
//   * 插上音效卡就把 USB 傳輸緩衝要好,串流停在暫停;響鈴只是恢復,不會到那時才發現記憶體不夠
//   * 環形緩衝與兩個工作的 stack 放 PSRAM;驅動自己的工作(4 KB)與 DMA 緩衝只能在內部 RAM
//   * 內部 RAM:沒插卡多用約 8 KB,插上卡再多約 6 KB(使用者實測 112 -> 106 KB)。2026-12-29 白牌 800x480 實測(沒插卡):
//     套用省記憶體設定(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL 256 等三項)後最低剩 97 KB;沒套用時只剩 9.8 KB
//
// 板子要在 yaml 加:-DRADAR_LOCAL_SPK=1、-DRADAR_USB_SPK=1、usb_host_uac 元件、
// logger 改走 UART0(預設的 USB_SERIAL_JTAG 用的是同一組腳)。見 boards/usb_speaker.yaml。
#pragma once
#include <atomic>

#ifdef RADAR_USB_SPK
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include "esp_heap_caps.h"
#include "esphome/core/log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "usb/uac_host.h"
#include "usb/usb_host.h"

namespace usbspk {

static const char *const TAG = "usbspk";
inline constexpr uint8_t  VOLUME    = 80;      // 音效卡自己的音量(%);沒有音量控制的卡會略過
inline constexpr float    TONE_HZ   = 1046.5f; // C6
inline constexpr float    TONE_AMP  = 0.5f;
inline constexpr int      BLOCK_MS  = 10;
inline constexpr uint32_t RING_BYTES = 9600;   // 48 kHz 16-bit 立體聲約 50 ms
// 鈴聲:三短聲一組(170 ms 響 / 170 ms 停,第三聲後多停一拍),重複 8 組約 9.5 秒;
// common/core.yaml 每 15 秒重播一次,直到按 DISMISS
inline constexpr int BEEP_MS = 170, GROUP_MS = BEEP_MS * 7, GROUPS = 8;
static_assert(GROUP_MS % BLOCK_MS == 0, "a group must end on a block, or the next beep starts without its fade-in");

enum class Ev : uint8_t { CONNECT, GONE, RING, HUSH };
struct Msg {
  Ev ev;
  uint8_t addr{0}, iface{0};
  uac_host_device_handle_t h{nullptr};
};

inline std::atomic<bool> g_ready{false};       // 音效卡已插上而且串流準備好
inline QueueHandle_t g_q = nullptr;

inline bool ready() { return g_ready.load(); }
inline void post(const Msg &m) { if (g_q != nullptr) xQueueSend(g_q, &m, 0); }
inline void ring() { post({Ev::RING}); }
inline void hush() { post({Ev::HUSH}); }

inline unsigned ram_kb() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024; }

// 驅動的 callback 都在 USB 工作裡,只負責排進佇列;會卡住的呼叫全部留給 worker
inline void on_driver(uint8_t addr, uint8_t iface, const uac_host_driver_event_t ev, void *) {
  if (ev == UAC_HOST_DRIVER_EVENT_TX_CONNECTED) post({Ev::CONNECT, addr, iface});
}
inline void on_device(uac_host_device_handle_t h, const uac_host_device_event_t ev, void *) {
  if (ev == UAC_HOST_DRIVER_EVENT_DISCONNECTED) post({Ev::GONE, 0, 0, h});
}

struct Player {
  uac_host_device_handle_t dev{nullptr};
  uac_host_stream_config_t fmt{};
  bool playing{false};
  int  pos_ms{0};
  float phase{0};
  int16_t *buf{nullptr};                       // 一塊 BLOCK_MS,PSRAM

  // 挑 16-bit 格式:先 48 kHz,再來 44.1 kHz,其他的隨便一個都行
  bool pick() {
    uac_host_dev_info_t info{};
    if (uac_host_get_device_info(dev, &info) != ESP_OK) return false;
    ESP_LOGI(TAG, "sound card %04X:%04X, %u format(s)", info.VID, info.PID, info.iface_alt_num);
    int best = 0;
    for (int a = 1; a <= info.iface_alt_num; a++) {
      uac_host_dev_alt_param_t p{};
      if (uac_host_get_device_alt_param(dev, a, &p) != ESP_OK) continue;
      const int n = p.sample_freq_type == 0 ? 2 : std::min<int>(p.sample_freq_type, UAC_FREQ_NUM_MAX);
      for (int k = 0; k < n; k++) {
        ESP_LOGI(TAG, "  %d: %u ch, %u bit, %u Hz%s", a, p.channels, p.bit_resolution, (unsigned) p.sample_freq[k],
                 p.sample_freq_type == 0 ? " (range)" : "");
      }
      if (p.bit_resolution != 16 || p.subframe_size != 2 || p.channels < 1 || p.channels > 2) continue;
      auto consider = [&](uint32_t hz) {
        const int score = hz == 48000 ? 3 : hz == 44100 ? 2 : 1;
        if (hz >= 8000 && hz <= 48000 && score > best) { best = score; fmt = {p.channels, 16, hz, 0}; }
      };
      if (p.sample_freq_type == 0) {
        for (uint32_t hz : std::initializer_list<uint32_t>{48000, 44100, p.sample_freq_lower})
          if (hz >= p.sample_freq_lower && hz <= p.sample_freq_upper) consider(hz);
      } else {
        for (int k = 0; k < n; k++) consider(p.sample_freq[k]);
      }
    }
    return best > 0;
  }

  void open(const Msg &m) {
    if (dev != nullptr) close();
    uac_host_device_config_t c{};
    c.addr = m.addr;
    c.iface_num = m.iface;
    c.buffer_size = RING_BYTES;
    c.buffer_threshold = RING_BYTES / 4;
    c.callback = on_device;
    c.buffer_heap_caps = MALLOC_CAP_SPIRAM;
    const unsigned before = ram_kb();
    esp_err_t e = uac_host_device_open(&c, &dev);
    if (e != ESP_OK) {
      ESP_LOGW(TAG, "open failed: %s", esp_err_to_name(e));
      dev = nullptr;
      return;
    }
    if (!pick()) {
      ESP_LOGW(TAG, "no 16-bit format, not usable");
      close();
      return;
    }
    fmt.flags = FLAG_STREAM_SUSPEND_AFTER_START;
    e = uac_host_device_start(dev, &fmt);
    if (e != ESP_OK) {
      ESP_LOGW(TAG, "start failed: %s (RAM %u KB)", esp_err_to_name(e), ram_kb());
      close();
      return;
    }
    // 沒有音量 / 靜音控制的卡會回錯誤,不影響播放
    uac_host_device_set_mute(dev, false);
    uac_host_device_set_volume(dev, VOLUME);
    g_ready = true;
    ESP_LOGI(TAG, "ready: %u Hz, %u ch, RAM %u -> %u KB", (unsigned) fmt.sample_freq, fmt.channels, before, ram_kb());
  }

  void close() {
    g_ready = false;
    playing = false;
    if (dev == nullptr) return;
    const esp_err_t e = uac_host_device_close(dev);
    if (e != ESP_OK) ESP_LOGW(TAG, "close failed: %s", esp_err_to_name(e));
    dev = nullptr;
  }

  void start() {
    if (!g_ready) {
      ESP_LOGW(TAG, "alarm is ringing but there is no USB sound card");
      return;
    }
    pos_ms = 0;
    phase = 0;
    if (playing) return;
    const esp_err_t e = uac_host_device_resume(dev);
    if (e != ESP_OK) {
      ESP_LOGW(TAG, "resume failed: %s", esp_err_to_name(e));
      return;
    }
    playing = true;
    ESP_LOGI(TAG, "tone on");
  }

  void stop() {
    if (!playing) return;
    playing = false;
    uac_host_device_suspend(dev);
    ESP_LOGI(TAG, "tone off");
  }

  // 送下一塊;放完或裝置出錯就停。寫入滿了會等,所以這個工作平常都在睡
  void feed() {
    if (pos_ms >= GROUP_MS * GROUPS) {
      vTaskDelay(pdMS_TO_TICKS(80));           // 讓環形緩衝裡剩下的播完
      stop();
      return;
    }
    const int n = fmt.sample_freq * BLOCK_MS / 1000;
    const float step = 2.0f * (float) M_PI * TONE_HZ / fmt.sample_freq;
    const float ms = 1000.0f / fmt.sample_freq;
    int16_t *w = buf;
    for (int i = 0; i < n; i++) {
      const float t = (pos_ms % GROUP_MS) + i * ms;
      const int seg = (int) t / BEEP_MS;       // 0 2 4 = 響,1 3 5 6 = 停
      float a = 0;
      if (seg <= 4 && (seg & 1) == 0) {
        const float in = t - seg * BEEP_MS;    // 頭尾 5 ms 淡入淡出,免得啪一聲
        a = TONE_AMP * std::min(1.0f, std::min(in, BEEP_MS - in) / 5.0f);
      }
      const int16_t v = (int16_t) (32767.0f * a * sinf(phase));
      phase += step;
      if (phase > 2.0f * (float) M_PI) phase -= 2.0f * (float) M_PI;
      for (int c = 0; c < fmt.channels; c++) *w++ = v;
    }
    pos_ms += BLOCK_MS;
    const esp_err_t e = uac_host_device_write(dev, (uint8_t *) buf, (w - buf) * 2, pdMS_TO_TICKS(200));
    if (e != ESP_OK) {
      ESP_LOGW(TAG, "write failed: %s", esp_err_to_name(e));
      stop();
    }
  }
};

inline void worker_fn(void *) {
  static Player p;
  p.buf = (int16_t *) heap_caps_malloc(48 * BLOCK_MS * 2 * 2, MALLOC_CAP_SPIRAM);
  if (p.buf == nullptr) {
    ESP_LOGE(TAG, "no memory");
    vTaskDelete(nullptr);
    return;
  }
  for (;;) {
    Msg m;
    if (xQueueReceive(g_q, &m, p.playing ? 0 : portMAX_DELAY) == pdTRUE) {
      switch (m.ev) {
        case Ev::CONNECT: p.open(m); break;
        case Ev::GONE:
          if (m.h == p.dev) { ESP_LOGI(TAG, "sound card unplugged"); p.close(); }
          break;
        case Ev::RING: p.start(); break;
        case Ev::HUSH: p.stop(); break;
      }
      continue;
    }
    p.feed();
  }
}

// USB host 的事件工作。在 core 0 安裝:中斷跟著安裝的核心走,core 1 要留給 RGB 補圖
inline void host_fn(void *) {
  const unsigned before = ram_kb();
  usb_host_config_t hc{};
  esp_err_t e = usb_host_install(&hc);
  if (e == ESP_OK) {
    uac_host_driver_config_t uc{};
    uc.create_background_task = true;
    uc.task_priority = 19;                     // 每次只醒一下補傳輸;比網路工作高才不會斷音
    uc.stack_size = 4096;
    uc.core_id = 0;
    uc.callback = on_driver;
    e = uac_host_install(&uc);
  }
  if (e != ESP_OK) {
    ESP_LOGE(TAG, "USB host failed: %s", esp_err_to_name(e));
    vTaskDelete(nullptr);
    return;
  }
  ESP_LOGI(TAG, "USB host on, RAM %u -> %u KB", before, ram_kb());
  for (;;) usb_host_lib_handle_events(portMAX_DELAY, nullptr);
}

// boards/usb_speaker.yaml 每秒呼叫,只有第一次有作用
inline void begin() {
  if (g_q != nullptr) return;
  g_q = xQueueCreate(8, sizeof(Msg));
  if (g_q == nullptr) return;
  constexpr uint32_t CAPS = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
  if (xTaskCreatePinnedToCoreWithCaps(worker_fn, "usbspk", 6144, nullptr, 3, nullptr, 0, CAPS) != pdPASS ||
      xTaskCreatePinnedToCoreWithCaps(host_fn, "usbhost", 4096, nullptr, 5, nullptr, 0, CAPS) != pdPASS)
    ESP_LOGE(TAG, "task create failed");
}

}  // namespace usbspk
#endif
