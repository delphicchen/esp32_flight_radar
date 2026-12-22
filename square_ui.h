#pragma once
// 480x480 方形版面(PLAN_480.md):左上 400x400 內容區、右欄 8 顆鈕、下方資訊列。
// 右欄 / 下方列 / SYS 分頁列在 top layer,所有頁面共用;這裡只負責「現在在哪個畫面 → 誰顯示、誰反白」。
// 元件都在 ui/ui_480x480.yaml(tools/make_ui_480.py 產生),由那邊的 sq_init 交進來。
#include "lvgl.h"

namespace sq {
enum View { V_RADAR, V_LIST, V_CLK, V_SENSOR, V_CTRL, V_ALM, V_SETUP, V_ATC, V_NET, V_INFO };

struct Ui {
  lv_obj_t *main_pg, *clock_pg, *set_pg, *net_pg;
  lv_obj_t *rail, *bar, *bar_clk, *bar_sel, *tabbar, *atc_panel, *info_panel, *keypad;
  lv_obj_t *b_clk, *b_sys, *b_alm, *b_ctrl, *b_sens, *handle_l;
  lv_obj_t *tab[4];    // SETUP / ATC / NET / INFO
  lv_obj_t *info[7];   // radar_show_sysinfo 的七行
  const bool *info_on, *list_on;
  const int *sys_tab;
  const std::string *sel;
};
inline Ui u{};
inline bool g_ready = false;

inline View view() {
  lv_obj_t *s = lv_scr_act();
  if (s == u.set_pg) return V_SETUP;
  if (s == u.net_pg) return V_NET;
  if (s == u.clock_pg) {
    if (shub::g_mode == shub::M_ALARM) return V_ALM;
    if (shub::g_big) return V_CLK;
    return shub::g_mode == shub::M_CTRL ? V_CTRL : V_SENSOR;
  }
  if (*u.info_on) return *u.sys_tab == 1 ? V_ATC : V_INFO;
  return *u.list_on ? V_LIST : V_RADAR;
}

inline void paint(lv_obj_t *b, bool on, uint32_t fill, uint32_t ink_on, uint32_t ink_off) {
  lv_obj_set_style_bg_color(b, lv_color_hex(on ? fill : 0x040C08), 0);
  lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(on ? ink_on : ink_off), 0);
}

// 狀態有變才動元件;core 的 atc_panel_sync 會先照橫式版規則排一次,那裡用 force 蓋回來
inline void sync(bool force = false) {
  if (!g_ready) return;
  const View v = view();
  const bool sel = !u.sel->empty();
  static int last = -1;
  const int sig = (int) v * 2 + sel;
  if (sig == last && !force) return;
  if (sig != last) lvq::show(u.keypad, false);
  last = sig;
  const bool sys = v >= V_SETUP;
  paint(u.b_clk, v == V_CLK, 0x00C060, 0x04180C, 0x00C060);
  paint(u.b_sys, sys, 0x00C060, 0x04180C, 0x00C060);
  paint(u.b_alm, v == V_ALM, 0xE8A020, 0x201200, 0xE8A020);
  paint(u.b_ctrl, v == V_CTRL, 0x00C060, 0x04180C, 0x00C060);
  paint(u.b_sens, v == V_SENSOR, 0x00C060, 0x04180C, 0x00C060);
  lvq::show(u.tabbar, sys);
  for (int i = 0; i < 4; i++) paint(u.tab[i], (int) v == V_SETUP + i, 0xE8A020, 0x201200, 0xE8A020);
  lvq::show(u.atc_panel, v == V_ATC);
  lvq::show(u.info_panel, v == V_INFO);
  lvq::show(u.rail, v != V_NET);   // 全寬鍵盤要用到整個下半部
  lvq::show(u.bar, v != V_NET);
  lvq::show(u.bar_clk, !sel);
  lvq::show(u.bar_sel, sel);
  lv_label_set_text(u.handle_l, v == V_LIST ? LV_SYMBOL_DOWN : LV_SYMBOL_UP);
}
}  // namespace sq
