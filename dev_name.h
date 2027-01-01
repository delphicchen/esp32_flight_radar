// dev_name.h — 名稱加上這台 MAC 的最後 6 碼(選用,網頁 / HA 的「Unique Device Name」開關,重開機後生效)。
// 家裡不只一台時,路由器、.local 網址、網頁標題、Home Assistant 與設定用的熱點才分得出是哪一台:
//   flight-radar → flight-radar-a1b2c3    Flight Radar → Flight Radar a1b2c3    Radar-Setup → Radar-Setup-a1b2c3
// 預設關:打開後 flight-radar.local 這個網址就不通了,已經在用的人不該更新完就連不上。
// 格式與 ESPHome 的 name_add_mac_suffix 相同;那是編譯時的設定,用網頁安裝的人改不了,所以做成開關。
#pragma once
#include <cstdio>
#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#ifdef USE_WIFI_AP
#include "esphome/components/wifi/wifi_component.h"
#endif

namespace devname {

// 名稱是 Application 的非公開成員,沒有執行期的介面 → 用明確實體化取得(標準允許,同 web_pw.h)
esphome::StringRef &app_name(esphome::Application &a);
esphome::StringRef &app_friendly(esphome::Application &a);
template<auto M> struct NameAccess {
  friend esphome::StringRef &app_name(esphome::Application &a) { return a.*M; }
};
template<auto M> struct FriendlyAccess {
  friend esphome::StringRef &app_friendly(esphome::Application &a) { return a.*M; }
};
template struct NameAccess<&esphome::Application::name_>;
template struct FriendlyAccess<&esphome::Application::friendly_name_>;

// 要在 Wi-Fi、mDNS、API 啟動前呼叫(core.yaml 的 on_boot priority 600)
inline void boot(bool on) {
  using esphome::App;
  if (!on || App.is_name_add_mac_suffix_enabled()) return;   // YAML 自己開了 name_add_mac_suffix 就不重複加
  char mac[esphome::MAC_ADDRESS_BUFFER_SIZE];
  esphome::get_mac_address_into_buffer(mac);
  const char *id = mac + 6;                                  // 12 碼的後 6 碼
  static char name[64], friendly[128];                       // StringRef 只存指標
  const int n = snprintf(name, sizeof(name), "%s-%s", App.get_name().c_str(), id);
  const int f = snprintf(friendly, sizeof(friendly), "%s %s", App.get_friendly_name().c_str(), id);
  if (n >= (int) sizeof(name) || f >= (int) sizeof(friendly)) return;
  app_name(App) = esphome::StringRef(name, n);
  if (!App.get_friendly_name().empty()) app_friendly(App) = esphome::StringRef(friendly, f);
#ifdef USE_WIFI_AP
  auto *w = esphome::wifi::global_wifi_component;
  auto ap = w->get_ap();
  const std::string ssid = std::string(ap.get_ssid().c_str()) + "-" + id;
  if (ssid.size() > 7 && ssid.size() <= 32) {                // YAML 沒取熱點名稱時 ESPHome 會用上面的裝置名稱
    ap.set_ssid(ssid);
    w->set_ap(ap);
  }
#endif
  ESP_LOGI("devname", "this board is %s", name);
}

}  // namespace devname
