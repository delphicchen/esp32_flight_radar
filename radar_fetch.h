// 背景航班抓取引擎:跑在 core 1 的 FreeRTOS task,主迴圈(UI)完全不阻塞。
// 主迴圈用 request_states()/request_route() 丟工作,
// 每秒輪詢 g_states_ready / g_route_ready 取結果。
#pragma once
// ---- Per-board geometry (override via build_flags in boards/*.yaml) ----
//   RADAR_CANVAS  square radar canvas side (px); must equal the LVGL
//                 base_canvas size in the matching ui/ package.
//   SCREEN_W/H    panel size, used by the screenshot framebuffer copy.
//   RADAR_DISPLAY_RGB  which display driver the screenshot grab should use:
//                 1 = parallel-RGB via `rpi_dpi_rgb`  (generic 800x480 board)
//                 2 = parallel-RGB via `mipi_rgb`     (Waveshare Touch-LCD-5/5B)
//                 0 = neither (e.g. MIPI-DSI on ESP32-P4) -> screenshot disabled
//                 1 and 2 are both parallel-RGB panels, so the IDF call
//                 esp_lcd_rgb_panel_get_frame_buffer() works for both; only the
//                 ESPHome wrapper class holding the panel handle differs.
#ifndef RADAR_CANVAS
#define RADAR_CANVAS 456
#endif
#ifndef SCREEN_W
#define SCREEN_W 800
#endif
#ifndef SCREEN_H
#define SCREEN_H 480
#endif
// 小面板(480x272):版面由 tools/make_ui_480x272.py 產生,字級不能照比例縮,少數地方要另外排
#define RADAR_SMALL (SCREEN_H < 400)
#define MARK_CX RS(20)                     // 標籤在右側時,飛機中心在標記容器裡的 x(y 也是 RS(20))
#define AC_ICO_MAX (2 * MARK_CX)           // 機型圖示最大邊長:再大會被容器左 / 上緣切掉
#if RADAR_SMALL
#define PLANE_HALF 10                      // 入口檔 plane_px 的一半
#define MARK_LBL_W 62                      // 10px 字的「FL238↑329kts」比 RS(88) 寬
#define MARK_LX (MARK_LBL_W + RS(20))      // 標籤在左側時,飛機中心在容器裡的 x
#define STRIP_H 30
#define STRIP_SEL_H 44
#define STRIP_GAP 2
#define MAP_FONT (&lv_font_montserrat_10)
#else
#define PLANE_HALF 14
#define MARK_LBL_W RS(88)
#define MARK_LX RS(108)
#define STRIP_H RS(46)
#define STRIP_SEL_H RS(68)
#define STRIP_GAP RS(4)
#define MAP_FONT lv_font_default()
#endif
#ifndef RADAR_DISPLAY_RGB
#define RADAR_DISPLAY_RGB 1
#endif
// 背光是否接在可 PWM 的原生 GPIO。Waveshare ESP32-S3-Touch-LCD-5/5B 的背光走
// CH422G 擴充腳(EXIO2),官方 waveshare_lcd_port.h 的 EXAMPLE_LCD_BL_IO = -1,
// 且 CH422G 無 PWM 通道 → 只能開/關。那些板子設 0,亮度滑桿改控 LVGL 暗化遮罩。
#ifndef RADAR_BL_PWM
#define RADAR_BL_PWM 1
#endif
// 三指截圖是否另存一份到 microSD。Waveshare Touch-LCD-5/5B 的 TF 走 SPI:
// MOSI/CLK/MISO 是原生 GPIO,但 CS 在 CH422G EXIO4(擴充腳,無法給 sdspi 驅動用)。
// 因為那條 SPI 上只有 SD 一個裝置,板檔用一個 gpio switch 於開機時把 EXIO4 拉低
// (restore_mode: ALWAYS_OFF)並保持,驅動這邊就以 SDSPI_SLOT_NO_CS 掛載。
// 沒有卡或掛載失敗時只是不寫檔,HTTP(:8081)那條路照舊。
#ifndef RADAR_SD_SPI
#define RADAR_SD_SPI 0
#endif
// 雷達可同時顯示的航班數(= ui/*.yaml 裡 ac/ai/sq/ad/vec/tr 這幾組 widget 的組數)。
// 資料端不設上限:radar_fetch 依距離由近而遠排序,超過這個數的遠機不繪出。
// 改這個值必須同步 ui/ui_800x480.yaml 的 widget 組數(並重跑 tools/scale_layout.py)。
#define AC_SLOTS 40
#define RADAR_CX (RADAR_CANVAS / 2)        // canvas center
#define RADAR_R  (RADAR_CANVAS / 2 - 2)    // usable radar radius
// UI scale factor vs the reference 800x480 layout (456px canvas). The LVGL
// layouts for other resolutions are generated from that reference by
// tools/scale_layout.py with the same round-half-up rule, so RS() of a
// reference-layout pixel value always lands on the generated widget position.
// Used by the YAML lambdas in common/core.yaml for page-coordinate math.
#define RADAR_SCALE ((float) RADAR_CANVAS / 456.0f)
#define RS(v) ((int) ((v) * RADAR_SCALE + 0.5f))
#ifdef USE_ESP32
#include "esp_psram.h"
#endif
#include <string>
#include <vector>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cctype>
#include <cmath>
#include <map>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "tz_db.h"
#include "freertos/queue.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#if RADAR_DISPLAY_RGB
#include "esp_lcd_panel_rgb.h"
#endif
#include "esp_heap_caps.h"
#include "esp_flash.h"
#include "esp_ota_ops.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#if RADAR_SD_SPI
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "esp_vfs_fat.h"
#include <ctime>
#endif
extern "C" {
#include "pngle.h"
}
#include "esp_log.h"
#include "esphome/core/application.h"   // App.feed_wdt():截圖寫卡是主迴圈裡的長工作
#include "esphome/components/json/json_util.h"
#include "esphome/components/image/image.h"
#if RADAR_DISPLAY_RGB == 1
#include "esphome/components/rpi_dpi_rgb/rpi_dpi_rgb.h"
#elif RADAR_DISPLAY_RGB == 2
#include "esphome/components/mipi_rgb/mipi_rgb.h"
#endif
#include "map_tiles.h"   // 地圖改為執行期從 maps 分割區載入(原 map_data.h)

#if !RADAR_BL_PWM
// 夜間模式(背光只有開/關的板子):night_level 100 = 不調暗、5 = 最暗(約兩成亮度)
namespace esphome { namespace lvgl { void set_pixel_dim(int level); } }   // components/lvgl,0~32
inline void radar_night_dim(int pct) {
  pct = pct < 5 ? 5 : pct > 100 ? 100 : pct;
  esphome::lvgl::set_pixel_dim((int) (32.5f - (100 - pct) * 25.1f / 95.0f));
}
#endif

// ---- 金鑰欄位(HA Token、OpenSky Client Secret)----
// web_server 對 mode: password 的實體只遮 state,JSON 的 value 仍是原文,而網頁沒有認證 → 區網上誰都讀得到。
// 所以 on_value 時把真值收進這裡,實體上只留 ********(未設定 = 空白);快閃裡存的仍是真值,舊設定照用
//
// HA Token 只送到「存它的時候」的 HA URL:網頁沒有密碼,區網上誰都能把 HA URL 改成自己的位址,板子就會帶著
// 真的 token 連過去。網址不符時 ha_token 是空的(等於沒設定)、網頁欄位變空白,重新貼上 token 才綁到新網址;
// 改回原網址則自動恢復。比對用整串網址,不用雜湊(雜湊可以湊出相同值)
namespace secrets {
inline std::string ha_token, os_secret;      // ha_token = 現在可以送出去的;其他程式只用它
inline std::string ha_saved, ha_bound;       // 存著的真值、它綁定的網址
inline bool g_boot_ok = false;               // ha_boot() 跑過才放行:開機還原的順序不保證網址先到
inline bool g_own = false;                   // 自己寫回真值 / 更新欄位顯示,不是使用者輸入
inline bool g_changed = false;               // ha_token 變了,等主迴圈更新畫面上的提示
inline bool g_bind_save = false;             // 等主迴圈把綁定寫進快閃(排在 token 後面,中途斷電也不會放行)
inline bool g_resave = false;   // 快閃裡被存進遮罩字元,等主迴圈把真值寫回去(control() 是先發布才存檔)
template<typename T> inline void take(T *t, std::string &dst) {
  const std::string raw = t->state;
  const size_t a = raw.find_first_not_of('*');   // 新值貼在遮罩前後都認得
  if (a != std::string::npos) dst = raw.substr(a, raw.find_last_not_of('*') - a + 1);
  else if (raw.empty()) dst.clear();             // 清空 = 刪除;整串都是 * = 沒改,留著原本的
  if (raw != dst) g_resave = true;
  t->state = dst.empty() ? "" : "********";
}
template<typename T> inline void save(T *t, const std::string &v) {
  auto c = t->make_call();
  c.set_value(v);
  g_own = true;
  c.perform();
  g_own = false;
}

inline std::string norm_url(std::string u) {
  while (!u.empty() && (u.back() == '/' || isspace((unsigned char) u.back()))) u.pop_back();
  while (!u.empty() && isspace((unsigned char) u.front())) u.erase(0, 1);
  return u.empty() ? "http://homeassistant.local:8123" : u;
}
struct BindRec { char url[256]; };
inline esphome::ESPPreferenceObject &bind_pref() {
  static esphome::ESPPreferenceObject p =
      esphome::global_preferences->make_preference<BindRec>(esphome::fnv1_hash("ha_token_bound_url"));
  return p;
}
inline void bind_store() {
  g_bind_save = false;
  BindRec b{};
  strncpy(b.url, ha_bound.c_str(), sizeof(b.url) - 1);
  bind_pref().save(&b);
}
// 網址或 token 有變動就重算能不能送;欄位跟著顯示空白 / ********
template<typename T> inline void ha_gate(T *t, const std::string &url) {
  if (!g_boot_ok) return;
  const bool ok = !ha_saved.empty() && norm_url(url) == ha_bound;
  if (!ok && !ha_token.empty() && !ha_saved.empty())
    ESP_LOGW("secrets", "HA URL changed: HA Token is on hold until it is entered again");
  if (ha_token != (ok ? ha_saved : "")) g_changed = true;
  ha_token = ok ? ha_saved : "";
  const char *show = ok ? "********" : "";
  if (t->state != show) { g_own = true; t->publish_state(show); g_own = false; }
}
// HA Token 的 on_value
template<typename T> inline void ha_take(T *t, const std::string &url) {
  if (g_own && t->state.find_first_not_of('*') == std::string::npos) return;   // ha_gate() 更新顯示
  const bool typed = !g_own && t->state.find_first_not_of('*') != std::string::npos;
  take(t, ha_saved);
  if (!g_boot_ok) return;             // 開機還原:等 ha_boot()
  if (typed) { ha_bound = norm_url(url); g_bind_save = true; }   // 只有真的輸入新值才綁定;整串 * 不算
  ha_gate(t, url);
}
// 開機、所有設定都還原之後:讀綁定。沒有紀錄 = 從 v1.6.20 以前升級上來,綁到目前的網址
template<typename T> inline void ha_boot(T *t, const std::string &url) {
  BindRec b{};
  if (bind_pref().load(&b)) {
    b.url[sizeof(b.url) - 1] = 0;
    ha_bound = b.url;
  } else if (!ha_saved.empty()) {
    ha_bound = norm_url(url);
    g_bind_save = true;
  }
  g_boot_ok = true;
  ha_gate(t, url);
}
}  // namespace secrets

namespace radar_bg {

struct AcInfo {
  float lat, lon, trk, vel, alt, vr, dist;
  uint32_t lc;   // last_contact (epoch 秒),ATC 模式判斷訊號延遲用
  std::string cs;
  std::string sq;   // squawk / mode-A code(三家來源都有;OpenSky 是 states[14])
  std::string ty;   // ICAO 機型代碼(如 B738);只有 airplanes.live / adsb.lol 提供
  // 以下四項只有 readsb v2(airplanes.live / adsb.lol)有,OpenSky 全部留空/0。
  std::string reg;  // 註冊號(如 B-5416)
  std::string desc; // 機型全名(如 BOEING 737-800);aircraft_db 查不到時的後備
  std::string cat;  // ADS-B 發射器類別(A1~A7 / B1~B7 / C1~C3),查不到機型時的通用輪廓
  uint32_t hex = 0; // ICAO24 位址,查註冊國籍用(0 = 未知,OpenSky 走這條)
};

// 沒有呼號的飛機:用 ICAO24 位址當名字("#8990AB")。以前全部叫 "?",點一架會同時選到好幾架、軌跡也互相接錯
inline std::string no_callsign(uint32_t hex) {
  if (hex == 0) return "?";
  char b[12];
  snprintf(b, sizeof(b), "#%06X", (unsigned) hex);
  return b;
}

struct Job {
  int type;  // 1 = states, 2 = route, 3 = echo, 4 = weather, 5 = speakers,
             // 6 = route cache, 7 = 機型查詢(callsign 欄放 ICAO24 十六進位字串),
             // 8 = 下載地圖圖磚,9 = HA 感測器清單(#24),10 = HA 感測器數值(callsign 欄放逗號分隔的 entity_id)
             // 11 = HA 控制實體清單,12 = HA 控制實體狀態(callsign 同 10)(時鐘頁 CTRL,PLAN_CTRL.md)
             // 13 = HA 服務呼叫(callsign = "domain/service\nJSON body",src = 格號*1000+序號)
             // 5 / 9~16 是 Home Assistant 的工作,走自己的 ha task(見 ha_queue()),其餘走 radar_fetch
             // 14 = HA 媒體庫瀏覽(callsign = "喇叭 entity_id\nmedia_content_id\nmedia_content_type")
             // 15 = HA TTS 引擎清單(鬧鐘 VOICE,PLAN_ALARM.md)
             // 16 = 喇叭目前狀態(callsign = entity_id;鬧鐘 MUSIC 播完才重播)
             // 17 = 整區機型(OpenSky 用,見 do_area_types)
  std::string cid, sec, callsign;
  float lat, lon, range;
  int src;   // states 資料來源:0=OpenSky 1=airplanes.live 2=adsb.lol 3=adsb.fi
  uint32_t t_q = 0;   // 排進佇列的 millis()(HA 控制的 log 印排隊多久)
};

// ---- task → main 的結果(g_states_ready/g_route_ready 當柵欄)----
inline std::vector<AcInfo> g_result;
inline volatile bool g_states_ready = false;
inline std::string g_route;
inline volatile bool g_route_ready = false;
// 回波以 1/ECHO_DS 解析度存放,混進底圖時每格放大成 ECHO_DS×ECHO_DS。
// 降雨本來就是大片色塊,RainViewer 原圖精細度也差不多這個等級,看不出差別;
// 1024x600 板(畫布 570)的緩衝從 952KB 降到 238KB。7B 的 PSRAM 只剩 ~930KB,
// 原本 952KB + 1MB tile 暫存根本配不到,雨雲永遠畫不出來(#17)。
#define ECHO_DS 2
#define ECHO_N ((RADAR_CANVAS + ECHO_DS - 1) / ECHO_DS)
// 一整幀回波(PSRAM,像素緊接在結構後面)。背景下載時寫進新的一份,四塊圖都成功才交給主迴圈換上;
// 下載到一半、或有一塊抓不到,底圖都照舊用上一幀,不會把缺的那塊當成沒下雨
struct EchoFrame {
  float lat, lon, range;                 // 這一幀對應的畫面;換了地點或比例尺就不能再用
  // 非透明格的逐列水平範圍(x0 > x1 = 該列全透明):降雨通常只佔一小塊,底圖混色只走有資料的區段
  int16_t x0[ECHO_N], x1[ECHO_N];
  uint8_t *px() { return (uint8_t *) (this + 1); }   // ECHO_N * ECHO_N * 3
};
inline EchoFrame *g_echo = nullptr;       // 底圖用的這一幀,只有主迴圈會碰
inline EchoFrame *g_echo_next = nullptr;  // 剛抓好、等主迴圈換上的(mtx 保護)
inline EchoFrame *echo_new(float lat, float lon, float range) {
  const size_t n = (size_t) ECHO_N * ECHO_N * 3;
  auto *f = (EchoFrame *) heap_caps_malloc(sizeof(EchoFrame) + n, MALLOC_CAP_SPIRAM);
  if (f == nullptr) return nullptr;
  f->lat = lat; f->lon = lon; f->range = range;
  for (int y = 0; y < ECHO_N; y++) { f->x0[y] = ECHO_N; f->x1[y] = -1; }
  memset(f->px(), 0, n);
  return f;
}
// 目前底圖上哪些回波格有雨(每格 1 位元,PSRAM):掃描線只提亮雨區(sweep_fx.h),不提亮顏色相近的縣市界。
// 只有主迴圈(底圖重建 / 繪圖)會碰
static constexpr int RAIN_STRIDE = (ECHO_N + 7) / 8;
inline uint8_t *g_rain = nullptr;
inline volatile bool g_echo_ready = false;   // true=g_echo_next 有整幀待主迴圈換上
inline volatile bool g_echo_retry = false;   // true=回波請求被丟掉/失敗,主迴圈稍後重排(換比例尺後常撞到佇列滿)
inline uint8_t g_echo_opa = 100;           // 回波透明度 20~100%,合成時乘上每格 alpha(#23)
inline volatile uint32_t g_echo_wait = 5000;   // 重排前至少隔多久(ms);圖磚一直抓不到就逐次拉長
inline volatile bool g_auth_fail = false;
struct WxInfo { float temp, hum, wspd, wdir, pres; };   // pres:海平面氣壓 hPa   // 在地天氣(Open-Meteo)
inline WxInfo g_wx;
inline volatile bool g_wx_ready = false;   // true=g_wx 有新資料待主迴圈取用
inline volatile bool g_wx_retry = false;   // true=天氣請求被丟掉/連線失敗,主迴圈 1 分鐘後重抓(不等 10 分鐘,#23)
inline bool g_wx_valid = false;            // 曾成功抓過至少一次
// 時區 AUTO:天氣請求順便帶 timezone=auto,Open-Meteo 依座標回 IANA 名稱 → 查 tz_db.h
// 轉 POSIX。g_tz_new 是背景 task 交給主迴圈的(g_tz_ready 當柵欄);
// g_tz_auto 只歸主迴圈所有,tz_posix(TZ_AUTO) 回傳的就是它。
inline std::string g_tz_new;
inline volatile bool g_tz_ready = false;
inline std::string g_tz_auto;
inline std::string g_speakers;             // HA 喇叭清單:每行 entity_id|friendly_name
// #24 時鐘頁 HA 感測器:清單(挑選用)與數值(每 60 秒),格式皆為每行 entity_id|name|unit|state
inline std::string g_ha_list;
inline int g_ha_list_status = 0;
inline volatile bool g_ha_list_ready = false;
inline std::string g_ha_vals;
inline volatile bool g_ha_vals_ready = false;
// 時鐘頁 CTRL:控制實體清單(挑選用)與選定實體的狀態
inline std::string g_ctl_list;
inline int g_ctl_list_status = 0;
inline volatile bool g_ctl_list_ready = false;
inline std::string g_ctl_states;
inline volatile bool g_ctl_states_ready = false;
// 服務呼叫結果:(src, HTTP 狀態);可能連續好幾個才被主迴圈收,所以排成一列
inline std::vector<std::pair<int, int>> g_ctl_calls;
inline volatile bool g_ctl_calls_ready = false;
// 每格正在送的服務呼叫(src)與開始的 millis():ctrl 的「沒回應」逾時從真的送出算起,不含排隊。
// 兩條控制通道會同時送不同格的指令,所以一格一組(格號 = src / 1000)
inline constexpr int CTL_SLOTS = 8;
inline volatile int g_ctl_run_src[CTL_SLOTS] = {-1, -1, -1, -1, -1, -1, -1, -1};
inline volatile uint32_t g_ctl_run_ms[CTL_SLOTS] = {};
inline volatile bool g_speakers_ready = false;
inline int g_spk_status = 0;               // HTTP 狀態:200 成功 / 401 token 錯 / <=0 連不上
// 鬧鐘 MUSIC 的 SCAN:media_player.browse_media 的一層(PLAN_ALARM.md)
struct MediaItem {
  std::string title, cls, id, type;   // media_class / media_content_id / media_content_type
  bool play, expand;                  // can_play / can_expand
};
static const size_t BROWSE_MAX = 50;          // 每層最多留幾筆(畫面一頁頁翻)
static const size_t BROWSE_CAP = 48 * 1024;   // 一層最多讀這麼多;HA 沒有分頁,大曲庫一層可達數百 KB
inline std::vector<MediaItem> g_browse;
inline std::string g_browse_title;            // 這一層的標題(BACK 列顯示用)
inline std::string g_browse_req;              // 這次瀏覽的 media_content_id(UI 對得上才收,丟掉過時的結果)
inline int g_browse_more = 0;                 // 超出 BROWSE_MAX 的筆數;-1 = 讀到上限被截斷、確切數目不明
inline int g_browse_status = 0;
inline volatile bool g_browse_ready = false;
// 鬧鐘 VOICE:TTS 引擎清單,每行 entity_id|name
inline std::string g_tts_list;
inline int g_tts_status = 0;
inline volatile bool g_tts_ready = false;
// 鬧鐘 MUSIC 響鈴中:喇叭的 state(playing / idle / paused …),空字串 = 查不到
inline std::string g_spk_state;
inline volatile bool g_spk_state_ready = false;

inline volatile int g_os_remaining = -1;   // OpenSky X-Rate-Limit-Remaining(-1=未知)
inline bool g_want_rl = false;             // 只在 states 請求期間擷取(bg task 序列執行,無競態;
                                           // 同時在連線的 HA 控制 task 不會收到這個 header)
inline volatile uint32_t g_os_cooldown_until = 0;  // OpenSky 失敗冷卻期限(millis 秒),期間走免費來源
inline volatile int g_last_src = -1;       // 最近一次成功抓取的來源(0..3,-1=尚未成功)
// 免費 v2 來源的 429 退避:冷卻期限(millis 秒)+ 目前的懲罰秒數(成功後歸位)。
// OpenSky 掛掉退到免費來源時,節奏是 poll_interval_alt 的 15 秒,曾把 adsb.lol
// 撞到回 429;繼續用固定間隔撞牆只會讓限速更久才解除,所以收到 429 就指數退避。
inline volatile uint32_t g_v2_cooldown_until[4] = {0, 0, 0, 0};   // 索引對齊 src(0 不用)
inline uint32_t g_v2_penalty_s[4] = {60, 60, 60, 60};
inline uint8_t g_v2_consec_fail[4] = {0, 0, 0, 0};  // 連續失敗數(連不上、5xx、內容壞掉;成功歸零)
// 冷卻原因(狀態列用):0 = 沒有 / 短暫退避,1 = 每日額度用完(回應帶 x-ratelimit-reset),2 = 403 拒絕
inline volatile uint8_t g_v2_why[4] = {0, 0, 0, 0};
inline bool g_want_v2rl = false;          // 只在免費來源 states 請求期間擷取 x-ratelimit-reset
inline volatile int g_v2_rl_reset = -1;   // 額度還要幾秒重置(-1 = 回應沒帶)
// 429 之外,adsb.lol 被限速時更常直接把 TLS 交握切線(st=-1、CONN_EOF)或
// ECONNABORTED —— 不回狀態碼,光認 429 攔不住。連續兩次連線失敗就套同一組
// 指數退避:少打不只少撞牆,Wi-Fi TX 爆發變稀也同時緩解面板抖動(EMI)。

// HTTP body 上限。150KB 太緊:250km 半徑在繁忙空域(英國、日本)的航班清單就會
// 超過,回應被截斷後解析必定失敗。字串配在 PSRAM,384KB 對 8MB PSRAM 綽綽有餘,
// 而且每次成長前都會檢查最大可用區塊,不會因為調高而變得容易 abort。
static const size_t HTTP_MAX_BODY = 384 * 1024;

inline esp_err_t http_evt_cb(esp_http_client_event_t *evt) {
  if (evt->event_id == HTTP_EVENT_ON_HEADER && g_want_rl &&
      strcasecmp(evt->header_key, "X-Rate-Limit-Remaining") == 0)
    g_os_remaining = atoi(evt->header_value);
  // adsb.lol 額度用完回 429 時會帶 x-ratelimit-reset(還要幾秒重置,每 IP 每天 500 次)
  if (evt->event_id == HTTP_EVENT_ON_HEADER && g_want_v2rl &&
      (strcasecmp(evt->header_key, "x-ratelimit-reset") == 0 ||
       strcasecmp(evt->header_key, "ratelimit-reset") == 0))
    g_v2_rl_reset = atoi(evt->header_value);
  return ESP_OK;
}

// 開機到現在幾秒。不可用 millis() / 1000:49.7 天會歸零,冷卻期限與憑證期限記的是絕對時間,
// 歸零後會一直「還沒到」,最久再等 49 天
inline uint32_t up_s() { return (uint32_t) (esp_timer_get_time() / 1000000); }

inline SemaphoreHandle_t mtx() {
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}
inline QueueHandle_t queue() {
  static QueueHandle_t q = xQueueCreate(4, sizeof(Job *));
  return q;
}

// 現在要不要得到 n bytes:真的要一次再還回去(跟 std::string 走同一個配置器)。
// 不可以用 heap_caps_get_largest_free_block():它鎖住 heap 逐塊走完(白牌實測最長 4.6ms),主迴圈剛好
// 也要配置記憶體時會關著中斷等它,RGB 面板每 0.48ms 要補一次的資料就漏掉 → 畫面瞬間位移一下
inline bool can_alloc(size_t n) {
  void *volatile p = malloc(n);   // volatile:不然編譯器會把「要了又還」整個刪掉
  if (p == nullptr) return false;
  free(p);
  return true;
}

// ---- 簡易 HTTP(直接用 esp_http_client,不經 ESPHome 元件)----
inline std::string http_req(const std::string &url, bool post, const std::string &body,
                            const char *ctype, const std::string &bearer, int &status,
                            size_t reserve_hint = 8192, size_t cap = HTTP_MAX_BODY,
                            bool *trunc_out = nullptr) {
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.timeout_ms = 20000;
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 8192;   // OpenSky JWT 很大
  cfg.method = post ? HTTP_METHOD_POST : HTTP_METHOD_GET;
  cfg.event_handler = http_evt_cb;   // 擷取 OpenSky 額度 header(g_want_rl 才動作)
  status = -1;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (c == nullptr) return "";
  if (ctype != nullptr) esp_http_client_set_header(c, "Content-Type", ctype);
  std::string auth;
  if (!bearer.empty()) {
    auth = "Bearer " + bearer;
    esp_http_client_set_header(c, "Authorization", auth.c_str());
  }
  // 記憶體不足時要「這次抓取失敗」,不能變成「整台重開」。
  // C++ 例外是關閉的(CONFIG_COMPILER_CXX_EXCEPTIONS 未設),所以 std::string
  // 配置失敗會丟 bad_alloc → __wrap___cxa_allocate_exception → abort()。
  // 專案裡所有 heap_caps_malloc 都有檢查 null,只有 std::string 這條路徑沒有、
  // 也無法用 try/catch 擋,只能事前確認要得到才動手。
  // (P4 v1.3.0 實機就是這樣無限重開的:回波把記憶體推到尖峰,下一個請求的
  //  128KB reserve 失敗 → abort。)
  if (!can_alloc(reserve_hint + 16384)) {
    ESP_LOGW("radar_bg", "http: skipping %.60s -- no free block of %uKB (%uKB free in total)",
             url.c_str(), (unsigned) ((reserve_hint + 16384) / 1024),
             (unsigned) (heap_caps_get_free_size(MALLOC_CAP_DEFAULT) / 1024));
    esp_http_client_cleanup(c);
    status = -2;              // 呼叫端一律把非 200 視為失敗,會自行退避重試
    return "";
  }
  std::string out;
  out.reserve(reserve_hint);   // >16KB 的配置會進 PSRAM(SPIRAM_USE_MALLOC)
  if (esp_http_client_open(c, body.size()) == ESP_OK) {
    if (!body.empty()) esp_http_client_write(c, body.c_str(), body.size());
    esp_http_client_fetch_headers(c);
    status = esp_http_client_get_status_code(c);
    char buf[2048];
    int n;
    bool truncated = false;
    while ((n = esp_http_client_read(c, buf, sizeof(buf))) > 0) {
      // 成長也會丟例外,所以上限之外再看一次剩餘空間,寧可截斷也不要 abort
      if (out.size() > cap) {
        ESP_LOGW("radar_bg", "http: response over %uKB cap -- %.60s",
                 (unsigned) (cap / 1024), url.c_str());
        truncated = true;
        break;
      }
      if (out.size() + n > out.capacity() && !can_alloc(out.capacity() * 2 + 16384)) {
        ESP_LOGW("radar_bg", "http: truncating at %u bytes -- out of room", (unsigned) out.size());
        truncated = true;
        break;
      }
      out.append(buf, n);
    }
    // 截斷過的 body 一定是壞掉的 JSON。以前直接回傳,呼叫端照樣拿去解析,
    // 結果只看得到一句 `Parse error: IncompleteInput` —— 完全指不出真正的原因
    // (使用者把半徑調到 250km、空域又密,航班清單就超過上限)。現在當成失敗
    // 回報,呼叫端本來就會退避重試,而 log 直接說出是哪個網址、超過多少。
    // trunc_out:呼叫端自己能處理不完整的 body(例如逐筆解析媒體庫),保留讀到的部分
    if (truncated && trunc_out) {
      *trunc_out = true;
    } else if (truncated) {
      status = -3;
      out.clear();
      out.shrink_to_fit();
    }
  }
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  return out;
}

// ---- OpenSky token(task 內部狀態)----
inline std::string t_token;
inline uint32_t t_token_exp = 0;

inline bool ensure_token(const Job &j) {
  if (!t_token.empty() && up_s() < t_token_exp) return true;
  int st = 0;
  std::string b = "grant_type=client_credentials&client_id=" + j.cid +
                  "&client_secret=" + j.sec;
  std::string r = http_req(
      "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token",
      true, b, "application/x-www-form-urlencoded", "", st);
  if (st != 200 || r.empty()) {
    ESP_LOGW("radar_bg", "token failed: %d", st);
    t_token.clear();
    g_auth_fail = true;
    return false;
  }
  bool ok = esphome::json::parse_json(r, [](JsonObject root) -> bool {
    t_token = (const char *) (root["access_token"] | "");
    uint32_t exp = root["expires_in"] | 1800;
    t_token_exp = up_s() + exp - 120;
    return true;
  });
  if (!ok || t_token.empty()) { g_auth_fail = true; return false; }
  ESP_LOGI("radar_bg", "token OK");
  return true;
}

inline bool do_states_opensky(const Job &j) {
  if (!ensure_token(j)) return false;
  float coslat = cosf(j.lat * 3.14159265f / 180.0f);
  float dlat = j.range / 110.574f;
  float dlon = j.range / (111.320f * coslat);
  char url[192];
  snprintf(url, sizeof(url),
           "https://opensky-network.org/api/states/all?lamin=%.4f&lomin=%.4f&lamax=%.4f&lomax=%.4f",
           j.lat - dlat, j.lon - dlon, j.lat + dlat, j.lon + dlon);
  int st = 0;
  g_want_rl = true;
  std::string r = http_req(url, false, "", nullptr, t_token, st, 131072);
  g_want_rl = false;
  if (st == 401) { t_token.clear(); return false; }   // 下一輪重新換發
  if (st != 200 || r.empty()) {
    ESP_LOGW("radar_bg", "states failed: %d (%u bytes)", st, (unsigned) r.size());
    return false;
  }
  std::vector<AcInfo> acs;
  float lat0 = j.lat, lon0 = j.lon;
  const bool whole = esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    JsonArray sts = root["states"].as<JsonArray>();
    if (sts.isNull()) return true;
    for (JsonVariant v : sts) {
      JsonArray a = v.as<JsonArray>();
      if (a.isNull()) continue;
      if (a[8] | false) continue;                 // on_ground
      float alon = a[5] | NAN, alat = a[6] | NAN;
      if (isnan(alon) || isnan(alat)) continue;
      AcInfo ac;
      ac.lat = alat; ac.lon = alon;
      ac.alt = a[7] | 0.0f;
      ac.vel = a[9] | 0.0f;
      ac.trk = a[10] | 0.0f;
      ac.vr  = a[11] | 0.0f;
      ac.lc  = a[4] | 0u;
      ac.sq  = a[14] | "";     // squawk;OpenSky 不提供機型,ty 由 hex 事後查 adsbdb 補
      ac.hex = (uint32_t) strtoul(a[0] | "0", nullptr, 16);   // states[0] = ICAO24
      const char *c = a[1] | "";
      ac.cs = c;
      while (!ac.cs.empty() && ac.cs.back() == ' ') ac.cs.pop_back();
      if (ac.cs.empty()) ac.cs = no_callsign(ac.hex);
      float e = (alon - lon0) * 111.320f * coslat;
      float n = (alat - lat0) * 110.574f;
      ac.dist = sqrtf(e * e + n * n);
      acs.push_back(ac);
    }
    return true;
  });
  if (!whole) {   // 只收到一半(連線中斷):畫面留著上一次的飛機
    ESP_LOGW("radar_bg", "states: incomplete reply (%u bytes), keeping the last one", (unsigned) r.size());
    return false;
  }
  std::sort(acs.begin(), acs.end(),
            [](const AcInfo &a, const AcInfo &b) { return a.dist < b.dist; });
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_result = std::move(acs);
  g_states_ready = true;
  g_last_src = 0;
  xSemaphoreGive(mtx());
  return true;
}

// airplanes.live / adsb.lol / adsb.fi(readsb JSON,免金鑰):回傳英制,這裡換算回公制
// 使 UI/ATC 端與 OpenSky 完全同構;lc 由 now(epoch ms)- seen 還原成 last_contact
inline void v2_cool(int src, uint32_t secs, uint8_t why) {
  g_v2_cooldown_until[src] = up_s() + secs;
  g_v2_why[src] = why;
}

// 依結果記帳冷卻(st = HTTP 狀態;200 但內容空的 / 只有一半傳 V2_BAD_BODY)。
// 冷卻中的來源不發請求(手選來源也一樣),被拒的請求也算額度。
static const int V2_BAD_BODY = -4;
inline void v2_note_status(int src, int st) {
  if (src < 1 || src > 3) return;
  if (st == 429 && g_v2_rl_reset > 0) {
    // 每日額度用完:伺服器說了幾秒後重置,就停到那時(多留 60 秒),不要每隔幾分鐘再撞一次
    uint32_t s = (uint32_t) g_v2_rl_reset;
    if (s > 86400) s = 86400;
    v2_cool(src, s + 60, 1);
    ESP_LOGW("radar_bg", "v2 states(src %d) rate limited -- quota resets in %us, pausing until then",
             src, (unsigned) s);
  } else if (st == 429 || st == 403) {
    // 沒說何時重置的 429,或 403(airplanes.live 自 2026-08-13 起一律拒絕):
    // 指數退避 60→120→…→600s(封頂);403 另外標記,狀態列會說明
    v2_cool(src, g_v2_penalty_s[src], st == 403 ? 2 : 0);
    ESP_LOGW("radar_bg", "v2 states(src %d) %s -- backing off %us", src,
             st == 403 ? "refused (403)" : "rate limited", (unsigned) g_v2_penalty_s[src]);
    g_v2_penalty_s[src] = std::min<uint32_t>(g_v2_penalty_s[src] * 2, 600);
  } else if (st == 200) {
    g_v2_penalty_s[src] = 60;   // 成功就歸位,下次從最短退避開始
    g_v2_consec_fail[src] = 0;
    g_v2_why[src] = 0;
  }
  if (st != 200 && st != 429 && st != 403 && ++g_v2_consec_fail[src] >= 2) {
    // 其他失敗(連不上、5xx、200 但內容壞掉)連續兩次也退避:伺服器切線式限速不會給 429。
    // 手選的來源一退避,do_states 就改抓 adsb.fi
    v2_cool(src, g_v2_penalty_s[src], 0);
    ESP_LOGW("radar_bg", "v2 states(src %d) failed x%u (%d) -- backing off %us",
             src, (unsigned) g_v2_consec_fail[src], st, (unsigned) g_v2_penalty_s[src]);
    if (g_v2_consec_fail[src] > 200) g_v2_consec_fail[src] = 200;   // uint8_t 繞回 0 會多凍住一輪
    g_v2_penalty_s[src] = std::min<uint32_t>(g_v2_penalty_s[src] * 2, 600);
  }
}

// 狀態列用:這個來源因每日額度或 403 還要停幾秒(短暫退避回 0,不打擾畫面)
inline uint32_t v2_hold_left(int src) {
  if (src < 1 || src > 3 || g_v2_why[src] == 0) return 0;
  const uint32_t now = up_s(), until = g_v2_cooldown_until[src];
  return now < until ? until - now : 0;
}

// 抓一個免費來源的整區飛機(航班與補機型共用)。空字串 = 失敗,st = HTTP 狀態
inline std::string v2_fetch(const Job &j, int src, int &st) {
  float r_nm = j.range / 1.852f;
  if (r_nm > 250.0f) r_nm = 250.0f;   // v2 API 半徑上限 250 nm(463 km)
  char url[160];
  if (src == 3)   // v3 的格式才跟另外兩家相同(ac[] + now 毫秒);v2 是 aircraft[] + 秒
    snprintf(url, sizeof(url), "https://opendata.adsb.fi/api/v3/lat/%.4f/lon/%.4f/dist/%.0f",
             j.lat, j.lon, r_nm);
  else
    snprintf(url, sizeof(url), "https://%s/v2/point/%.4f/%.4f/%.0f",
             src == 2 ? "api.adsb.lol" : "api.airplanes.live", j.lat, j.lon, r_nm);
  st = 0;
  g_v2_rl_reset = -1;
  g_want_v2rl = true;
  std::string r = http_req(url, false, "", nullptr, "", st, 131072);
  g_want_v2rl = false;
  if (st == 200 && !r.empty()) return r;
  v2_note_status(src, st == 200 ? V2_BAD_BODY : st);
  ESP_LOGW("radar_bg", "v2 states(src %d) failed: %d (%u bytes)", src, st, (unsigned) r.size());
  return "";
}

inline bool do_states_v2(const Job &j, int src) {
  if (up_s() < g_v2_cooldown_until[src]) return false;   // 冷卻中:手選來源也不發請求
  int st = 0;
  std::string r = v2_fetch(j, src, st);
  if (r.empty()) return false;
  std::vector<AcInfo> acs;
  float lat0 = j.lat, lon0 = j.lon;
  float coslat = cosf(j.lat * 3.14159265f / 180.0f);
  const bool whole = esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    uint32_t now_s = (uint32_t) ((root["now"] | 0.0) / 1000.0);
    JsonArray arr = root["ac"].as<JsonArray>();
    if (arr.isNull()) return true;
    for (JsonVariant v : arr) {
      JsonObject a = v.as<JsonObject>();
      if (a.isNull()) continue;
      if (a["alt_baro"].is<const char *>()) continue;   // "ground" = 地面,跳過
      float alat = a["lat"] | NAN, alon = a["lon"] | NAN;
      if (isnan(alat) || isnan(alon)) continue;
      AcInfo ac;
      ac.lat = alat; ac.lon = alon;
      ac.alt = (a["alt_baro"] | 0.0f) * 0.3048f;    // ft → m
      ac.vel = (a["gs"] | 0.0f) * 0.514444f;        // kt → m/s
      ac.trk = a["track"] | 0.0f;
      ac.vr  = (a["baro_rate"] | 0.0f) * 0.00508f;  // ft/min → m/s
      float seen = a["seen"] | 0.0f;
      ac.lc = now_s > (uint32_t) seen ? now_s - (uint32_t) seen : 0;
      ac.sq = a["squawk"] | "";
      ac.ty = a["t"] | "";     // ICAO 機型代碼
      ac.reg = a["r"] | "";    // 註冊號
      ac.desc = a["desc"] | "";
      ac.cat = a["category"] | "";
      ac.hex = (uint32_t) strtoul(a["hex"] | "0", nullptr, 16);
      const char *c = a["flight"] | "";
      ac.cs = c;
      while (!ac.cs.empty() && ac.cs.back() == ' ') ac.cs.pop_back();
      if (ac.cs.empty()) ac.cs = no_callsign(ac.hex);
      float e = (alon - lon0) * 111.320f * coslat;
      float n = (alat - lat0) * 110.574f;
      ac.dist = sqrtf(e * e + n * n);
      acs.push_back(ac);
    }
    return true;
  });
  v2_note_status(src, whole ? 200 : V2_BAD_BODY);
  if (!whole) {   // 只收到一半(連線中斷):畫面留著上一次的飛機
    ESP_LOGW("radar_bg", "states: incomplete reply (%u bytes), keeping the last one", (unsigned) r.size());
    return false;
  }
  std::sort(acs.begin(), acs.end(),
            [](const AcInfo &a, const AcInfo &b) { return a.dist < b.dist; });
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_result = std::move(acs);
  g_states_ready = true;
  g_last_src = src;
  xSemaphoreGive(mtx());
  return true;
}

inline void do_states(const Job &j) {
  if (j.src >= 1 && j.src <= 3) {
    if (do_states_v2(j, j.src)) return;
    // 手選的來源退避中(額度用完、403、連續失敗兩次,不管哪一種):改抓 adsb.fi(沒有每日上限),
    // 恢復後自動切回。以前只認前兩種,adsb.lol 直接斷線時飛機就一直停在舊位置(#18)
    if (j.src != 3 && up_s() < g_v2_cooldown_until[j.src]) do_states_v2(j, 3);
    return;
  }
  // OpenSky 主線:冷卻中直接走免費來源;失敗設 10 分鐘冷卻,到期自動回試
  uint32_t now = up_s();
  if (now >= g_os_cooldown_until) {
    if (do_states_opensky(j)) { g_os_cooldown_until = 0; return; }
    g_os_cooldown_until = now + 600;
    ESP_LOGW("radar_bg", "opensky failed, fallback to free sources for 600s");
  }
  // adsb.lol 先試,adsb.fi 次之,airplanes.live 墊底:最後這家自 2026-08-13 起關閉公開 API,
  // 對所有人一律 403(不是我們被封)。原本的順序等於每一輪都先浪費一次必定失敗
  // 的 TLS 連線,才輪到真正能用的來源 —— 也讓 adsb.lol 更容易撞到它的速率限制。
  // 保留它當最後順位:如果哪天恢復開放,不必改碼就會自己回來。
  // 429 冷卻中的來源直接跳過,不發請求(退避由 do_states_v2 記帳)。
  if (do_states_v2(j, 2)) return;
  if (do_states_v2(j, 3)) return;
  do_states_v2(j, 1);
}

// ---- 起訖站查詢 ----
// 先查 VRS standing data(每天更新的靜態檔,CC0),沒有這班才問 adsbdb:adsbdb 的航線有些是舊的
//(#31 回報;2026-12-26 比對 31 架,4 架不同,其中至少 2 架是 adsbdb 錯)。
// rt = "KHH-KIX",有中停時列到三站 "ORD-ANC-TPE"。回傳 1 = 查到,0 = 查無資料,-1 = 網路 / 限流,之後再試
inline int lookup_route(const std::string &cs, std::string &rt) {
  bool plain = cs.size() > 2;                       // 呼號要放進網址:只收英數字
  for (char c : cs) if (!isalnum((unsigned char) c)) plain = false;
  if (!plain) return 0;
  int st = 0;
  std::string r = http_req("https://vrs-standing-data.adsb.lol/routes/" + cs.substr(0, 2) + "/" + cs + ".json",
                           false, "", nullptr, "", st);
  bool vrs_ok = st == 404;                          // 404 = 確定沒有這班
  if (st == 200 && !r.empty()) {
    vrs_ok = esphome::json::parse_json(r, [&](JsonObject root) -> bool {
      JsonArray ap = root["_airports"];
      const size_t n = ap.size();
      if (n < 2) return true;
      std::string s;
      for (size_t i = 0; i < n; i++) {
        if (n > 3 && i != 0 && i != n - 1) continue;   // 四站以上只留頭尾,標籤放不下
        const char *c = ap[i]["iata"] | "";
        if (c[0] == 0) return true;                    // 有機場沒有 IATA 代碼:交給 adsbdb
        if (!s.empty()) s += "-";
        s += c;
      }
      rt = s;
      return true;
    });
    if (!rt.empty()) return 1;
  }
  r = http_req("https://api.adsbdb.com/v0/callsign/" + cs, false, "", nullptr, "", st);
  if (st == 200 && !r.empty()) {
    const bool whole = esphome::json::parse_json(r, [&](JsonObject root) -> bool {
      JsonObject fr = root["response"]["flightroute"];
      if (!fr.isNull()) {
        const char *o = fr["origin"]["iata_code"] | "";
        const char *d = fr["destination"]["iata_code"] | "";
        if (o[0] != 0 && d[0] != 0) rt = std::string(o) + "-" + d;
      }
      return true;
    });
    if (!whole) return -1;
  } else if (st != 200 && st != 404) {
    return -1;
  }
  if (rt.empty() && !vrs_ok) return -1;              // adsbdb 沒有、VRS 又沒連上:不能說「查無資料」
  return rt.empty() ? 0 : 1;
}

// 右欄 / strip 顯示的文字:"KHH-KIX" → "ROUTE  KHH - KIX";空字串或 "-" = 查無資料
inline std::string route_text(const std::string &r) {
  if (r.size() < 3) return "ROUTE N/A";
  std::string t = "ROUTE  ";
  for (char c : r) { if (c == '-') t += " - "; else t += c; }
  return t;
}

// ---- 全機隊起訖站快取(ATC ROUTE 標籤行)----
// callsign → "KHH-KIX";"" = 查詢中,"-" = 查無資料(不再重查)。
// 與 g_route 同一把 mtx 保護;背景 task 逐架查 lookup_route(),查過即快取。
inline std::map<std::string, std::string> g_rcache;
inline std::map<std::string, uint32_t> g_rretry;     // 連不上的那幾班:幾秒(up_s)之後才再查,不要每幀重問

inline void do_route(const Job &j) {                 // 使用者選中的那一架
  std::string r;
  const int res = lookup_route(j.callsign, r);
  xSemaphoreTake(mtx(), portMAX_DELAY);
  if (res >= 0) g_rcache[j.callsign] = res ? r : std::string("-");
  g_route = route_text(r);
  g_route_ready = true;
  xSemaphoreGive(mtx());
}

inline void do_route_cache(const Job &j) {
  std::string rt;
  const int res = lookup_route(j.callsign, rt);
  xSemaphoreTake(mtx(), portMAX_DELAY);
  if (res < 0) {                                     // 網路 / 限流:不寫入快取,5 分鐘後重試
    g_rcache.erase(j.callsign);
    if (g_rretry.size() > 120) g_rretry.clear();
    g_rretry[j.callsign] = up_s() + 300;
  } else g_rcache[j.callsign] = res ? rt : std::string("-");
  xSemaphoreGive(mtx());
}

// ---- 機型快取(OpenSky 用;ICAO24 → 機型代碼 / 註冊號 / 全名)----
// readsb 來源(airplanes.live / adsb.lol)本來就給 t/r/desc,這條路只給 OpenSky 走:
// OpenSky 的 states 只有 ICAO24,機型要另外查 adsbdb(查航線用的同一個免金鑰 API)。
// done=false 表示「查詢中」,用來去重;done=true 而 ty 空 = 查無資料,不再重查。
struct AcMeta { std::string ty, reg, desc; bool done = false; };
inline std::map<uint32_t, AcMeta> g_tcache;

inline void do_type_cache(const Job &j) {
  int st = 0;
  std::string r = http_req("https://api.adsbdb.com/v0/aircraft/" + j.callsign,
                           false, "", nullptr, "", st);
  AcMeta m;
  m.done = true;
  if (st == 200 && !r.empty()) {
    esphome::json::parse_json(r, [&](JsonObject root) -> bool {
      JsonObject a = root["response"]["aircraft"];
      if (a.isNull()) return true;
      m.ty  = a["icao_type"] | "";      // 4 碼 ICAO 代碼,正是 ac_spec_find() 要的
      m.reg = a["registration"] | "";
      std::string mfr = a["manufacturer"] | "";
      std::string mdl = a["type"] | "";
      m.desc = mfr.empty() ? mdl : (mdl.empty() ? mfr : mfr + " " + mdl);
      for (char &c : m.desc) c = toupper((unsigned char) c);   // 面板其餘欄位都是大寫
      return true;
    });
  } else if (st != 200 && st != 404) {
    // 非 404 的失敗(網路/限流)不寫入快取,之後重試
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_tcache.erase((uint32_t) strtoul(j.callsign.c_str(), nullptr, 16));
    xSemaphoreGive(mtx());
    return;
  }
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_tcache[(uint32_t) strtoul(j.callsign.c_str(), nullptr, 16)] = m;
  xSemaphoreGive(mtx());
}

// ---- 整區機型表(OpenSky 用)----
// OpenSky 不給機型,一架一架查 adsbdb 會撞限流。改成向 adsb.fi 問一次同一區,用 ICAO24 對回去:
// 2027-01-01 實測高雄 7 架對到 6 架、瑞士 75 架對到 64 架。adsb.fi 的上限是每秒 1 次,這裡最快 5 分鐘一次,
// 而且畫面上的飛機都認得時不問。只記在 PSRAM(28 KB),重開機再問一次就有。
struct AreaType { uint32_t hex; char ty[5], cat[3], reg[12], desc[32]; };
static const int AREA_N = 500;                 // 倫敦 250 km 內約 140 架在天上(元旦早上),繁忙時再多幾倍
static const uint32_t AREA_EVERY_S = 300;
inline AreaType *g_area = nullptr;             // 以 mtx() 保護;依 hex 排序(二分搜尋,主迴圈一次要查幾百架)
inline int g_area_n = 0;
inline volatile bool g_area_ready = false;     // 剛更新過:主迴圈把目前這批補上
inline uint32_t g_area_last = 0;               // 以下只有主迴圈碰:上次排隊的時間與範圍
inline float g_area_lat = NAN, g_area_lon = NAN, g_area_range = 0;

inline bool area_less(const AreaType &a, const AreaType &b) { return a.hex < b.hex; }
inline const AreaType *area_find(const AreaType *t, int n, uint32_t hex) {
  AreaType k;
  k.hex = hex;
  const AreaType *e = t + n, *p = std::lower_bound(t, e, k, area_less);
  return p != e && p->hex == hex ? p : nullptr;
}

// 補上空著的欄位。呼叫端已持有 mtx()
inline void area_fill(uint32_t hex, std::string &ty, std::string &reg, std::string &desc, std::string &cat) {
  const AreaType *a = hex != 0 && g_area != nullptr ? area_find(g_area, g_area_n, hex) : nullptr;
  if (a == nullptr) return;
  if (ty.empty()) ty = a->ty;
  if (reg.empty()) reg = a->reg;
  if (desc.empty()) desc = a->desc;
  if (cat.empty()) cat = a->cat;
}

inline void do_area_types(const Job &j) {
  if (up_s() < g_v2_cooldown_until[3]) return;      // adsb.fi 退避中:不發請求
  int st = 0;
  std::string r = v2_fetch(j, 3, st);
  if (r.empty()) return;
  AreaType *nu = (AreaType *) heap_caps_calloc(AREA_N, sizeof(AreaType), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!nu) return;
  int n = 0;
  const bool whole = esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    for (JsonVariant v : root["ac"].as<JsonArray>()) {
      if (n >= AREA_N) break;
      const char *ty = v["t"] | "", *cat = v["category"] | "";
      const uint32_t hex = (uint32_t) strtoul(v["hex"] | "0", nullptr, 16);   // "~xxxxxx" 不是 ICAO24 → 0
      if (hex == 0 || (ty[0] == 0 && cat[0] == 0) || v["alt_baro"].is<const char *>()) continue;   // 地面的不顯示
      AreaType &a = nu[n++];
      a.hex = hex;
      snprintf(a.ty, sizeof(a.ty), "%s", ty);
      snprintf(a.cat, sizeof(a.cat), "%s", cat);
      snprintf(a.reg, sizeof(a.reg), "%s", v["r"] | "");
      snprintf(a.desc, sizeof(a.desc), "%s", v["desc"] | "");
    }
    return true;
  });
  v2_note_status(3, whole ? 200 : V2_BAD_BODY);
  if (!whole) { heap_caps_free(nu); return; }
  const int got = n;
  std::sort(nu, nu + got, area_less);
  for (int i = 0; i < g_area_n && n < AREA_N; i++)     // 這次沒出現的舊資料也留著(g_area 只有這條 task 會改)
    if (area_find(nu, got, g_area[i].hex) == nullptr) nu[n++] = g_area[i];
  std::sort(nu, nu + n, area_less);
  xSemaphoreTake(mtx(), portMAX_DELAY);
  AreaType *old = g_area;
  g_area = nu;
  g_area_n = n;
  g_area_ready = true;
  xSemaphoreGive(mtx());
  heap_caps_free(old);
  ESP_LOGI("radar_bg", "types from adsb.fi: %d aircraft, %d known", got, n);
}

// #18 東亞/東南亞的氣溫改用 4 模型平均。Open-Meteo 在這區的預設(best_match)多半退回全球
// 模型(ECMWF 9 km、日韓是 JMA),晴朗無風的夜晚偏冷 1–2°C。2025-12~2026-02 歷史比對:香港九龍
// MAE 1.22 → 0.86°C,台北/東京/首爾約好 15%;但歐美有 2–3 km 區域模型的地方平均反而變差
// (倫敦/柏林/紐約 +36~56%),所以只在這個框裡做。邊界是看 14 個城市定的經驗值,雪梨刻意排除。
inline bool wx_blend_region(float lat, float lon) {
  return lon >= 90.0f && lon <= 150.0f && lat >= -11.0f && lat <= 50.0f;
}

// 4 個模型目前 15 分鐘時段的氣溫平均;至少 3 個有值才算,否則回 NAN(呼叫端沿用 best_match)。
// 回應約 560 bytes;n = 有值的模型數(log 用)。
inline float wx_blend_temp(float lat, float lon, int &n) {
  char url[320];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&minutely_15=temperature_2m&models=ecmwf_ifs,icon_seamless,gfs_seamless,meteofrance_seamless"
           "&forecast_minutely_15=1&timezone=GMT",
           lat, lon);
  int st = 0;
  std::string r = http_req(url, false, "", nullptr, "", st);
  n = 0;
  if (st != 200 || r.empty()) {
    ESP_LOGW("radar_bg", "weather blend failed: %d", st);
    return NAN;
  }
  float sum = 0;
  esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    JsonObject m = root["minutely_15"];
    if (m.isNull()) return true;
    for (JsonPair kv : m) {   // 鍵是 temperature_2m_<模型>,值是只有一格的陣列;模型缺值時是 null
      if (strncmp(kv.key().c_str(), "temperature_2m_", 15) != 0) continue;
      float t = kv.value()[0] | NAN;
      if (!isnan(t)) { sum += t; n++; }
    }
    return true;
  });
  return n >= 3 ? sum / n : NAN;
}

// Open-Meteo 目前天氣(免金鑰、開源資料)→ g_wx
inline void do_weather(const Job &j) {
  char url[256];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,wind_speed_10m,wind_direction_10m,pressure_msl"
           "&timezone=auto",
           j.lat, j.lon);
  int st = 0;
  std::string r = http_req(url, false, "", nullptr, "", st);
  if (st != 200 || r.empty()) {
    ESP_LOGW("radar_bg", "weather failed: %d", st);
    g_wx_retry = true;
    return;
  }
  WxInfo w{};
  bool got = false;
  std::string tz;
  esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    // 時區:IANA 名稱查得到就用完整 POSIX(含日光節約規則);查不到退回目前的
    // UTC 偏移組固定時區,日光節約切換後要等下一次天氣更新(≤10 分鐘)才跟上
    const char *name = root["timezone"] | "";
    const char *px = tzdb::lookup(name);
    if (px) {
      tz = px;
    } else if (!root["utc_offset_seconds"].isNull()) {
      int off = root["utc_offset_seconds"] | 0;
      int a = abs(off) / 60;
      char b[24];   // POSIX 的正負號與 UTC 偏移相反:UTC-5 寫成 <-0500>5:00
      snprintf(b, sizeof(b), "<%c%02d%02d>%s%d:%02d", off < 0 ? '-' : '+', a / 60, a % 60,
               off < 0 ? "" : "-", a / 60, a % 60);
      tz = b;
    }
    if (!tz.empty()) ESP_LOGI("radar_bg", "timezone %s -> %s", name, tz.c_str());
    JsonObject cur = root["current"];
    if (cur.isNull()) return true;
    w.temp = cur["temperature_2m"] | NAN;
    w.hum  = cur["relative_humidity_2m"] | NAN;
    w.wspd = cur["wind_speed_10m"] | NAN;
    w.wdir = cur["wind_direction_10m"] | NAN;
    w.pres = cur["pressure_msl"] | NAN;
    got = !isnan(w.temp);
    return true;
  });
  if (!tz.empty()) {
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_tz_new = tz;
    g_tz_ready = true;
    xSemaphoreGive(mtx());
  }
  if (!got) { ESP_LOGW("radar_bg", "weather parse fail"); return; }
  // #18 亞洲區:氣溫換成 4 模型平均,濕度/風/氣壓/時區仍來自上面的 current。先算好再發佈,
  // 畫面不會在兩個值之間跳;第二個請求失敗就沿用 best_match,也不觸發重抓(g_wx_retry)。
  if (wx_blend_region(j.lat, j.lon)) {
    int n = 0;
    float b = wx_blend_temp(j.lat, j.lon, n);
    ESP_LOGI("radar_bg", "weather blend %d/4 %.1f (default %.1f)", n, b, w.temp);
    if (!isnan(b)) w.temp = b;
  }
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_wx = w;
  g_wx_valid = true;
  g_wx_ready = true;
  xSemaphoreGive(mtx());
}

// 用 HA REST /api/template 列出所有 media_player(j.cid=HA URL、j.sec=長期 token)
inline void do_speakers(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  // Jinja 模板在 HA 端渲染,回應為純文字:每行 entity_id|friendly_name
  std::string body =
      "{\"template\":\"{% for e in states.media_player %}"
      "{{ e.entity_id }}|{{ e.name }}\\n{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  ESP_LOGI("radar_bg", "speakers http %d (%u bytes)", st, (unsigned) r.size());
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_spk_status = st;
  g_speakers = (st == 200) ? r : "";
  g_speakers_ready = true;
  xSemaphoreGive(mtx());
}

// ---- 鬧鐘 SCAN:HA 媒體庫(PLAN_ALARM.md)--------------------------------
// JSON 字串值的跳脫(請求 body 用)
inline std::string json_q(const std::string &v) {
  std::string o = "\"";
  for (unsigned char c : v) {
    if (c == '"' || c == '\\') { o += '\\'; o += (char) c; }
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += (char) c;
  }
  return o + "\"";
}

// 要放進 HA 模板的名稱只收 entity_id 的字元:json_q() 不處理單引號,別的字元能夾帶模板指令
inline bool ent_ok(const std::string &id) {
  if (id.empty() || id.size() > 255 || id.find('.') == std::string::npos) return false;
  for (unsigned char c : id) if (!(isalnum(c) || c == '_' || c == '.')) return false;
  return true;
}

// 從 s[p](開頭的引號)讀一個 JSON 字串值,p 移到結尾引號之後;不完整回 false
inline bool json_read_str(const std::string &s, size_t &p, std::string &out) {
  if (p >= s.size() || s[p] != '"') return false;
  for (p++; p < s.size();) {
    char c = s[p++];
    if (c == '"') return true;
    if (c != '\\') { out += c; continue; }
    if (p >= s.size()) return false;
    char e = s[p++];
    if (e == 'n') out += '\n';
    else if (e == 't') out += '\t';
    else if (e == 'u') {
      if (p + 4 > s.size()) return false;
      unsigned cp = (unsigned) strtoul(s.substr(p, 4).c_str(), nullptr, 16);
      p += 4;
      if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= s.size() && s[p] == '\\' && s[p + 1] == 'u') {
        unsigned lo = (unsigned) strtoul(s.substr(p + 2, 4).c_str(), nullptr, 16);   // 代理對
        p += 6;
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
      }
      if (cp < 0x80) out += (char) cp;
      else if (cp < 0x800) { out += (char) (0xC0 | (cp >> 6)); out += (char) (0x80 | (cp & 0x3F)); }
      else if (cp < 0x10000) {
        out += (char) (0xE0 | (cp >> 12)); out += (char) (0x80 | ((cp >> 6) & 0x3F));
        out += (char) (0x80 | (cp & 0x3F));
      } else {
        out += (char) (0xF0 | (cp >> 18)); out += (char) (0x80 | ((cp >> 12) & 0x3F));
        out += (char) (0x80 | ((cp >> 6) & 0x3F)); out += (char) (0x80 | (cp & 0x3F));
      }
    } else out += e;   // \" \\ \/ 以及其餘
  }
  return false;
}

// POST /api/services/media_player/browse_media?return_response(只回傳資料的動作,一定要帶這個參數)
// 回應 {"changed_states":[],"service_response":{"<喇叭>":{"title":…,"children":[{…},{…}]}}}。
// 讀到 BROWSE_CAP 就停:body 不完整,所以不整包解析,而是逐一找出完整的 children 物件、各自解析。
inline void do_browse(const Job &j) {
  std::string spk, cid, ctype;
  {
    size_t a = j.callsign.find('\n');
    size_t b = a == std::string::npos ? a : j.callsign.find('\n', a + 1);
    spk = j.callsign.substr(0, a);
    if (a != std::string::npos) cid = j.callsign.substr(a + 1, b == std::string::npos ? b : b - a - 1);
    if (b != std::string::npos) ctype = j.callsign.substr(b + 1);
  }
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/services/media_player/browse_media?return_response";
  std::string body = "{\"entity_id\":" + json_q(spk);
  if (!cid.empty()) body += ",\"media_content_id\":" + json_q(cid);
  if (!ctype.empty()) body += ",\"media_content_type\":" + json_q(ctype);
  body += "}";
  int st = 0;
  bool trunc = false;
  std::string r = http_req(url, true, body, "application/json", j.sec, st, 16384, BROWSE_CAP, &trunc);

  std::vector<MediaItem> items;
  std::string title;
  int total = 0;
  size_t sr = st == 200 ? r.find("\"service_response\"") : std::string::npos;
  if (sr != std::string::npos) {
    size_t tp = r.find("\"title\"", sr);   // BrowseMedia.as_dict 第一個欄位就是 title
    if (tp != std::string::npos) {
      tp = r.find('"', r.find(':', tp + 7));
      if (tp != std::string::npos) json_read_str(r, tp, title);
    }
    size_t p = r.find("\"children\"", sr);
    if (p != std::string::npos) p = r.find('[', p);
    if (p != std::string::npos) {
      const size_t n = r.size();
      for (p++;;) {
        while (p < n && (r[p] == ' ' || r[p] == ',' || r[p] == '\n' || r[p] == '\r' || r[p] == '\t')) p++;
        if (p >= n) { trunc = true; break; }
        if (r[p] != '{') break;   // ']' = 這層讀完
        size_t q = p;
        int depth = 0;
        bool str = false, esc = false, done = false;
        for (; q < n; q++) {
          char c = r[q];
          if (str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') str = false;
          } else if (c == '"') str = true;
          else if (c == '{') depth++;
          else if (c == '}' && --depth == 0) { done = true; break; }
        }
        if (!done) { trunc = true; break; }   // 最後一筆被 BROWSE_CAP 切斷
        total++;
        if (items.size() < BROWSE_MAX) {
          MediaItem it;
          esphome::json::parse_json((const uint8_t *) r.data() + p, q - p + 1, [&](JsonObject o) -> bool {
            it.title = (const char *) (o["title"] | "");
            it.cls = (const char *) (o["media_class"] | "");
            it.id = (const char *) (o["media_content_id"] | "");
            it.type = (const char *) (o["media_content_type"] | "");
            it.play = o["can_play"] | false;
            it.expand = o["can_expand"] | false;
            return true;
          });
          items.push_back(std::move(it));
        }
        p = q + 1;
      }
    }
  }
  int more = trunc ? -1 : total - (int) items.size();
  ESP_LOGI("radar_bg", "browse %s [%s] http %d: %s, %d items%s (%u bytes)%s%s%s%s", spk.c_str(),
           cid.empty() ? "root" : cid.c_str(), st, title.c_str(), (int) items.size(),
           more < 0 ? " +more (cut)" : more > 0 ? " +more" : "", (unsigned) r.size(),
           items.size() > 0 ? " | " : "", items.size() > 0 ? items[0].title.c_str() : "",
           items.size() > 1 ? " | " : "", items.size() > 1 ? items[1].title.c_str() : "");
  r.clear();
  r.shrink_to_fit();
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_browse = std::move(items);
  g_browse_title = title;
  g_browse_req = cid;
  g_browse_more = more;
  g_browse_status = st;
  g_browse_ready = true;
  xSemaphoreGive(mtx());
}

// 鬧鐘 VOICE 的 TTS 引擎清單(同 do_speakers,模板在 HA 端渲染)
inline void do_tts_list(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string body =
      "{\"template\":\"{% for e in states.tts %}"
      "{{ e.entity_id }}|{{ e.name | replace('|','/') }}\\n{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  ESP_LOGI("radar_bg", "tts engines http %d (%u bytes)", st, (unsigned) r.size());
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_tts_status = st;
  g_tts_list = (st == 200) ? r : "";
  g_tts_ready = true;
  xSemaphoreGive(mtx());
}

// 鬧鐘 MUSIC:喇叭還在不在播(模板 states('<entity>'))
inline void do_spk_state(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string body = "{\"template\":" + json_q("{{ states('" + j.callsign + "') }}") + "}";
  int st = 0;
  std::string r;
  if (ent_ok(j.callsign)) r = http_req(url, true, body, "application/json", j.sec, st, 1024);
  while (!r.empty() && (r.back() == '\n' || r.back() == ' ')) r.pop_back();
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_spk_state = (st == 200) ? r : "";
  g_spk_state_ready = true;
  xSemaphoreGive(mtx());
}

// #24 HA 感測器清單:模板在 HA 端過濾(有單位、數值是數字),依名稱排序最多 400 個(裝置端分頁顯示)
inline void do_ha_list(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string body =
      "{\"template\":\"{% set ns = namespace(n=0) %}"
      "{% for e in states.sensor | sort(attribute='name') %}"
      "{% if ns.n < 400 and e.state | is_number and e.attributes.unit_of_measurement is defined %}"
      "{% set ns.n = ns.n + 1 %}"
      "{{ e.entity_id }}|{{ e.name | replace('|','/') }}|{{ e.attributes.unit_of_measurement }}|{{ e.state }}|{{ e.attributes.device_class | default('') }}\\n"
      "{% endif %}{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  ESP_LOGI("radar_bg", "ha list http %d (%u bytes)", st, (unsigned) r.size());
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_ha_list_status = st;
  g_ha_list = (st == 200) ? r : "";
  g_ha_list_ready = true;
  xSemaphoreGive(mtx());
}

// #24 選定的 HA 感測器數值(最多 4 個,一次請求)
inline void do_ha_vals(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string ids;   // 'a','b' —— entity_id 只含 [a-z0-9_.],呼叫端已過濾
  size_t p = 0;
  while (p <= j.callsign.size()) {
    size_t q = j.callsign.find(',', p);
    if (q == std::string::npos) q = j.callsign.size();
    const std::string e = j.callsign.substr(p, q - p);
    if (ent_ok(e)) { if (!ids.empty()) ids += ","; ids += "'" + e + "'"; }
    p = q + 1;
  }
  if (ids.empty()) return;
  std::string body =
      "{\"template\":\"{% for i in [" + ids + "] %}"
      "{{ i }}|{{ (state_attr(i,'friendly_name') or i) | replace('|','/') }}|"
      "{{ state_attr(i,'unit_of_measurement') or '' }}|{{ states(i) }}\\n{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  if (st != 200) ESP_LOGW("radar_bg", "ha vals http %d", st);
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_ha_vals = (st == 200) ? r : "";
  g_ha_vals_ready = (st == 200);
  xSemaphoreGive(mtx());
}

// 時鐘頁 CTRL:可控制的實體全部列出,最多 400 個;每行 id|name|state。開關 / 自動化動輒上百個,
// 排在後面(各組內依名稱),超過上限時才不會擠掉燈、窗簾、空調、風扇
inline void do_ctl_list(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string body =
      "{\"template\":\"{% set ns = namespace(n=0) %}"
      "{% for e in (((states.light | list) + (states.cover | list) + (states.climate | list) + (states.fan | list))"
      " | sort(attribute='name') | list)"
      " + ((states.script | list) | sort(attribute='name') | list)"
      " + ((states.automation | list) | sort(attribute='name') | list)"
      " + ((states.switch | list) | sort(attribute='name') | list) %}"
      "{% if ns.n < 400 %}{% set ns.n = ns.n + 1 %}"
      "{{ e.entity_id }}|{{ e.name | replace('|','/') }}|{{ e.state }}\\n"
      "{% endif %}{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  ESP_LOGI("radar_bg", "ctl list http %d (%u bytes)", st, (unsigned) r.size());
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_ctl_list_status = st;
  g_ctl_list = (st == 200) ? r : "";
  g_ctl_list_ready = true;
  xSemaphoreGive(mtx());
}

// 時鐘頁 CTRL:選定實體(最多 6 個)的狀態與控制需要的屬性,每行一筆、欄位順序見 ctrl::apply。
// 巨集 a():沒有的屬性輸出空字串,清單(hvac_modes 等)用逗號接起來,字串裡的 | 換掉。
inline void do_ctl_states(const Job &j) {
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/template";
  std::string ids;   // 'a','b' —— entity_id 只含 [a-z0-9_.],呼叫端已過濾
  size_t p = 0;
  while (p <= j.callsign.size()) {
    size_t q = j.callsign.find(',', p);
    if (q == std::string::npos) q = j.callsign.size();
    const std::string e = j.callsign.substr(p, q - p);
    if (ent_ok(e)) { if (!ids.empty()) ids += ","; ids += "'" + e + "'"; }
    p = q + 1;
  }
  if (ids.empty()) return;
  std::string body =
      "{\"template\":\"{% macro a(i,k) %}{% set v = state_attr(i,k) %}"
      "{% if v is none %}{% elif v is string %}{{ v | replace('|','/') }}"
      "{% elif v is iterable %}{{ v | join(',') }}{% else %}{{ v }}{% endif %}{% endmacro %}"
      "{% for i in [" + ids + "] %}"
      "{{ i }}|{{ (state_attr(i,'friendly_name') or i) | replace('|','/') }}|{{ states(i) }}|"
      "{{ a(i,'brightness') }}|{{ a(i,'current_position') }}|{{ a(i,'current_temperature') }}|"
      "{{ a(i,'temperature') }}|{{ a(i,'hvac_modes') }}|{{ a(i,'min_temp') }}|{{ a(i,'max_temp') }}|"
      "{{ a(i,'target_temp_step') }}|{{ a(i,'percentage') }}|{{ a(i,'percentage_step') }}|"
      "{{ a(i,'oscillating') }}|{{ a(i,'supported_features') }}|{{ a(i,'supported_color_modes') }}|"
      "{{ a(i,'color_temp_kelvin') }}|{{ a(i,'min_color_temp_kelvin') }}|{{ a(i,'max_color_temp_kelvin') }}|"
      "{{ (state_attr(i,'effect_list') or []) | join(';') | replace('|','/') }}|{{ a(i,'effect') }}\\n"
      "{% endfor %}\"}";
  int st = 0;
  std::string r = http_req(url, true, body, "application/json", j.sec, st);
  if (st != 200) ESP_LOGW("radar_bg", "ctl states http %d", st);
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_ctl_states = (st == 200) ? r : "";
  g_ctl_states_ready = (st == 200);
  xSemaphoreGive(mtx());
}

// 時鐘頁 CTRL:POST /api/services/<domain>/<service>(body 由主迴圈組好,entity_id 已驗證)
inline void do_ctl_call(const Job &j) {
  size_t nl = j.callsign.find('\n');
  if (nl == std::string::npos) return;
  std::string url = j.cid;
  while (!url.empty() && url.back() == '/') url.pop_back();
  url += "/api/services/" + j.callsign.substr(0, nl);
  int st = 0;
  const uint32_t t0 = millis();
  const int slot = j.src / 1000;
  if (slot >= 0 && slot < CTL_SLOTS) {
    g_ctl_run_ms[slot] = t0;
    g_ctl_run_src[slot] = j.src;
  }
  http_req(url, true, j.callsign.substr(nl + 1), "application/json", j.sec, st);
  ESP_LOGI("radar_bg", "ctl call %s http %d (queued %u ms, took %u ms)", j.callsign.substr(0, nl).c_str(), st,
           (unsigned) (t0 - j.t_q), (unsigned) (millis() - t0));
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_ctl_calls.emplace_back(j.src, st);
  g_ctl_calls_ready = true;
  xSemaphoreGive(mtx());
}

// ---- pngle 解碼 context:tile 像素解出來就直接寫進回波幀 ----
// 原本先把整塊 tile 解進 512x512 RGBA 暫存(1MB PSRAM)再逐格取樣。改成事先算好
// 「tile 第 tx 欄 / 第 ty 列覆蓋哪幾個回波格」,解碼回呼查表直接寫,省掉暫存;
// 每格取的仍是格中心落到的那個 tile 像素(最近鄰),結果跟原本取樣一致。
struct PngCtx {
  int w, h;
  const int16_t *xlo, *xhi, *ylo, *yhi;   // tile 欄/列 → 回波格範圍 [lo,hi],lo>hi=不覆蓋
  EchoFrame *f;
};

inline void png_on_draw(pngle_t *p, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        const uint8_t rgba[4]) {
  if (rgba[3] < 32) return;   // 無降雨=透明
  PngCtx *c = (PngCtx *) pngle_get_user_data(p);
  lv_color_t col = lv_color_make(rgba[0], rgba[1], rgba[2]);
  for (uint32_t yy = y; yy < y + h && (int) yy < c->h; yy++) {
    for (int ey = c->ylo[yy]; ey <= c->yhi[yy]; ey++) {
      int dy = ey * ECHO_DS + ECHO_DS / 2 - RADAR_CX;
      uint8_t *orow = c->f->px() + (size_t) ey * ECHO_N * 3;
      for (uint32_t xx = x; xx < x + w && (int) xx < c->w; xx++) {
        for (int ex = c->xlo[xx]; ex <= c->xhi[xx]; ex++) {
          int dx = ex * ECHO_DS + ECHO_DS / 2 - RADAR_CX;
          if (dx * dx + dy * dy > RADAR_R * RADAR_R) continue;   // 圓外(留透明)
          uint8_t *op = orow + (size_t) ex * 3;
          op[0] = col.full & 0xFF;
          op[1] = (col.full >> 8) & 0xFF;
          op[2] = rgba[3];
          if (ex < c->f->x0[ey]) c->f->x0[ey] = (int16_t) ex;   // 這列有降雨的左右界,
          if (ex > c->f->x1[ey]) c->f->x1[ey] = (int16_t) ex;   // 供底圖混合跳過空白區
        }
      }
    }
  }
}

// 單一軸向的對照表:回波第 e 格(取格中心的畫布像素)落在 tile t 的第幾欄/列,
// 反過來記成每欄/列覆蓋的回波格範圍。座標單調,所以每欄/列對到的是連續一段。
inline void echo_axis_map(int16_t *lo, int16_t *hi, int n, int t, float b,
                          float tile_km, float kmpp) {
  for (int k = 0; k < n; k++) { lo[k] = INT16_MAX; hi[k] = -1; }
  const float inv_tile = 1.0f / tile_km;
  for (int e = 0; e < ECHO_N; e++) {
    float km = b * tile_km + (float) (e * ECHO_DS + ECHO_DS / 2 - RADAR_CX) * kmpp;
    if ((int) floorf(km * inv_tile) != t) continue;
    int k = (int) ((km - (float) t * tile_km) * inv_tile * (float) n);
    if (k < 0 || k >= n) continue;
    if (e < lo[k]) lo[k] = (int16_t) e;
    if (e > hi[k]) hi[k] = (int16_t) e;
  }
}

// 下載單一 tile PNG → pngle 邊解碼邊寫進這一幀對應的回波格
// 回波格 3 bytes:[color_lo][color_hi][alpha](= LVGL TRUE_COLOR_ALPHA 16bpp)
// map:4*tw 個 int16 的對照表空間(tw == th)
inline bool echo_composite_tile(EchoFrame *f, const std::string &url, int16_t *map, int tw, int th,
                                int i, int j, float bx, float by,
                                float tile_km, float range) {
  int st = 0;
  std::string png = http_req(url, false, "", nullptr, "", st, 32768);
  if (st != 200 || png.empty()) { ESP_LOGW("radar_bg", "tile http %d", st); return false; }
  const float kmpp = 2.0f * range / (float) RADAR_CANVAS;
  PngCtx ctx = { tw, th, map, map + tw, map + 2 * tw, map + 3 * tw, f };
  echo_axis_map(map, map + tw, tw, i, bx, tile_km, kmpp);
  echo_axis_map(map + 2 * tw, map + 3 * tw, th, j, by, tile_km, kmpp);
  pngle_t *p = pngle_new();
  if (!p) return false;
  pngle_set_user_data(p, &ctx);
  pngle_set_draw_callback(p, png_on_draw);
  int fed = pngle_feed(p, png.data(), png.size());
  pngle_destroy(p);
  if (fed < 0) ESP_LOGW("radar_bg", "png decode err");
  return fed >= 0;
}

// RainViewer:抓最新圖層 → 2x2 拼磚,全程背景下載+解碼+合成
// 回波每塊圖之間的空檔(分散 PSRAM / 網路壓力):期間佇列裡有別的工作就先做,不要讓航班、點選的
// 起訖站、天氣乾等(白牌實測:開機那次回波佔住通道 23 秒,天氣排了 23 秒)。又來一個回波請求就丟掉、
// 記 g_echo_retry,這一幀做完主迴圈再重排。
inline void run_main(Job *j);
inline void serve_while_waiting(uint32_t ms) {
  const uint32_t end = millis() + ms;
  for (;;) {
    const int32_t left = (int32_t) (end - millis());
    if (left <= 0) return;
    Job *j = nullptr;
    if (xQueueReceive(queue(), &j, pdMS_TO_TICKS(left)) != pdTRUE || j == nullptr) continue;
    if (j->type == 3) {
      delete j;
      g_echo_retry = true;
      continue;
    }
    run_main(j);
  }
}

inline void do_echo(const Job &j) {
  int st = 0;
  std::string r = http_req("https://api.rainviewer.com/public/weather-maps.json",
                           false, "", nullptr, "", st);
  if (st != 200 || r.empty()) { ESP_LOGW("radar_bg", "rainviewer meta %d", st); g_echo_retry = true; return; }
  std::string host, path;
  esphome::json::parse_json(r, [&](JsonObject root) -> bool {
    host = (const char *) (root["host"] | "");
    JsonArray past = root["radar"]["past"].as<JsonArray>();
    if (!past.isNull() && past.size() > 0)
      path = (const char *) (past[past.size() - 1]["path"] | "");
    return true;
  });
  if (host.empty() || path.empty()) { g_echo_retry = true; return; }
  float latr = j.lat * 3.14159265f / 180.0f;
  int zbest = -1; float tkm = 0;
  for (int z = 7; z >= 2; z--) {
    float tile_km = 40075.017f * cosf(latr) / (float) (1 << z);
    if (tile_km >= 2.0f * j.range) { zbest = z; tkm = tile_km; break; }
  }
  if (zbest < 0) { ESP_LOGW("radar_bg", "range too large"); return; }
  float n = (float) (1 << zbest);
  float xf = (j.lon + 180.0f) / 360.0f * n;
  float yf = (1.0f - asinhf(tanf(latr)) / 3.14159265f) / 2.0f * n;
  long x0 = (long) floorf(xf - 0.5f);
  long y0 = (long) floorf(yf - 0.5f);
  float bx = xf - x0, by = yf - y0;

  const int TW = 512, TH = 512;
  static int16_t *map = nullptr;               // tile → 回波格對照表,4KB
  if (!map) map = (int16_t *) heap_caps_malloc((size_t) TW * 4 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  EchoFrame *f = echo_new(j.lat, j.lon, j.range);
  bool ok = f != nullptr && map != nullptr;
  if (!ok) ESP_LOGE("radar_bg", "echo buf alloc fail");
  const long nt = 1L << zbest;
  for (int k = 0; ok && k < 4; k++) {
    const long tx = ((x0 + k % 2) % nt + nt) % nt, ty = y0 + k / 2;   // 換日線附近:x 繞回另一邊
    if (ty < 0 || ty >= nt) continue;                                 // 南北極以外沒有圖
    char url[200];
    snprintf(url, sizeof(url), "%s%s/512/%d/%ld/%ld/2/1_1.png",
             host.c_str(), path.c_str(), zbest, tx, ty);
    ok = echo_composite_tile(f, url, map, TW, TH, k % 2, k / 2, bx, by, tkm, j.range);
    if (ok && k < 3) serve_while_waiting(2500);   // 每塊間隔,分散 PSRAM/網路壓力(空檔先做別的工作)
  }
  static uint8_t fails = 0;
  if (!ok) {                                   // 缺一塊就整幀不要:畫面留著上一幀,30 秒、1 分…最長 8 分鐘後重抓
    heap_caps_free(f);
    g_echo_wait = 30000u << std::min<int>(fails, 4);
    if (fails < 4) fails++;
    g_echo_retry = true;
    return;
  }
  fails = 0;
  g_echo_wait = 5000;
  xSemaphoreTake(mtx(), portMAX_DELAY);
  std::swap(f, g_echo_next);                   // 上一幀主迴圈還沒取走的話,換回來釋放掉
  g_echo_ready = true;
  xSemaphoreGive(mtx());
  heap_caps_free(f);
  ESP_LOGI("radar_bg", "echo frame ready z=%d tile=%.0fkm", zbest, tkm);
}

// 主迴圈:把抓好的一幀換上(回傳 true = 要重建底圖)
inline bool echo_take() {
  if (!g_echo_ready) return false;
  xSemaphoreTake(mtx(), portMAX_DELAY);
  EchoFrame *f = g_echo_next;
  g_echo_next = nullptr;
  g_echo_ready = false;
  xSemaphoreGive(mtx());
  if (f == nullptr) return false;
  heap_caps_free(g_echo);
  g_echo = f;
  return true;
}

// ---- 地圖圖磚下載(job 8)-------------------------------------------------
// 圖磚在 flight-radar-maps 這個 repo,由 GitHub Pages 供應,10 度一格。
// 詳見 PLAN_MAPTILES.md 與該 repo 的 README。
inline const char MAPS_BASE[] = "https://delphicchen.github.io/flight-radar-maps/v1";

inline volatile bool g_maps_ready = false;   // true=分割區有新地圖待主迴圈載入
inline volatile bool g_maps_busy = false;
inline volatile bool g_maps_partial = false;   // 隨 g_maps_ready:有格子沒抓到,主迴圈不記成功 key、稍後補抓
inline volatile bool g_maps_retry = false;     // 一格都沒抓到:主迴圈 1 分鐘後重試,不等 5 分鐘(#23)
// 給 UI 顯示進度用。分母只用「格數」而不是位元組總量 —— 每格大小不一、海上的格
// 子甚至不存在(404),總量要全部抓完才知道。先發 HEAD 問大小會讓請求數翻倍,
// 為了一個進度條不划算。格數則是一開始就算得出來的,不會出現假進度。
inline volatile int g_maps_progress = 0;     // 已成功寫入的圖磚數
inline volatile int g_maps_total = 0;        // 這一輪要抓的格數
inline volatile uint32_t g_maps_bytes = 0;   // 累計已寫入的位元組

// 半徑決定細節層:容差是照「約一個雷達像素」算的,所以半徑越小要越細的那一層。
inline int maps_level_for(float range_km) {
  if (range_km > 250.0f) return 1;
  if (range_km > 100.0f) return 2;
  return 3;
}

inline std::string maps_cell_name(int lat0, int lon0) {
  char b[8];
  snprintf(b, sizeof(b), "%c%02d%c%03d", lat0 >= 0 ? 'N' : 'S', abs(lat0),
           lon0 >= 0 ? 'E' : 'W', abs(lon0));
  return std::string(b);
}

inline int floor10(float v) {
  int f = (int) floorf(v / 10.0f) * 10;
  return f;
}

inline void do_maps(const Job &j) {
  g_maps_busy = true;
  g_maps_progress = 0;
  g_maps_total = 0;
  g_maps_bytes = 0;
  const int level = maps_level_for(j.range);
  const esp_partition_t *part = maptiles::partition();
  if (!part) {
    ESP_LOGE("radar_bg", "maps: no partition -- reflash over USB for the new table");
    g_maps_busy = false;
    return;
  }

  // 需要涵蓋的格子:以半徑換成度數往外擴,再對齊 10 度網格。
  // 經度每度的公里數隨緯度縮短,高緯度同樣的半徑會橫跨更多格。
  const float coslat = fmaxf(cosf(j.lat * 3.14159265f / 180.0f), 0.05f);
  const float dlat = j.range / 110.574f;
  const float dlon = j.range / (111.320f * coslat);
  std::vector<std::pair<int, int>> cells;
  for (int la = floor10(j.lat - dlat); la <= floor10(j.lat + dlat); la += 10)
    for (int lo = floor10(j.lon - dlon); lo <= floor10(j.lon + dlon); lo += 10) {
      if (la < -80 || la >= 80) continue;                  // 產生器不出極區
      int wlo = lo;
      while (wlo < -180) wlo += 360;                       // 跨換日線時繞回
      while (wlo >= 180) wlo -= 360;
      cells.push_back({la, wlo});
      if (cells.size() >= 12) break;                       // 保險上限
    }

  g_maps_total = (int) cells.size();
  // 分割區等第一格確定抓到、驗證過才抹(下面的迴圈):斷線或伺服器壞掉時,原本的地圖還在
  size_t at = 0;
  int n = 0, http_fail = 0;   // http_fail:逾時/非 200/驗證不過 —— 404(海上)不算
  for (auto &c : cells) {
    std::string url = std::string(MAPS_BASE) + "/L" + std::to_string(level) + "/" +
                      maps_cell_name(c.first, c.second) + ".bin";
    int status = -1;
    std::string blob = http_req(url, false, "", nullptr, "", status, 40000);
    if (status == 404) continue;      // 海上的格子沒有檔案,是正常狀況不是錯誤
    if (status != 200) { http_fail++; continue; }
    // 三道關卡缺一不可。GitHub Pages 的 404 會回一頁 9KB 的 HTML,只看「有沒有
    // 拿到位元組」的話就會把網頁當成地圖寫進 flash。
    if (!maptiles::validate((const uint8_t *) blob.data(), blob.size())) {
      ESP_LOGW("radar_bg", "maps: %s failed validation (%d bytes)",
               url.c_str(), (int) blob.size());
      http_fail++;
      continue;
    }
    if (at + blob.size() + sizeof(maptiles::StoreHeader) > part->size) break;
    if (n == 0 && !maptiles::store_begin(part, j.lat, j.lon, (uint16_t) j.range, (uint8_t) level,
                                         part->size - sizeof(maptiles::StoreHeader))) {
      ESP_LOGE("radar_bg", "maps: erase/begin failed");
      g_maps_busy = false;
      return;
    }
    if (!maptiles::store_append(part, at, blob.data(), blob.size())) {
      ESP_LOGE("radar_bg", "maps: flash write failed");
      g_maps_busy = false;
      return;                          // complete 旗標沒補上,開機會當成沒地圖
    }
    at += blob.size();
    n++;
    g_maps_progress = n;
    g_maps_bytes = (uint32_t) at;
  }

  if (n == 0) {
    // 一格都沒拿到:分割區沒動過,舊地圖還在,下次連上網再重試。
    ESP_LOGW("radar_bg", "maps: nothing downloaded (%d http failures)", http_fail);
    if (http_fail > 0) g_maps_retry = true;
    g_maps_busy = false;
    return;
  }
  if (!maptiles::store_finalize(part, (uint8_t) n, (uint32_t) at, http_fail > 0)) {
    ESP_LOGE("radar_bg", "maps: finalize failed");
    g_maps_busy = false;
    return;
  }
  ESP_LOGI("radar_bg", "maps: stored %d tiles (%u bytes) L%d for %.3f,%.3f r=%.0fkm%s",
           n, (unsigned) at, level, j.lat, j.lon, j.range,
           http_fail > 0 ? " -- PARTIAL, will retry" : "");
  xSemaphoreTake(mtx(), portMAX_DELAY);
  g_maps_partial = http_fail > 0;
  g_maps_ready = true;
  xSemaphoreGive(mtx());
  g_maps_busy = false;
}

// ---- 量測:每條背景通道約每 60 秒印一行各類工作的次數、排隊與執行時間(平均 / 最長 ms)
//      與佇列滿被丟掉的次數,例:lane main 61s: t1:4 w0/2 r812/1203 t6:15 w2300/6100 r640/980 d3
//      (t = Job 種類,w = 排隊,r = 執行,d = 丟掉,stk = stack 最少剩幾 bytes)。查「點了多久才有反應」、決定佇列深度用。
struct JobStat {
  uint16_t n;
  uint32_t w_sum, w_max, r_sum, r_max;
};
struct LaneStat {
  const char *name;
  uint32_t since;
  JobStat s[18];
  volatile uint16_t drop[18];   // 主迴圈寫(佇列滿)、背景 task 印完歸零;差一兩次無妨
};
inline LaneStat g_lane_main{"main", 0, {}, {}};
inline LaneStat g_lane_ha{"ha", 0, {}, {}};
inline LaneStat g_lane_ctl[2] = {{"ctl0", 0, {}, {}}, {"ctl1", 0, {}, {}}};

inline void stat_add(LaneStat &L, const Job &j, uint32_t t0, uint32_t t1) {
  if (j.type <= 0 || j.type >= 17) return;
  JobStat &x = L.s[j.type];
  const uint32_t w = j.t_q ? t0 - j.t_q : 0, r = t1 - t0;
  x.n++;
  x.w_sum += w;
  x.r_sum += r;
  if (w > x.w_max) x.w_max = w;
  if (r > x.r_max) x.r_max = r;
  if (L.since == 0) L.since = t0;
  if (t1 - L.since < 60000) return;
  char b[480];
  int n = 0;
  for (int t = 1; t < 18 && n < (int) sizeof(b) - 56; t++) {
    const JobStat &y = L.s[t];
    if (y.n)
      n += snprintf(b + n, sizeof(b) - n, " t%d:%u w%u/%u r%u/%u", t, (unsigned) y.n, (unsigned) (y.w_sum / y.n),
                    (unsigned) y.w_max, (unsigned) (y.r_sum / y.n), (unsigned) y.r_max);
    if (L.drop[t]) n += snprintf(b + n, sizeof(b) - n, " d%d:%u", t, (unsigned) L.drop[t]);
  }
  // stk = 這條 task 開機以來 stack 最少剩多少 bytes(回波空檔裡會巢狀跑別的工作,盯著它)
  ESP_LOGI("radar_bg", "lane %s %us:%s stk%u", L.name, (unsigned) ((t1 - L.since) / 1000), b,
           (unsigned) uxTaskGetStackHighWaterMark(nullptr));
  memset(L.s, 0, sizeof(L.s));
  for (auto &d : L.drop) d = 0;
  L.since = t1;
}

// 主通道:航班、起訖站 / 機型、回波、天氣、底圖(多半是網際網路上的 TLS 下載)。
// run_main 也會在回波的空檔裡被叫(serve_while_waiting),那時的回波執行時間含這些工作。
inline void run_main(Job *j) {
  const uint32_t t0 = millis();
  if (j->type == 1) do_states(*j);
  else if (j->type == 2) do_route(*j);
  else if (j->type == 6) do_route_cache(*j);
  else if (j->type == 7) do_type_cache(*j);
  else if (j->type == 3) do_echo(*j);
  else if (j->type == 4) do_weather(*j);
  else if (j->type == 8) do_maps(*j);
  else if (j->type == 17) do_area_types(*j);
  stat_add(g_lane_main, *j, t0, millis());
  delete j;
}

inline void task_fn(void *arg) {
  for (;;) {
    Job *j = nullptr;
    if (xQueueReceive(queue(), &j, portMAX_DELAY) == pdTRUE && j != nullptr) run_main(j);
  }
}

inline void ensure_task() {
  static bool created = false;
  if (!created) {
    created = true;
    // 釘 core 0(與 WiFi 同核),避開 core 1 的主迴圈/LVGL 與 RGB 面板 bounce buffer ISR。
    // #22/#23 量測:放 core 1 時每次抓資料(TLS/解析)讓 ISR 晚 ~1ms → 畫面瞬間跳動。
    // 作法同 theqkash/esp32flight(flight_task 釘 core 0)。
    xTaskCreatePinnedToCore(task_fn, "radar_fetch", 12288, nullptr, 1, nullptr, 0);
  }
}

// Home Assistant 的工作(喇叭 / 感測器 / 控制實體清單、感測器數值、控制狀態與服務呼叫、媒體庫、TTS、
// 喇叭狀態)走自己的佇列與 task:以前跟航班 / 回波 / 底圖共用上面那條,控制指令插隊也得等手上那件
// (TLS 下載,一件可能好幾秒)做完,回讀狀態、SCAN 排在後面還常因佇列滿被丟掉 → 點了燈好幾秒才動、
// 開機頭 20 秒 SCAN 等很久。HA 多半在區網,一件約 0.1 秒。
// stack 放 PSRAM(ESP-IDF 5.5 的 WithCaps),不吃 1024 板吃緊的內部 RAM;只做 HTTP,不碰 flash。
inline QueueHandle_t ha_queue() {
  static QueueHandle_t q = xQueueCreate(8, sizeof(Job *));
  return q;
}

inline void ha_task_fn(void *arg) {
  for (;;) {
    Job *j = nullptr;
    if (xQueueReceive(ha_queue(), &j, portMAX_DELAY) == pdTRUE && j != nullptr) {
      const uint32_t t0 = millis();
      if (j->type == 5) do_speakers(*j);
      else if (j->type == 9) do_ha_list(*j);
      else if (j->type == 10) do_ha_vals(*j);
      else if (j->type == 11) do_ctl_list(*j);
      else if (j->type == 12) do_ctl_states(*j);
      else if (j->type == 13) do_ctl_call(*j);   // 平常走控制通道;只有控制通道開不起來時才會到這
      else if (j->type == 14) do_browse(*j);
      else if (j->type == 15) do_tts_list(*j);
      else if (j->type == 16) do_spk_state(*j);
      stat_add(g_lane_ha, *j, t0, millis());
      delete j;
    }
  }
}

inline void ensure_ha_task() {
  static bool created = false;
  if (!created) {
    created = true;
    // 優先權比 radar_fetch 高一級:兩條同時有事做時先送 HA(大部分時間都在等網路,不搶 CPU)
    if (xTaskCreatePinnedToCoreWithCaps(ha_task_fn, "ha", 12288, nullptr, 2, nullptr, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
      xTaskCreatePinnedToCore(ha_task_fn, "ha", 8192, nullptr, 2, nullptr, 0);
  }
}

// 控制指令(Job 13)另外兩條通道:HA 執行服務要等裝置做完才回,雲端整合的燈 / 風扇實測 2 秒多。
// 跟 HA 通道擠一條時,那 2 秒裡感測器數值、回讀狀態、別格的指令全都在等;兩條並行 → 點燈接著點窗簾,
// 兩個指令同時送。同一格的指令由 ctrl::tick() 等上一個回來才送,先後順序不會反。
inline QueueHandle_t ctl_queue() {
  static QueueHandle_t q = xQueueCreate(8, sizeof(Job *));
  return q;
}

inline void ctl_task_fn(void *arg) {
  LaneStat &L = g_lane_ctl[(int) (intptr_t) arg];
  for (;;) {
    Job *j = nullptr;
    if (xQueueReceive(ctl_queue(), &j, portMAX_DELAY) == pdTRUE && j != nullptr) {
      const uint32_t t0 = millis();
      do_ctl_call(*j);
      stat_add(L, *j, t0, millis());
      delete j;
    }
  }
}

// 兩條都開不起來(PSRAM 不夠)回 false,控制指令改走 HA 通道
inline bool ensure_ctl_tasks() {
  static int n = -1;
  if (n < 0) {
    n = 0;
    static const char *const NAME[2] = {"ctl0", "ctl1"};
    for (int k = 0; k < 2; k++)   // 只做 HTTP,一件 stack 用不到 5KB;放 PSRAM,不吃內部 RAM
      if (xTaskCreatePinnedToCoreWithCaps(ctl_task_fn, NAME[k], 8192, (void *) (intptr_t) k, 2, nullptr, 0,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS)
        n++;
  }
  return n > 0;
}

// 排工作:記下排入時間(量測用);佇列滿回 false 並記一筆 drop。front = 插到最前面(使用者剛點的)
inline bool q_put(QueueHandle_t q, LaneStat &L, Job *j, bool front) {
  j->t_q = millis();
  if ((front ? xQueueSendToFront(q, &j, 0) : xQueueSend(q, &j, 0)) == pdTRUE) return true;
  if (j->type > 0 && j->type < 18) L.drop[j->type]++;
  return false;
}
inline bool q_main(Job *j, bool front = false) {
  ensure_task();
  return q_put(queue(), g_lane_main, j, front);
}
inline bool q_ha(Job *j, bool front = false) {
  ensure_ha_task();
  return q_put(ha_queue(), g_lane_ha, j, front);
}

inline void request_states(const std::string &cid, const std::string &sec,
                           float lat, float lon, float range, int src) {
  ensure_task();
  Job *j = new Job{1, cid, sec, "", lat, lon, range, src};
  if (!q_main(j)) delete j;
}

// 有飛機不知道機型時才呼叫。最快 5 分鐘一次;搬家或把範圍放大的話,上次那份蓋不到,1 分鐘後就可以再問
inline void request_area_types(float lat, float lon, float range) {
  const uint32_t now = up_s();
  const bool moved = lat != g_area_lat || lon != g_area_lon || range > g_area_range;
  if (g_area_last != 0 && now - g_area_last < (moved ? 60u : AREA_EVERY_S)) return;
  if (now < g_v2_cooldown_until[3]) return;
  Job *j = new Job{17, "", "", "", lat, lon, range};
  if (!q_main(j)) { delete j; return; }                  // 佇列滿:下一輪航班進來再試
  g_area_last = now ? now : 1;
  g_area_lat = lat; g_area_lon = lon; g_area_range = range;
}

inline void request_echo(float lat, float lon, float range) {
  ensure_task();
  Job *j = new Job{3, "", "", "", lat, lon, range};
  // 佇列深度 4:換比例尺時同時會排 states/maps/天氣,回波常被靜默丟掉 → 記起來讓主迴圈重排
  if (!q_main(j)) { delete j; g_echo_retry = true; }
}

// 回傳 false = 沒排進去(佇列滿)。開機時航班/天氣/回波/時區同時排隊,深度 4
// 常滿;呼叫端不能把這次當成「試過了」,否則要白等 5 分鐘才再送(#23)。
inline bool request_maps(float lat, float lon, float range) {
  if (g_maps_busy) return true;       // 一次只跑一輪,避免重複下載
  ensure_task();
  Job *j = new Job{8, "", "", "", lat, lon, range};
  if (!q_main(j)) { delete j; return false; }
  return true;
}

inline void request_weather(float lat, float lon) {
  ensure_task();
  Job *j = new Job{4, "", "", "", lat, lon, 0};
  if (!q_main(j)) { delete j; g_wx_retry = true; }
}

inline void request_speakers(const std::string &url, const std::string &token) {
  Job *j = new Job{5, url, token, "", 0, 0, 0};
  if (!q_ha(j)) {   // 佇列滿也給 UI 一個結果(-2),不要一直 SCANNING
    delete j;
    ESP_LOGW("radar_bg", "speakers: queue full, dropped");
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_spk_status = -2;
    g_speakers.clear();
    g_speakers_ready = true;
    xSemaphoreGive(mtx());
  }
}

// 鬧鐘 SCAN:瀏覽喇叭 spk 的媒體庫,cid 空 = 最上層。佇列滿也要給 UI 一個結果(不要一直 SCANNING)
inline void request_browse(const std::string &url, const std::string &token, const std::string &spk,
                           const std::string &cid, const std::string &ctype) {
  Job *j = new Job{14, url, token, spk + "\n" + cid + "\n" + ctype, 0, 0, 0};
  if (!q_ha(j)) {
    delete j;
    ESP_LOGW("radar_bg", "browse: queue full, dropped");
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_browse.clear();
    g_browse_title.clear();
    g_browse_req = cid;
    g_browse_more = 0;
    g_browse_status = -2;
    g_browse_ready = true;
    xSemaphoreGive(mtx());
  }
}

inline void request_tts_list(const std::string &url, const std::string &token) {
  Job *j = new Job{15, url, token, "", 0, 0, 0};
  if (!q_ha(j)) {
    delete j;
    ESP_LOGW("radar_bg", "tts list: queue full, dropped");
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_tts_status = -2;
    g_tts_list = "";
    g_tts_ready = true;
    xSemaphoreGive(mtx());
  }
}

inline void request_spk_state(const std::string &url, const std::string &token, const std::string &spk) {
  Job *j = new Job{16, url, token, spk, 0, 0, 0};
  if (!q_ha(j)) delete j;   // 下一輪(15 秒)再查
}

inline void request_ha_list(const std::string &url, const std::string &token) {
  Job *j = new Job{9, url, token, "", 0, 0, 0};
  if (!q_ha(j)) {
    delete j;
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_ha_list_status = -2;   // 佇列滿:讓畫面顯示失敗,不要一直 LOADING
    g_ha_list = "";
    g_ha_list_ready = true;
    xSemaphoreGive(mtx());
  }
}

inline void request_ha_vals(const std::string &url, const std::string &token, const std::string &ids) {
  if (ids.empty()) return;
  Job *j = new Job{10, url, token, ids, 0, 0, 0};
  if (!q_ha(j)) delete j;   // 下一輪(60 秒)再抓
}

inline void request_ctl_list(const std::string &url, const std::string &token) {
  Job *j = new Job{11, url, token, "", 0, 0, 0};
  if (!q_ha(j)) {
    delete j;
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_ctl_list_status = -2;   // 佇列滿:讓畫面顯示失敗,不要一直 LOADING
    g_ctl_list = "";
    g_ctl_list_ready = true;
    xSemaphoreGive(mtx());
  }
}

inline void request_ctl_states(const std::string &url, const std::string &token, const std::string &ids) {
  if (ids.empty()) return;
  Job *j = new Job{12, url, token, ids, 0, 0, 0};
  if (!q_ha(j)) delete j;   // 下一輪(5 秒)再抓
}

// 控制指令排進控制通道(依序,先點先送);佇列滿就回 false,由 ctrl::tick() 下一輪重送。
// 控制通道開不起來時插到 HA 佇列最前面(排在輪詢的狀態前)
inline bool request_ctl_call(const std::string &url, const std::string &token, const std::string &path,
                             const std::string &body, int src) {
  Job *j = new Job{13, url, token, path + "\n" + body, 0, 0, 0, src};
  const bool ok = ensure_ctl_tasks() ? q_put(ctl_queue(), g_lane_ctl[0], j, false) : q_ha(j, true);
  if (!ok) {
    delete j;
    return false;
  }
  return true;
}

// 使用者點選的那一架:插到最前面,不等排在前面的航班 / 回波 / 底圖下載(所有標籤的起訖站照排)
// 標籤已經查過這一架就直接用。佇列滿(標籤的起訖站正在一架一架查)→ 記在 g_route_want,主迴圈每秒重排,
// 不然右欄會一直停在「ROUTE ...」
inline std::string g_route_want;                     // 只有主迴圈用
inline void request_route(const std::string &cs) {
  g_route_want.clear();
  if (cs.empty()) return;
  ensure_task();
  xSemaphoreTake(mtx(), portMAX_DELAY);
  auto it = g_rcache.find(cs);
  const bool hit = it != g_rcache.end() && !it->second.empty();
  if (hit) {
    g_route = route_text(it->second);
    g_route_ready = true;
  }
  xSemaphoreGive(mtx());
  if (hit) return;
  Job *j = new Job{2, "", "", cs, 0, 0, 0};
  if (!q_main(j, true)) { delete j; g_route_want = cs; }
}

// 查起訖站快取;未知就排一次背景查詢。回傳 "" = 還不知道,"-" = 查無資料。
// 佇列滿(深度 4)時清掉「查詢中」標記,下一幀重試,路線會分幾秒陸續補齊。
inline std::string route_cache_get(const std::string &cs) {
  if (cs.empty()) return "";
  ensure_task();
  xSemaphoreTake(mtx(), portMAX_DELAY);
  auto it = g_rcache.find(cs);
  if (it != g_rcache.end()) {
    std::string v = it->second;
    xSemaphoreGive(mtx());
    return v;
  }
  auto rt = g_rretry.find(cs);
  if (rt != g_rretry.end()) {
    if (up_s() < rt->second) { xSemaphoreGive(mtx()); return ""; }
    g_rretry.erase(rt);
  }
  if (g_rcache.size() > 120) g_rcache.clear();   // 防跨日航班累積吃 PSRAM
  g_rcache[cs] = "";                             // 標記查詢中(去重)
  xSemaphoreGive(mtx());
  Job *j = new Job{6, "", "", cs, 0, 0, 0};
  if (!q_main(j)) {
    delete j;
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_rcache.erase(cs);
    xSemaphoreGive(mtx());
  }
  return "";
}

// 查機型快取;未知就排一次背景查詢(只給 OpenSky 用,見 g_tcache)。
// 回傳 true 表示 ty/reg/desc 已填(可能是空字串 = 查無此機),false = 還不知道。
// 只在「使用者選中的那一架」呼叫,不要整個機隊掃 —— adsbdb 是免費 API,
// 一輪十幾架會撞上限流,而規格面板本來也只看得到一架。使用者剛點的,所以插到佇列最前面。
inline bool type_cache_get(uint32_t hex, std::string &ty, std::string &reg,
                           std::string &desc) {
  if (hex == 0) return false;
  ensure_task();
  xSemaphoreTake(mtx(), portMAX_DELAY);
  auto it = g_tcache.find(hex);
  if (it != g_tcache.end()) {
    bool done = it->second.done;
    if (done) { ty = it->second.ty; reg = it->second.reg; desc = it->second.desc; }
    xSemaphoreGive(mtx());
    return done;
  }
  if (g_tcache.size() > 120) g_tcache.clear();   // 同 g_rcache:防長時間累積吃 PSRAM
  g_tcache[hex] = AcMeta{};                      // 標記查詢中(去重)
  xSemaphoreGive(mtx());
  char h[8];
  snprintf(h, sizeof(h), "%06X", (unsigned) hex);
  Job *j = new Job{7, "", "", h, 0, 0, 0};
  if (!q_main(j, true)) {
    delete j;
    xSemaphoreTake(mtx(), portMAX_DELAY);
    g_tcache.erase(hex);   // 佇列滿:下一幀重試
    xSemaphoreGive(mtx());
  }
  return false;
}

// 選中那一架若沒有機型(= OpenSky 來源),用 ICAO24 補查並寫回這一輪的向量。
// 第一次呼叫只是排隊,回來前 ty 維持空字串(徽章仍隱藏),下一次刷新才補上。
inline void type_fill(std::string &ty, std::string &reg, std::string &desc, uint32_t hex) {
  if (!ty.empty() || hex == 0) return;
  std::string t, r, d;
  if (!type_cache_get(hex, t, r, d)) return;
  ty = t;
  if (reg.empty()) reg = r;
  if (desc.empty()) desc = d;
}

// ---- 時區:下拉選單 index → POSIX TZ 字串(供 time.set_timezone 執行期切換)----
// 顯示名清單在 ui/ 的 dropdown options,兩邊 index 必須對齊。
// 新項目一律加在最後:NVS 存的是 index,插隊會讓既有裝置的時區整個錯位。
// TZ_AUTO = 依座標自動(見 g_tz_auto),還沒抓到過就先用 UTC。
#define TZ_AUTO 15
inline const char *tz_posix(int i) {
  if (i == TZ_AUTO) return g_tz_auto.empty() ? "UTC0" : g_tz_auto.c_str();
  static const char *const T[] = {
      "CST-8",                            // 0 Taipei
      "JST-9",                            // 1 Tokyo
      "CST-8",                            // 2 Shanghai
      "HKT-8",                            // 3 Hong Kong
      "KST-9",                            // 4 Seoul
      "ICT-7",                            // 5 Bangkok
      "GMT0BST,M3.5.0/1,M10.5.0",         // 6 London
      "CET-1CEST,M3.5.0,M10.5.0/3",       // 7 Paris
      "CET-1CEST,M3.5.0,M10.5.0/3",       // 8 Berlin
      "EST5EDT,M3.2.0,M11.1.0",           // 9 New York
      "PST8PDT,M3.2.0,M11.1.0",           // 10 Los Angeles
      "UTC0",                             // 11 UTC
      "CST6CDT,M3.2.0,M11.1.0",           // 12 Chicago
      "MST7MDT,M3.2.0,M11.1.0",           // 13 Denver
      "MST7",                             // 14 Phoenix(亞利桑那不實施日光節約)
      // 15 = TZ_AUTO,在上面處理
  };
  const int n = sizeof(T) / sizeof(T[0]);
  return (i >= 0 && i < n) ? T[i] : T[0];
}

}  // namespace radar_bg

// ---- 底圖層:底色+輪廓(快取)+ 預混合回波 + 距離環/十字線 → 單一不透明 canvas ----
// 貴的輪廓重畫(逐段 draw context,~40ms)只在座標/範圍/MAP 開關變更時做並存入快取;
// 平時重建 = memcpy 快取 + 回波混色 + 畫環,~15ms。距離環/十字線內容不變但位於
// map/echo 之上,烤進底圖後每幀連這幾個 widget 的圓弧邊框繪製也省掉。
// alpha 混色只在資料更新時做這一次,之後每幀渲染對這層只剩不透明 blit(省 PSRAM 頻寬)。
// ATC 圖層 bitmask:bit0 空域 / bit1 跑道 / bit2 機場 / bit3 導航點;ATC 模式關閉 = 0
// ATC CONF 的圖層(空域 / 跑道 / 機場 / 導航點)套用到整張地圖,不只 ATC 模式(Discussion #27)。
// atc 參數保留:呼叫端不用改,之後若要「只在 ATC 模式」再接回來。
inline uint8_t atc_layer_mask(bool atc, bool asp, bool rwy, bool apt, bool fix) {
  (void) atc;
  return (uint8_t) ((asp ? 1 : 0) | (rwy ? 2 : 0) | (apt ? 4 : 0) | (fix ? 8 : 0));
}

// 最近一次底圖重建時,半徑內的輪廓點數(-1 = 尚未算過 / MAP 關閉)。輪廓線只在
// 「線段至少一端落在雷達半徑內」才畫:資料載入成功(MAP Nt Np)但 near=0,就代表
// 點全在範圍外 —— 是範圍/圖磚密度的問題,不是繪製 bug。SYS 頁的 MAP 行會顯示。
inline volatile int g_map_near = -1;

// 海岸線段(畫布座標),給 sweep_fx.h 的 coastfx 做「被掃到時亮起、再慢慢暗回底色」。
// 底圖裡的海岸線改用 COAST_FLOOR(餘暉的底色)畫,亮的部分由覆蓋層在上面補畫。
// ang = 線段中點的方位角(0.1° 單位,北 = 0、順時針),依它排序,每幀二分搜尋。
struct CoastSeg { int16_t x1, y1, x2, y2, bx1, by1, bx2, by2; uint16_t ang; };
inline std::vector<CoastSeg> g_coast;
static const uint32_t COAST_FLOOR = 0x7A7248;   // 原色 0xD8C878 的約 55%

// 一段海岸線加進 g_coast:切成每小段不超過 COAST_STEP 像素,每段有自己的方位角。
// 圖資精簡時一段可達幾十像素,不切的話中點進了掃描扇形就整段一起亮,看起來像一長條同時亮起。
// 切細後亮起範圍緊貼扇形;實際要畫的像素量不變,只是多一些範圍檢查(線段在 PSRAM)。
static const int COAST_STEP = RS(8);

// 海岸線(2px)連同兩側各約 1px 的像素位置,每像素 1 位元(PSRAM,跟底圖快取一起更新)。
// 底圖的海岸線只有 55% 亮度,大雨一蓋就看不出陸地形狀(#18);混回波時靠它認出海岸線,改畫原色加暗邊。
// 不能看顏色認:國界 / 縣市界的顏色跟它的反鋸齒邊緣重疊
static constexpr int COAST_PX_STRIDE = (RADAR_CANVAS + 7) / 8;
inline uint8_t *g_coast_px = nullptr;
inline void coast_mark(int x0, int y0, int x1, int y1) {
  if (!g_coast_px) return;
  const int dx = x1 - x0, dy = y1 - y0;
  const bool flat = abs(dx) >= abs(dy);
  const int n = LV_MAX(LV_MAX(abs(dx), abs(dy)), 1);
  for (int k = 0; k <= n; k++) {
    const int cx = x0 + dx * k / n, cy = y0 + dy * k / n;
    for (int w = -2; w <= 1; w++) {   // LVGL 的 2px 線佔中心和它的前一個像素,兩側各再多 1
      const int x = flat ? cx : cx + w, y = flat ? cy + w : cy;
      if (x < 0 || y < 0 || x >= RADAR_CANVAS || y >= RADAR_CANVAS) continue;
      g_coast_px[(size_t) y * COAST_PX_STRIDE + (x >> 3)] |= (uint8_t) (1 << (x & 7));
    }
  }
}

inline void coast_add(int x0, int y0, int x1, int y1) {
  coast_mark(x0, y0, x1, y1);
  int dx = x1 - x0, dy = y1 - y0;
  int n = (int) ceilf(sqrtf((float) (dx * dx + dy * dy)) / COAST_STEP);
  if (n < 1) n = 1;
  int px = x0, py = y0;
  for (int k = 1; k <= n; k++) {
    int qx = x0 + dx * k / n, qy = y0 + dy * k / n;
    float mx = (px + qx) * 0.5f - RADAR_CX, my = RADAR_CX - (py + qy) * 0.5f;
    float deg = atan2f(mx, my) * 57.29578f;
    if (deg < 0) deg += 360.0f;
    CoastSeg c{(int16_t) px, (int16_t) py, (int16_t) qx, (int16_t) qy,
               (int16_t) (LV_MIN(px, qx) - 4), (int16_t) (LV_MIN(py, qy) - 4),   // 亮線 4px 的範圍
               (int16_t) (LV_MAX(px, qx) + 4), (int16_t) (LV_MAX(py, qy) + 4),
               (uint16_t) ((int) (deg * 10.0f) % 3600)};
    g_coast.push_back(c);
    px = qx; py = qy;
  }
}


inline void radar_rebuild_base(lv_obj_t *cv, float lat0, float lon0, float rng,
                               bool map_show, bool echo_show, uint8_t atc_layers) {
  lv_img_dsc_t *img = lv_canvas_get_img(cv);
  if (!img || !img->data) return;

  // 地圖資料以前是 map_data.h 裡的編譯期陣列,現在是 maptiles 從 maps 分割區
  // 載入的 vector。這幾個別名讓底下的繪製迴圈完全不用改寫 —— 那些迴圈很細膩
  // (逐段的範圍裁切、虛線切段),能不動就不動。
  // 取 .data() 是安全的:圖磚只在載入時 append,繪製期間不會再動到 vector。
  const float *const MAP_OUTLINE = maptiles::OUTLINE.data();
  const int MAP_OUTLINE_LEN = (int) maptiles::OUTLINE.size();
  const MapAirport *const AIRPORTS = maptiles::AIRPORTS.data();
  const int AIRPORTS_LEN = (int) maptiles::AIRPORTS.size();
  const MapRunway *const RUNWAYS = maptiles::RUNWAYS.data();
  const int RUNWAYS_LEN = (int) maptiles::RUNWAYS.size();
  const MapFix *const FIXES = maptiles::FIXES.data();
  const int FIXES_LEN = (int) maptiles::FIXES.size();
  const MapAirspace *const AIRSPACES = maptiles::AIRSPACES.data();
  const int AIRSPACES_LEN = (int) maptiles::AIRSPACES.size();
  const float *const AIRSPACE_PTS = maptiles::AIRSPACE_PTS.data();

  const size_t BYTES = (size_t) RADAR_CANVAS * RADAR_CANVAS * sizeof(lv_color_t);
  static uint8_t *cache = nullptr;   // 底色+輪廓快取(PSRAM,416KB)
  if (!cache) cache = (uint8_t *) heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  static float c_lat = NAN, c_lon = NAN, c_rng = NAN;
  static bool c_map = false;
  static uint32_t c_gen = 0;
  // c_gen 不能省:座標/半徑/開關都沒變,但地圖下載完成時資料換了一整套,
  // 沒有它畫面會停在舊的(或空的)底圖,直到使用者剛好去動座標才更新。
  bool fresh = cache && c_lat == lat0 && c_lon == lon0 && c_rng == rng &&
               c_map == map_show && c_gen == maptiles::generation;
  if (fresh) {
    memcpy((void *) img->data, cache, BYTES);
  } else {
    if (!map_show) g_map_near = -1;   // MAP 關掉就別讓 SYS 頁顯示舊的點數
    g_coast.clear();
    if (!g_coast_px)
      g_coast_px = (uint8_t *) heap_caps_malloc((size_t) COAST_PX_STRIDE * RADAR_CANVAS, MALLOC_CAP_SPIRAM);
    if (g_coast_px) memset(g_coast_px, 0, (size_t) COAST_PX_STRIDE * RADAR_CANVAS);
    // 不要用 lv_canvas_fill_bg:它逐像素呼叫 set_px_color + set_px_alpha
    // (570x570 = 324,900 次 x2),每次都重算 offset 再走 lv_memcpy_small。
    // 1024x600 的 RGB 面板 GDMA 同時在吃 PSRAM 頻寬,兩者相撞會慢到每像素
    // ~230us,開機直接被 task watchdog 打死。canvas 是 TRUE_COLOR(無 alpha)
    // 且此處為不透明填滿,可直接對緩衝區做 16-bit 填充(lv_color_fill 在 IRAM)。
    lv_color_fill((lv_color_t *) img->data, lv_color_hex(0x040C08),
                  (uint32_t) RADAR_CANVAS * RADAR_CANVAS);
    lv_obj_invalidate(cv);   // 補回 lv_canvas_fill_bg 原本會做的失效標記
    if (map_show) {
      float coslat = cosf(lat0 * 3.14159265f / 180.0f);
      // 輪廓分層:海岸線最亮、國界次之、州/省界更暗、縣市/郡界最暗,近距離時線
      // 一多才分得出主次(每階約前一階的七成亮度)。分隔符(NAN,kind)的第二個
      // 值帶種類;舊 map_data.h 是 NAN,NAN,讀到 NAN 一律當 0=海岸線,外觀與改版
      // 前完全相同。kind 3 由 make_tiles.py 的 --add-geojson FILE:KIND 產生。
      static const uint32_t MAP_KIND_COLOR[4] = {0xD8C878, 0x9A8B54, 0x685E38, 0x494227};
      lv_draw_line_dsc_t dsc;
      lv_draw_line_dsc_init(&dsc);
      dsc.color = lv_color_hex(COAST_FLOOR);   // 舊格式沒有分隔種類:當海岸線
      dsc.width = 2;                           // 海岸線底色 2px;被掃到時覆蓋層畫成 3px 亮線(sweep_fx.h)
      dsc.opa = LV_OPA_COVER;
      float r2 = rng * rng;
      bool have_prev = false;
      uint8_t cur_kind = 0;   // 舊格式沒有分隔種類:預設海岸線
      lv_point_t prev{0, 0};
      float pd2 = 1e18f;
      int near_pts = 0;
      for (int i = 0; i + 1 < MAP_OUTLINE_LEN; i += 2) {
        float la = MAP_OUTLINE[i], lo = MAP_OUTLINE[i + 1];
        if (isnan(la)) {
          have_prev = false;
          uint8_t kind = isnan(lo) ? 0 : (uint8_t) lo;
          if (kind > 3) kind = 3;
          cur_kind = kind;
          dsc.color = lv_color_hex(kind == 0 ? COAST_FLOOR : MAP_KIND_COLOR[kind]);
          dsc.width = kind == 0 ? 2 : 1;
          continue;
        }
        float e = (lo - lon0) * 111.320f * coslat;
        float n = (la - lat0) * 110.574f;
        float d2 = e * e + n * n;
        if (d2 <= r2) near_pts++;   // 診斷:半徑內的點數(SYS 頁 MAP 行)
        lv_point_t p;
        p.x = (lv_coord_t) (RADAR_CX + e / rng * (float) RADAR_R);
        p.y = (lv_coord_t) (RADAR_CX - n / rng * (float) RADAR_R);
        if (have_prev && (d2 <= r2 || pd2 <= r2)) {
          lv_point_t seg[2] = {prev, p};
          lv_canvas_draw_line(cv, seg, 2, &dsc);
          if (cur_kind == 0) coast_add(prev.x, prev.y, p.x, p.y);
        }
        prev = p;
        pd2 = d2;
        have_prev = true;
      }
      g_map_near = near_pts;
      std::sort(g_coast.begin(), g_coast.end(),
                [](const CoastSeg &a, const CoastSeg &b) { return a.ang < b.ang; });
    }
    if (cache) {
      memcpy(cache, img->data, BYTES);
      c_lat = lat0; c_lon = lon0; c_rng = rng; c_map = map_show;
      c_gen = maptiles::generation;
    }
  }
  // 回波預混合:回波幀為 [color_lo][color_hi][alpha],每格放大成
  // ECHO_DS×ECHO_DS 混進底圖。只走 x0/x1 記下的逐列範圍——降雨通常只佔
  // 畫面一小塊,沒下雨時整張全空,只碰真的有資料的區段。底圖重建每次都做這一步
  // (不進快取),所以省下的是每次的固定成本。
  if (!radar_bg::g_rain)
    radar_bg::g_rain = (uint8_t *) heap_caps_malloc((size_t) radar_bg::RAIN_STRIDE * ECHO_N, MALLOC_CAP_SPIRAM);
  if (radar_bg::g_rain) memset(radar_bg::g_rain, 0, (size_t) radar_bg::RAIN_STRIDE * ECHO_N);
  radar_bg::EchoFrame *const ef = radar_bg::g_echo;
  // 換了地點或比例尺、新的一幀還沒到:舊的位置對不上,先不畫
  if (echo_show && ef != nullptr && ef->lat == lat0 && ef->lon == lon0 && ef->range == rng) {
    const uint16_t eopa = radar_bg::g_echo_opa;   // 使用者設的回波透明度(%)
    lv_color_t *rows = (lv_color_t *) (void *) img->data;
    // 地圖輪廓蓋在回波上(#23:大雨把海岸線整片蓋掉):混色後與快取(底色+輪廓)
    // 逐通道取亮者。暗底色幾乎不影響回波,亮黃輪廓則穿透出來;反鋸齒邊緣較暗,
    // 取亮者不會在雨區留下黑邊。快取配置失敗就維持舊行為。
    const lv_color_t *outl = (map_show && cache) ? (const lv_color_t *) (const void *) cache : nullptr;
    // 海岸線例外:原色蓋上去、兩側壓暗(像地圖的描邊),淺色大雨或深藍小雨上都看得到
    const lv_color_t coast_c = lv_color_hex(0xD8C878), base_c = lv_color_hex(0x040C08);
    const int floor_g = LV_COLOR_GET_G(lv_color_hex(COAST_FLOOR)), base_g = LV_COLOR_GET_G(base_c);
    for (int y = 0; y < RADAR_CANVAS; y++) {
      const int ey = y / ECHO_DS;
      const int xa = ef->x0[ey], xb = ef->x1[ey];
      if (xa > xb) continue;   // 整列無降雨:一次 PSRAM 讀取都不必
      const uint8_t *srow = ef->px() + (size_t) ey * ECHO_N * 3;
      if (radar_bg::g_rain && y % ECHO_DS == 0) {
        uint8_t *mr = radar_bg::g_rain + (size_t) ey * radar_bg::RAIN_STRIDE;
        for (int ex = xa; ex <= xb; ex++)
          if (srow[ex * 3 + 2] >= 8) mr[ex >> 3] |= (uint8_t) (1 << (ex & 7));
      }
      const int x0 = xa * ECHO_DS;
      const int x1 = std::min(xb * ECHO_DS + ECHO_DS - 1, RADAR_CANVAS - 1);
      lv_color_t *dst = rows + (size_t) y * RADAR_CANVAS + x0;
      for (int x = x0; x <= x1; x++, dst++) {
        const uint8_t *sp = srow + (size_t) (x / ECHO_DS) * 3;
        if (sp[2] < 8) continue;   // 區段內的空隙,保留底圖
        lv_color_t fg;
        fg.full = (uint16_t) sp[0] | ((uint16_t) sp[1] << 8);
        lv_color_t m = lv_color_mix(fg, *dst, (lv_opa_t) (sp[2] * eopa / 100));
        if (outl) {
          const lv_color_t o = outl[(size_t) y * RADAR_CANVAS + x];
          if (g_coast_px && (g_coast_px[(size_t) y * COAST_PX_STRIDE + (x >> 3)] >> (x & 7) & 1)) {
            const int cov = (LV_COLOR_GET_G(o) - base_g) * 255 / (floor_g - base_g);   // 線在這一點的覆蓋率(反鋸齒)
            *dst = lv_color_mix(coast_c, lv_color_mix(base_c, m, 150), (lv_opa_t) LV_CLAMP(0, cov, 255));
            continue;
          }
          if (LV_COLOR_GET_R(o) > LV_COLOR_GET_R(m)) LV_COLOR_SET_R(m, LV_COLOR_GET_R(o));
          if (LV_COLOR_GET_G(o) > LV_COLOR_GET_G(m)) LV_COLOR_SET_G(m, LV_COLOR_GET_G(o));
          if (LV_COLOR_GET_B(o) > LV_COLOR_GET_B(m)) LV_COLOR_SET_B(m, LV_COLOR_GET_B(o));
        }
        *dst = m;
      }
    }
  }
  // 十字線與 4 圈距離環:蓋在回波上,顏色/位置與原 widget 版一致
  lv_draw_line_dsc_t xd;
  lv_draw_line_dsc_init(&xd);
  xd.color = lv_color_hex(0x003820);
  xd.width = 1;
  lv_point_t xh[2] = {{0, RADAR_CX}, {RADAR_CANVAS, RADAR_CX}};
  lv_canvas_draw_line(cv, xh, 2, &xd);
  lv_point_t xv[2] = {{RADAR_CX, 0}, {RADAR_CX, RADAR_CANVAS}};
  lv_canvas_draw_line(cv, xv, 2, &xd);
  lv_draw_arc_dsc_t ad;
  lv_draw_arc_dsc_init(&ad);
  ad.color = lv_color_hex(0x006030);
  ad.width = 1;
  const lv_coord_t RINGS[4] = {RADAR_CX, (lv_coord_t)(RADAR_CX*3/4), (lv_coord_t)(RADAR_CX/2), (lv_coord_t)(RADAR_CX/4)};
  for (int k = 0; k < 4; k++)
    lv_canvas_draw_arc(cv, RADAR_CX, RADAR_CX, RINGS[k], 0, 360, &ad);
  // ---- ATC 靜態圖層(僅 ATC 模式,依 bitmask 逐層開關):空域/跑道+延伸線/機場/導航點 ----
  // 跟距離環一樣每次重建時畫、不進快取;重建只在切換或座標變更時發生,成本無感
  if (atc_layers) {
    float coslat = cosf(lat0 * 3.14159265f / 180.0f);
    float r2 = rng * rng;
    auto prj = [&](float la, float lo, float &e, float &n, lv_point_t &p) {
      e = (lo - lon0) * 111.320f * coslat;
      n = (la - lat0) * 110.574f;
      p.x = (lv_coord_t) (RADAR_CX + e / rng * (float) RADAR_R);
      p.y = (lv_coord_t) (RADAR_CX - n / rng * (float) RADAR_R);
    };
    // 空域邊界(最底):TMA/CTA 暗藍、CTR 類亮一階
    if (atc_layers & 1) {
    lv_draw_line_dsc_t asd;
    lv_draw_line_dsc_init(&asd);
    asd.width = 1;
    for (int a = 0; a < AIRSPACES_LEN; a++) {
      const MapAirspace &as = AIRSPACES[a];
      asd.color = lv_color_hex(as.cls == 0 ? 0x3A7A9A : 0x2A5070);
      bool hp = false;
      lv_point_t prev{0, 0};
      float pd2 = 1e18f;
      for (int k = 0; k < as.npts; k++) {
        float e, n;
        lv_point_t p;
        prj(AIRSPACE_PTS[as.off + 2 * k], AIRSPACE_PTS[as.off + 2 * k + 1], e, n, p);
        float d2 = e * e + n * n;
        if (hp && (d2 <= r2 || pd2 <= r2)) {
          lv_point_t s[2] = {prev, p};
          lv_canvas_draw_line(cv, s, 2, &asd);
        }
        prev = p; pd2 = d2; hp = true;
      }
    }
    }
    // 跑道延伸中線(虛線)+ 跑道本體(亮實線)
    if (atc_layers & 2) {
    lv_draw_line_dsc_t exd;
    lv_draw_line_dsc_init(&exd);
    exd.color = lv_color_hex(0x4A7A8A);
    exd.width = 1;
    lv_draw_line_dsc_t rwd;
    lv_draw_line_dsc_init(&rwd);
    rwd.color = lv_color_hex(0xD0E4EE);
    rwd.width = 2;
    for (int i = 0; i < RUNWAYS_LEN; i++) {
      const MapRunway &r = RUNWAYS[i];
      float e1, n1, e2, n2;
      lv_point_t p1, p2, x1, x2;
      prj(r.xlat1, r.xlon1, e1, n1, x1);
      prj(r.xlat2, r.xlon2, e2, n2, x2);
      if (e1 * e1 + n1 * n1 > r2 && e2 * e2 + n2 * n2 > r2) continue;
      // LVGL sw 渲染器的 dash 不支援斜線,延伸中線手動切段畫虛線(5px 畫 4px 空)
      float ddx = (float) (x2.x - x1.x), ddy = (float) (x2.y - x1.y);
      float dl = sqrtf(ddx * ddx + ddy * ddy);
      if (dl >= 2.0f) {
        for (float s = 0; s < dl; s += 9.0f) {
          float t0 = s / dl, t1 = (s + 5.0f) / dl;
          if (t1 > 1.0f) t1 = 1.0f;
          lv_point_t sx[2] = {
              {(lv_coord_t) (x1.x + ddx * t0), (lv_coord_t) (x1.y + ddy * t0)},
              {(lv_coord_t) (x1.x + ddx * t1), (lv_coord_t) (x1.y + ddy * t1)}};
          lv_canvas_draw_line(cv, sx, 2, &exd);
        }
      }
      prj(r.lat1, r.lon1, e1, n1, p1);
      prj(r.lat2, r.lon2, e2, n2, p2);
      lv_point_t sr[2] = {p1, p2};
      lv_canvas_draw_line(cv, sr, 2, &rwd);
    }
    }
    // 導航點:小空心三角 + 名稱(暗色,避免壓過航機)
    if (atc_layers & 8) {
    lv_draw_line_dsc_t fxd;
    lv_draw_line_dsc_init(&fxd);
    fxd.color = lv_color_hex(0x4A7A5A);
    fxd.width = 1;
    lv_draw_label_dsc_t fld;
    lv_draw_label_dsc_init(&fld);
    fld.font = MAP_FONT;
    fld.color = lv_color_hex(0x50805E);
    for (int i = 0; i < FIXES_LEN; i++) {
      float e, n;
      lv_point_t p;
      prj(FIXES[i].lat, FIXES[i].lon, e, n, p);
      if (e * e + n * n > r2) continue;
      lv_point_t tri[4] = {{(lv_coord_t)(p.x), (lv_coord_t)(p.y - 3)},
                           {(lv_coord_t)(p.x + 3), (lv_coord_t)(p.y + 3)},
                           {(lv_coord_t)(p.x - 3), (lv_coord_t)(p.y + 3)},
                           {(lv_coord_t)(p.x), (lv_coord_t)(p.y - 3)}};
      lv_canvas_draw_line(cv, tri, 4, &fxd);
      lv_canvas_draw_text(cv, p.x + 5, p.y - (RADAR_SMALL ? 5 : 6), 60, &fld, FIXES[i].name);
    }
    }
    // 機場:實心小方塊 + ICAO 代碼(最上層)
    if (atc_layers & 4) {
    lv_draw_rect_dsc_t apd;
    lv_draw_rect_dsc_init(&apd);
    apd.bg_color = lv_color_hex(0xE0ECF4);
    apd.bg_opa = LV_OPA_COVER;
    lv_draw_label_dsc_t ald;
    lv_draw_label_dsc_init(&ald);
    ald.font = MAP_FONT;
    ald.color = lv_color_hex(0x9AC8E0);
    for (int i = 0; i < AIRPORTS_LEN; i++) {
      float e, n;
      lv_point_t p;
      prj(AIRPORTS[i].lat, AIRPORTS[i].lon, e, n, p);
      if (e * e + n * n > r2) continue;
      lv_canvas_draw_rect(cv, p.x - 2, p.y - 2, 5, 5, &apd);
      lv_canvas_draw_text(cv, p.x + 5, p.y - (RADAR_SMALL ? 10 : 14), 60, &ald, AIRPORTS[i].icao);
    }
    }
  }
  lv_obj_invalidate(cv);
}

// ---- 三指下滑截圖:抓 RGB 面板 framebuffer → BMP,經 HTTP(:8081)供 HA downloader 下載 ----
// framebuffer 裡的 RGB565 是不是位元組交換過的,取決於 LVGL 的 byte_order:
//   S3 板:LVGL 預設 big_endian(LV_COLOR_16_SWAP=1)→ 要交換 → 1
//   P4  :板檔把 display 與 lvgl 都設 little_endian → 原生序 → 用 build_flags 設 0
// (實測:P4 上開著交換時,背景 0x040C08 的 RGB565 0x0061 被讀成 0x6100,
//  深綠變成深橘褐 (96,32,0)。)
#ifndef SHOT_SWAP_BYTES
#define SHOT_SWAP_BYTES 1
#endif
// 截圖是否要轉 180°。LVGL 的軟體旋轉是「先把 UI 轉好再送進 framebuffer」,面板
// 再以相差 180° 的方向掃出來,所以使用者看到的是正的、framebuffer 裡存的是顛倒的。
// 直接讀回來會得到顛倒的畫面,需要轉回來。跟著板檔的 lvgl: rotation: 一起設。
#ifndef RADAR_SHOT_ROT180
#define RADAR_SHOT_ROT180 0
#endif
inline uint8_t *g_shot_buf = nullptr;        // 截圖的像素來源:PSRAM 快照,記憶體不夠時直接指向 framebuffer
inline uint32_t *g_shot_rle = nullptr;       // 非空 = 改用壓縮快照(shotrle),格式見該處
inline char g_shot_path[40] = "";            // 寫進 SD 的檔名(不含目錄);空=沒寫到卡
                                             // 宣告在 RADAR_DISPLAY_RGB 守衛外:截圖停用的
                                             // 板子(P4 DSI)其狀態列 lambda 仍會讀這個變數
inline std::atomic<bool> g_shot_valid{false};
inline std::atomic<bool> g_shot_busy{false};  // HTTP 正在送這張圖:這時不能換掉快照

#if RADAR_DISPLAY_RGB
// 兩個 RGB 驅動的 panel handle 都叫 handle_ 且都是 protected,只有類別不同。
#if RADAR_DISPLAY_RGB == 1
using RadarRgbDisplay = esphome::rpi_dpi_rgb::RpiDpiRgb;
#else
using RadarRgbDisplay = esphome::mipi_rgb::MipiRgb;
#endif
// esp_lcd panel handle 在 ESPHome 元件裡是 protected,用衍生類取用(單 FB,拿到即當前畫面)
struct RpiSpy : public RadarRgbDisplay {
  static esp_lcd_panel_handle_t handle(RadarRgbDisplay *d) {
    return static_cast<RpiSpy *>(d)->handle_;
  }
};

// 24-bit BMP 標頭(row 3*W 對 800/1024 都是 4 的倍數,免 padding)。HTTP 與 SD 共用。
// 標頭墊到 512 B(一個磁區)而不是緊湊的 54 B。BMP 的 bfOffBits 欄位本來就允許
// 像素資料放在任意偏移,所有讀取器都會遵守,所以這是合規做法而非 hack。
// 為什麼要這樣:像素資料若從第 54 B 開始,後面每一批寫入都跨在 512 B 磁區邊界上,
// FATFS 只能對每個磁區做「讀-改-寫」,無法把整磁區直接串流給卡片。實機量到
// 1.8MB 花 8.2 秒(約 225 KB/s),對 4-bit 40MHz 的 SDMMC 慢得離譜。
// 對齊之後每批 48KB 剛好是 96 個完整磁區。
#define SHOT_HDR_BYTES 512
inline void shot_bmp_header(uint8_t hdr[SHOT_HDR_BYTES]) {
  memset(hdr, 0, SHOT_HDR_BYTES);
  uint32_t img = (uint32_t) SCREEN_W * SCREEN_H * 3, sz = SHOT_HDR_BYTES + img,
           off = SHOT_HDR_BYTES, ihsz = 40;
  int32_t w = SCREEN_W, h = SCREEN_H;
  uint16_t planes = 1, bpp = 24;
  hdr[0] = 'B'; hdr[1] = 'M';
  memcpy(hdr + 2, &sz, 4);  memcpy(hdr + 10, &off, 4);  memcpy(hdr + 14, &ihsz, 4);
  memcpy(hdr + 18, &w, 4);  memcpy(hdr + 22, &h, 4);
  memcpy(hdr + 26, &planes, 2);  memcpy(hdr + 28, &bpp, 2);  memcpy(hdr + 34, &img, 4);
}

// ---- 壓縮快照:1024x600 的板子剩下的 PSRAM 放不下整張(1200KB)----
// 逐列 RLE。每段一個控制字:0x8000 | n = 後面一個像素重複 n 次;n = 後面 n 個原樣像素。
// 配置的一塊依序是:SCREEN_H 個列起點(以 uint16_t 計)、資料
namespace shotrle {
// 壓一列;out 為空時只算長度。回傳用掉幾個 uint16_t
inline size_t row(const uint16_t *s, uint16_t *out) {
  size_t o = 0;
  int x = 0, lit = 0;                        // lit = 還沒寫出的原樣像素數(緊接在 x 之前)
  auto flush = [&]() {
    if (!lit) return;
    if (out) { out[o] = (uint16_t) lit; memcpy(out + o + 1, s + x - lit, (size_t) lit * 2); }
    o += 1 + (size_t) lit;
    lit = 0;
  };
  while (x < SCREEN_W) {
    int n = 1;
    while (x + n < SCREEN_W && s[x + n] == s[x]) n++;
    if (n >= 3) {
      flush();
      if (out) { out[o] = (uint16_t) (0x8000 | n); out[o + 1] = s[x]; }
      o += 2;
    } else {
      lit += n;
    }
    x += n;
  }
  flush();
  return o;
}
inline void unrow(const uint16_t *p, uint16_t *dst) {
  for (int x = 0; x < SCREEN_W;) {
    const uint16_t c = *p++;
    const int n = std::min<int>(c & 0x7FFF, SCREEN_W - x);
    if (n <= 0) return;
    if (c & 0x8000) { std::fill_n(dst + x, n, *p++); }
    else { memcpy(dst + x, p, (size_t) n * 2); p += n; }
    x += n;
  }
}
// 壓整張;剩餘不到 keep 位元組就不配置
inline uint32_t *make(const uint16_t *fb, size_t keep) {
  size_t total = 0;
  for (int y = 0; y < SCREEN_H; y++) total += row(fb + (size_t) y * SCREEN_W, nullptr);
  // 面板正在顯示的畫面不會變(主迴圈在這裡,沒人在畫),兩趟的長度一致
  const size_t bytes = SCREEN_H * sizeof(uint32_t) + total * 2;
  if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < bytes + keep) return nullptr;
  auto *b = (uint32_t *) heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  if (!b) return nullptr;
  auto *d = (uint16_t *) (b + SCREEN_H);
  size_t o = 0;
  for (int y = 0; y < SCREEN_H; y++) { b[y] = o; o += row(fb + (size_t) y * SCREEN_W, d + o); }
  ESP_LOGI("shot", "compressed snapshot %u KB", (unsigned) (bytes / 1024));
  return b;
}
}  // namespace shotrle

// 把快照的第 y 列(RGB565)轉成 BMP 的一列(24-bit BGR)。
inline void shot_bmp_row(int y, uint8_t *row) {
  // 呼叫端從 SCREEN_H-1 往下數(BMP 由下往上存)。ROT180 時把來源的列與欄都反向,
  // 合起來就是 180° 旋轉;#if 是編譯期的,內圈不會多出分支。
#if RADAR_SHOT_ROT180
  y = SCREEN_H - 1 - y;
#endif
  const uint16_t *src = (const uint16_t *) g_shot_buf + (size_t) y * SCREEN_W;
  if (g_shot_rle) {                          // 解到自己這塊:HTTP task 與主迴圈(存 SD)不會同時用
    uint16_t *line = (uint16_t *) (row + SCREEN_W);          // 放在 row 後 2/3,由前往後轉換不會蓋到還沒讀的
    shotrle::unrow((const uint16_t *) (g_shot_rle + SCREEN_H) + g_shot_rle[y], line);
    src = line;
  }
  for (int x = 0; x < SCREEN_W; x++) {
#if RADAR_SHOT_ROT180
    uint16_t v = src[SCREEN_W - 1 - x];
#else
    uint16_t v = src[x];
#endif
#if SHOT_SWAP_BYTES
    v = (uint16_t) ((v >> 8) | (v << 8));
#endif
    row[x * 3 + 0] = (uint8_t) ((v & 0x1F) << 3);          // B
    row[x * 3 + 1] = (uint8_t) (((v >> 5) & 0x3F) << 2);   // G
    row[x * 3 + 2] = (uint8_t) (((v >> 11) & 0x1F) << 3);  // R
  }
}

// ---- microSD(SPI):三指截圖另存一份到 TF 卡 ----
// 檔名 shot_YYYYMMDD_HHMMSS.bmp;SNTP 還沒對到時間就退回流水號。
// 掛載只嘗試一次(g_sd_tried),失敗就永遠走 HTTP 那條路,不每次重試拖慢截圖。
#if RADAR_SD_SPI
inline bool g_sd_ready = false;
inline bool g_sd_tried = false;

inline bool sd_mount() {
  if (g_sd_tried) return g_sd_ready;
  g_sd_tried = true;
  spi_bus_config_t bus = {};
  bus.mosi_io_num = RADAR_SD_MOSI;
  bus.miso_io_num = RADAR_SD_MISO;
  bus.sclk_io_num = RADAR_SD_CLK;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = 4096;
  esp_err_t e = spi_bus_initialize((spi_host_device_t) RADAR_SD_HOST, &bus, SPI_DMA_CH_AUTO);
  const bool own_bus = e == ESP_OK;
  if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {   // INVALID_STATE = 這條 bus 已被初始化過
    ESP_LOGW("radar_sd", "spi_bus_initialize: %s", esp_err_to_name(e));
    return false;
  }
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = RADAR_SD_HOST;
  sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
  dev.host_id = (spi_host_device_t) RADAR_SD_HOST;
  dev.gpio_cs = SDSPI_SLOT_NO_CS;    // CS 在 CH422G EXIO4,由板檔的 switch 常拉低
  esp_vfs_fat_sdmmc_mount_config_t mnt = {};
  mnt.format_if_mount_failed = false;   // 不要動使用者的卡
  mnt.max_files = 2;
  mnt.allocation_unit_size = 16 * 1024;
  sdmmc_card_t *card = nullptr;
  e = esp_vfs_fat_sdspi_mount("/sdcard", &host, &dev, &mnt, &card);
  if (e != ESP_OK) {
    ESP_LOGW("radar_sd", "mount failed: %s (no card?)", esp_err_to_name(e));
    if (own_bus) spi_bus_free((spi_host_device_t) RADAR_SD_HOST);   // 還回 DMA 描述元(內部 RAM 很緊)
    return false;
  }
  ESP_LOGI("radar_sd", "mounted %lluMB", ((uint64_t) card->csd.capacity * card->csd.sector_size) >> 20);
  g_sd_ready = true;
  return true;
}

inline bool sd_save_shot() {
  g_shot_path[0] = 0;
  if (!sd_mount()) return false;
  char path[64];
  time_t t = ::time(nullptr);   // ::  = 避開 esphome::time 命名空間
  struct tm tv;
  localtime_r(&t, &tv);
  if (tv.tm_year + 1900 >= 2024) {
    snprintf(path, sizeof(path), "/sdcard/shot_%04d%02d%02d_%02d%02d%02d.bmp",
             tv.tm_year + 1900, tv.tm_mon + 1, tv.tm_mday, tv.tm_hour, tv.tm_min, tv.tm_sec);
  } else {
    static int seq = 0;    // 時間還沒同步
    snprintf(path, sizeof(path), "/sdcard/shot_%03d.bmp", ++seq);
  }
  FILE *f = fopen(path, "wb");
  if (!f) { ESP_LOGW("radar_sd", "fopen %s failed", path); return false; }
  uint8_t hdr[SHOT_HDR_BYTES];
  shot_bmp_header(hdr);
  bool ok = fwrite(hdr, 1, SHOT_HDR_BYTES, f) == SHOT_HDR_BYTES;
  // 一次湊滿 CHUNK_ROWS 列再寫。原本一列一列寫(1024x600 = 600 次 × 3KB)在 P4 上
  // 慢到把主迴圈卡死、觸發 task watchdog 重開機:整張圖是 1.8MB,而每次 fwrite 都
  // 要穿過 FATFS 的 512B 磁區快取。加大到 48KB 一批,交易次數少 16 倍。
  // 這仍然是主迴圈裡的同步阻塞操作(截圖是使用者主動觸發、可以接受頓一下),
  // 所以每批之後餵一次看門狗——不然寫得再快也只是把爆掉的門檻往後推。
  const int CHUNK_ROWS = 16;
  const size_t ROW_BYTES = (size_t) SCREEN_W * 3;
  uint8_t *buf = (uint8_t *) heap_caps_malloc(ROW_BYTES * CHUNK_ROWS, MALLOC_CAP_SPIRAM);
  if (buf == nullptr) buf = (uint8_t *) malloc(ROW_BYTES * CHUNK_ROWS);
  if (buf == nullptr) {
    ok = false;
  } else {
    int n = 0;                                    // 緩衝內已累積的列數
    for (int y = SCREEN_H - 1; ok && y >= 0; y--) {
      shot_bmp_row(y, buf + (size_t) n * ROW_BYTES);
      if (++n == CHUNK_ROWS || y == 0) {
        ok = fwrite(buf, 1, ROW_BYTES * n, f) == ROW_BYTES * n;
        n = 0;
        esphome::App.feed_wdt();
      }
    }
    free(buf);
  }
  fclose(f);
  esphome::App.feed_wdt();                        // fclose 會 flush + 更新目錄項目
  if (!ok) { remove(path); ESP_LOGW("radar_sd", "write failed (card full?)"); return false; }
  snprintf(g_shot_path, sizeof(g_shot_path), "%s", strrchr(path, '/') + 1);
  ESP_LOGI("radar_sd", "saved %s", path);
  return true;
}
#else
inline bool sd_save_shot() { return false; }
#endif  // RADAR_SD_SPI

inline esp_err_t shot_http_get(httpd_req_t *req) {
  if (!webpw::http_ok(req)) return ESP_OK;     // 設了 Web Password 就要登入
  struct Busy { Busy() { g_shot_busy = true; } ~Busy() { g_shot_busy = false; } } busy;
  if (!g_shot_valid || (!g_shot_buf && !g_shot_rle)) { httpd_resp_send_404(req); return ESP_OK; }
  const int H = SCREEN_H;
  const size_t ROW = SCREEN_W * 3;
  uint8_t *row = (uint8_t *) heap_caps_malloc(ROW, MALLOC_CAP_SPIRAM);
  if (!row) { httpd_resp_send_500(req); return ESP_OK; }
  uint8_t hdr[SHOT_HDR_BYTES];
  shot_bmp_header(hdr);
  httpd_resp_set_type(req, "image/bmp");
  httpd_resp_send_chunk(req, (const char *) hdr, SHOT_HDR_BYTES);
  for (int y = H - 1; y >= 0; y--) {         // BMP 由下往上
    shot_bmp_row(y, row);
    if (httpd_resp_send_chunk(req, (const char *) row, ROW) != ESP_OK) {
      heap_caps_free(row);
      return ESP_FAIL;
    }
  }
  heap_caps_free(row);
  httpd_resp_send_chunk(req, nullptr, 0);
  return ESP_OK;
}

inline bool screenshot_capture(RadarRgbDisplay *disp) {
  const size_t BYTES = (size_t) SCREEN_W * SCREEN_H * 2;
  void *fb = nullptr;
  if (esp_lcd_rgb_panel_get_frame_buffer(RpiSpy::handle(disp), 1, &fb) != ESP_OK || !fb) {
    ESP_LOGW("shot", "no framebuffer");
    return false;
  }
  // 快照要一整個畫面(1024x600 = 1200KB),5B / 7B 只剩約 1100KB → 改存壓縮的。不論哪一種,
  // 配置後至少還要留 KEEP 給抓資料(TLS、回波圖磚);都放不下才直接讀 framebuffer(下載中掃描線會被拉彎)
  static const size_t KEEP = 512 * 1024;
  static uint8_t *snap = nullptr;
  g_shot_valid = false;
  if (g_shot_busy) {                         // 上一張還在下載:不能動它的記憶體
    g_shot_valid = true;
    ESP_LOGW("shot", "previous screenshot is still being downloaded");
    return false;
  }
  if (!snap && heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= BYTES + KEEP)
    snap = (uint8_t *) heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
  heap_caps_free(g_shot_rle);
  g_shot_rle = nullptr;
  if (snap) memcpy(snap, fb, BYTES);
  else g_shot_rle = shotrle::make((const uint16_t *) fb, KEEP);
  g_shot_buf = snap ? snap : (uint8_t *) fb;
  g_shot_valid = true;
  sd_save_shot();                            // 有卡就另存一份;失敗不影響 HTTP 這條路
  static httpd_handle_t srv = nullptr;       // 首次截圖才啟動 HTTP 服務
  if (!srv) {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 8081;
    cfg.ctrl_port = 32780;                   // 避開 ESPHome web_server 的 httpd ctrl port
    cfg.max_open_sockets = 2;                // 預設 7 太浪費,一次只服務一個下載
    cfg.lru_purge_enable = true;             // 閒置連線自動回收,不佔 socket
    cfg.task_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;   // 堆疊放 PSRAM:5B 內部 RAM 只剩十幾 KB,要留給 TLS
    if (httpd_start(&srv, &cfg) == ESP_OK) {
      static const httpd_uri_t uri = {"/screenshot.bmp", HTTP_GET, shot_http_get, nullptr};
      httpd_register_uri_handler(srv, &uri);
    } else {
      ESP_LOGW("shot", "HTTP server on :8081 failed to start");
      srv = nullptr;
      return false;
    }
  }
  return true;
}
#else   // RADAR_DISPLAY_RGB == 0 : non-RGB bus (e.g. ESP32-P4 MIPI-DSI)
// Framebuffer screenshot relies on the parallel-RGB panel API; disable it on
// other display buses so the rest of the firmware still builds. Returns false
// so the caller reports "screenshot unavailable" instead of crashing.
inline bool screenshot_capture(void *disp) { (void) disp; return false; }
#endif  // RADAR_DISPLAY_RGB

// ---- 航班詳情:SQUAWK 一列 + 機型徽章 ----
// SQUAWK 三家來源都有;7500 劫機 / 7600 通訊失效 / 7700 一般緊急 → 轉紅,
// 呼應 ATC 告警配色。無值顯示 ----(例如剛出現、還沒收到 mode-A 碼)。
inline void radar_sq_line(lv_obj_t *lbl, const char *sq) {
  if (sq == nullptr || *sq == 0) sq = "----";
  char b[32];
  snprintf(b, sizeof(b), "SQUAWK %s", sq);
  lv_label_set_text(lbl, b);
  bool emerg = (strcmp(sq, "7500") == 0 || strcmp(sq, "7600") == 0 ||
                strcmp(sq, "7700") == 0);
  lv_obj_set_style_text_color(lbl, lv_color_hex(emerg ? 0xFF5030 : 0xD2E6D7), 0);
}

// ICAO 機型代碼的反白徽章。只有 airplanes.live / adsb.lol 提供機型,OpenSky 沒有,
// 所以無值時整個隱藏——否則會在呼號旁留一塊空的綠底。
inline void radar_type_badge(lv_obj_t *lbl, const char *ty) {
  if (ty == nullptr || *ty == 0) {
    lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_label_set_text(lbl, ty);
  lv_obj_clear_flag(lbl, LV_OBJ_FLAG_HIDDEN);
}

// ---- 機型輪廓 + 技術規格(按下機型徽章後蓋在航班資訊上的 spec_panel)----
// aircraft_db.h 只放純資料(A8 點陣 + AC_SPECS 表),LVGL 的型別隔在這一小段:
// main 是 LVGL 8.4、lvgl9 分支是 9.x,descriptor 的欄位名不同。
//
// 縮放為什麼自己算,不交給 lv_img_set_zoom():
//   LVGL 9 的 lv_draw_sw_img.c 只有「未經 transform 的 A8」有專用快路徑
//   (:240,blend_dsc.color = draw_dsc->recolor,正是我們要的上色方式)。
//   一旦設了 zoom,transformed 為真,A8 就掉進通用的 transform_and_recolor,
//   那條路按彩色點陣圖的位元組寬度走 stride,把 1 byte/px 的 alpha 當成
//   2~4 bytes/px 讀 → 每列漂移、整塊變雜訊(P4 實測)。LVGL 8 反而支援,
//   所以這是兩個分支唯一會表現不同的地方。
//   自己做盒式平均縮放:兩個版本都只走那條已知正確的快路徑,邊緣品質也更好,
//   而且只在按下徽章時算一次(最多 96x96 次迴圈)。
#if defined(LVGL_VERSION_MAJOR) && LVGL_VERSION_MAJOR >= 9
// LVGL 9 的兩個快取都以「來源指標」為 key,而我們是同一個 descriptor 換內容(尺寸也會變),
// 所以資料與 header 兩份都要丟掉。這兩支函式實作在 misc/cache/instance/,但 lvgl.h
// 沒有把它們的標頭轉出來(9.5 實測),所以在這裡自己宣告。
extern "C" void lv_image_cache_drop(const void *src);
extern "C" void lv_image_header_cache_drop(const void *src);
#define RADAR_ANIM_TIME(a, ms) lv_anim_set_duration((a), (ms))
#define RADAR_ANIM_DEL(var, cb) lv_anim_delete((var), (cb))
#else
#define RADAR_ANIM_TIME(a, ms) lv_anim_set_time((a), (ms))
#define RADAR_ANIM_DEL(var, cb) lv_anim_del((var), (cb))
#endif

inline constexpr int RADAR_SIL_MIN_PX = RADAR_SMALL ? 20 : 32;         // 太小會糊成一團,翼展數字仍照實印
inline constexpr int RADAR_SIL_MAX_PX = RADAR_SMALL ? 54 : AC_SIL_W;   // 480x272 的外框只有 54 高

// 輪廓依「真實翼展」等比縮放:A380(79.8 m)佔滿整格、C172(11 m)只有一小塊。
inline int radar_sil_px(uint16_t span_dm) {
  const float span_m = span_dm ? span_dm * 0.1f : 30.0f;   // 未知翼展 → 中等大小
  int px = (int) (RADAR_SIL_MAX_PX * span_m / 80.0f + 0.5f);       // 80 m ≈ A380,對到滿格
  if (px < RADAR_SIL_MIN_PX) px = RADAR_SIL_MIN_PX;
  if (px > RADAR_SIL_MAX_PX) px = RADAR_SIL_MAX_PX;
  return px;
}

// 雷達上的飛機圖示:依機型選輪廓、依翼展選大小。照真實比例的話 C172 只剩 5px、A380 又佔掉半個雷達,
// 所以取平方根壓縮(11 m → 20、34 m → 28、80 m → 40 px)。沒有機型就用 ADS-B 類別的通用輪廓,
// 兩者都沒有時 tile = nullptr(維持原本的 plane.png)。
struct AcIcon { const uint8_t *tile; int16_t sil; uint8_t px; };
inline AcIcon radar_ac_icon(const char *ty, const char *cat) {
  const AcSpec *s = ac_spec_find(ty);
  int sil = s ? s->sil : -1;
  float m = s ? s->span_dm * 0.1f : 0.0f;
  bool heli = s && strcmp(s->cls, "Helicopter") == 0;
  if (sil < 0) sil = ac_cat_sil(cat);
  if (sil < 0 || sil >= AC_SIL_N) return {nullptr, -1, 0};
  if (m <= 0.0f) {                                   // 只知道類別:各級的代表翼展(公尺)
    static constexpr uint8_t A[8] = {30, 11, 24, 34, 38, 62, 14, 12};
    const bool a = cat && cat[0] == 'A' && cat[1] >= '0' && cat[1] <= '7';
    m = a ? A[cat[1] - '0'] : 12.0f;
    heli = a && cat[1] == '7';
  }
  float p = 8.2f + 3.56f * sqrtf(m);
  if (heli && p < 24.0f) p = 24.0f;                  // 直升機機身細,太小只剩一條線
  p = RADAR_SMALL ? 14.0f + (p - 20.0f) * 0.4f : p * RADAR_SCALE;
  int px = ((int) (p + 1.0f)) & ~1;                  // 取偶數,中心才落在整數像素
  if (px < 14) px = 14;
  if (px > AC_ICO_MAX) px = AC_ICO_MAX & ~1;
  return {AC_SIL_A8 + (size_t) sil * AC_SIL_W * AC_SIL_H, (int16_t) sil, (uint8_t) px};
}

// 把第 idx 張輪廓縮到 px×px 後餵給 image widget。只有一個 descriptor 與一塊緩衝,
// 因為同一時間只顯示一台飛機;但 LVGL 的 image cache 以來源指標為 key,內容換了
// 指標沒換 → 必須先把快取丟掉,否則會畫到上一個機型。
inline void radar_sil_set(lv_obj_t *img, int idx, uint16_t span_dm) {
  static uint8_t *buf = nullptr;                 // 9KB,放 PSRAM:大螢幕 S3 的內部 RAM 很緊
  static lv_img_dsc_t dsc;
  if (!buf) buf = (uint8_t *) heap_caps_malloc((size_t) AC_SIL_W * AC_SIL_H, MALLOC_CAP_SPIRAM);
  if (!buf || idx < 0 || idx >= AC_SIL_N) {
    lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const uint8_t *src = AC_SIL_A8 + (size_t) idx * AC_SIL_W * AC_SIL_H;
  const int px = radar_sil_px(span_dm);

  // 面板每秒會重填一次(機型碼可能後補、單位可能被改),圖沒變就不要重算重畫:
  // 省掉每秒一次的縮放與 invalidate,也不會打斷正在跑的掃描動畫。
  static int last_idx = -1, last_px = -1;
  if (idx == last_idx && px == last_px && !lv_obj_has_flag(img, LV_OBJ_FLAG_HIDDEN)) return;
  last_idx = idx;
  last_px = px;

  // 盒式平均(px == AC_SIL_W 時每格只有一個來源像素,等於直接複製)
  for (int y = 0; y < px; y++) {
    const int sy0 = y * AC_SIL_H / px, sy1 = (y + 1) * AC_SIL_H / px;
    for (int x = 0; x < px; x++) {
      const int sx0 = x * AC_SIL_W / px, sx1 = (x + 1) * AC_SIL_W / px;
      uint32_t sum = 0, n = 0;
      for (int sy = sy0; sy < sy1; sy++)
        for (int sx = sx0; sx < sx1; sx++) { sum += src[sy * AC_SIL_W + sx]; n++; }
      buf[y * px + x] = n ? (uint8_t) (sum / n) : 0;
    }
  }

#if defined(LVGL_VERSION_MAJOR) && LVGL_VERSION_MAJOR >= 9
  lv_image_cache_drop(&dsc);
  lv_image_header_cache_drop(&dsc);
  dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  dsc.header.cf = LV_COLOR_FORMAT_A8;
  dsc.header.stride = px;
#else
  lv_img_cache_invalidate_src(&dsc);
  dsc.header.always_zero = 0;
  dsc.header.cf = LV_IMG_CF_ALPHA_8BIT;
#endif
  dsc.header.w = px;
  dsc.header.h = px;
  dsc.data_size = (uint32_t) px * px;
  dsc.data = buf;

  lv_img_set_src(img, &dsc);
  lv_obj_clear_flag(img, LV_OBJ_FLAG_HIDDEN);
  lv_obj_invalidate(img);
}


// ---- 輪廓的掃描式出現 ----
// 一條亮黃掃描線由上而下掠過,線走過的地方才露出輪廓。遮罩與掃描線是 spec_img_box 裡
// 的兩個 obj(宣告在 image 之後,所以疊在圖上面),動畫只驅動它們的 y / height。
// 只在按下徽章時放一次;面板每秒的重填不會重放,否則會一直閃。
inline lv_obj_t *g_scan_cover = nullptr;
inline lv_obj_t *g_scan_line = nullptr;
inline int32_t g_scan_h = 0;

inline void radar_scan_exec(void *, int32_t v) {
  if (g_scan_cover == nullptr) return;
  lv_obj_set_y(g_scan_cover, v);              // 遮罩上緣往下退 = 由上而下露出
  lv_obj_set_height(g_scan_cover, g_scan_h - v);
  lv_obj_set_y(g_scan_line, v);               // 掃描線停在露出邊界上
}

inline void radar_scan_done(lv_anim_t *) {
  if (g_scan_cover == nullptr) return;
  lv_obj_add_flag(g_scan_cover, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_scan_line, LV_OBJ_FLAG_HIDDEN);
}

inline void radar_sil_scan(lv_obj_t *img, lv_obj_t *cover, lv_obj_t *line) {
  if (lv_obj_has_flag(img, LV_OBJ_FLAG_HIDDEN)) return;   // 這個機型沒有圖,不用掃
  g_scan_cover = cover;
  g_scan_line = line;
  // 高度取自外框 spec_img_box:800x480 是 96,1024x600 被 scale_layout 放成 120
  g_scan_h = lv_obj_get_height(lv_obj_get_parent(cover));
  if (g_scan_h <= 0) return;

  RADAR_ANIM_DEL(cover, radar_scan_exec);   // 連點時重來,不要兩個動畫疊著跑
  lv_obj_clear_flag(cover, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(line, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_y(cover, 0);
  lv_obj_set_height(cover, g_scan_h);
  lv_obj_set_y(line, 0);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, cover);
  lv_anim_set_exec_cb(&a, radar_scan_exec);
  lv_anim_set_values(&a, 0, g_scan_h);
  RADAR_ANIM_TIME(&a, 420);
  lv_anim_set_ready_cb(&a, radar_scan_done);
  lv_anim_start(&a);
}

// 八個 label + 一個 image。分兩層:
//   上半(l0~l4 + l7)是「機型」——查 AC_SPECS,查不到就退到 API 給的 desc。
//     發動機(l7)屬於機型的性能參數,所以跟 SPAN/LEN/MTOW/CRZ 同區同字級。
//   下半(l5/l6)是「這一台」——註冊號、註冊國、營運者,不需要機型資料庫也印得出來;
//     字級與上半一致(font_mono),只用顏色分層次。
// 數值 0 代表資料庫沒這一項 → 印 "--",不要印出 0.0 m 這種假數字。
inline void radar_fill_spec(lv_obj_t *img, lv_obj_t *l0, lv_obj_t *l1, lv_obj_t *l2,
                            lv_obj_t *l3, lv_obj_t *l4, lv_obj_t *l5, lv_obj_t *l6,
                            lv_obj_t *l7,
                            const char *ty, const char *reg, const char *desc,
                            const char *cat, uint32_t hex, const char *cs,
                            bool imperial) {
  const AcSpec *s = ac_spec_find(ty);
  char b[64];

  // ---- 標題:資料庫的 製造商+型號 優先,其次 API 的 desc,再其次只印代碼 ----
  if (s && *s->mfr)        snprintf(b, sizeof(b), "%s %s", s->mfr, s->model);
  else if (desc && *desc)  snprintf(b, sizeof(b), "%s", desc);
  else                     snprintf(b, sizeof(b), "%s  -  NO SPEC DATA",
                                    ty && *ty ? ty : "UNKNOWN TYPE");
  lv_label_set_text(l0, b);

  // ---- 尺寸四行 ----
  // 直升機的 span_dm 存的是主旋翼直徑,標題跟著換,免得看成「翼展」。
  const bool heli = s && (strcmp(s->cls, "Helicopter") == 0 ||
                          strcmp(s->cls, "Gyrocopter") == 0);
  const char *span_tag = heli ? "ROTOR" : "SPAN ";
  if (s && s->span_dm)
    snprintf(b, sizeof(b), imperial ? "%s %5.0f ft" : "%s %5.1f m",
             span_tag, s->span_dm * (imperial ? 0.32808f : 0.1f));
  else
    snprintf(b, sizeof(b), "%s    --", span_tag);
  lv_label_set_text(l1, b);

  if (s && s->len_dm)
    snprintf(b, sizeof(b), imperial ? "LEN   %5.0f ft" : "LEN   %5.1f m",
             s->len_dm * (imperial ? 0.32808f : 0.1f));
  else
    snprintf(b, sizeof(b), "LEN      --");
  lv_label_set_text(l2, b);

  if (s && s->mtow_100kg)
    snprintf(b, sizeof(b), imperial ? "MTOW %6.0f lb" : "MTOW  %5.1f t",
             s->mtow_100kg * (imperial ? 220.462f : 0.1f));
  else
    snprintf(b, sizeof(b), "MTOW     --");
  lv_label_set_text(l3, b);

  if (s && s->cruise_kt)
    snprintf(b, sizeof(b), imperial ? "CRZ   %5.0f mph" : "CRZ   %5.0f km/h",
             s->cruise_kt * (imperial ? 1.1508f : 1.852f));
  else
    snprintf(b, sizeof(b), "CRZ      --");
  lv_label_set_text(l4, b);

  // ---- 發動機:型號與數量,屬於機型規格,與上面四行同區 ----
  static const char *const ENG[] = {"", "PISTON", "TURBOPROP", "JET", "ELECTRIC"};
  char eng[32] = "";
  if (s) {
    const char *et = s->eng_t <= 4 ? ENG[s->eng_t] : "";
    if (s->eng_n && *s->eng)      snprintf(eng, sizeof(eng), "%u x %s", (unsigned) s->eng_n, s->eng);
    else if (s->eng_n && *et)     snprintf(eng, sizeof(eng), "%u x %s", (unsigned) s->eng_n, et);
    else if (*s->eng)             snprintf(eng, sizeof(eng), "%s", s->eng);
  }
  // 對齊上面四行的 "TAG   value" 排版;沒資料就跟它們一樣印 "--"
  if (*eng) snprintf(b, sizeof(b), "ENG   %s", eng);
  else      snprintf(b, sizeof(b), "ENG      --");
  lv_label_set_text(l7, b);

  // ---- 這一台飛機:註冊號 / 註冊國(由 ICAO24 位址反查)----
  const char *country = ac_country_find(hex);
  snprintf(b, sizeof(b), "%s%s%s",
           reg && *reg ? reg : "",
           (reg && *reg && country) ? "  -  " : "",       // 分隔號用 ASCII;字型的預設 glyph 集沒有 U+00B7
           country ? country : "");
  lv_label_set_text(l5, *b ? b : " ");

  // ---- 營運者:呼號前三碼查 ICAO Doc 8585 三字代碼 ----
  const AcOperator *op = ac_operator_find(cs);
  if (op) {
    // 電台呼號常常就等於公司名(EMIRATES / RYANAIR),那就只印一次
    const bool same = strcasecmp(op->name, op->radio) == 0;
    if (*op->radio && !same) snprintf(b, sizeof(b), "%s  -  %s", op->name, op->radio);
    else                     snprintf(b, sizeof(b), "%s", op->name);
    lv_label_set_text(l6, b);
  } else {
    lv_label_set_text(l6, " ");
  }

  // ---- 輪廓:先查機型,查不到退到 ADS-B 發射器類別的通用剪影 ----
  int16_t sil = s ? s->sil : -1;
  if (sil < 0) sil = ac_cat_sil(cat);
  radar_sil_set(img, sil, s ? s->span_dm : 0);
}

// ---- SYS 面板的 FPS / CPU:同 LVGL perf monitor 的算法,但不在畫面角落另開標籤 ----
// FPS = 最近這段時間「每幀渲染耗時」換算成每秒可畫幾幀(只算 >5000px 的幀),
// 上限 = 刷新週期(30ms → 33);沒在重繪時顯示上限。CPU = 100 - LVGL 計時器閒置率。
#ifdef PERF_SLOW_LOG
namespace esphome { namespace lvgl { extern uint32_t g_diag_flush_us, g_diag_flush_n; } }
namespace coastfx { extern uint32_t g_diag_fx_us; extern uint32_t g_diag_part[4]; }
#endif
namespace perf {
inline uint32_t g_elaps = 0, g_frames = 0;
inline uint32_t g_inv_req = 0;   // DIAG:這一幀的失效要求數(rounder 每次失效都會被叫;LVGL 上限 LV_INV_BUF_SIZE = 64)
inline void (*g_prev)(lv_disp_drv_t *, uint32_t, uint32_t) = nullptr;
inline bool g_hooked = false;
// 接在 LVGL 每次刷新完成的 monitor_cb 上(串接原本的回呼,不蓋掉)
inline void hook() {
  if (g_hooked) return;
  lv_disp_t *d = lv_disp_get_default();
  if (!d || !d->driver) return;
  g_hooked = true;
  g_prev = d->driver->monitor_cb;
  d->driver->monitor_cb = [](lv_disp_drv_t *drv, uint32_t t, uint32_t px) {
    if (px > 5000) { g_elaps += t; g_frames++; }
#ifdef PERF_SLOW_LOG
    // DIAG(5B 每秒卡頓):繪製超過 60ms 的幀印出耗時與像素數,對照時間點找是哪個每秒更新
    if (t > 60)
      ESP_LOGW("perf", "slow frame %u ms, %u px, flush %u ms, fx %u ms (fan %u coast %u ring %u beam %u)",
               (unsigned) t, (unsigned) px, (unsigned) (esphome::lvgl::g_diag_flush_us / 1000),
               (unsigned) (coastfx::g_diag_fx_us / 1000), (unsigned) (coastfx::g_diag_part[0] / 1000),
               (unsigned) (coastfx::g_diag_part[1] / 1000), (unsigned) (coastfx::g_diag_part[2] / 1000),
               (unsigned) (coastfx::g_diag_part[3] / 1000));
    {
      // DIAG:每 10 秒印一次平均。render = LVGL 一幀的總耗時(含 flush),load = render 佔牆上時間的比例,
      // areas = 一幀重畫幾個區域(= flush 次數),full = 失效表滿了整屏重畫的幀數
      static uint32_t ab_t0 = 0, ab_n = 0, ab_ms = 0, ab_px = 0, ab_fx = 0, ab_fl = 0, ab_pt[4] = {0, 0, 0, 0};
      static uint32_t ab_areas = 0, ab_max = 0, ab_full = 0;
      ab_n++; ab_ms += t; ab_px += px;
      if (px >= (uint32_t) lv_disp_get_hor_res(nullptr) * lv_disp_get_ver_res(nullptr)) ab_full++;   // 整屏(失效表滿)
      ab_fx += coastfx::g_diag_fx_us; ab_fl += esphome::lvgl::g_diag_flush_us;
      ab_areas += esphome::lvgl::g_diag_flush_n;
      if (t > ab_max) ab_max = t;
      static uint32_t ab_inv = 0;
      if (g_inv_req > ab_inv) ab_inv = g_inv_req;
      g_inv_req = 0;
      for (int k = 0; k < 4; k++) ab_pt[k] += coastfx::g_diag_part[k];
      const uint32_t now = millis();
      if (!ab_t0) ab_t0 = now;
      if (now - ab_t0 >= 10000) {
        const uint32_t n = ab_n ? ab_n : 1;
        ESP_LOGI("perf", "avg %u frames/%us, load %u%%, render %u us/frame, %u px, fx %u us "
                 "(fan %u coast %u ring %u beam %u), flush %u us, %u.%u areas, max %u ms, inv max %u, full %u",
                 (unsigned) ab_n, (unsigned) ((now - ab_t0) / 1000),
                 (unsigned) (ab_ms * 100 / (now - ab_t0)), (unsigned) (ab_ms * 1000 / n), (unsigned) (ab_px / n),
                 (unsigned) (ab_fx / n), (unsigned) (ab_pt[0] / n), (unsigned) (ab_pt[1] / n),
                 (unsigned) (ab_pt[2] / n), (unsigned) (ab_pt[3] / n), (unsigned) (ab_fl / n),
                 (unsigned) (ab_areas / n), (unsigned) (ab_areas * 10 / n % 10), (unsigned) ab_max,
                 (unsigned) ab_inv, (unsigned) ab_full);
        ab_t0 = now; ab_n = ab_ms = ab_px = ab_fx = ab_fl = ab_areas = ab_max = ab_inv = ab_full = 0;
        for (auto &v : ab_pt) v = 0;
      }
    }
    esphome::lvgl::g_diag_flush_us = 0;
    esphome::lvgl::g_diag_flush_n = 0;
    coastfx::g_diag_fx_us = 0;
    for (auto &v : coastfx::g_diag_part) v = 0;
#endif
    if (g_prev) g_prev(drv, t, px);
  };
#ifdef PERF_SLOW_LOG
  // DIAG:每個被標成要重畫、超過 1.5 萬像素的區域印出座標(rounder_cb 在每次失效時都會被呼叫)
  static void (*prev_round)(lv_disp_drv_t *, lv_area_t *) = nullptr;
  prev_round = d->driver->rounder_cb;
  d->driver->rounder_cb = [](lv_disp_drv_t *drv, lv_area_t *a) {
    if (prev_round) prev_round(drv, a);
    g_inv_req++;
    uint32_t sz = lv_area_get_size(a);
    if (sz > 15000) ESP_LOGW("perf", "inv %d,%d-%d,%d (%u px)", a->x1, a->y1, a->x2, a->y2, (unsigned) sz);
  };
#endif
}
// 取一次讀數並歸零(SYS 面板每秒呼叫)
inline void read(uint32_t &fps, uint32_t &cpu) {
  hook();
  lv_disp_t *d = lv_disp_get_default();
  uint32_t lim = (d && d->refr_timer && d->refr_timer->period) ? 1000 / d->refr_timer->period
                                                                : 1000 / LV_DISP_DEF_REFR_PERIOD;
  uint32_t f = g_frames ? 1000 * g_frames / (g_elaps ? g_elaps : 1) : lim;
  fps = f > lim ? lim : f;
  g_frames = 0;
  g_elaps = 0;
  cpu = 100 - lv_timer_get_idle();
}
}  // namespace perf

// ---- 系統資訊(SYS 鈕):CPU / RAM / PSRAM / FLASH / FPS 填入右下角 label ----
// sq(SQUAWK 列)在系統資訊模式下挪給 MAP 狀態專用:800x480 右下面板只有
// 292px 寬(font_mono 一字 11.3px ≈ 26 字),「FLASH .. APP .. MAP ..」塞同一行
// 會被螢幕右緣切掉——切掉的偏偏就是要使用者回報的 MAP 欄位(issue #7)。
// 拆成兩行後各 ≤ 24 字都放得下,且 MAP 提到第二列更醒目。
inline void radar_show_sysinfo(lv_obj_t *cs, lv_obj_t *route, lv_obj_t *sq,
                               lv_obj_t *l1, lv_obj_t *l2, lv_obj_t *l3,
                               lv_obj_t *l4, int rssi, const char *ver) {
  char b[48];
  lv_label_set_text(cs, "SYSTEM");
  snprintf(b, sizeof(b), "ESP32-S3 %uMHz   RSSI %d",
           (unsigned) esp_rom_get_cpu_ticks_per_us(), rssi);
  lv_label_set_text(route, b);
  // 地圖狀態:**這是使用者唯一看得到它的地方**。Guition 那塊板的 I2C 佔用
  // GPIO19/20(原生 USB 資料腳),app 一啟動 USB serial 就死,拿不到開機 log;
  // 而地圖在 Wi-Fi 之前就載入,web UI 的 log 也接不到。沒有這一行,「地圖不顯示」
  // 只能靠猜是下載、儲存還是繪製出問題(issue #7)。
  //   MAP 2t 3075p = 2 張圖磚、3075 個輪廓點 → 資料在,問題在繪製
  //   MAP none     = 分割區裡沒有有效地圖 → 問題在下載或儲存
  // 尾碼 Nnr = 半徑內的輪廓點數(底圖重建時順手統計):0nr 但點數正常,代表點全在
  // 雷達半徑外 —— 是範圍/圖磚密度的問題,不是畫不出來(issue #7 的 Will:
  // MAP 1t 688p 卻整片空白,先用這個分辨「範圍太小/資料太疏」還是投影 bug)。
  if (maptiles::loaded) {
    if (g_map_near >= 0)
      snprintf(b, sizeof(b), "MAP %dt %up %dnr",
               maptiles::stored_tiles, (unsigned) (maptiles::OUTLINE.size() / 2),
               g_map_near);
    else
      snprintf(b, sizeof(b), "MAP %dt %up",
               maptiles::stored_tiles, (unsigned) (maptiles::OUTLINE.size() / 2));
  } else
    snprintf(b, sizeof(b), "MAP none");
  lv_label_set_text(sq, b);
  snprintf(b, sizeof(b), "RAM   %4u / %4u KB",
           (unsigned) (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
           (unsigned) (heap_caps_get_total_size(MALLOC_CAP_INTERNAL) / 1024));
  lv_label_set_text(l1, b);
#ifdef USE_ESP32
  // 剩餘 / 晶片容量;FW = 開機時整份複製進 PSRAM 執行的韌體(不在 heap 裡,XIP from PSRAM)
  const size_t ps_chip = esp_psram_get_size(), ps_heap = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
  snprintf(b, sizeof(b), "PSRAM %uK/%uM  FW %.1fM", (unsigned) (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
           (unsigned) (ps_chip >> 20), ps_chip > ps_heap ? (ps_chip - ps_heap) / 1048576.0f : 0.0f);
#else
  snprintf(b, sizeof(b), "PSRAM %4u / %4u KB",
           (unsigned) (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
           (unsigned) (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024));
#endif
  lv_label_set_text(l2, b);
  uint32_t fsz = 0;
  esp_flash_get_size(nullptr, &fsz);
  const esp_partition_t *ap = esp_ota_get_running_partition();
  snprintf(b, sizeof(b), "FLASH %u MB  APP %.1f MB",
           (unsigned) (fsz >> 20), ap ? ap->size / 1048576.0f : 0.0f);
  lv_label_set_text(l3, b);
  uint32_t fps, cpu;
  perf::read(fps, cpu);
  // 韌體版本接在最後一行(標題列被分頁按鈕蓋住):OTA 沒更新成功時看這裡就知道(Discussion #18)。
  // 800x480 這一行最多約 26 字、P4 的版面約 28 字
  snprintf(b, sizeof(b), "FPS %2u CPU %2u%%  %s", (unsigned) fps, (unsigned) cpu, ver);
  lv_label_set_text(l4, b);
}
