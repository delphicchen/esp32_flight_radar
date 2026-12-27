// web_pw.h — 網頁密碼(選用,網頁 / HA 的「Web Password」欄位)。設了之後這些入口都要密碼:
//   • 板子的網頁、網頁上的韌體更新(:80)  帳號固定 admin
//   • esphome 的無線更新(:3232)           直接停用;自己在 YAML 設了 ota: password: 的話照常(它有自己的密碼)
//   • 截圖(:8081)                         同一組帳號密碼
// HA 用的 API(:6053)還沒配對加密金鑰時誰都能連,連上就能把密碼清掉,所以一併鎖住;
// 已經配對的 HA 不受影響,要新加入 HA 得先清空密碼。
// 留空 = 不用密碼(跟以前一樣)。忘記密碼:在板子上按住 SYS 頁的 SYSTEM 分頁 5 秒就會清除。
#pragma once
#include <cstring>
#include <string>
#include "esphome/core/application.h"
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/macros.h"
#include "esphome/core/version.h"
#if __has_include("esphome/core/alloc_helpers.h")
#include "esphome/core/alloc_helpers.h"
#endif
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#ifdef USE_WEBSERVER_AUTH
#include "esphome/components/web_server_base/web_server_base.h"
#endif
#if !defined(USE_OTA_PASSWORD) && __has_include("esphome/components/esphome/ota/ota_esphome.h")
#define WEBPW_OTA 1
#include "esphome/components/esphome/ota/ota_esphome.h"
#ifdef USE_LWIP_FAST_SELECT
#include "esphome/core/lwip_fast_select.h"
#endif
#endif
#if defined(USE_API) && defined(USE_API_NOISE)
#define WEBPW_API 1
#include "esphome/components/api/api_server.h"
#endif

namespace webpw {

static constexpr const char *const USER = "admin";
static constexpr const char *const UNSET = "set-on-the-board";   // core.yaml 的佔位密碼。不是它 = 使用者在 YAML 自己設了帳密
inline std::string pw;            // 真正的密碼;實體的 .state 只有 ********
inline bool g_ready = false;      // on_boot 跑過(所有元件都 setup 完)
inline bool g_resave = false;     // 快閃裡被存進遮罩字元,等主迴圈把真值寫回去(同 radar_fetch.h 的 secrets)
inline bool g_clear = false;      // 板子上按住 SYSTEM 5 秒,等主迴圈清除
inline bool on() { return !pw.empty(); }

// ESPHome 沒有「執行期換網頁密碼」的介面,成員又是 protected → 用明確實體化取得成員(標準允許)
#ifdef USE_WEBSERVER_AUTH
using Cred = esphome::web_server_base::internal::Credentials;
Cred &web_cred(esphome::web_server_base::WebServerBase &b);
template<auto M> struct WebCredAccess {
  friend Cred &web_cred(esphome::web_server_base::WebServerBase &b) { return b.*M; }
};
template struct WebCredAccess<&esphome::web_server_base::WebServerBase::credentials_>;

inline void web_swap(void *arg) {   // 在 httpd 的 task 裡換:登入檢查也在那個 task,不會讀到換到一半的字串
  Cred *n = (Cred *) arg;
  web_cred(*esphome::web_server_base::global_web_server_base) = std::move(*n);
  delete n;
}
inline void web_apply() {
  auto *b = esphome::web_server_base::global_web_server_base;
  if (b == nullptr) return;
  static const Cred yaml = web_cred(*b);
  const bool own = yaml.password != UNSET;
  if (!on() && !g_ready) return;    // 網頁處理器要在「有帳號」時註冊才會套上登入檢查,開機完成後才放行
  Cred *n = on() ? new Cred{own ? yaml.username : std::string(USER), pw}
                 : (own ? new Cred(yaml) : new Cred{"", ""});   // 帳號空白 = 不檢查
  httpd_handle_t h = b->get_server() != nullptr ? b->get_server()->get_server() : nullptr;
  if (h == nullptr || httpd_queue_work(h, web_swap, n) != ESP_OK) web_swap(n);
}
#else
inline void web_apply() {}
#endif

#ifdef WEBPW_OTA
using Comps = esphome::StaticVector<esphome::Component *, ESPHOME_COMPONENT_COUNT>;
Comps &app_components(esphome::Application &a);
template<auto M> struct AppAccess {
  friend Comps &app_components(esphome::Application &a) { return a.*M; }
};
template struct AppAccess<&esphome::Application::components_>;
#if defined(USE_LWIP_FAST_SELECT) && ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 6, 0)
#define WEBPW_OTA_WAKE 1
using Listener = esphome::socket::ListenSocket *;
Listener &ota_listener(esphome::ESPHomeOTAComponent &o);
template<auto M> struct OtaAccess {
  friend Listener &ota_listener(esphome::ESPHomeOTAComponent &o) { return o.*M; }
};
template struct OtaAccess<&esphome::ESPHomeOTAComponent::server_>;
#endif

// 不用 YAML 的 id:使用者自己加 `ota:` 時 ESPHome 會合併兩段並換掉 id,lambda 就編不過
inline esphome::ESPHomeOTAComponent *find_ota() {
  for (auto *c : app_components(esphome::App))
    if (strcmp(LOG_STR_ARG(c->get_component_log_str()), "esphome.ota") == 0)
      return static_cast<esphome::ESPHomeOTAComponent *>(c);
  return nullptr;
}
// 設了密碼就停用 :3232(停掉那個元件的 loop:連得上但不會有回應),清空密碼就恢復。
// 不能改用 ESPHome 的 OTA 密碼:只要編進 USE_OTA_PASSWORD,沒設密碼時它也照樣要求登入(狀態機少一個 break),
// 沒設網頁密碼的人用 esphome run 就更新不了(2026-12-28 白牌實測)
inline void ota_apply() {
  static esphome::ESPHomeOTAComponent *const o = find_ota();
  static bool paused = false;
  if (o == nullptr) {
    if (on() && !paused) ESP_LOGE("webpw", "OTA component not found: port 3232 stays open");
    paused = on();
    return;
  }
  if (on()) {
#ifdef WEBPW_OTA_WAKE
    esphome_fast_select_set_ota_listener_sock(nullptr);   // 不然一有人連線就會把 loop 叫醒
#endif
    o->disable_loop();
  } else if (paused) {
#ifdef WEBPW_OTA_WAKE
    if (ota_listener(*o) != nullptr) esphome_fast_select_set_ota_listener_sock(esphome_lwip_get_sock(ota_listener(*o)->get_fd()));
#endif
    o->enable_loop();
  }
  paused = on();
}
#else
inline void ota_apply() {}
#endif

// API:設了密碼、又沒有配對過的金鑰 → 放一把隨機金鑰(只在記憶體),沒有人連得上
inline void api_apply() {
#ifdef WEBPW_API
  auto *a = esphome::api::global_api_server;
  static bool locked = false;
  if (a == nullptr) return;
  if (on() && !a->get_noise_ctx().has_psk()) {
    esphome::api::psk_t k;
    esphome::random_bytes(k.data(), k.size());
    a->set_noise_psk(k);
    locked = true;
  } else if (!on() && locked) {
    a->set_noise_psk(esphome::api::psk_t{});
    locked = false;
  }
#endif
}

// ---- 截圖伺服器(:8081)的登入檢查 ----
inline std::string g_basic;         // "Basic ....";空 = 不用密碼。主迴圈寫、httpd task 讀
inline SemaphoreHandle_t basic_mtx() {
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}
inline void shot_apply() {
  const std::string up = std::string(USER) + ":" + pw;
  std::string b = on() ? "Basic " + esphome::base64_encode((const uint8_t *) up.data(), up.size()) : std::string();
  xSemaphoreTake(basic_mtx(), portMAX_DELAY);
  g_basic = std::move(b);
  xSemaphoreGive(basic_mtx());
}
inline bool http_ok(httpd_req_t *req) {   // false = 已經回 401,呼叫端直接結束
  xSemaphoreTake(basic_mtx(), portMAX_DELAY);
  const std::string want = g_basic;
  xSemaphoreGive(basic_mtx());
  if (want.empty()) return true;
  std::string got(want.size() + 1, '\0');
  if (httpd_req_get_hdr_value_len(req, "Authorization") == want.size() &&
      httpd_req_get_hdr_value_str(req, "Authorization", &got[0], got.size()) == ESP_OK) {
    uint8_t diff = 0;
    for (size_t i = 0; i < want.size(); i++) diff |= (uint8_t) (got[i] ^ want[i]);
    if (diff == 0) return true;
  }
  httpd_resp_set_status(req, "401 Unauthorized");
  httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"Flight Radar\"");
  httpd_resp_send(req, nullptr, 0);
  return false;
}

// Web Password 的 on_value:收下真值,欄位只留 ********
template<typename T> inline void take(T *t) {
  static const std::string MASK = "********";
  const std::string raw = t->state, old = pw;
  std::string v = raw;
  // 整串都是 * = 沒改;新值貼在遮罩前後都認得(只去掉遮罩本身,密碼自己可以有 *)
  if (!v.empty() && v.find_first_not_of('*') == std::string::npos) v = pw;
  else if (v.size() > MASK.size() && v.compare(0, MASK.size(), MASK) == 0) v.erase(0, MASK.size());
  else if (v.size() > MASK.size() && v.compare(v.size() - MASK.size(), MASK.size(), MASK) == 0) v.erase(v.size() - MASK.size());
  pw = v;
  if (raw != pw) g_resave = true;
  t->state = on() ? MASK : "";
  if (pw == old) return;
  web_apply();
  shot_apply();
  if (!g_ready) return;             // OTA 與 API 還沒 setup,由 boot() 套用
  ota_apply();
  api_apply();
  ESP_LOGI("webpw", "web password %s", on() ? "set" : "removed");
}
inline void boot() {                // on_boot,所有元件都 setup 完
  g_ready = true;
  web_apply();
  ota_apply();
  api_apply();
}
inline void tick() {                // 每秒:HA 把裝置移除時會清掉金鑰,密碼還在就要再鎖上
  if (g_ready && on()) { api_apply(); ota_apply(); }
}

// 忘記密碼:按住 5 秒(碰得到板子的人才做得到)
inline void hold_cb(lv_event_t *e) {
  static uint32_t t0 = 0;
  static bool done = false;
  const lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_PRESSED) { t0 = esphome::millis(); done = false; }
  else if (c == LV_EVENT_PRESSING && !done && on() && esphome::millis() - t0 >= 5000) { done = true; g_clear = true; }
}
inline void attach(lv_obj_t *btn) {
  if (btn != nullptr) lv_obj_add_event_cb(btn, hold_cb, LV_EVENT_ALL, nullptr);
}

}  // namespace webpw
