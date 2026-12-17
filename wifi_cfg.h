#pragma once
// NETWORK / OPENSKY API 設定頁(config_page)的小工具 —— issue #29 的三個回報:
//   1. 看不到游標:LVGL 預設主題只在 FOCUSED 狀態畫游標,顏色又是淺色主題的近黑字色,
//      在深綠底上等於隱形。ui 那邊給 textarea 加了 cursor: focused: 亮綠;這裡負責
//      「選哪一格就只讓那一格 focused」,並把該格邊框反白,一眼看得出正在打哪一格。
//   2. 沒連上時 SSID 欄是空的:wifi_ssid() 只回「連線中」的 SSID → 退回已存的設定。
//   3. SAVE 什麼都不說:save() 回傳要不要留在本頁,並把結果寫到狀態列 cfg_status。
// main(LVGL 8)與 lvgl9(LVGL 9)共用同一份,差異只在送事件的函式名。
// 連線中的 SSID 用 wifi_ssid_to():wifi_ssid() 在 2026.12 已移除(#30),wifi_ssid_to() 從
// 2026.3 起就有,main 的 2026.3.3 也能用,所以不依賴 lvgl9 的 esphome_compat.h。

#include <string>
#include <cstring>
#include <esp_wifi.h>

namespace wificfg {

static constexpr uint32_t COL_OK   = 0x00E66E;   // 亮綠:成功 / 進行中
static constexpr uint32_t COL_WARN = 0xE8A020;   // 琥珀:要使用者處理
static constexpr uint32_t COL_IDLE = 0x00A050;   // 一般欄位邊框(同 ui 的 border_color)

inline std::string g_target;   // 剛存的 SSID,wifi_cfg_watch 用它判斷「連上的是不是這個」

inline void send_(lv_obj_t *o, lv_event_code_t c) {
#if LVGL_VERSION_MAJOR >= 9
  lv_obj_send_event(o, c, nullptr);
#else
  lv_event_send(o, c, nullptr);
#endif
}

// 讓 ta 成為鍵盤目標:只有它 focused(游標閃爍)、邊框反白;其餘三格恢復一般樣式。
// 點欄位時 LVGL 自己也會送 FOCUSED/DEFOCUSED,但程式切換目標(開頁時)不會,而且
// LVGL 記得的「上一個 focused」可能已過期 → 一律在這裡收斂成只有一格。
inline void select(lv_obj_t *kb, lv_obj_t *ta, lv_obj_t *a, lv_obj_t *b, lv_obj_t *c, lv_obj_t *d) {
  lv_obj_t *all[4] = {a, b, c, d};
  for (lv_obj_t *o : all) {
    const bool on = (o == ta);
    lv_obj_set_style_border_color(o, lv_color_hex(on ? COL_OK : COL_IDLE), 0);
    if (!on && lv_obj_has_state(o, LV_STATE_FOCUSED)) {
      send_(o, LV_EVENT_DEFOCUSED);
      lv_obj_clear_state(o, LV_STATE_FOCUSED);
    }
  }
  if (!lv_obj_has_state(ta, LV_STATE_FOCUSED)) {
    lv_obj_add_state(ta, LV_STATE_FOCUSED);
    send_(ta, LV_EVENT_FOCUSED);   // 啟動游標閃爍(lv_textarea 在 FOCUSED 事件裡開動畫)
  }
  lv_keyboard_set_textarea(kb, ta);
}

inline std::string connected_ssid_() {
  char buf[esphome::wifi::SSID_BUFFER_SIZE];
  return esphome::wifi::global_wifi_component->wifi_ssid_to(buf);
}

// 預填 SSID 欄:連線中就用連上的,否則用已存的那組(連線失敗後也看得到存了什麼)。
inline std::string current_ssid() {
  auto *w = esphome::wifi::global_wifi_component;
  std::string s = connected_ssid_();
  if (s.empty()) {
    auto ap = w->get_sta();                 // 傳值回來的暫存物件,先存成區域變數再取字串
    auto r = ap.get_ssid();
    s.assign(r.c_str(), r.size());
  }
  return s;
}

inline void status(lv_obj_t *st, const char *msg, uint32_t col) {
  lv_label_set_text(st, msg);
  lv_obj_set_style_text_color(st, lv_color_hex(col), 0);
}

// SAVE 的 Wi-Fi 部分。回傳:0 = Wi-Fi 沒動,照舊回主畫面;1 = 已存、留在本頁等連線結果;
// 2 = 有問題、留在本頁(訊息已寫到狀態列)。
inline int save(const char *ss, const char *ps, lv_obj_t *st) {
  if (ss == nullptr || *ss == '\0') {
    status(st, "ENTER THE NETWORK NAME (SSID)", COL_WARN);
    return 2;
  }
  const bool pw = ps != nullptr && *ps != '\0';
  if (!pw && current_ssid() == ss) {
    // 密碼空白、SSID 沒改 = 只想改 OpenSky 那兩欄,Wi-Fi 保持原樣(舊行為)。
    // 但沒連上時使用者多半是想修 Wi-Fi,這時要講出來,不能默默回主畫面。
    if (esphome::wifi::global_wifi_component->is_connected()) return 0;
    status(st, "PASSWORD IS EMPTY - WI-FI NOT CHANGED", COL_WARN);
    return 2;
  }
  // 密碼空白但 SSID 換了 → 當成沒有密碼的開放網路(以前根本存不進去)
  auto *w = esphome::wifi::global_wifi_component;
  const bool was_up = w->is_connected();
  w->save_wifi_sta(ss, pw ? ps : "");
  // 已連線時 save_wifi_sta() 只存不重連:舊連線留著,錯的密碼也會顯示 CONNECTED,下次開機才連不上。
  // 主動斷線,ESPHome 的斷線重連就會用剛存的這組。不要改用 disable()/enable():2026.6 以前
  // 重跑 start() 會換掉 NVS 的 key,之後存的設定開機讀不到。
  if (was_up) esp_wifi_disconnect();
  g_target = ss;
  status(st, pw ? "SAVED - CONNECTING..." : "SAVED (NO PASSWORD) - CONNECTING...", COL_OK);
  return 1;
}

inline bool target_up() {
  return esphome::wifi::global_wifi_component->is_connected() && connected_ssid_() == g_target;
}

inline void report(lv_obj_t *st) {
  if (target_up()) {
    std::string m = "CONNECTED TO " + g_target;
    status(st, m.c_str(), COL_OK);
  } else {
    status(st, "NOT CONNECTED - CHECK THE PASSWORD", COL_WARN);
  }
}

}  // namespace wificfg
