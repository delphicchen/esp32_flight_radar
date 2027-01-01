#pragma once
// 鬧鐘畫面(PLAN_ALARM.md 第 3 段):時鐘頁 ALARM 模式的鬧鐘列表(一組一列 strip,最多 10 組,
// 可新增 / 刪除)、strip 形式的設定頁、SCAN 清單。跟 ctrl_hub.h 一樣由 C++ 建 LVGL 物件,
// 共用 sensors_hub.h 的卡片區、字型與 S() 倍率,800x480 / 1024x600 同一份。
// 每組鬧鐘的設定存在這裡的 preferences 表(網頁 / HA 沒有每組的欄位);預設喇叭、TTS 引擎等
// 仍是 yaml 的實體,yaml 每秒用 sync() 交進來。網路請求一律由 yaml 丟背景 task,
// 結果回來時 yaml 呼叫 on_speakers / on_tts / on_browse。
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "alarm.h"
#include "sensors_hub.h"

namespace alarmui {
using shub::S;
static const int MAX = 10;   // 最多幾組(PLAN_ALARM.md 2026-12-06 決定)

// ---------------- 資料 ----------------
struct Cfg {
  uint32_t a = 0;                  // alarm.h 打包的 啟用 / 星期 / 時 / 分
  std::string spk;                 // 專屬喇叭(空 = 預設喇叭)
  int sound = alarmpk::SND_DEFAULT;
  std::string media, mtype, mtitle;   // MUSIC:media_content_id / media_content_type / 曲名
  int voice = 15;                  // VOICE 播報項目(alarm.h VoiceItem 位元)
};
inline Cfg g_cfg[MAX];
inline int g_n = 0;                       // 目前幾組
inline std::string g_def_spk, g_engine;   // 預設喇叭、TTS 引擎(entity_id)
inline bool g_ha_ok = false;              // 有 HA token:掃描、MUSIC、VOICE 才能用
inline bool g_local = false;              // 板子有板載喇叭(RADAR_LOCAL_SPK)
inline int g_ring = -1;                   // 正在響 / 貪睡中的那組(-1 = 沒有)
inline bool g_snooze = false;

inline std::string media_title(const Cfg &c) { return c.mtitle.empty() ? alarmpk::media_tail(c.media) : c.mtitle; }
inline std::string media_type(const Cfg &c) { return c.mtype.empty() ? std::string("music") : c.mtype; }

// ---------------- 存檔:一張表(同 presets.h),約 5.8 KB,只在讀寫時暫時配置 ----------------
struct Slot {
  uint32_t a;
  uint8_t sound, voice, rsv[2];
  char spk[128];
  char media[256];
  char mtype[40];
  char mtitle[152];
};
struct Tab {
  uint32_t magic, n;
  Slot s[MAX];
};
static const uint32_t MAGIC = 0x414C3031;   // "AL01"
inline esphome::ESPPreferenceObject g_pref;
inline bool g_pref_ok = false;

inline void put(char *d, size_t n, const std::string &v) {
  const std::string t = alarmpk::utf8_cut(v, n - 1);
  memcpy(d, t.c_str(), t.size() + 1);
}
inline std::string get(char *d, size_t n) {
  d[n - 1] = 0;
  return d;
}
// false = 沒存過(第一次用新格式):yaml 接著呼叫 migrate() 把舊版 4 組搬進來
inline bool load() {
  g_pref = esphome::global_preferences->make_preference<Tab>(esphome::fnv1_hash("alarm_tab_v1"));
  g_pref_ok = true;
  std::unique_ptr<Tab> t(new Tab());
  if (!g_pref.load(t.get()) || t->magic != MAGIC) return false;
  g_n = t->n > (uint32_t) MAX ? MAX : (int) t->n;
  for (int i = 0; i < g_n; i++) {
    Slot &s = t->s[i];
    Cfg &c = g_cfg[i];
    c.a = s.a;
    c.sound = s.sound <= alarmpk::SND_VOICE ? s.sound : alarmpk::SND_DEFAULT;
    c.voice = s.voice & 15;
    c.spk = get(s.spk, sizeof(s.spk));
    c.media = get(s.media, sizeof(s.media));
    c.mtype = get(s.mtype, sizeof(s.mtype));
    c.mtitle = get(s.mtitle, sizeof(s.mtitle));
  }
  return true;
}
// now = 立刻寫 flash(離開設定頁、新增、刪除、列表上切開關);否則照 ESPHome 每分鐘一次
inline void save(bool now) {
  if (!g_pref_ok) return;
  std::unique_ptr<Tab> t(new Tab());   // () = 清成 0
  t->magic = MAGIC;
  t->n = g_n;
  for (int i = 0; i < g_n; i++) {
    const Cfg &c = g_cfg[i];
    Slot &s = t->s[i];
    s.a = c.a;
    s.sound = (uint8_t) c.sound;
    s.voice = (uint8_t) c.voice;
    put(s.spk, sizeof(s.spk), c.spk);
    put(s.media, sizeof(s.media), c.media);
    put(s.mtype, sizeof(s.mtype), c.mtype);
    put(s.mtitle, sizeof(s.mtitle), c.mtitle);
  }
  g_pref.save(t.get());
  if (now) esphome::global_preferences->sync();
}
// ---------------- 貪睡:到期時間與是哪一組也存 flash,斷電重開後接著等(discussion #18)----------------
inline constexpr uint32_t SNOOZE_S = 540;        // 9 分鐘(響鈴面板的按鈕寫 9m)
inline constexpr uint32_t SNOOZE_LATE_S = 1800;  // 復電時過期超過這麼久就不補響
struct SnoozeRec {
  uint32_t at;                            // >0 = 貪睡中,到期的 epoch 秒
  int32_t i;                              // 哪一組
};
inline esphome::ESPPreferenceObject g_snz_pref;
inline SnoozeRec g_snz{0, -1};
inline bool g_snz_saved = false;          // flash 裡有紀錄。重響時不清:響到一半斷電也要再響,按 DISMISS 才清
inline bool g_snz_cold = false;           // 重開機讀回來的:ring_* 是空的,到期要重新解析那一組

inline void snooze_write() {
  if (!g_pref_ok) return;
  g_snz_pref.save(&g_snz);
  esphome::global_preferences->sync();
  g_snz_saved = g_snz.at > 0;
}
inline void snooze_set(uint32_t at) {
  g_snz = {at, g_ring};
  g_snz_cold = false;
  snooze_write();
}
inline void snooze_clear() {
  g_snz = {0, -1};
  if (g_snz_saved) snooze_write();
}
inline void snooze_load() {               // 開機,load() 之後。有沒有過期要等對時才知道
  g_snz_pref = esphome::global_preferences->make_preference<SnoozeRec>(esphome::fnv1_hash("alarm_snooze_v1"));
  SnoozeRec r;
  if (!g_snz_pref.load(&r) || r.at == 0) return;
  g_snz = r;
  g_snz_saved = g_snz_cold = true;
}
inline void changed();
// g_snz.at > 0、沒在響、時間有效時每秒呼叫:0 = 還沒到、1 = 該響了、2 = 該響了而且要重新解析那一組
inline int snooze_due(uint32_t now) {
  if (g_snz_cold && g_ring < 0) {         // 重開機後第一次有時間
    if (now > g_snz.at + SNOOZE_LATE_S || g_snz.i < 0 || g_snz.i >= g_n) {
      ESP_LOGI("alarm", "snooze from before the restart is too old, dropped");
      snooze_clear();
      return 0;
    }
    ESP_LOGI("alarm", "snooze of alarm %d kept over the restart, due in %d s", (int) g_snz.i, (int) (g_snz.at - now));
    g_ring = g_snz.i;
    g_snooze = true;
    changed();
  }
  if (now < g_snz.at) return 0;
  g_snz.at = 0;
  g_snooze = false;
  changed();
  return g_snz_cold ? 2 : 1;
}

// 舊版:4 組(globals al0..al3 + 文字實體 Alarm N Speaker)。時間是 0 且沒設喇叭的組不搬
inline void migrate(const uint32_t *a, const std::string *spk, int n) {
  g_n = 0;
  for (int i = 0; i < n && g_n < MAX; i++) {
    if (a[i] == 0 && spk[i].empty()) continue;
    Cfg c;
    c.a = a[i];
    c.spk = spk[i];
    g_cfg[g_n++] = c;
  }
  save(true);
  ESP_LOGI("alarm", "migrated %d alarm(s) from the old 4-slot settings", g_n);
}

typedef std::vector<std::pair<std::string, std::string>> IdNames;   // entity_id, 名稱
inline IdNames g_spks;                    // HA 喇叭清單
inline int g_spk_st = 0;                  // 0 = 還沒掃、1 = 掃描中、-2 = 佇列滿待重送、200 = 好、其他 = 失敗碼
inline int g_spk_retry = 0;
inline uint32_t g_spk_ms = 0;
inline IdNames g_tts;                     // TTS 引擎清單

struct Item {                             // 媒體庫的一筆(radar_bg::MediaItem 的複本,這裡不依賴 radar_fetch.h)
  std::string title, cls, id, type;
  bool play = false, expand = false;
};

// ---------------- 回呼(yaml 提供)----------------
inline void (*g_on_def_spk)(const std::string &id) = nullptr;           // 寫 Alarm Speaker
inline void (*g_on_engine)(const std::string &id) = nullptr;            // 寫 TTS Engine
inline void (*g_req_spk)() = nullptr;
inline void (*g_req_tts)() = nullptr;
inline void (*g_req_browse)(const std::string &spk, const std::string &cid, const std::string &ctype) = nullptr;
inline void (*g_test)(int i, bool start) = nullptr;                    // 試聽 / 停止

// ---------------- 樣式 ----------------
static const uint32_t C_BG = 0x07140D, C_EDGE = 0x1E4A32, C_STRIP = 0x0A1F12, C_STRIP_EDGE = 0x003820;
static const uint32_t C_GREEN = 0x00C060, C_BRIGHT = 0x00E66E, C_TEXT = 0xD2E6D7, C_SOFT = 0x9AE6B4;
static const uint32_t C_DIM = 0x6E8273, C_DARK = 0x2E4A38, C_AMBER = 0xE6B800, C_RED = 0xFF4040, C_CYAN = 0x00B4D0;
inline const lv_font_t *g_f_clk = nullptr, *g_f_mid = nullptr, *g_f_mono = nullptr, *g_f_tiny = nullptr,
                       *g_f_sym = nullptr;

inline lv_obj_t *label(lv_obj_t *par, const lv_font_t *f, uint32_t col) { return shub::mk_label(par, f, col); }
inline void text(lv_obj_t *l, const char *t) { shub::set_text(l, t); }
inline void text(lv_obj_t *l, const std::string &t) { shub::set_text(l, t.c_str()); }
inline void tcolor(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, lv_color_hex(c), 0); }
inline void bcolor(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, lv_color_hex(c), 0); }
inline void show(lv_obj_t *o, bool on) {
  if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
inline void checked(lv_obj_t *o, bool on) {
  if (on == lv_obj_has_state(o, LV_STATE_CHECKED)) return;
  if (on) lv_obj_add_state(o, LV_STATE_CHECKED);
  else lv_obj_clear_state(o, LV_STATE_CHECKED);
}

// 綠框按鈕;勾選(CHECKED)時反白。回傳按鈕,label 是第一個子物件
inline lv_obj_t *button(lv_obj_t *par, const char *t, const lv_font_t *f, lv_event_cb_t cb, intptr_t user) {
  lv_obj_t *b = lv_btn_create(par);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x0A2416), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_GREEN), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_GREEN), LV_STATE_CHECKED);
  lv_obj_set_style_text_color(b, lv_color_hex(C_SOFT), 0);
  lv_obj_set_style_text_color(b, lv_color_hex(0x04180C), LV_STATE_CHECKED);
  lv_obj_set_style_border_color(b, lv_color_hex(0x00A050), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_radius(b, S(4), 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_ext_click_area(b, S(3));
  lv_obj_t *l = lv_label_create(b);
  lv_obj_set_style_text_font(l, f, 0);
  lv_label_set_text(l, t);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *) user);
  return b;
}
inline void btn_text(lv_obj_t *b, const char *t) { text(lv_obj_get_child(b, 0), t); }

// 單行、太長用 … 收尾(LVGL 的 DOT 模式高度要固定,不然會換行長高)
inline void one_line(lv_obj_t *l, lv_coord_t w) {
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_set_size(l, w, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
}

// OFF | ON 滑塊開關:外框左右兩格字,滑塊蓋在目前那一格(ON = 綠、OFF = 暗灰),點一下滑過去。
// 自己畫(LVGL 的 switch 元件 YAML 沒用到,不編進來);CHECKED = ON,切換時送 VALUE_CHANGED。
// 子物件:0 = "OFF"、1 = "ON"、2 = 滑塊(子物件 0 是滑塊上的字)
inline void toggle_place(lv_obj_t *b, bool anim) {
  lv_obj_t *knob = lv_obj_get_child(b, 2);
  const bool on = lv_obj_has_state(b, LV_STATE_CHECKED);
  const lv_coord_t cw = lv_obj_get_content_width(b), ch = lv_obj_get_content_height(b), kw = cw / 2;
  if (cw <= 0) return;   // 還沒排版:SIZE_CHANGED 時再放
  lv_obj_set_size(knob, kw, ch);
  lv_obj_align(lv_obj_get_child(b, 0), LV_ALIGN_CENTER, -cw / 4, 0);   // 左半格中央
  lv_obj_align(lv_obj_get_child(b, 1), LV_ALIGN_CENTER, cw / 4, 0);    // 右半格中央
  bcolor(knob, on ? C_GREEN : C_DARK);
  lv_obj_t *kl = lv_obj_get_child(knob, 0);
  text(kl, on ? "ON" : "OFF");
  tcolor(kl, on ? 0x04180C : C_TEXT);
  const lv_coord_t x = on ? cw - kw : 0;
  lv_anim_del(knob, nullptr);
  if (!anim || lv_obj_get_x(knob) == x) { lv_obj_set_x(knob, x); return; }
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, knob);
  lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t) lv_obj_set_x);
  lv_anim_set_values(&a, lv_obj_get_x(knob), x);
  lv_anim_set_time(&a, 140);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}
inline lv_obj_t *toggle(lv_obj_t *par, lv_event_cb_t cb, intptr_t user) {
  lv_obj_t *b = lv_obj_create(par);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);   // 按開關不能變成切卡片模式
  lv_obj_add_flag(b, LV_OBJ_FLAG_CHECKABLE);
  lv_obj_set_ext_click_area(b, S(10));
  lv_obj_set_style_bg_color(b, lv_color_hex(0x0A2416), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(b, lv_color_hex(0x00A050), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_radius(b, S(4), 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  for (const char *t : {"OFF", "ON"}) {
    lv_obj_t *l = label(b, g_f_mono, C_DARK);
    lv_label_set_text(l, t);
  }
  lv_obj_t *knob = lv_obj_create(b);
  lv_obj_remove_style_all(knob);
  lv_obj_clear_flag(knob, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_opa(knob, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(knob, S(3), 0);
  lv_obj_t *kl = label(knob, g_f_mono, C_TEXT);
  lv_obj_center(kl);
  // LVGL 9 的 lv_event_get_target 回傳 void *,要轉型(LVGL 8 本來就是 lv_obj_t *,轉了也無妨)
  lv_obj_add_event_cb(b, [](lv_event_t *e) { toggle_place((lv_obj_t *) lv_event_get_target(e), false); }, LV_EVENT_SIZE_CHANGED, nullptr);
  lv_obj_add_event_cb(b, [](lv_event_t *e) { toggle_place((lv_obj_t *) lv_event_get_target(e), true); }, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(b, cb, LV_EVENT_VALUE_CHANGED, (void *) user);
  return b;
}
inline void toggle_set(lv_obj_t *b, bool on) {
  if (on == lv_obj_has_state(b, LV_STATE_CHECKED)) return;
  checked(b, on);
  toggle_place(b, true);
}

// 一條 strip 的外框:深色底、細框、左側色條(同航班列表)
inline lv_obj_t *strip_box(lv_obj_t *par, lv_obj_t **bar) {
  lv_obj_t *o = lv_obj_create(par);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(o, lv_color_hex(C_STRIP), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(o, lv_color_hex(C_STRIP_EDGE), 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_radius(o, 2, 0);
  lv_obj_set_style_pad_all(o, 0, 0);
  *bar = lv_obj_create(o);
  lv_obj_remove_style_all(*bar);
  lv_obj_set_style_bg_opa(*bar, LV_OPA_COVER, 0);
  bcolor(*bar, C_GREEN);
  lv_obj_clear_flag(*bar, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

// 全畫面覆蓋層(設定頁、SCAN 清單):擋住底下的時鐘頁,滑動也不能冒泡去切卡片模式
inline lv_obj_t *overlay() {
  lv_obj_t *o = lv_obj_create(shub::g_page);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, shub::g_W, shub::g_H);
  lv_obj_set_style_bg_color(o, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_GESTURE_BUBBLE);
  return o;
}

// ---------------- 顯示用字串 ----------------
static const char *const DAY2[7] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};   // iCalendar BYDAY 的寫法
static const char *const KIND[3] = {"DEFAULT", "MUSIC", "VOICE"};

inline std::string spk_name(const std::string &id) {
  if (id.empty()) return "";
  if (alarmpk::is_local_spk(id)) return alarmpk::LOCAL_SPK_NAME;
  for (auto &s : g_spks) if (s.first == id) return s.second;
  std::string n = id.compare(0, 13, "media_player.") == 0 ? id.substr(13) : id;   // 還沒掃到:用 id 湊
  for (auto &c : n) c = c == '_' ? ' ' : (char) toupper((unsigned char) c);
  return n;
}
inline std::string tts_name(const std::string &id) {
  for (auto &s : g_tts) if (s.first == id) return s.second;
  return id.compare(0, 4, "tts.") == 0 ? id.substr(4) : id;
}
inline std::string eff_spk(int i) { return g_cfg[i].spk.empty() ? g_def_spk : g_cfg[i].spk; }

inline std::string days_str(uint32_t a) {
  const uint8_t d = alarmpk::dow(a);
  if (d == 0x7F) return "EVERY DAY";
  if (d == 0x3E) return "WEEKDAYS";
  if (d == 0x41) return "WEEKEND";
  if (d == 0) return "ONCE";   // 只響一次,響了自動關
  std::string s;
  for (int k = 0; k < 7; k++)
    if (alarmpk::day_on(a, k)) { if (!s.empty()) s += ' '; s += DAY2[k]; }
  return s;
}
inline std::string voice_str(int v) {
  static const char *const VN[4] = {"TIME", "WEATHER", "SENSORS", "FLIGHTS"};
  std::string s;
  for (int k = 0; k < 4; k++)
    if (v & (1 << k)) { if (!s.empty()) s += " "; s += VN[k]; }
  return s.empty() ? "GREETING ONLY" : s;
}
// 這組的聲音實際能不能用(不能 → 響的時候退回 DEFAULT;同 core.yaml 的 alarm_arm)
inline bool sound_ok(int i) {
  const Cfg &c = g_cfg[i];
  if (c.sound == alarmpk::SND_DEFAULT) return true;
  if (alarmpk::is_local_spk(eff_spk(i)) || !g_ha_ok) return false;
  return c.sound == alarmpk::SND_MUSIC ? !c.media.empty() : !g_engine.empty();
}
inline std::string sound_str(int i) {
  const Cfg &c = g_cfg[i];
  if (c.sound == alarmpk::SND_MUSIC) return c.media.empty() ? std::string("NO TRACK") : media_title(c);
  if (c.sound == alarmpk::SND_VOICE) return g_engine.empty() ? std::string("NO TTS ENGINE") : voice_str(c.voice);
  return alarmpk::is_local_spk(eff_spk(i)) ? "BUILT-IN TONE" : "ALARM SOUND URL";
}
inline std::string mins_str(int m) {
  char b[24];
  if (m >= 1440) snprintf(b, sizeof(b), "%dd %dh", m / 1440, (m % 1440) / 60);
  else if (m >= 60) snprintf(b, sizeof(b), "%dh %02dm", m / 60, m % 60);
  else snprintf(b, sizeof(b), "%dm", m);
  return b;
}

// ---------------- 狀態:下一個要響的 ----------------
inline int g_next = -1, g_next_min = -1;   // 最快要響的那組與剩幾分鐘
inline int g_wd = -1, g_hour = 0, g_min = 0;
inline void calc_next() {
  g_next = -1;
  g_next_min = -1;
  if (g_wd < 0) return;
  for (int i = 0; i < g_n; i++) {
    int m = alarmpk::mins_until(g_cfg[i].a, g_wd, g_hour, g_min);
    if (m > 0 && (g_next_min < 0 || m < g_next_min)) { g_next = i; g_next_min = m; }
  }
}
inline uint32_t bar_color(int i) {
  if (g_ring == i) return g_snooze ? C_AMBER : C_RED;
  return alarmpk::en(g_cfg[i].a) ? C_GREEN : C_DARK;
}
inline std::string status_str(int i) {
  if (g_ring == i) return g_snooze ? "SNOOZE" : "RINGING";
  if (i == g_next) return "NEXT  " + mins_str(g_next_min);
  return "";
}

inline void render();
inline void commit_alarm(int i, uint32_t a, bool now) {
  if (i < 0 || i >= g_n) return;
  g_cfg[i].a = a;
  save(now);
  calc_next();
  render();
}
inline int add() {   // 新的一組:啟用、週一到週五 07:00、DEFAULT
  if (g_n >= MAX) return -1;
  Cfg c;
  c.a = alarmpk::pack(true, 0x3E, 7, 0);
  g_cfg[g_n++] = c;
  save(true);
  calc_next();
  return g_n - 1;
}
inline void remove(int i) {   // 後面的往前補;響鈴 / 貪睡中不給刪(g_ring 是 index)
  if (i < 0 || i >= g_n || g_ring >= 0) return;
  for (int k = i; k + 1 < g_n; k++) g_cfg[k] = g_cfg[k + 1];
  g_cfg[--g_n] = Cfg();
  if (g_snz.at > 0) {             // 重開機後還沒對時(g_ring 還是 -1):等著的貪睡也是記 index
    if (g_snz.i == i) snooze_clear();
    else if (g_snz.i > i) { g_snz.i--; snooze_write(); }
  }
  save(true);
  calc_next();
}

inline void req_speakers() {
  g_spk_st = 1;
  g_spk_ms = millis();
  if (g_req_spk) g_req_spk();
}

// ================= 時鐘頁 ALARM 列表:一組一列 strip,最後一列 + NEW ALARM,排不下就翻頁 =================
static const int LROWS = 8;        // 一頁最多幾列(800x480 一般模式排得下 6)
struct LRow { lv_obj_t *box, *bar, *code, *time, *day[7], *once, *kind, *snd, *stat, *sw; };
inline LRow g_lr[LROWS];
inline int g_lidx[LROWS];          // 各列顯示哪一組(-1 = 不用)
inline lv_obj_t *g_list = nullptr, *g_new, *g_new_bar, *g_lp_prev, *g_lp_next, *g_lp_lbl;
inline int g_lpage = 0, g_per = 1, g_pages = 1;
inline int g_lfocus = -1;          // 下次排版翻到這組所在的頁(剛新增的)
inline lv_coord_t g_lw = 0, g_lh = 0;
inline bool g_built = false;
inline void open_edit(int i, bool fresh = false);
static const char *const DAY1[7] = {"S", "M", "T", "W", "T", "F", "S"};

inline void render_list() {
  if (!g_list) return;
  char b[16];
  for (int r = 0; r < LROWS; r++) {
    const int k = g_lidx[r];
    if (k < 0) continue;
    LRow &w = g_lr[r];
    const Cfg &f = g_cfg[k];
    const bool on = alarmpk::en(f.a);
    bcolor(w.bar, bar_color(k));
    toggle_set(w.sw, on);
    snprintf(b, sizeof(b), "AL%d", k + 1);
    text(w.code, b);
    snprintf(b, sizeof(b), "%02d:%02d", alarmpk::hh(f.a), alarmpk::mm(f.a));
    text(w.time, b);
    tcolor(w.time, on ? C_BRIGHT : C_DIM);
    const bool once = alarmpk::once(f.a);   // 只響一次:星期那欄改寫 ONCE
    for (int d = 0; d < 7; d++) {
      show(w.day[d], !once);
      tcolor(w.day[d], alarmpk::day_on(f.a, d) ? (on ? C_BRIGHT : C_DIM) : C_DARK);
    }
    show(w.once, once);
    tcolor(w.once, on ? C_BRIGHT : C_DIM);
    text(w.kind, KIND[f.sound]);
    tcolor(w.kind, sound_ok(k) ? C_SOFT : C_AMBER);   // 琥珀 = 響的時候會退回 DEFAULT
    text(w.snd, sound_str(k) + "  >  " + spk_name(eff_spk(k)));
    tcolor(w.snd, on ? C_TEXT : C_DIM);
    const std::string st = status_str(k);
    text(w.stat, st);
    tcolor(w.stat, g_ring == k ? (g_snooze ? C_AMBER : C_RED) : C_AMBER);
    // 曲名欄讓出 NEXT / RINGING 的寬度,兩者不重疊(太長的曲名以 … 收尾)
    lv_coord_t sw = 0;
    if (!st.empty()) {
      lv_point_t sz;
      lv_txt_get_size(&sz, st.c_str(), g_f_mono, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
      sw = sz.x + S(12);
    }
#if RADAR_SQUARE   // 兩行一組:聲音 > 喇叭 在第二行,NEXT 在第一行,不搶寬度
    one_line(w.snd, g_lw - S(92) - S(106));
#else
    one_line(w.snd, std::max<lv_coord_t>(S(40), g_lw - S(356) - S(106) - sw));
#endif
  }
  snprintf(b, sizeof(b), "%d / %d", g_lpage + 1, g_pages);
  text(g_lp_lbl, b);
}

#if RADAR_SQUARE
inline constexpr int ROW_H = 72, ROW_P = 79;   // 400px 寬放不下一行:時間 / 星期一行,聲音 / 喇叭一行
#else
inline constexpr int ROW_H = 46, ROW_P = 52;
#endif

// 依卡片區大小與組數排列;新增 / 刪除 / 換頁後也呼叫
inline void layout_list() {
  if (!g_list || g_lh <= 0) return;
  const int items = g_n + (g_n < MAX ? 1 : 0);
  const lv_coord_t p = S(ROW_P);
  const int fit = (g_lh + S(6)) / p;
  if (items <= fit) {
    g_per = fit;
    g_pages = 1;
  } else {   // 底下留一列給翻頁鈕
    g_per = (g_lh - S(44) + S(6)) / p;
    if (g_per < 1) g_per = 1;
    g_pages = (items + g_per - 1) / g_per;
  }
  if (g_per > LROWS) g_per = LROWS;
  if (g_lfocus >= 0) { g_lpage = g_lfocus / g_per; g_lfocus = -1; }
  if (g_lpage >= g_pages) g_lpage = g_pages - 1;
  if (g_lpage < 0) g_lpage = 0;
  show(g_new, false);
  for (int r = 0; r < LROWS; r++) {
    const int k = g_lpage * g_per + r;
    g_lidx[r] = (r < g_per && k < g_n) ? k : -1;
    show(g_lr[r].box, g_lidx[r] >= 0);
    if (g_lidx[r] >= 0) lv_obj_set_pos(g_lr[r].box, 0, r * p);
    else if (r < g_per && k == g_n && g_n < MAX) {
      show(g_new, true);
      lv_obj_set_pos(g_new, 0, r * p);
    }
  }
  for (lv_obj_t *o : {g_lp_prev, g_lp_next, g_lp_lbl}) show(o, g_pages > 1);
  render_list();
}

// shub 交來整個卡片區(n = 1);n = 0 = 別的模式,整個藏起來
inline void place(int n, const lv_area_t *r) {
  if (!g_list) return;
  if (n <= 0) { show(g_list, false); return; }
  g_lw = r[0].x2 - r[0].x1 + 1;
  g_lh = r[0].y2 - r[0].y1 + 1;
  lv_obj_set_pos(g_list, r[0].x1, r[0].y1);
  lv_obj_set_size(g_list, g_lw, g_lh);
  show(g_list, true);
  const lv_coord_t h = S(ROW_H);
  for (int i = 0; i < LROWS; i++) {
    LRow &w = g_lr[i];
    lv_obj_set_size(w.box, g_lw, h);
    lv_obj_set_size(w.bar, S(6), h);
    lv_obj_align(w.code, LV_ALIGN_LEFT_MID, S(16), 0);
    lv_obj_align(w.time, LV_ALIGN_LEFT_MID, S(66), 0);
    for (int d = 0; d < 7; d++) lv_obj_align(w.day[d], LV_ALIGN_LEFT_MID, S(148) + d * S(15), 0);
    lv_obj_align(w.once, LV_ALIGN_LEFT_MID, S(148), 0);
    lv_obj_align(w.kind, LV_ALIGN_LEFT_MID, S(266), 0);
    lv_obj_align(w.snd, LV_ALIGN_LEFT_MID, S(356), 0);
    lv_obj_align(w.stat, LV_ALIGN_RIGHT_MID, -S(106), 0);
    lv_obj_align(w.sw, LV_ALIGN_RIGHT_MID, -S(8), 0);
#if RADAR_SQUARE
    const lv_coord_t dy = S(16);
    lv_obj_align(w.code, LV_ALIGN_LEFT_MID, S(16), -dy);
    lv_obj_align(w.time, LV_ALIGN_LEFT_MID, S(56), -dy);
    for (int d = 0; d < 7; d++) lv_obj_align(w.day[d], LV_ALIGN_LEFT_MID, S(126) + d * S(15), -dy);
    lv_obj_align(w.once, LV_ALIGN_LEFT_MID, S(126), -dy);
    lv_obj_align(w.kind, LV_ALIGN_LEFT_MID, S(16), dy);
    lv_obj_align(w.snd, LV_ALIGN_LEFT_MID, S(92), dy);
    lv_obj_align(w.stat, LV_ALIGN_RIGHT_MID, -S(100), -dy);
#endif
  }
  lv_obj_set_size(g_new, g_lw, h);
  lv_obj_set_size(g_new_bar, S(6), h);
  const lv_coord_t yb = g_lh - S(40);
  lv_obj_set_pos(g_lp_next, g_lw - S(72), yb);
  lv_obj_set_pos(g_lp_prev, g_lw - S(232), yb);
  lv_obj_set_pos(g_lp_lbl, g_lw - S(148), yb + S(8));
  layout_list();
}

inline void build_list() {
  g_list = lv_obj_create(shub::g_page);
  lv_obj_remove_style_all(g_list);
  lv_obj_clear_flag(g_list, LV_OBJ_FLAG_SCROLLABLE);
  for (int r = 0; r < LROWS; r++) {
    LRow &w = g_lr[r];
    g_lidx[r] = -1;
    w.box = strip_box(g_list, &w.bar);
    lv_obj_add_event_cb(w.box, [](lv_event_t *e) {
      if (millis() - shub::g_gesture_ms < 600) return;   // 滑完放開的那一下不算點
      const int k = g_lidx[(int) (intptr_t) lv_event_get_user_data(e)];
      if (k >= 0) open_edit(k);
    }, LV_EVENT_CLICKED, (void *) (intptr_t) r);
    w.code = label(w.box, g_f_mono, C_SOFT);
    w.time = label(w.box, g_f_mid, C_BRIGHT);
    for (int d = 0; d < 7; d++) {
      w.day[d] = label(w.box, g_f_mono, C_DARK);
      lv_label_set_text(w.day[d], DAY1[d]);
    }
    w.once = label(w.box, g_f_mono, C_BRIGHT);
    lv_label_set_text(w.once, "ONCE");
    w.kind = label(w.box, g_f_mono, C_SOFT);
    w.snd = label(w.box, shub::g_f_name, C_TEXT);
    w.stat = label(w.box, g_f_mono, C_AMBER);
    w.sw = toggle(w.box, [](lv_event_t *e) {
      const int r = (int) (intptr_t) lv_event_get_user_data(e), k = g_lidx[r];
      if (k >= 0) commit_alarm(k, alarmpk::set_en(g_cfg[k].a, lv_obj_has_state(g_lr[r].sw, LV_STATE_CHECKED)), true);
    }, r);
    lv_obj_set_size(w.sw, S(88), S(34));
    show(w.box, false);
  }
  g_new = strip_box(g_list, &g_new_bar);
  bcolor(g_new_bar, C_DARK);
  lv_obj_add_event_cb(g_new, [](lv_event_t *e) {
    if (millis() - shub::g_gesture_ms < 600) return;
    const int k = add();
    if (k < 0) return;
    g_lfocus = k;
    layout_list();
    open_edit(k, true);
  }, LV_EVENT_CLICKED, nullptr);
  lv_obj_t *nl = label(g_new, g_f_mono, C_SOFT);
  lv_label_set_text(nl, "+  NEW ALARM");
  lv_obj_align(nl, LV_ALIGN_LEFT_MID, S(16), 0);
  g_lp_prev = button(g_list, LV_SYMBOL_LEFT, g_f_sym, [](lv_event_t *e) {
    if (g_lpage > 0) { g_lpage--; layout_list(); }
  }, 0);
  g_lp_next = button(g_list, LV_SYMBOL_RIGHT, g_f_sym, [](lv_event_t *e) {
    if (g_lpage + 1 < g_pages) { g_lpage++; layout_list(); }
  }, 0);
  lv_obj_set_size(g_lp_prev, S(64), S(38));
  lv_obj_set_size(g_lp_next, S(64), S(38));
  g_lp_lbl = label(g_list, shub::g_f_name, C_SOFT);
  show(g_list, false);
}

// ================= 設定頁(strip 形式)=================
enum { ST_TIME = 0, ST_DAYS, ST_SPKR, ST_SOUND, ST_N };
struct Strip { lv_obj_t *box, *bar, *code, *val, *chev, *body; lv_coord_t body_h; };
inline Strip g_st[ST_N];
inline lv_obj_t *g_ed = nullptr;
inline int g_ei = 0;          // 編輯中的鬧鐘
inline int g_open = -1;       // 展開中的 strip(-1 = 全收)
inline lv_obj_t *g_ed_title, *g_ed_stat, *g_ed_sw, *g_ed_del;
inline bool g_del_arm = false;                         // DELETE 按了一下,3 秒內再按 = 確定
inline uint32_t g_del_ms = 0;
inline lv_obj_t *g_rh, *g_rm;                          // TIME:時 / 分捲輪
inline lv_obj_t *g_dbtn[7], *g_qbtn[4];                // DAYS
static const int SP_ROWS = 3;
inline lv_obj_t *g_sp_row[SP_ROWS], *g_sp_def[SP_ROWS], *g_sp_prev, *g_sp_next, *g_sp_scan, *g_sp_msg;
inline int g_sp_page = 0;
inline IdNames g_sp_list;                              // SPKR 清單(第一筆 = 預設喇叭)
inline lv_obj_t *g_sbtn[3], *g_s_test, *g_s_info, *g_s_scan, *g_vbtn[4], *g_s_eng, *g_s_eng_btn;
inline bool g_testing = false;
inline uint32_t g_test_ms = 0;

inline lv_coord_t strip_w() { return shub::g_W - S(24); }

inline void layout_strips() {
  lv_coord_t y = S(60);
  const lv_coord_t sh = S(48);
  for (int k = 0; k < ST_N; k++) {
    Strip &s = g_st[k];
    const bool open = k == g_open;
    const lv_coord_t h = sh + (open ? s.body_h : 0);
    lv_obj_set_pos(s.box, S(12), y);
    lv_obj_set_size(s.box, strip_w(), h);
    lv_obj_set_size(s.bar, S(6), h);
    lv_obj_set_style_border_color(s.box, lv_color_hex(open ? C_BRIGHT : C_STRIP_EDGE), 0);
    lv_label_set_text(s.chev, open ? LV_SYMBOL_DOWN : LV_SYMBOL_RIGHT);
    show(s.body, open);
    y += h + S(6);
  }
}

inline void sp_rebuild() {
  g_sp_list.clear();
  g_sp_list.push_back({"", "DEFAULT  >  " + (g_def_spk.empty() ? std::string("NOT SET") : spk_name(g_def_spk))});
  if (g_local) g_sp_list.push_back({alarmpk::LOCAL_SPK_ID, alarmpk::LOCAL_SPK_NAME});
  for (auto &s : g_spks) g_sp_list.push_back(s);
  // 目前指定的喇叭不在清單裡(還沒掃 / HA 上已刪除)也要列出來,才看得到、改得掉
  const std::string &cur = g_cfg[g_ei].spk;
  bool found = cur.empty();
  for (auto &s : g_sp_list) if (s.first == cur) found = true;
  if (!found) g_sp_list.push_back({cur, spk_name(cur)});
}

inline void render_edit() {
  if (!g_ed || g_ei >= g_n) return;
  const Cfg &c = g_cfg[g_ei];
  char b[48];
  snprintf(b, sizeof(b), "ALARM %d", g_ei + 1);
  text(g_ed_title, b);
  text(g_ed_stat, status_str(g_ei));
  tcolor(g_ed_stat, g_ring == g_ei ? (g_snooze ? C_AMBER : C_RED) : C_AMBER);
  toggle_set(g_ed_sw, alarmpk::en(c.a));
  show(g_ed_del, g_ring < 0);
  btn_text(g_ed_del, g_del_arm ? "CONFIRM?" : "DELETE");
  lv_obj_set_style_border_color(g_ed_del, lv_color_hex(g_del_arm ? C_RED : 0x00A050), 0);
  tcolor(g_ed_del, g_del_arm ? C_RED : C_SOFT);
  const bool on = alarmpk::en(c.a);
  for (int k = 0; k < ST_N; k++) bcolor(g_st[k].bar, on ? C_GREEN : C_DARK);
  if (!sound_ok(g_ei)) bcolor(g_st[ST_SOUND].bar, C_AMBER);   // 響的時候會退回 DEFAULT

  // TIME
  snprintf(b, sizeof(b), "%02d:%02d", alarmpk::hh(c.a), alarmpk::mm(c.a));
  text(g_st[ST_TIME].val, b);
  if ((int) lv_roller_get_selected(g_rh) != alarmpk::hh(c.a)) lv_roller_set_selected(g_rh, alarmpk::hh(c.a), LV_ANIM_OFF);
  if ((int) lv_roller_get_selected(g_rm) != alarmpk::mm(c.a)) lv_roller_set_selected(g_rm, alarmpk::mm(c.a), LV_ANIM_OFF);
  // DAYS
  text(g_st[ST_DAYS].val, days_str(c.a));
  for (int k = 0; k < 7; k++) checked(g_dbtn[k], alarmpk::day_on(c.a, k));
  static const uint8_t QM[4] = {0x3E, 0x41, 0x7F, 0x00};
  for (int q = 0; q < 4; q++) checked(g_qbtn[q], alarmpk::dow(c.a) == QM[q]);
  // SPKR
  text(g_st[ST_SPKR].val, c.spk.empty() ? "DEFAULT  >  " + spk_name(g_def_spk) : spk_name(c.spk));
  sp_rebuild();
  const int pages = ((int) g_sp_list.size() + SP_ROWS - 1) / SP_ROWS;
  if (g_sp_page >= pages) g_sp_page = pages - 1;
  if (g_sp_page < 0) g_sp_page = 0;
  for (int r = 0; r < SP_ROWS; r++) {
    const int k = g_sp_page * SP_ROWS + r;
    const bool has = k < (int) g_sp_list.size();
    show(g_sp_row[r], has);
    show(g_sp_def[r], has && k > 0);
    if (!has) continue;
    btn_text(g_sp_row[r], g_sp_list[k].second.c_str());
    checked(g_sp_row[r], g_sp_list[k].first == c.spk);
    if (k > 0) checked(g_sp_def[r], g_sp_list[k].first == g_def_spk);
  }
  show(g_sp_prev, pages > 1);
  show(g_sp_next, pages > 1);
  if (!g_ha_ok) text(g_sp_msg, "SET HA URL / TOKEN IN WEB UI");
  else if (g_spk_st == 1) text(g_sp_msg, "SCANNING ...");
  else if (g_spk_st == -2) text(g_sp_msg, "BUSY  -  RETRYING ...");
  else if (g_spk_st == 401 || g_spk_st == 403) text(g_sp_msg, "TOKEN INVALID");
  else if (g_spk_st != 0 && g_spk_st != 200) text(g_sp_msg, "HA UNREACHABLE");
  else if (pages > 1) { snprintf(b, sizeof(b), "%d / %d", g_sp_page + 1, pages); text(g_sp_msg, b); }
  else text(g_sp_msg, "");
  show(g_sp_scan, g_ha_ok);
  // SOUND
  text(g_st[ST_SOUND].val, std::string(KIND[c.sound]) + "  >  " + sound_str(g_ei));
  for (int k = 0; k < 3; k++) checked(g_sbtn[k], c.sound == k);
  const bool local = alarmpk::is_local_spk(eff_spk(g_ei));
  const bool music = c.sound == alarmpk::SND_MUSIC, voice = c.sound == alarmpk::SND_VOICE;
  std::string info;
  if (local) info = "LOCAL SPEAKER PLAYS THE BUILT-IN TONE ONLY";
  else if (!g_ha_ok && c.sound != alarmpk::SND_DEFAULT) info = "SET HA URL / TOKEN IN WEB UI";
  else if (music) info = c.media.empty() ? "NO TRACK  -  TAP SCAN" : media_title(c);
  else if (c.sound == alarmpk::SND_DEFAULT) info = "PLAYS THE ALARM SOUND URL (WEB UI)";
  show(g_s_info, !voice || local || !g_ha_ok);
  text(g_s_info, info);
  show(g_s_scan, music && !local && g_ha_ok);
  for (int k = 0; k < 4; k++) {
    show(g_vbtn[k], voice && !local && g_ha_ok);
    checked(g_vbtn[k], (c.voice >> k) & 1);
  }
  show(g_s_eng, voice && !local && g_ha_ok);
  show(g_s_eng_btn, voice && !local && g_ha_ok);
  text(g_s_eng, "ENGINE  " + (g_engine.empty() ? std::string("NOT SET") : tts_name(g_engine)));
  show(g_s_test, g_ring < 0);   // 響鈴 / 貪睡中不試聽(會蓋掉響鈴中的聲音設定)
  btn_text(g_s_test, g_testing ? "STOP" : "TEST");
}

inline void render() {
  render_list();
  render_edit();
}

inline void close_edit() {
  if (g_testing && g_test) g_test(g_ei, false);
  g_testing = false;
  g_del_arm = false;
  if (g_ed && !lv_obj_has_flag(g_ed, LV_OBJ_FLAG_HIDDEN)) save(true);   // 編輯中的改動現在寫 flash
  if (g_ed) show(g_ed, false);
  layout_list();
}

inline void set_sound(int kind) {
  g_cfg[g_ei].sound = kind;
  save(false);
  render();
}

inline void open_scan_media();
inline void open_scan_tts();

inline Strip mk_strip(int k, const char *code, lv_coord_t body_h) {
  Strip s;
  s.box = strip_box(g_ed, &s.bar);
  s.body_h = body_h;
  lv_obj_add_event_cb(s.box, [](lv_event_t *e) {
    int k = (int) (intptr_t) lv_event_get_user_data(e);
    g_open = g_open == k ? -1 : k;
    layout_strips();
  }, LV_EVENT_CLICKED, (void *) (intptr_t) k);
  s.code = label(s.box, g_f_mono, C_SOFT);
  lv_label_set_text(s.code, code);
  lv_obj_set_pos(s.code, S(18), S(14));
  s.val = label(s.box, shub::g_f_name, C_TEXT);
  one_line(s.val, strip_w() - S(170));
  lv_obj_set_pos(s.val, S(110), S(11));
  s.chev = label(s.box, g_f_sym, C_DIM);
  lv_obj_align(s.chev, LV_ALIGN_TOP_RIGHT, -S(14), S(13));
  s.body = lv_obj_create(s.box);   // 預設可點:點在內容空白處不會收合 strip
  lv_obj_remove_style_all(s.body);
  lv_obj_clear_flag(s.body, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(s.body, S(18), S(48));
  lv_obj_set_size(s.body, strip_w() - S(30), body_h - S(6));
  return s;
}

inline lv_obj_t *mk_roller(lv_obj_t *par, const char *opts) {
  lv_obj_t *r = lv_roller_create(par);
  // 不用 INFINITE:那會把選項疊 7 份,60 分 × 7 列超過 LVGL 8 的座標上限(8191),整個捲輪變空白
  lv_roller_set_options(r, opts, LV_ROLLER_MODE_NORMAL);
  lv_obj_set_style_text_font(r, g_f_mid, 0);              // 字型要先設:可見列數依字高算
  lv_obj_set_style_text_line_space(r, S(14), 0);
  lv_roller_set_visible_row_count(r, 3);
  lv_obj_set_width(r, S(110));
  lv_obj_set_style_bg_color(r, lv_color_hex(0x0A2416), LV_PART_MAIN);
  lv_obj_set_style_text_color(r, lv_color_hex(C_DIM), LV_PART_MAIN);
  lv_obj_set_style_border_color(r, lv_color_hex(0x00A050), LV_PART_MAIN);
  lv_obj_set_style_border_width(r, 1, LV_PART_MAIN);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_GREEN), LV_PART_SELECTED);
  lv_obj_set_style_text_color(r, lv_color_hex(0x04180C), LV_PART_SELECTED);
  lv_obj_clear_flag(r, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(r, [](lv_event_t *e) {
    Cfg &c = g_cfg[g_ei];
    int h = lv_roller_get_selected(g_rh), m = lv_roller_get_selected(g_rm);
    if (h == alarmpk::hh(c.a) && m == alarmpk::mm(c.a)) return;
    commit_alarm(g_ei, alarmpk::set_m(alarmpk::set_h(c.a, h), m), false);
  }, LV_EVENT_VALUE_CHANGED, nullptr);
  return r;
}

inline void build_edit() {
  g_ed = overlay();
  // ---- 標題列:BACK、ALARM n、狀態、開關 ----
  lv_obj_t *back = button(g_ed, "BACK", shub::g_f_name, [](lv_event_t *e) { close_edit(); }, 0);
  lv_obj_set_size(back, S(96), S(40));
  lv_obj_set_pos(back, S(12), S(10));
  g_ed_title = label(g_ed, g_f_mid, C_BRIGHT);
  lv_obj_set_pos(g_ed_title, S(126), S(14));
  g_ed_stat = label(g_ed, shub::g_f_name, C_AMBER);
  lv_obj_set_pos(g_ed_stat, S(270), S(17));
#if RADAR_SQUARE
  show(g_ed_stat, false);   // 標題列放不下;NEXT / RINGING 看列表那一行
#endif
  g_ed_sw = toggle(g_ed, [](lv_event_t *e) {
    commit_alarm(g_ei, alarmpk::set_en(g_cfg[g_ei].a, lv_obj_has_state(g_ed_sw, LV_STATE_CHECKED)), false);
  }, 0);
  lv_obj_set_size(g_ed_sw, S(96), S(40));
  lv_obj_align(g_ed_sw, LV_ALIGN_TOP_RIGHT, -S(12), S(10));
  g_ed_del = button(g_ed, "DELETE", shub::g_f_name, [](lv_event_t *e) {
    if (!g_del_arm) {
      g_del_arm = true;
      g_del_ms = millis();
      render_edit();
      return;
    }
    if (g_testing && g_test) g_test(g_ei, false);
    g_testing = false;
    g_del_arm = false;
    remove(g_ei);
    show(g_ed, false);
    layout_list();
  }, 0);
  lv_obj_set_size(g_ed_del, S(120), S(40));
  lv_obj_align(g_ed_del, LV_ALIGN_TOP_RIGHT, -S(118), S(10));

  const lv_coord_t bw = strip_w() - S(30);   // strip 內容區寬度
  // ---- TIME:時 / 分捲輪,轉到就存(不需要 DONE)----
  g_st[ST_TIME] = mk_strip(ST_TIME, "TIME", S(140));
  {
    lv_obj_t *bd = g_st[ST_TIME].body;
    g_rh = mk_roller(bd, "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23");
    std::string mo;
    for (int m = 0; m < 60; m++) { char b[4]; snprintf(b, sizeof(b), "%02d", m); if (m) mo += '\n'; mo += b; }
    g_rm = mk_roller(bd, mo.c_str());
    lv_obj_align(g_rh, LV_ALIGN_TOP_MID, -S(80), 0);
    lv_obj_align(g_rm, LV_ALIGN_TOP_MID, S(80), 0);
    // 展開高度依捲輪實際高度(字高 × 3 列;1024 板的字型不是剛好 1.25 倍)
    lv_obj_update_layout(g_rh);
    const lv_coord_t rh = lv_obj_get_height(g_rh);
    g_st[ST_TIME].body_h = rh + S(14);
    lv_obj_set_height(bd, rh + S(8));
    lv_obj_t *colon = label(bd, g_f_clk, C_BRIGHT);
    lv_label_set_text(colon, ":");
    lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, (rh - lv_font_get_line_height(g_f_clk)) / 2);
  }
  // ---- DAYS:七個星期 + 快捷 ----
  g_st[ST_DAYS] = mk_strip(ST_DAYS, "DAYS", S(108));
  {
    lv_obj_t *bd = g_st[ST_DAYS].body;
    const lv_coord_t dw = (bw - 6 * S(8)) / 7;
    for (int k = 0; k < 7; k++) {
      g_dbtn[k] = button(bd, DAY2[k], shub::g_f_name, [](lv_event_t *e) {
        int k = (int) (intptr_t) lv_event_get_user_data(e);
        commit_alarm(g_ei, alarmpk::toggle_day(g_cfg[g_ei].a, k), false);
      }, k);
      lv_obj_set_size(g_dbtn[k], dw, S(42));
      lv_obj_set_pos(g_dbtn[k], k * (dw + S(8)), 0);
    }
    // ONCE = 星期全部取消:只響一次,響了自動關(同手機鬧鐘)
    static const char *const QN[4] = {"WEEKDAYS", "WEEKEND", "DAILY", "ONCE"};
    const lv_coord_t qw = (bw - 3 * S(8)) / 4;
    for (int q = 0; q < 4; q++) {
      g_qbtn[q] = button(bd, QN[q], shub::g_f_name, [](lv_event_t *e) {
        static const uint8_t QM[4] = {0x3E, 0x41, 0x7F, 0x00};
        const uint32_t a = g_cfg[g_ei].a;
        commit_alarm(g_ei, alarmpk::pack(alarmpk::en(a), QM[(int) (intptr_t) lv_event_get_user_data(e)],
                                         alarmpk::hh(a), alarmpk::mm(a)), false);
      }, q);
      lv_obj_set_size(g_qbtn[q], qw, S(42));
      lv_obj_set_pos(g_qbtn[q], q * (qw + S(8)), S(52));
    }
  }
  // ---- SPKR:清單(每頁 3 筆)、DEF = 設成預設喇叭、SCAN 重掃 ----
  g_st[ST_SPKR] = mk_strip(ST_SPKR, "SPKR", S(196));
  {
    lv_obj_t *bd = g_st[ST_SPKR].body;
    for (int r = 0; r < SP_ROWS; r++) {
      g_sp_row[r] = button(bd, "", shub::g_f_name, [](lv_event_t *e) {
        int k = g_sp_page * SP_ROWS + (int) (intptr_t) lv_event_get_user_data(e);
        if (k >= (int) g_sp_list.size()) return;
        g_cfg[g_ei].spk = g_sp_list[k].first;
        save(false);
        render();
      }, r);
      lv_obj_set_size(g_sp_row[r], bw - S(96), S(40));
      lv_obj_set_pos(g_sp_row[r], 0, r * S(46));
      lv_obj_t *l = lv_obj_get_child(g_sp_row[r], 0);
      one_line(l, bw - S(120));
      lv_obj_align(l, LV_ALIGN_LEFT_MID, S(10), 0);
      g_sp_def[r] = button(bd, "DEF", g_f_tiny, [](lv_event_t *e) {
        int k = g_sp_page * SP_ROWS + (int) (intptr_t) lv_event_get_user_data(e);
        if (k <= 0 || k >= (int) g_sp_list.size()) return;
        g_def_spk = g_sp_list[k].first;
        if (g_on_def_spk) g_on_def_spk(g_def_spk);
        render();
      }, r);
      lv_obj_set_size(g_sp_def[r], S(84), S(40));
      lv_obj_set_pos(g_sp_def[r], bw - S(84), r * S(46));
    }
    const lv_coord_t yc = SP_ROWS * S(46);
    g_sp_prev = button(bd, LV_SYMBOL_LEFT, g_f_sym, [](lv_event_t *e) { g_sp_page--; render_edit(); }, 0);
    g_sp_next = button(bd, LV_SYMBOL_RIGHT, g_f_sym, [](lv_event_t *e) { g_sp_page++; render_edit(); }, 0);
    g_sp_scan = button(bd, "SCAN", shub::g_f_name, [](lv_event_t *e) {
      g_spk_retry = 0;
      req_speakers();
      render_edit();
    }, 0);
    for (lv_obj_t *b : {g_sp_prev, g_sp_next}) lv_obj_set_size(b, S(64), S(40));
    lv_obj_set_size(g_sp_scan, S(110), S(40));
    lv_obj_set_pos(g_sp_prev, 0, yc);
    lv_obj_set_pos(g_sp_next, S(72), yc);
    lv_obj_set_pos(g_sp_scan, bw - S(110), yc);
    g_sp_msg = label(bd, shub::g_f_name, C_AMBER);
    lv_obj_set_pos(g_sp_msg, S(154), yc + S(8));
  }
  // ---- SOUND:DEFAULT / MUSIC / VOICE 三選一 + 試聽 ----
  g_st[ST_SOUND] = mk_strip(ST_SOUND, "SOUND", S(152));
  {
    lv_obj_t *bd = g_st[ST_SOUND].body;
    const lv_coord_t kw = std::min<lv_coord_t>(S(140), (bw - S(110) - 3 * S(8)) / 3);   // 右邊留給 TEST
    for (int k = 0; k < 3; k++) {
      g_sbtn[k] = button(bd, KIND[k], shub::g_f_name, [](lv_event_t *e) {
        set_sound((int) (intptr_t) lv_event_get_user_data(e));
      }, k);
      lv_obj_set_size(g_sbtn[k], kw, S(42));
      lv_obj_set_pos(g_sbtn[k], k * (kw + S(8)), 0);
    }
    g_s_test = button(bd, "TEST", shub::g_f_name, [](lv_event_t *e) {
      g_testing = !g_testing;
      g_test_ms = millis();
      if (g_test) g_test(g_ei, g_testing);
      render_edit();
    }, 0);
    lv_obj_set_size(g_s_test, S(110), S(42));
    lv_obj_set_pos(g_s_test, bw - S(110), 0);
    g_s_info = label(bd, shub::g_f_name, C_TEXT);
    one_line(g_s_info, bw - S(130));
    lv_obj_set_pos(g_s_info, S(4), S(62));
    g_s_scan = button(bd, "SCAN", shub::g_f_name, [](lv_event_t *e) { open_scan_media(); }, 0);
    lv_obj_set_size(g_s_scan, S(110), S(42));
    lv_obj_set_pos(g_s_scan, bw - S(110), S(52));
    static const char *const VN[4] = {"TIME", "WEATHER", "SENSORS", "FLIGHTS"};
    const lv_coord_t vw = (bw - 3 * S(8)) / 4;
    for (int k = 0; k < 4; k++) {
      g_vbtn[k] = button(bd, VN[k], shub::g_f_name, [](lv_event_t *e) {
        Cfg &c = g_cfg[g_ei];
        c.voice ^= 1 << (int) (intptr_t) lv_event_get_user_data(e);
        save(false);
        render();
      }, k);
      lv_obj_set_size(g_vbtn[k], vw, S(42));
      lv_obj_set_pos(g_vbtn[k], k * (vw + S(8)), S(52));
    }
    g_s_eng = label(bd, shub::g_f_name, C_TEXT);
    one_line(g_s_eng, bw - S(130));
    lv_obj_set_pos(g_s_eng, S(4), S(112));
    g_s_eng_btn = button(bd, "SCAN", shub::g_f_name, [](lv_event_t *e) { open_scan_tts(); }, 0);
    lv_obj_set_size(g_s_eng_btn, S(110), S(42));
    lv_obj_set_pos(g_s_eng_btn, bw - S(110), S(102));
  }
  layout_strips();
  show(g_ed, false);
}

inline void open_edit(int i, bool fresh) {
  if (i < 0 || i >= g_n || !g_built) return;
  if (!g_ed) build_edit();
  if (g_ei != i || fresh) { g_open = fresh ? ST_TIME : -1; g_sp_page = 0; }   // 新的一組:先設時間
  g_ei = i;
  g_del_arm = false;
  // 喇叭名稱要靠 SCAN;第一次進設定頁就順便掃
  if (g_ha_ok && g_spk_st == 0) { g_spk_retry = 0; req_speakers(); }
  if (g_ha_ok && g_tts.empty() && g_req_tts) g_req_tts();
  layout_strips();
  render_edit();
  show(g_ed, true);
  lv_obj_move_foreground(g_ed);
}

// ================= SCAN 清單(媒體庫 / TTS 引擎)=================
enum { SC_MEDIA = 0, SC_TTS = 1 };
struct Level { std::string id, type, title; bool play; };
inline lv_obj_t *g_sc = nullptr;
inline int g_sc_kind = SC_MEDIA;
inline std::vector<Level> g_stack;          // 瀏覽路徑;BACK 退一層
inline std::vector<Item> g_items;
inline int g_sc_st = 0;                     // 0 = 掃描中,其他 = HTTP 狀態
inline int g_sc_more = 0, g_sc_page = 0, g_sc_retry = 0, g_reveal = 0;
inline uint32_t g_sc_ms = 0;
static const int SC_ROWS = 7;
inline lv_obj_t *g_sc_title, *g_sc_stat, *g_sc_pick, *g_sc_scope, *g_sc_wait, *g_sc_prev, *g_sc_next, *g_sc_pg;
static const int SW_N = 5;                  // 掃描線 + 殘影
inline lv_obj_t *g_sw_line[SW_N];
inline shub::spark_pt_t g_sw_pt[SW_N][2];   // lv_line 的點:LVGL 9 是 lv_point_precise_t(見 sensors_hub.h)
inline int g_sw_ang = 0;
struct Row { lv_obj_t *box, *bar, *code, *name, *chev; };
inline Row g_row[SC_ROWS];
inline lv_timer_t *g_sc_tmr = nullptr;

inline void close_scan() {
  if (g_sc_tmr) { lv_timer_del(g_sc_tmr); g_sc_tmr = nullptr; }
  if (g_sc) { lv_obj_del_async(g_sc); g_sc = nullptr; }   // 常在自己的按鈕事件裡關:延後刪
}

inline const char *cls_code(const Item &it) {
  if (it.id.compare(0, 28, "media-source://radio_browser") == 0 && it.play) return "RADIO";
  const std::string &c = it.cls;
  if (c == "directory") return "FOLDER";
  if (c == "music" || c == "track") return "MUSIC";
  if (c == "playlist") return "PLAYLIST";
  if (c == "album") return "ALBUM";
  if (c == "artist") return "ARTIST";
  if (c == "app") return "SOURCE";
  if (c == "channel") return "RADIO";
  if (c == "podcast" || c == "episode") return "PODCAST";
  return it.expand ? "FOLDER" : "MEDIA";
}

inline void render_scan() {
  if (!g_sc) return;
  const bool loading = g_sc_st == 0 || g_sc_st == -2;
  show(g_sc_scope, loading);
  show(g_sc_wait, loading || (g_sc_st == 200 && g_items.empty()));
  char b[48];
  if (g_sc_st == 0) text(g_sc_wait, "SCANNING ...");
  else if (g_sc_st == -2) text(g_sc_wait, "BUSY  -  RETRYING ...");
  else if (g_sc_st == 200 && g_items.empty()) text(g_sc_wait, "EMPTY");
  if (loading) text(g_sc_stat, "");
  else if (g_sc_st == 401 || g_sc_st == 403) text(g_sc_stat, "TOKEN INVALID");
  else if (g_sc_st != 200) { snprintf(b, sizeof(b), "HA UNREACHABLE (%d)", g_sc_st); text(g_sc_stat, b); }
  else if (g_sc_more < 0) { snprintf(b, sizeof(b), "FIRST %d", (int) g_items.size()); text(g_sc_stat, b); }   // 讀到上限截斷
  else if (g_sc_more > 0) {
    snprintf(b, sizeof(b), "FIRST %d OF %d", (int) g_items.size(), (int) g_items.size() + g_sc_more);
    text(g_sc_stat, b);
  } else { snprintf(b, sizeof(b), "%d ITEM%s", (int) g_items.size(), g_items.size() == 1 ? "" : "S"); text(g_sc_stat, b); }
  show(g_sc_pick, g_sc_kind == SC_MEDIA && !g_stack.empty() && g_stack.back().play && !loading);

  const int pages = ((int) g_items.size() + SC_ROWS - 1) / SC_ROWS;
  if (g_sc_page >= pages) g_sc_page = pages > 0 ? pages - 1 : 0;
  const std::string cur = g_sc_kind == SC_TTS ? g_engine : g_cfg[g_ei].media;
  for (int r = 0; r < SC_ROWS; r++) {
    const int k = g_sc_page * SC_ROWS + r;
    const bool has = !loading && k < (int) g_items.size() && r < g_reveal;
    show(g_row[r].box, has);
    if (!has) continue;
    const Item &it = g_items[k];
    text(g_row[r].code, g_sc_kind == SC_TTS ? "TTS" : cls_code(it));
    text(g_row[r].name, it.title.empty() ? it.id : it.title);
    bcolor(g_row[r].bar, it.expand ? C_CYAN : C_GREEN);
    lv_label_set_text(g_row[r].chev, it.expand ? LV_SYMBOL_RIGHT : (it.play ? LV_SYMBOL_PLAY : ""));
    lv_obj_set_style_border_color(g_row[r].box, lv_color_hex(it.id == cur ? C_BRIGHT : C_STRIP_EDGE), 0);
  }
  show(g_sc_prev, pages > 1);
  show(g_sc_next, pages > 1);
  show(g_sc_pg, pages > 1);
  if (pages > 1) { snprintf(b, sizeof(b), "%d / %d", g_sc_page + 1, pages); text(g_sc_pg, b); }
}

inline void scan_request() {
  g_sc_st = 0;
  g_items.clear();
  g_sc_page = 0;
  g_reveal = 0;
  g_sc_ms = millis();
  if (g_sc_kind == SC_TTS) { if (g_req_tts) g_req_tts(); }
  else if (g_req_browse && !g_stack.empty()) g_req_browse(eff_spk(g_ei), g_stack.back().id, g_stack.back().type);
  if (g_sc) text(g_sc_title, g_sc_kind == SC_TTS ? std::string("TTS ENGINES") : g_stack.back().title);
  render_scan();
}

inline void scan_pick(const Item &it) {
  if (g_sc_kind == SC_TTS) {
    g_engine = it.id;
    if (g_on_engine) g_on_engine(it.id);
  } else {
    if (it.id.size() >= sizeof(Slot::media)) {   // 存不下(極少見的超長網址)
      text(g_sc_stat, "ID TOO LONG");
      return;
    }
    Cfg &c = g_cfg[g_ei];
    c.media = it.id;
    c.mtype = it.type;
    c.mtitle = it.title;
    c.sound = alarmpk::SND_MUSIC;
    save(false);
  }
  close_scan();
  render();
}

inline void scan_tap(int r) {
  const int k = g_sc_page * SC_ROWS + r;
  if (k >= (int) g_items.size()) return;
  const Item it = g_items[k];
  if (g_sc_kind == SC_MEDIA && it.expand && g_stack.size() < 10) {
    g_stack.push_back({it.id, it.type, it.title, it.play});
    scan_request();
  } else if (it.play || g_sc_kind == SC_TTS) {
    scan_pick(it);
  }
}

inline void open_scan(int kind) {
  close_scan();
  g_sc_kind = kind;
  g_sc = overlay();
  const lv_coord_t W = shub::g_W, H = shub::g_H;
  lv_obj_t *back = button(g_sc, "BACK", shub::g_f_name, [](lv_event_t *e) {
    if (g_sc_kind == SC_MEDIA && g_stack.size() > 1) { g_stack.pop_back(); scan_request(); }
    else close_scan();
  }, 0);
  lv_obj_set_size(back, S(96), S(40));
  lv_obj_set_pos(back, S(12), S(10));
  g_sc_title = label(g_sc, shub::g_f_name, C_BRIGHT);
#if RADAR_SQUARE
  one_line(g_sc_title, W - S(270));   // 狀態搬到最下面,跟翻頁同一列
#else
  one_line(g_sc_title, W - S(440));
#endif
  lv_obj_set_pos(g_sc_title, S(124), S(18));
  g_sc_stat = label(g_sc, shub::g_f_name, C_AMBER);
#if RADAR_SQUARE
  lv_obj_align(g_sc_stat, LV_ALIGN_BOTTOM_RIGHT, -S(12), -S(16));
#else
  lv_obj_align(g_sc_stat, LV_ALIGN_TOP_RIGHT, -S(150), S(18));
#endif
  // 資料夾本身可播(播放清單、專輯):整個挑起來
  g_sc_pick = button(g_sc, "USE ALL", shub::g_f_name, [](lv_event_t *e) {
    if (g_stack.empty()) return;
    const Level &l = g_stack.back();
    Item it;
    it.id = l.id; it.type = l.type; it.title = l.title; it.play = true;
    scan_pick(it);
  }, 0);
  lv_obj_set_size(g_sc_pick, S(126), S(40));
  lv_obj_align(g_sc_pick, LV_ALIGN_TOP_RIGHT, -S(12), S(10));

  // 掃描中:小雷達鏡面,掃描線帶殘影轉圈
  const lv_coord_t R = S(70);
  g_sc_scope = lv_obj_create(g_sc);
  lv_obj_remove_style_all(g_sc_scope);
  lv_obj_clear_flag(g_sc_scope, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(g_sc_scope, 2 * R + 1, 2 * R + 1);
  lv_obj_align(g_sc_scope, LV_ALIGN_CENTER, 0, -S(20));
  for (int k = 0; k < 2; k++) {   // 外圈 + 半徑一半的距離環
    lv_obj_t *ring = lv_obj_create(g_sc_scope);
    lv_obj_remove_style_all(ring);
    lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);
    const lv_coord_t r = k ? R / 2 : R;
    lv_obj_set_size(ring, 2 * r + 1, 2 * r + 1);
    lv_obj_center(ring);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring, k ? 1 : S(2), 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(k ? 0x1E4A32 : 0x00A050), 0);
  }
  for (int k = SW_N - 1; k >= 0; k--) {
    lv_obj_t *l = g_sw_line[k] = lv_line_create(g_sc_scope);
    lv_obj_set_style_line_width(l, k ? S(2) : S(3), 0);
    lv_obj_set_style_line_color(l, lv_color_hex(k ? C_GREEN : C_BRIGHT), 0);
    lv_obj_set_style_line_opa(l, (lv_opa_t) (255 - k * 48), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    g_sw_pt[k][0] = g_sw_pt[k][1] = {R, R};
    lv_line_set_points(l, g_sw_pt[k], 2);
  }
  g_sc_wait = label(g_sc, shub::g_f_name, C_BRIGHT);
  lv_obj_align(g_sc_wait, LV_ALIGN_CENTER, 0, R);

  for (int r = 0; r < SC_ROWS; r++) {
    Row &w = g_row[r];
    w.box = strip_box(g_sc, &w.bar);
    lv_obj_set_pos(w.box, S(12), S(60) + r * S(52));
    lv_obj_set_size(w.box, W - S(24), S(46));
    lv_obj_set_size(w.bar, S(6), S(46));
    lv_obj_add_event_cb(w.box, [](lv_event_t *e) { scan_tap((int) (intptr_t) lv_event_get_user_data(e)); },
                        LV_EVENT_CLICKED, (void *) (intptr_t) r);
    w.code = label(w.box, g_f_mono, C_SOFT);
    lv_obj_set_pos(w.code, S(18), S(12));
    w.name = label(w.box, shub::g_f_name, C_TEXT);
    one_line(w.name, W - S(210));
    lv_obj_set_pos(w.name, S(128), S(9));
    w.chev = label(w.box, g_f_sym, C_DIM);
    lv_obj_align(w.chev, LV_ALIGN_RIGHT_MID, -S(14), 0);
    show(w.box, false);
  }
  const lv_coord_t yf = H - S(48);
  g_sc_prev = button(g_sc, LV_SYMBOL_LEFT, g_f_sym, [](lv_event_t *e) {
    if (g_sc_page > 0) { g_sc_page--; g_reveal = SC_ROWS; render_scan(); }
  }, 0);
  g_sc_next = button(g_sc, LV_SYMBOL_RIGHT, g_f_sym, [](lv_event_t *e) {
    if ((g_sc_page + 1) * SC_ROWS < (int) g_items.size()) { g_sc_page++; g_reveal = 0; render_scan(); }
  }, 0);
  lv_obj_set_size(g_sc_prev, S(80), S(40));
  lv_obj_set_size(g_sc_next, S(80), S(40));
  lv_obj_set_pos(g_sc_prev, S(12), yf);
  lv_obj_set_pos(g_sc_next, S(100), yf);
  g_sc_pg = label(g_sc, shub::g_f_name, C_SOFT);
  lv_obj_set_pos(g_sc_pg, S(196), yf + S(8));

  // 掃描線轉動 + 結果一條條出現(像雷達抓到目標)
  g_sc_tmr = lv_timer_create([](lv_timer_t *t) {
    if (!g_sc) return;
    if (g_sc_st == 0 || g_sc_st == -2) {
      g_sw_ang = (g_sw_ang + 9) % 360;
      const lv_coord_t R = S(70);
      for (int k = 0; k < SW_N; k++) {
        const float a = (g_sw_ang - k * 7) * 0.0174533f;
        g_sw_pt[k][1] = {(lv_coord_t) (R + lroundf(R * cosf(a))), (lv_coord_t) (R + lroundf(R * sinf(a)))};
        lv_line_set_points(g_sw_line[k], g_sw_pt[k], 2);
      }
    } else if (g_reveal < SC_ROWS) {
      g_reveal++;
      render_scan();
    }
  }, 40, nullptr);
  lv_obj_move_foreground(g_sc);
}

inline void open_scan_media() {
  const std::string spk = eff_spk(g_ei);
  if (spk.empty() || alarmpk::is_local_spk(spk)) {   // 媒體庫是「這個喇叭能播什麼」,沒有 HA 喇叭就沒得瀏覽
    text(g_s_info, "PICK AN HA SPEAKER FIRST (SPKR)");
    return;
  }
  g_stack.clear();
  g_stack.push_back({"", "", "MEDIA", false});
  g_sc_retry = 0;
  open_scan(SC_MEDIA);
  scan_request();
}
inline void open_scan_tts() {
  g_sc_retry = 0;
  open_scan(SC_TTS);
  scan_request();
}

// ================= yaml 呼叫 =================
inline IdNames parse_lines(const std::string &raw) {   // "id|name" 每行一筆
  IdNames v;
  size_t pos = 0;
  while (pos < raw.size()) {
    size_t nl = raw.find('\n', pos);
    if (nl == std::string::npos) nl = raw.size();
    std::string line = raw.substr(pos, nl - pos);
    pos = nl + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t bar = line.find('|');
    if (bar == std::string::npos || bar == 0) continue;
    v.push_back({line.substr(0, bar), line.substr(bar + 1)});
  }
  return v;
}

inline void on_speakers(const std::string &raw, int st) {
  g_spk_st = (st == -2 && g_spk_retry >= 5) ? -1 : st;   // -2 = 佇列滿:tick() 稍後重送
  if (st == 200) g_spks = parse_lines(raw);
  render();
}

inline void on_tts(const std::string &raw, int st) {
  if (st == 200) g_tts = parse_lines(raw);
  if (g_sc && g_sc_kind == SC_TTS) {
    if (st == -2 && g_sc_retry < 5) { g_sc_st = -2; render_scan(); return; }
    g_sc_st = st;
    g_items.clear();
    for (auto &t : g_tts) { Item it; it.id = t.first; it.title = t.second; it.play = true; g_items.push_back(it); }
    g_reveal = 0;
    render_scan();
  }
  render_edit();
}

inline void on_browse(std::vector<Item> items, const std::string &title, const std::string &req, int more, int st) {
  if (!g_sc || g_sc_kind != SC_MEDIA || g_stack.empty() || req != g_stack.back().id) return;   // 過時的結果
  if (st == -2 && g_sc_retry < 5) { g_sc_st = -2; render_scan(); return; }   // 佇列滿:tick() 稍後重送
  g_sc_st = st;
  g_sc_more = more;
  g_items.clear();
  for (auto &it : items) {
    if (it.id.compare(0, 18, "media-source://tts") == 0) continue;   // TTS 走 VOICE,不是曲目
    g_items.push_back(std::move(it));
  }
  if (g_stack.size() == 1 && !title.empty()) g_stack.back().title = title;
  text(g_sc_title, g_stack.back().title);
  g_reveal = 0;
  render_scan();
}

// 每秒(時鐘頁顯示中):NEXT 倒數、SCAN 重試 / 逾時、試聽自動結束
inline void tick(int wd, int hour, int minute) {
  if (!g_built) return;
  if (wd != g_wd || hour != g_hour || minute != g_min) {
    g_wd = wd; g_hour = hour; g_min = minute;
    calc_next();
    render();
  }
  if (g_sc && g_sc_st == -2 && millis() - g_sc_ms > 3000) {   // 背景佇列滿(多半是剛開機):隔 3 秒再送
    g_sc_retry++;
    scan_request();
  } else if (g_sc && g_sc_st == 0 && millis() - g_sc_ms > 30000) {   // http 逾時是 20 秒,再多就是沒回來
    g_sc_st = -1;
    render_scan();
  }
  if (g_spk_st == -2 && millis() - g_spk_ms > 3000) {
    g_spk_retry++;
    req_speakers();
    render_edit();
  }
  if (g_del_arm && millis() - g_del_ms > 3000) {   // DELETE 沒在 3 秒內確認:取消
    g_del_arm = false;
    render_edit();
  }
  if (g_testing && millis() - g_test_ms > 60000) {   // 試聽最多一分鐘,按鈕回到 TEST
    g_testing = false;
    render_edit();
  }
}

inline void changed() {
  calc_next();
  render();
}

// yaml 每秒(時鐘頁顯示中)把網頁 / HA 也能改的設定交進來;有變才重畫
inline void sync(const std::string &def_spk, const std::string &engine, bool ha_ok, bool local) {
  if (def_spk == g_def_spk && engine == g_engine && ha_ok == g_ha_ok && local == g_local) return;
  g_def_spk = def_spk;
  g_engine = engine;
  g_ha_ok = ha_ok;
  g_local = local;
  changed();
}

inline void build(const lv_font_t *f_clk, const lv_font_t *f_mid, const lv_font_t *f_mono, const lv_font_t *f_tiny,
                  const lv_font_t *f_sym) {
  if (g_built || !shub::g_page) return;
  g_built = true;
  g_f_clk = f_clk; g_f_mid = f_mid; g_f_mono = f_mono; g_f_tiny = f_tiny; g_f_sym = f_sym;
  build_list();
  calc_next();
  shub::g_alarm_place = place;
}

}  // namespace alarmui
