#pragma once
// 模擬器(sim/)用的 esp_wifi.h + 假 WiFi 元件。
// 假 WiFi 原本放在 sim_host.h,但 ESPHome 產生的 main.cpp 先 include wifi_cfg.h(core.yaml 的 includes)
// 才輪到板子層的 sim_host.h;wifi_cfg.h 的 inline 函式直接用 wifi::global_wifi_component,
// 所以宣告要在這裡(wifi_cfg.h 開頭就 include <esp_wifi.h>)。只提供韌體實際用到的部分。
#include <cstring>
#include <string>
#include "esp_err.h"
#include "esphome/core/hal.h"

inline esp_err_t esp_wifi_disconnect() { return ESP_OK; }   // wifi_cfg.h:SAVE 後斷線,讓 ESPHome 用新設定重連

namespace esphome {
namespace wifi {
static constexpr size_t SSID_BUFFER_SIZE = 33;
struct SimAP {
  std::string ssid;
  const std::string &get_ssid() const { return ssid; }
};
struct SimWifi {
  // 實機開機後要幾秒才連上 WiFi;「一開機就已連線」會讓開機排程(例如 600 秒一次的回波更新
  // 第一次觸發)比實機多做一輪
  bool is_connected() const { return millis() >= 4000; }
  int8_t wifi_rssi() { return -52; }
  std::string wifi_ssid() { return "SIMULATOR"; }
  const char *wifi_ssid_to(char *buf) {   // 實機是 std::span<char, SSID_BUFFER_SIZE>;呼叫端傳 char[33]
    strncpy(buf, is_connected() ? "SIMULATOR" : "", SSID_BUFFER_SIZE - 1);
    buf[SSID_BUFFER_SIZE - 1] = 0;
    return buf;
  }
  SimAP get_sta() const { return {"SIMULATOR"}; }
  void save_wifi_sta(const std::string &, const std::string &) {}
  void save_wifi_sta(const char *, const char *) {}
};
inline SimWifi g_sim_wifi;
inline SimWifi *global_wifi_component = &g_sim_wifi;
}  // namespace wifi
}  // namespace esphome
