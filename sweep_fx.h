#pragma once
// 掃描線的 CRT 效果(仿 P7 螢光粉:電子束打到時先閃一下,再是長餘暉,先快後慢地暗下去)
//  - 掃描線:亮白綠的細芯 + 寬而淡的綠色光暈
//  - 扇形:掃描線後面的餘暉,顆粒消融(設定見 sweepfx 開頭;SWEEP_GRAIN 0 = 階梯漸層)
//  - 海岸線與距離環:被掃到時亮起,在扇形範圍內暗回底色
//  - 飛機:被掃到時閃白,之後 ~ 1/(1+t/τ) 漸回原色,約一圈的 92%(τ = 一圈的 5%)
//
// 以上(飛機除外)全部畫在同一個蓋住雷達畫布的物件裡(coastfx::g_obj),每幀只把
// 「上一幀到這一幀各階交界掃過的細楔形」標成要重畫(沿扇形方向切細帶,見 coastfx::step)。原本掃描線 /
// 光暈 / 扇形各是一個物件、每幀失效整個外接矩形:指向 45° 時外接矩形接近 (R/√2)² —— 1024x600 的 5B
// 上約 4 萬像素,12 秒一圈每 3 秒碰到一次斜角,肉眼看得到週期性卡頓。
// 兩個分支共用(LVGL 8 / 9 的畫圖 API 不同,用 #if 分開)。
#include <algorithm>
#include <cmath>
#include <string>
#if LVGL_VERSION_MAJOR >= 9
#include "draw/lv_draw_private.h"   // lv_draw_task_t 的內容(fxr::target 檢查任務是否都畫完)
#endif

// ---------------- lv_line 只失效自己的外接矩形 ----------------
// lv_line 的物件大小是「物件原點到最遠的點」(lv_line.c GET_SELF_SIZE)。放在頁面原點、用頁面座標
// 給點時,每次改點都會失效「頁面左上角到線尾」整塊。速度向量 / 選中航跡每秒更新:5B 上每秒一幀
// 重畫約 29 萬像素、180ms(掃描線以前也是同一個問題)。這裡把物件移到點的外接矩形左上角,
// 點就地改成相對座標(呼叫端的陣列本來就是 static,LVGL 只存指標)。
namespace lineutil {
template <typename P>
inline void set_points(lv_obj_t *ln, P *pts, int n) {
  if (n <= 0) { lv_line_set_points(ln, pts, 0); return; }
  lv_coord_t m = lv_obj_get_style_line_width(ln, LV_PART_MAIN) / 2 + 1;
  lv_coord_t x1 = (lv_coord_t) pts[0].x, y1 = (lv_coord_t) pts[0].y;
  for (int i = 1; i < n; i++) {
    x1 = LV_MIN(x1, (lv_coord_t) pts[i].x);
    y1 = LV_MIN(y1, (lv_coord_t) pts[i].y);
  }
  x1 -= m;
  y1 -= m;
  for (int i = 0; i < n; i++) { pts[i].x -= x1; pts[i].y -= y1; }
  lv_obj_set_pos(ln, x1, y1);
  lv_line_set_points(ln, pts, n);
}
}  // namespace lineutil

// ---------------- 值有變才設定 ----------------
// LVGL 8 的 set_pos / set_style_* / clear_flag(HIDDEN) 不管值有沒有變都會失效整個物件。
// 每秒的航班更新對每架飛機無條件呼叫一串:5B 上每秒多畫 10 萬多像素(每個標記容器 164×92)。
namespace lvq {
inline bool ceq(lv_color_t a, lv_color_t b) {
#if LVGL_VERSION_MAJOR >= 9
  return lv_color_eq(a, b);
#else
  return a.full == b.full;
#endif
}
inline void pos(lv_obj_t *o, lv_coord_t x, lv_coord_t y) {
  if (lv_obj_get_style_x(o, LV_PART_MAIN) != x || lv_obj_get_style_y(o, LV_PART_MAIN) != y)
    lv_obj_set_pos(o, x, y);
}
inline void show(lv_obj_t *o, bool on) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == !on) return;
  if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
// 航跡 / 殘影點:40 架 × 6 點大多時候都藏著,但 LVGL 每個重畫區仍會逐一檢查(S3 約佔每幀一成)。
// 每架的 6 點放進一個 1×1 的群組,全藏時把群組也藏起來,LVGL 就不會往下走。
// 群組靠 OVERFLOW_VISIBLE 畫出範圍外的點;切換群組本身不失效(點自己會)
inline void group_hidden(lv_obj_t *g, bool hide) {
  if (lv_obj_has_flag(g, LV_OBJ_FLAG_HIDDEN) == hide) return;
#if LVGL_VERSION_MAJOR >= 9
  lv_display_t *d = lv_obj_get_display(g);
  lv_display_enable_invalidation(d, false);
#else
  lv_disp_t *d = lv_obj_get_disp(g);
  lv_disp_enable_invalidation(d, false);
#endif
  if (hide) lv_obj_add_flag(g, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(g, LV_OBJ_FLAG_HIDDEN);
#if LVGL_VERSION_MAJOR >= 9
  lv_display_enable_invalidation(d, true);
#else
  lv_disp_enable_invalidation(d, true);
#endif
}
// 把 n 個點收進新群組,放在 par 的第 index 層
inline void group(lv_obj_t *par, lv_obj_t **o, int n, int32_t index) {
  lv_obj_t *g = lv_obj_create(par);
  lv_obj_remove_style_all(g);
  lv_obj_set_pos(g, 0, 0);
  lv_obj_set_size(g, 1, 1);
  lv_obj_clear_flag(g, (lv_obj_flag_t) (LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_add_flag(g, (lv_obj_flag_t) (LV_OBJ_FLAG_OVERFLOW_VISIBLE | LV_OBJ_FLAG_USER_1));
  lv_obj_move_to_index(g, index);
  bool any = false;
  for (int i = 0; i < n; i++) {
    lv_obj_set_parent(o[i], g);
    any |= !lv_obj_has_flag(o[i], LV_OBJ_FLAG_HIDDEN);
  }
  group_hidden(g, !any);
}
// 群組裡的點用這個顯示 / 隱藏:先開群組再顯示點、點全藏了才關群組,失效區才會算對
inline void show_dot(lv_obj_t *o, bool on) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == !on) return;
  lv_obj_t *g = lv_obj_get_parent(o);
  const bool grouped = lv_obj_has_flag(g, LV_OBJ_FLAG_USER_1);
  if (on && grouped) group_hidden(g, false);
  show(o, on);
  if (on || !grouped) return;
  for (uint32_t i = 0, n = lv_obj_get_child_cnt(g); i < n; i++)
    if (!lv_obj_has_flag(lv_obj_get_child(g, i), LV_OBJ_FLAG_HIDDEN)) return;
  group_hidden(g, true);
}
inline void text_color(lv_obj_t *o, lv_color_t c) {
  if (!ceq(lv_obj_get_style_text_color(o, LV_PART_MAIN), c)) lv_obj_set_style_text_color(o, c, 0);
}
inline void bg_color(lv_obj_t *o, lv_color_t c) {
  if (!ceq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}
inline void recolor(lv_obj_t *o, lv_color_t c) {
#if LVGL_VERSION_MAJOR >= 9
  if (!ceq(lv_obj_get_style_image_recolor(o, LV_PART_MAIN), c)) lv_obj_set_style_image_recolor(o, c, 0);
#else
  if (!ceq(lv_obj_get_style_img_recolor(o, LV_PART_MAIN), c)) lv_obj_set_style_img_recolor(o, c, 0);
#endif
}
inline void recolor_opa(lv_obj_t *o, lv_opa_t v) {
#if LVGL_VERSION_MAJOR >= 9
  if (lv_obj_get_style_image_recolor_opa(o, LV_PART_MAIN) != v) lv_obj_set_style_image_recolor_opa(o, v, 0);
#else
  if (lv_obj_get_style_img_recolor_opa(o, LV_PART_MAIN) != v) lv_obj_set_style_img_recolor_opa(o, v, 0);
#endif
}
inline void border(lv_obj_t *o, lv_color_t c, lv_coord_t w) {
  if (!ceq(lv_obj_get_style_border_color(o, LV_PART_MAIN), c)) lv_obj_set_style_border_color(o, c, 0);
  if (lv_obj_get_style_border_width(o, LV_PART_MAIN) != w) lv_obj_set_style_border_width(o, w, 0);
}
inline void size(lv_obj_t *o, lv_coord_t w, lv_coord_t h) {
  if (lv_obj_get_style_width(o, LV_PART_MAIN) != w || lv_obj_get_style_height(o, LV_PART_MAIN) != h)
    lv_obj_set_size(o, w, h);
}
inline void radius(lv_obj_t *o, lv_coord_t r) {
  if (lv_obj_get_style_radius(o, LV_PART_MAIN) != r) lv_obj_set_style_radius(o, r, 0);
}
inline void line_color(lv_obj_t *o, lv_color_t c) {
  if (!ceq(lv_obj_get_style_line_color(o, LV_PART_MAIN), c)) lv_obj_set_style_line_color(o, c, 0);
}
inline void text(lv_obj_t *l, const char *t) {
  const char *o = lv_label_get_text(l);
  if (!o || strcmp(o, t) != 0) lv_label_set_text(l, t);
}
}  // namespace lvq

// ---------------- 飛機圖示:角度變了才轉 ----------------
// lv_img_set_angle 是每次重畫都逐像素反鋸齒旋轉 + 換色,掃描線每幀都會經過好幾架,約佔 LVGL 繪圖三成。
// 改成轉一次存成只有透明度的圖(A8,放 PSRAM,每架最多 AC_ICO_MAX 見方),重畫時直接用圖示顏色貼上。
// 取樣方式(以第 14 個像素為軸心、雙線性)與 LVGL 相同。沒有記憶體時退回 lv_img_set_angle
// 有機型時(tile != nullptr)改從 96x96 輪廓縮小 + 旋轉一次做完;取樣點較多,所以航向差 2 度以上才重算
namespace acicon {
struct Ico { uint8_t *px; int16_t ang, sil; uint8_t n; lv_img_dsc_t dsc; };
inline Ico g_ico[AC_SLOTS];
inline const lv_img_dsc_t *g_src = nullptr;      // 原圖(朝北)
// tw x tw 的輪廓 → n x n(tw 是偶數,最大 96)。先 2x2 平均成半尺寸(依序讀,快),再旋轉取樣:每個輸出像素取
// ss x ss 點平均。直接在原圖上取樣點數多兩倍以上,白牌實測一張 1.7 ms;飛機同時出現時會頓
// 沒有記憶體時回 false
inline bool shrink(uint8_t *o, const uint8_t *tile, int tw, int n, int16_t ang) {
  const int hw = tw / 2;
  static uint8_t *half = nullptr;                            // 2.3 KB,放 PSRAM:大螢幕 S3 的內部 RAM 很緊
  if (!half) half = (uint8_t *) heap_caps_malloc((size_t) hw * hw, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!half) return false;
  for (int y = 0; y < hw; y++) {
    const uint8_t *a = tile + (size_t) y * 2 * tw, *b = a + tw;
    uint8_t *q = half + y * hw;
    for (int x = 0; x < hw; x++, a += 2, b += 2) *q++ = (uint8_t) ((a[0] + a[1] + b[0] + b[1] + 2) >> 2);
  }
  const int ss = (hw + n - 1) / n < 2 ? 2 : (hw + n - 1) / n, m = n * ss;
  const float t = ang * 0.1f * 3.14159265f / 180.0f, k = 65536.0f * hw / m;
  const int32_t s = (int32_t) lroundf(sinf(t) * k), c = (int32_t) lroundf(cosf(t) * k), mid = hw * 32768;
  const int gain = (n >= 28 ? 256 : 256 + (28 - n) * 14) / (ss * ss);   // 越小的圖細節越淡,補亮一點
  uint16_t acc[AC_ICO_MAX];                                  // 最多 4x4 點 x 255,放得下
  for (int y = 0; y < n; y++) {
    memset(acc, 0, n * sizeof(acc[0]));
    for (int j = 0; j < ss; j++) {
      const int32_t v = 2 * (y * ss + j) + 1 - m;            // 離中心幾個半取樣點
      int32_t sx = mid + ((1 - m) * c + v * s) / 2, sy = mid + ((m - 1) * s + v * c) / 2;
      for (int x = 0; x < n; x++) {
        int sum = 0;
        for (int i = 0; i < ss; i++, sx += c, sy -= s) {
          const unsigned ix = (unsigned) (sx >> 16), iy = (unsigned) (sy >> 16);
          if (ix < (unsigned) hw && iy < (unsigned) hw) sum += half[iy * hw + ix];
        }
        acc[x] += sum;
      }
    }
    for (int x = 0; x < n; x++) {
      const int a = acc[x] * gain >> 8;
      *o++ = (uint8_t) (a > 255 ? 255 : a);
    }
  }
  return true;
}
// 圖示內容換好了:大小有變(或第一次)要重設來源,否則只要重畫
inline void put(Ico &I, lv_obj_t *img, int n, int16_t ang, int16_t sil) {
  const bool again = I.ang < 0 || I.n != n;
  I.ang = ang; I.sil = sil; I.n = (uint8_t) n;
  if (!again) { lv_obj_invalidate(img); return; }
  I.dsc.header.w = n; I.dsc.header.h = n;
#if LVGL_VERSION_MAJOR >= 9
  I.dsc.header.stride = n;
#endif
  I.dsc.data_size = (uint32_t) n * n;
  lv_img_set_src(img, &I.dsc);
}
inline void set(int k, lv_obj_t *img, int16_t ang, const uint8_t *tile = nullptr, int tw = 0, int16_t sil = -1, int n = 0) {   // ang:0.1 度
  Ico &I = g_ico[k];
  if (!I.px) {
    const lv_img_dsc_t *src = (const lv_img_dsc_t *) lv_img_get_src(img);
#if LVGL_VERSION_MAJOR >= 9
    const bool ok = src && src->header.cf == LV_COLOR_FORMAT_RGB565A8;
#else
    const bool ok = src && src->header.cf == LV_IMG_CF_TRUE_COLOR_ALPHA;
#endif
    const size_t full = std::max((size_t) src->header.w * src->header.h, (size_t) AC_ICO_MAX * AC_ICO_MAX);
    if (ok) I.px = (uint8_t *) heap_caps_malloc(full, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!I.px) { lv_img_set_angle(img, ang); return; }
    g_src = src;
    I.ang = -1;
    I.dsc = *src;
#if LVGL_VERSION_MAJOR >= 9
    I.dsc.header.cf = LV_COLOR_FORMAT_A8;
    I.dsc.header.stride = src->header.w;
#else
    I.dsc.header.cf = LV_IMG_CF_ALPHA_8BIT;
#endif
    I.dsc.data_size = (uint32_t) src->header.w * src->header.h;
    I.dsc.data = I.px;
  }
  if (tile) {
    int d = abs(ang - I.ang);
    if (d > 1800) d = 3600 - d;
    if (I.ang >= 0 && I.sil == sil && I.n == n && d < 20) return;
    if (shrink(I.px, tile, tw, n, ang)) { put(I, img, n, ang, sil); return; }
  }
  if (I.ang == ang && I.sil < 0) return;
  const int w = g_src->header.w, h = g_src->header.h, mx = w / 2, my = h / 2;
  const uint8_t *d = g_src->data;
  auto A = [&](int x, int y) -> int {
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
#if LVGL_VERSION_MAJOR >= 9
    return d[w * h * 2 + y * w + x];              // RGB565A8:透明度排在顏色後面
#else
    return d[(y * w + x) * LV_IMG_PX_SIZE_ALPHA_BYTE + LV_IMG_PX_SIZE_ALPHA_BYTE - 1];
#endif
  };
  const float t = ang * 0.1f * 3.14159265f / 180.0f;
  const int32_t s = (int32_t) lroundf(sinf(t) * 65536.0f), c = (int32_t) lroundf(cosf(t) * 65536.0f);
  uint8_t *o = I.px;
  for (int y = 0; y < h; y++) {
    int32_t sx = -mx * c + (y - my) * s + mx * 65536, sy = mx * s + (y - my) * c + my * 65536;
    for (int x = 0; x < w; x++, sx += c, sy -= s) {
      const int ix = sx >> 16, iy = sy >> 16, fx = (sx >> 8) & 0xFF, fy = (sy >> 8) & 0xFF;
      const int a = A(ix, iy) * (256 - fx) + A(ix + 1, iy) * fx, b = A(ix, iy + 1) * (256 - fx) + A(ix + 1, iy + 1) * fx;
      *o++ = (uint8_t) ((a * (256 - fy) + b * fy) >> 16);
    }
  }
  put(I, img, w, ang, -1);
}
}  // namespace acicon

// ---------------- 不會捲動的物件不要算捲軸 ----------------
// LVGL 的物件預設都可捲動,每次重畫都要算捲軸位置(文字標籤還要重新量一次字寬),但標籤 / 圖片 / 線 /
// 沒有子物件的方塊根本不會有捲軸。約佔 LVGL 繪圖 8~10%
inline void no_scrollbars(lv_obj_t *o) {
  const uint32_t n = lv_obj_get_child_cnt(o);
  if (lv_obj_check_type(o, &lv_label_class) || lv_obj_check_type(o, &lv_image_class) ||
      lv_obj_check_type(o, &lv_line_class) || (n == 0 && lv_obj_check_type(o, &lv_obj_class)))
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  for (uint32_t i = 0; i < n; i++) no_scrollbars(lv_obj_get_child(o, i));
}

// ---------------- 雷達頁大時鐘拆成「時:分」+「:秒」----------------
// 整串 HH:MM:SS 一個標籤時,每秒換秒數就重畫整個標籤(5B 上 340×142 = 4.8 萬像素)。
// 拆開後每秒只重畫「:秒」那一小塊。數字是等寬字,開機量一次位置就固定。
namespace clocksplit {
inline lv_obj_t *g_hm = nullptr, *g_sec = nullptr;
inline void create(lv_obj_t *hm) {
  if (g_sec) return;
  g_hm = hm;
  // 先用完整寬度的字串排一次,記下置中後的位置,再改成固定座標
  lv_label_set_text(hm, "00:00:00");
  lv_obj_update_layout(hm);
  lv_coord_t x = lv_obj_get_x(hm), y = lv_obj_get_y(hm);
  const lv_font_t *f = lv_obj_get_style_text_font(hm, LV_PART_MAIN);
  lv_point_t sz;
  lv_txt_get_size(&sz, "00:00", f, lv_obj_get_style_text_letter_space(hm, LV_PART_MAIN), 0,
                  LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_obj_set_align(hm, LV_ALIGN_TOP_LEFT);
  lv_obj_set_pos(hm, x, y);
  lv_label_set_text(hm, "--:--");
  g_sec = lv_label_create(lv_obj_get_parent(hm));
  lv_obj_set_style_text_font(g_sec, f, 0);
  lv_obj_set_style_text_color(g_sec, lv_obj_get_style_text_color(hm, LV_PART_MAIN), 0);
  lv_obj_set_pos(g_sec, x + sz.x, y);
  lv_label_set_text(g_sec, ":--");
  // 點秒數也跟點時鐘一樣(進時鐘頁):把點擊轉給原本的標籤
  lv_obj_add_flag(g_sec, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(g_sec, [](lv_event_t *e) {
#if LVGL_VERSION_MAJOR >= 9
    lv_obj_send_event(g_hm, LV_EVENT_CLICKED, nullptr);
#else
    lv_event_send(g_hm, LV_EVENT_CLICKED, nullptr);
#endif
  }, LV_EVENT_CLICKED, nullptr);
}
inline void set(const char *hm, const char *sec) {
  if (!g_sec) return;
  lvq::text(g_hm, hm);
  lvq::text(g_sec, sec);
}
inline void show(bool on) {
  if (g_hm) lvq::show(g_hm, on);
  if (g_sec) lvq::show(g_sec, on);
}
}  // namespace clocksplit

// ---------------- 飛機餘暉與轉速 ----------------
namespace sweepfx {

// ======== 掃描扇形的設定:要調大小 / 亮度只改這裡 ========
// 海岸線、距離環的亮度階用「第幾片」表示,交界一定落在扇片邊上,要重畫的範圍也自動跟著算。
// 一般模式與 PPI 模式共用(飛機 / 光點的餘暉照轉一圈的時間算,跟扇形大小無關)。
// 加大 FAN_DEG 只多一點重畫面積;加大 FAN_N 漸層較細,但每多一片就多一條要重畫的交界
static constexpr int FAN_N = 5;                     // 扇片數
static constexpr int GLOW_N = 4;                    // 線條亮度階的交界數(含 0)
static constexpr float FAN_DEG = 15.0f;             // 扇形總長(度)
// 顆粒消融:扇形不分片,亮度連續變暗,同時螢光顆粒一顆一顆在原地熄滅。0 = 階梯漸層(FAN_N 片)。
// 扇形裡每幀都在變,重畫面積跟 FAN_DEG 成正比
#ifndef SWEEP_GRAIN
#define SWEEP_GRAIN 1
#endif
#if SWEEP_GRAIN
static constexpr float GRAIN_KEEP = 0.12f;          // 掃過後多久(佔扇形的比例)才開始有顆粒熄滅
static constexpr float GRAIN_SOFT = 0.10f;          // 一顆從亮到滅要多久(佔扇形的比例),越小越像雜訊
static constexpr float GRAIN_OPA = 0.42f;           // 緊貼掃描線處的不透明度
static constexpr int GRAIN_PX = RADAR_CANVAS > 512 ? 2 : 1;   // 一顆幾個像素見方
#ifndef SWEEP_GRAIN_ECHO
#define SWEEP_GRAIN_ECHO 1                          // 回波被掃到時用自己的顏色提亮(0 = 一律蓋綠色)
#endif
#endif
static constexpr float FAN_TAIL = 0.6f;             // 越大暗得越慢、尾端越亮
static constexpr int GLOW_AT[GLOW_N] = {0, 1, 3, 5};  // 線條:第幾片之後降一階,最後一個 = 回到底色
static constexpr float FAN_STEP = FAN_DEG / FAN_N;  // 以下由上面推算
static_assert(GLOW_AT[0] == 0 && GLOW_AT[GLOW_N - 1] <= FAN_N, "GLOW_AT 要從 0 開始、不超過 FAN_N");
// ==========================================================
inline float g_ang = 0;                 // 掃描線角度(度,北 = 0,順時針)

// 掃描線一前進就畫,不等 LVGL 自己的刷新計時器:兩個計時器各走各的,間隔會忽長忽短
inline void refresh_now() {
  lv_disp_t *d = lv_disp_get_default();
  if (!d) return;
#if LVGL_VERSION_MAJOR >= 9
  lv_timer_t *t = lv_display_get_refr_timer(d);
#else
  lv_timer_t *t = _lv_disp_get_refr_timer(d);
#endif
  if (t) lv_timer_ready(t);
}


inline uint32_t g_hit[AC_SLOTS] = {0};       // 最近一次被掃到的時間(0 = 沒被掃過)
inline uint8_t g_lvl[AC_SLOTS] = {0};        // 目前套用的亮度階(0~20),階有變才 recolor
inline uint32_t g_period = 12000;            // 掃描一圈的毫秒數(設定頁 / 網頁 Sweep Period)

// 0~20:1/(1+t/τ),τ = 一圈的 5%,一圈的 92% 後歸零(掃描線回來前剛好暗完)
inline uint8_t level(int i, uint32_t now) {
  if (!g_hit[i]) return 0;
  uint32_t t = now - g_hit[i];
  if (t >= g_period * 92 / 100) return 0;
  float g = 1.0f / (1.0f + t / (g_period * 0.05f));
  return (uint8_t) lroundf(g * 20.0f);
}

// 亮度階 → 顏色:原色(綠 / 選中的琥珀)往冷白(P7 的閃光)混
inline lv_color_t color(bool sel, uint8_t lvl) {
  float g = lvl / 20.0f;
  uint8_t br = sel ? 0xFF : 0x40, bg = sel ? 0xD2 : 0xFF, bb = sel ? 0x4A : 0x9A;
  return lv_color_make((uint8_t) (br + (0xE8 - br) * g), (uint8_t) (bg + (0xFF - bg) * g),
                       (uint8_t) (bb + (0xFF - bb) * g));
}

// 依高度上色(SYS → ATC CONF → FL COLOR):每 10,000 ft 一段。航班多半在 30~40k 巡航,那段維持原本的磷光綠,
// 畫面整體還是綠的;低空用琥珀橘而不是深橘,STCA 的紅才分得出來;40,000 ft 以上用青色
inline uint32_t alt_rgb(float alt_m) {
  static const uint32_t C[5] = {0xFF9A1F, 0xFFD84A, 0xB6F23C, 0x00FF41, 0x35E0FF};
  int b = (int) (alt_m / 3048.0f);   // 3048 m = 10,000 ft
  return C[b < 0 ? 0 : (b > 4 ? 4 : b)];
}
// 同色降亮度(訊號延遲用;依高度上色時不能再用黃色,會跟 10~20k 撞色)
inline uint32_t dim(uint32_t c, int pct) {
  return ((((c >> 16) & 0xFF) * pct / 100) << 16) | ((((c >> 8) & 0xFF) * pct / 100) << 8) | ((c & 0xFF) * pct / 100);
}
// 圖示亮度色:依高度上色時以高度色(選中 = 白)為底往冷白混,否則同 color()
inline lv_color_t icon_color(bool sel, uint8_t lvl, bool altcol, float alt_m) {
  if (!altcol) return color(sel, lvl);
  uint32_t c = sel ? 0xFFFFFF : alt_rgb(alt_m);
  float g = lvl / 20.0f;
  uint8_t br = (c >> 16) & 0xFF, bg = (c >> 8) & 0xFF, bb = c & 0xFF;
  return lv_color_make((uint8_t) (br + (0xE8 - br) * g), (uint8_t) (bg + (0xFF - bg) * g),
                       (uint8_t) (bb + (0xFF - bb) * g));
}

// 相容舊呼叫:掃描線與扇形現在都由 radarfx 畫
inline void create(lv_obj_t *, lv_coord_t, lv_coord_t, lv_coord_t) {}
inline void update(float ang) { g_ang = ang; }
inline void show(bool) {}

}  // namespace sweepfx

// ---------------- PPI 模式(SYS → ATC CONF → PPI,見 PLAN_PPI.md)----------------
// 一般雷達畫面改成老式 PPI:目標是圓點(借用 ATC 方塊 sqN),只有被掃描線掃到時才更新位置(paint),
// 閃白後衰減到底線亮度,留到下一圈;前兩次 paint 的位置留下更暗的殘影(借用 ATC 軌跡點 trN_0/1),
// 圓點沒有機頭,靠殘影看出飛行方向。順便省掉「每秒 40 架一起搬」的重畫尖峰。
// slot 會隨資料重排換成別架,paint 狀態要依 ICAO hex 存在表格裡,每秒把 slot 對到表格(g_ent1)。
namespace ppi {
static const int N = 64;                          // 圈內最多 40 架(AC_SLOTS),留點餘裕給進出圈的
static const float FLOOR = 0.45f;                 // 衰減後停住的亮度(下一圈前都看得到;30% 壓在回波上看不見)
static const float FLOOR_SEL = 0.75f;             // 選中的那架停得亮一點
static const float GHOST[2] = {0.30f, 0.17f};     // 殘影:上一圈、上上圈
struct Tgt {
  uint32_t key = 0;                               // 0 = 空槽,見 key()
  uint32_t t = 0;                                 // 最近一次 paint 的 millis
  uint32_t seen = 0;                              // 最近一次在圈內的 millis(表格滿了換掉最舊的)
  int16_t x[3] = {0, 0, 0}, y[3] = {0, 0, 0};     // paint 位置(頁面座標,0 = 最新)
  uint8_t n = 0;                                  // 有幾筆 paint(0 = 還沒被掃到)
};
inline Tgt g_tab[N];
inline uint8_t g_ent1[AC_SLOTS] = {0};            // slot → 表格索引 + 1(0 = 沒有)
inline int16_t g_cx[AC_SLOTS] = {0}, g_cy[AC_SLOTS] = {0};   // slot 目前的外插位置(每秒迴圈算)
inline uint32_t g_base[AC_SLOTS] = {0};           // slot 的底色(依高度 / 選中),每秒迴圈給
inline bool g_sel[AC_SLOTS] = {false};            // slot 是選中的那架
inline bool g_on = false;                         // PPI 生效中 = ppi_on && 非 ATC && 掃描線開
inline bool g_need_seed = true;                   // 剛清空:下一批飛機直接以已暗的亮度出現在目前位置
inline lv_obj_t *g_mark[AC_SLOTS] = {nullptr}, *g_dot[AC_SLOTS] = {nullptr}, *g_gh[AC_SLOTS][2] = {{nullptr}};
inline lv_coord_t g_offx = 0, g_offy = 0;         // 標記容器左上角 → 圓點中心
inline lv_coord_t g_dd = 10, g_dbloom = 4;        // 圓點直徑、剛被掃到時多脹幾 px(1024 版由每秒迴圈用 RS 換算)

inline uint32_t key(uint32_t hex, const std::string &cs) {
  if (hex) return (hex & 0xFFFFFF) | 0x1000000u;
  uint32_t h = 2166136261u;                       // 沒有 hex 的少數資料 → 用呼號(FNV-1a)
  for (char c : cs) h = (h ^ (uint8_t) c) * 16777619u;
  return h | 0x2000000u;
}
inline void clear() {
  for (auto &e : g_tab) e = Tgt();
  for (auto &s : g_ent1) s = 0;
  g_need_seed = true;
}
inline int find(uint32_t k) {
  for (int i = 0; i < N; i++)
    if (g_tab[i].key == k) return i;
  return -1;
}
inline int find_or_add(uint32_t k, uint32_t now, bool *added) {
  int fr = -1, old = -1;
  for (int i = 0; i < N; i++) {
    if (g_tab[i].key == k) { g_tab[i].seen = now; *added = false; return i; }
    if (!g_tab[i].key) { if (fr < 0) fr = i; }
    else if (old < 0 || (int32_t) (g_tab[i].seen - g_tab[old].seen) < 0) old = i;
  }
  // 滿了換掉最久沒出現的:這一輪已對到 slot 的都是 seen = now,最多 40 筆,換不到它們
  int i = fr >= 0 ? fr : old;
  g_tab[i] = Tgt();
  g_tab[i].key = k;
  g_tab[i].seen = now;
  *added = true;
  return i;
}
inline void paint(int i, int16_t x, int16_t y, uint32_t t) {
  Tgt &e = g_tab[i];
  for (int j = 2; j > 0; j--) { e.x[j] = e.x[j - 1]; e.y[j] = e.y[j - 1]; }
  e.x[0] = x;
  e.y[0] = y;
  e.t = t;
  if (e.n < 3) e.n++;
}
// 亮度階 0~20:20 = 剛被掃到,之後指數衰減(τ = 1/6 圈,約 0.6 圈降到 0 階 = 底線亮度)
inline uint8_t level(int i, uint32_t now) {
  const Tgt &e = g_tab[i];
  if (!e.n) return 0;
  float u = (float) (now - e.t) / (float) sweepfx::g_period;   // 經過幾圈
  if (u >= 1.0f) return 0;
  return (uint8_t) lroundf(20.0f * expf(-6.0f * u));
}
// 底色 × 亮度(底線~1);剛掃到的一瞬間往冷白混(同飛機圖示的 P7 閃光)
inline lv_color_t color(uint32_t base, uint8_t lvl, bool sel) {
  float g = lvl / 20.0f;
  float f = sel ? FLOOR_SEL : FLOOR;
  float b = f + (1.0f - f) * g;
  float w = g * g * g * g;
  auto ch = [&](int sh, float white) {
    float c = (float) ((base >> sh) & 0xFF) * b;
    return (uint8_t) lroundf(c + (white - c) * w);
  };
  return lv_color_make(ch(16, 232.0f), ch(8, 255.0f), ch(0, 255.0f));
}
inline lv_color_t scaled(uint32_t base, float b) {
  return lv_color_make((uint8_t) (((base >> 16) & 0xFF) * b), (uint8_t) (((base >> 8) & 0xFF) * b),
                       (uint8_t) ((base & 0xFF) * b));
}
// 圓點直徑:剛被掃到時脹大(磷光暈開),跟亮度一起縮回;只取偶數 px,中心才不會一格一格晃
inline lv_coord_t diam(uint8_t lvl) {
  float g = lvl / 20.0f;
  return g_dd + 2 * (lv_coord_t) lroundf(g_dbloom * 0.5f * g * g);
}
// 把 slot 的 paint 狀態套到 LVGL 物件(一律值有變才設):圓點位置 / 顯隱、亮度色 / 大小、殘影
inline void apply(int s, uint32_t now) {
  int i = (int) g_ent1[s] - 1;
  if (i < 0 || !g_mark[s]) return;
  const Tgt &e = g_tab[i];
  if (!e.n) {                                     // 還沒被掃到:真雷達上看不到
    lvq::show(g_mark[s], false);
    for (auto *g : g_gh[s]) lvq::show_dot(g, false);
    return;
  }
  lvq::pos(g_mark[s], e.x[0] - g_offx, e.y[0] - g_offy);
  uint8_t lv = level(i, now);
  sweepfx::g_lvl[s] = lv;
  lvq::bg_color(g_dot[s], color(g_base[s], lv, g_sel[s]));
  lv_coord_t d = diam(lv);
  lvq::size(g_dot[s], d, d);
  lvq::pos(g_dot[s], g_offx - d / 2, g_offy - d / 2);
  lvq::show(g_mark[s], true);
  for (int j = 0; j < 2; j++) {
    lv_obj_t *g = g_gh[s][j];
    if (j + 1 < e.n) {
      lv_coord_t hw = lv_obj_get_width(g) / 2;
      lvq::pos(g, e.x[j + 1] - hw, e.y[j + 1] - hw);
      lvq::bg_color(g, scaled(g_base[s], GHOST[j]));
      lvq::show_dot(g, true);
    } else {
      lvq::show_dot(g, false);
    }
  }
}
}  // namespace ppi

// ---------------- 雷達畫布上的掃描效果(單一物件)----------------
// 國界 / 省界 / 縣市界不亮(台灣圖磚的縣市界在圖資版次 1 改標成種類 3,見 map_tiles.h 的 MAPS_REV)。
namespace coastfx {

static constexpr int NB = sweepfx::GLOW_N;
// 海岸線 / 距離環亮度階的交界(0.1°),由 GLOW_AT 換算
constexpr int16_t bound_of(int k) { return (int16_t) (sweepfx::GLOW_AT[k] * sweepfx::FAN_STEP * 10.0f + 0.5f); }
static constexpr int16_t BOUND[NB] = {bound_of(0), bound_of(1), bound_of(2), bound_of(3)};
static const float BRIGHT[NB - 1] = {1.0f, 0.60f, 0.30f};
inline lv_obj_t *g_obj = nullptr;
inline bool g_static = false;      // 掃描線關掉:不畫掃描線 / 扇形,海岸線全部畫原色
inline int16_t g_sweep = 0;        // 目前掃描角(0.1°)

// 掃過後 d(0.1°)→ 階(0 最亮;NB-1 = 底色,不畫)
inline int level_of(int d) {
  for (int k = NB - 1; k >= 1; k--) if (d >= BOUND[k]) return k;
  return 0;
}
inline lv_color_t color_of(int lv) {
  // 底色 0x7A7248 → 亮的白黃 0xFFF8C8;掃描線關掉時用地圖原本的海岸線色
  if (g_static) return lv_color_hex(0xD8C878);
  // P7 磷光體:剛被掃到是藍白閃光(同飛機的閃光色),接著退成黃綠長餘暉,最後回底色 0x7A7248(底圖)
  static const uint32_t P7[NB - 1] = {0xE8FFFF, 0xB8F040, 0x8CB040};
  return lv_color_hex(P7[lv]);
}

// 扇形第 k 片(0 = 緊貼掃描線)的顏色與透明度
inline void fan_style(int k, lv_color_t &c, lv_opa_t &o) {
  float d = (k + 0.5f) * sweepfx::FAN_STEP;
  float a = 0.32f / (1.0f + d / (sweepfx::FAN_DEG * sweepfx::FAN_TAIL));            // 很淡:CRT 空白處只有雜訊微光
  o = (lv_opa_t) lroundf(a * 255.0f);
  float t = sweepfx::FAN_N > 1 ? (float) k / (sweepfx::FAN_N - 1) : 0.0f;   // 亮綠 → 深綠
  c = lv_color_make((uint8_t) (0x40 * (1 - t)), (uint8_t) (0xFF - 0x7F * t), (uint8_t) (0xA0 - 0x60 * t));
}

// 畫布座標的方位角 deg、半徑 r 處的點
inline void polar(float deg, float r, int &x, int &y) {
  float a = deg * 3.14159265f / 180.0f;
  x = RADAR_CX + (int) lroundf(r * sinf(a));
  y = RADAR_CX - (int) lroundf(r * cosf(a));
}

#if LVGL_VERSION_MAJOR >= 9
#define FX_CTX lv_layer_t *ctx
#else
#define FX_CTX lv_draw_ctx_t *ctx
#endif

inline void fx_line(FX_CTX, int x1, int y1, int x2, int y2, lv_color_t c, int w, lv_opa_t opa) {
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.color = c;
  d.width = w;
  d.opa = opa;
#if LVGL_VERSION_MAJOR >= 9
  d.p1.x = x1; d.p1.y = y1;
  d.p2.x = x2; d.p2.y = y2;
  lv_draw_line(ctx, &d);
#else
  lv_point_t p1{(lv_coord_t) x1, (lv_coord_t) y1}, p2{(lv_coord_t) x2, (lv_coord_t) y2};
  lv_draw_line(ctx, &d, &p1, &p2);
#endif
}

// ---------------- 扇形 / 掃描線直接混進繪圖緩衝 ----------------
// 不走 LVGL 的多邊形 / 線(每列要套好幾層遮罩)。2026-12-23 白牌 A/B(每 10 秒輪換):掃描效果每幀
// 9.4 → 4.8ms。S3 的向量指令(PIE)試過沒有幫助:完整覆蓋的橫段平均只有幾個像素,湊不滿一組。
// LVGL 9:繪製是排成任務的,但單執行緒(LV_USE_OS 0)時每個任務一加入就畫完,輪到這裡時底圖已經在緩衝裡;
// target() 會確認沒有還沒畫的任務,有就退回 LVGL 的三角形 / 線,順序才不會錯
#if LV_COLOR_DEPTH == 16 && \
    ((LVGL_VERSION_MAJOR < 9 && LV_COLOR_16_SWAP) || (LVGL_VERSION_MAJOR >= 9 && !LV_USE_OS))
#define FX_RASTER 1
namespace fxr {
// 半平面 d = a·x + b·y + c,d ≥ 0 為內側;(a, b) 是單位法向量,(x, y) 是相對圓心的像素座標。
// 像素的覆蓋率取 clamp(d + 0.5, 0, 1),多個半平面相乘
// hard = 1 / 2:不柔化,d ≥ 0 / d > 0 才畫(扇片之間的接縫:兩側各用一種,每個像素剛好屬於一片)
struct HP { float a, b, c; uint8_t hard; };

// 要畫進去的緩衝:每像素 RGB565(LVGL 8 的 S3 面板位元組對調,LVGL 9 的 P4 不對調)
struct Target {
  uint16_t *px;
  int stride;            // 每列幾個像素
  lv_area_t area, clip;  // 緩衝涵蓋的範圍 / 這次可以畫的範圍(螢幕座標)
};
#if LVGL_VERSION_MAJOR >= 9
inline uint16_t rd(uint16_t p) { return p; }
inline void wr(uint16_t &p, uint16_t v) { p = v; }
inline uint16_t c565(lv_color_t c) { return lv_color_to_u16(c); }
inline bool target(lv_layer_t *layer, Target &T) {
#ifdef PERF_FX_AB
  if (fxr_off()) return false;   // DIAG
#endif
  if (!layer->draw_buf || !layer->draw_buf->data || layer->color_format != LV_COLOR_FORMAT_RGB565) return false;
  for (const lv_draw_task_t *t = layer->draw_task_head; t; t = t->next)
    if (t->state != LV_DRAW_TASK_STATE_FINISHED) return false;
  T.px = (uint16_t *) layer->draw_buf->data;
  T.stride = layer->draw_buf->header.stride / 2;
  T.area = layer->buf_area;
  const lv_area_t &c = layer->_clip_area;
  T.clip.x1 = LV_MAX(c.x1, T.area.x1); T.clip.y1 = LV_MAX(c.y1, T.area.y1);
  T.clip.x2 = LV_MIN(c.x2, T.area.x2); T.clip.y2 = LV_MIN(c.y2, T.area.y2);
  return true;   // 沒有交集時 fill() 什麼都不畫
}
#else
inline uint16_t rd(uint16_t p) { return __builtin_bswap16(p); }
inline void wr(uint16_t &p, uint16_t v) { p = __builtin_bswap16(v); }
inline uint16_t c565(lv_color_t c) { return __builtin_bswap16(c.full); }
inline bool target(lv_draw_ctx_t *ctx, Target &T) {
  T.px = (uint16_t *) ctx->buf;
  T.stride = lv_area_get_width(ctx->buf_area);
  T.area = *ctx->buf_area;
  T.clip = *ctx->clip_area;
  return true;
}
#endif

// RGB565 混色,alpha 0~256。R / B 展開到同一個 32 位元(R 在 16~20、B 在 0~4,中間留 8 位元給乘積),
// G 另一個;前景先乘好 alpha,每像素只剩兩個乘法。精度同 LVGL 的 8-bit 混色(含四捨五入)
inline uint32_t rb_of(uint16_t c) { return ((c & 0xF800u) << 5) | (c & 0x001Fu); }
inline uint16_t mix(uint32_t frb_a, uint32_t fg_a, uint32_t ia, uint16_t bg) {
  const uint32_t rb = (frb_a + rb_of(bg) * ia + 0x00800080u) >> 8;
  const uint32_t g = (fg_a + (bg & 0x07E0u) * ia + 0x1000u) >> 8;
  return (uint16_t) (((rb >> 5) & 0xF800u) | (rb & 0x001Fu) | (g & 0x07E0u));
}

#if LVGL_VERSION_MAJOR >= 9
struct Flat {            // 整段同一個透明度時用
  uint32_t frb, fg, ia;
  Flat(uint16_t c, uint32_t a) : frb(rb_of(c) * a), fg((c & 0x07E0u) * a), ia(256 - a) {}
  uint16_t mix1(uint16_t v) const { return mix(frb, fg, ia, v); }
};
#else
// 整段同一個透明度時用:直接在對調過的排列上混 R、B,每像素少一次位元組對調
struct Flat {
  uint32_t ia, g, b, r;
  Flat(uint16_t c, uint32_t a) {
    const uint32_t s = (uint16_t) ((c >> 8) | (c << 8));
    ia = 256 - a;
    g = (c & 0x07E0u) * a + 0x1000u;
    b = (s & 0x1F00u) * a + 0x8000u;
    r = (s & 0x00F8u) * a + 0x0400u;
  }
  uint16_t mix1(uint16_t w) const {
    const uint32_t v = __builtin_bswap16(w);
    const uint32_t gg = (((v & 0x07E0u) * ia + g) >> 8) & 0x07E0u;
    return (uint16_t) (__builtin_bswap16((uint16_t) gg) | ((((w & 0x1F00u) * ia + b) >> 8) & 0x1F00u) |
                       ((((w & 0x00F8u) * ia + r) >> 8) & 0x00F8u));
  }
};
#endif

// n 個半平面的交集(凸多邊形)以定值色 / 不透明度混進畫圖緩衝。
// box = 形狀的外接矩形(螢幕座標),(ox, oy) = 半平面原點(圓心)的螢幕座標。
// 全部用 16.16 定點、逐列遞增:每幀約 1000 列、一半像素在邊緣,浮點版的時間都花在每列的
// floorf / fmaxf 呼叫。結果只跟像素座標有關、跟 clip 無關,局部重畫才不會有接縫
struct Edge {
  int32_t a, b, c;     // d = a·x + b·y + c(16.16)
  int32_t x0, x1, sx;  // 這條邊覆蓋率 0 / 1 的 x(y = 0)與每列的變化;flat 時不用
  uint8_t hard;
  bool flat;           // 幾乎水平(|a| < 1/50):交點會超出範圍,改看整列兩端
};
inline void fill(const Target &T, const HP *hp, int n, lv_area_t box, int ox, int oy, lv_color_t col,
                 lv_opa_t opa) {
  box.x1 = LV_MAX(box.x1, T.clip.x1); box.y1 = LV_MAX(box.y1, T.clip.y1);
  box.x2 = LV_MIN(box.x2, T.clip.x2); box.y2 = LV_MIN(box.y2, T.clip.y2);
  if (n > 4 || box.x1 > box.x2 || box.y1 > box.y2) return;
  const int stride = T.stride;
  const uint16_t fc = c565(col);
  const uint32_t frb = rb_of(fc), fgg = fc & 0x07E0u;
  const uint32_t A = opa + (opa >> 7);   // 0~255 → 0~256
  const Flat B(fc, A);
  static const int32_t HALF = 32768, ONE = 65536;
  Edge e[4];
  for (int i = 0; i < n; i++) {
    e[i].a = (int32_t) lroundf(hp[i].a * 65536.0f);
    e[i].b = (int32_t) lroundf(hp[i].b * 65536.0f);
    e[i].c = (int32_t) lroundf(hp[i].c * 65536.0f);
    e[i].hard = hp[i].hard;
    e[i].flat = fabsf(hp[i].a) < 0.02f;
    if (e[i].flat) continue;
    const float inv = 65536.0f / hp[i].a;
    if (hp[i].hard) {                                      // 交點本身算 hard = 1 那一側的
      e[i].x0 = (int32_t) lroundf(-hp[i].c * inv);
      if (hp[i].hard == 2) e[i].x0 += hp[i].a > 0 ? 1 : -1;
      e[i].x1 = e[i].x0;
    } else {
      e[i].x0 = (int32_t) lroundf((-0.5f - hp[i].c) * inv);
      e[i].x1 = (int32_t) lroundf((0.5f - hp[i].c) * inv);
    }
    e[i].sx = (int32_t) lroundf(-hp[i].b * inv);
  }
  const int bx1 = box.x1 - ox, bx2 = box.x2 - ox;          // 相對圓心
  uint16_t *row = T.px + (box.y1 - T.area.y1) * stride + (ox - T.area.x1);
  for (int y = box.y1 - oy; y <= box.y2 - oy; y++, row += stride) {
    int32_t lo = bx1 * ONE, hi = bx2 * ONE, flo = lo, fhi = hi;
    bool empty = false;
    for (int i = 0; i < n; i++) {
      const Edge &q = e[i];
      if (q.flat) {
        const int32_t k = q.b * y + q.c, d1 = k + q.a * bx1, d2 = k + q.a * bx2;
        if (q.hard) {
          const int32_t z = q.hard == 1 ? 0 : 1;           // d ≥ z 才畫
          if (LV_MAX(d1, d2) < z) { empty = true; break; }
          if (LV_MIN(d1, d2) < z) fhi = flo - ONE;
          continue;
        }
        if (LV_MAX(d1, d2) <= -HALF) { empty = true; break; }
        if (LV_MIN(d1, d2) < HALF) fhi = flo - ONE;        // 這一列有部分覆蓋:整列逐像素算
        continue;
      }
      const int32_t s = q.sx * y, x0 = q.x0 + s, x1 = q.x1 + s;
      if (q.a > 0) { if (x0 > lo) lo = x0; if (x1 > flo) flo = x1; }
      else         { if (x0 < hi) hi = x0; if (x1 < fhi) fhi = x1; }
    }
    if (empty || lo > hi) continue;
    // 覆蓋率在 lo / hi 上是 0,所以都往內取整;接縫的交點落在整數上時該像素要算
    const int xs = (lo + ONE - 1) >> 16, xe = hi >> 16;
    if (xs > xe) continue;
    int fs = xe + 1, fe = xe;                              // 預設沒有完全覆蓋段
    if (flo <= fhi) {
      const int f1 = LV_MAX(xs, (int) ((flo + ONE - 1) >> 16)), f2 = LV_MIN(xe, (int) (fhi >> 16));
      if (f1 <= f2) { fs = f1; fe = f2; }
    }
    // 這一段像素裡會用到的邊(整段都已完全覆蓋的邊不必逐像素算)
    auto edges = [&](int p, int pe) {
      int32_t d[4], da[4];
      bool hd[4];
      int m = 0;
      for (int i = 0; i < n; i++) {
        int32_t t = e[i].a * p + e[i].b * y + e[i].c + HALF;
        if (e[i].hard) {
          if (!e[i].flat) continue;                        // 範圍已經用交點切好
          t = t - HALF + (e[i].hard == 1 ? 1 : 0);         // > 0 才畫
          d[m] = t; da[m] = e[i].a; hd[m++] = true;
          continue;
        }
        const int32_t u = t + e[i].a * (pe - p);
        if (t >= ONE && u >= ONE) continue;
        d[m] = t; da[m] = e[i].a; hd[m++] = false;
      }
      for (; p <= pe; p++) {
        uint32_t a = A << 8;
        for (int i = 0; i < m; i++) {
          const int32_t t = d[i];
          d[i] = t + da[i];
          if (t <= 0) a = 0;
          else if (t < ONE && !hd[i]) a = (a * (uint32_t) (t >> 4)) >> 12;
        }
        a = (a + 128) >> 8;
        if (a) wr(row[p], mix(frb * a, fgg * a, 256 - a, rd(row[p])));
      }
    };
    if (xs < fs) edges(xs, fs - 1);
    if (fs <= fe) {
      uint16_t *p = &row[fs];
      const int w = fe - fs + 1;
      for (int i = 0; i < w; i++) p[i] = B.mix1(p[i]);
      if (fe < xe) edges(fe + 1, xe);
    }
  }
}

// 外接矩形:np 個相對圓心的點(浮點)各外擴 1px
inline lv_area_t bbox(const float *xs, const float *ys, int np, int ox, int oy) {
  float x1 = xs[0], x2 = xs[0], y1 = ys[0], y2 = ys[0];
  for (int i = 1; i < np; i++) {
    x1 = fminf(x1, xs[i]); x2 = fmaxf(x2, xs[i]);
    y1 = fminf(y1, ys[i]); y2 = fmaxf(y2, ys[i]);
  }
  lv_area_t a;
  a.x1 = (lv_coord_t) (ox + (int) floorf(x1) - 1);
  a.y1 = (lv_coord_t) (oy + (int) floorf(y1) - 1);
  a.x2 = (lv_coord_t) (ox + (int) ceilf(x2) + 1);
  a.y2 = (lv_coord_t) (oy + (int) ceilf(y2) + 1);
  return a;
}

// 扇片:方位角 t2(尾端)到 t1(靠掃描線)之間、半徑 r 的三角形(外緣是弦,同原本的多邊形)
// seam1 / seam2:t1 / t2 這條邊接著另一片,不柔化
inline void wedge(const Target &T, int cx, int cy, float t1_deg, float t2_deg, float r, lv_color_t col,
                  lv_opa_t opa, bool seam1, bool seam2) {
  const float D = 3.14159265f / 180.0f;
  const float t1 = t1_deg * D, t2 = t2_deg * D, tm = (t1 + t2) * 0.5f;
  const float s1 = sinf(t1), c1 = cosf(t1), s2 = sinf(t2), c2 = cosf(t2), sm = sinf(tm), cm = cosf(tm);
  // 方位角 θ 的方向 = (sinθ, -cosθ)(北 = 上、順時針)
  const HP hp[4] = {
      {-c1, -s1, 0.0f, (uint8_t) (seam1 ? 2 : 0)},                              // 在 t1 這條邊的逆時針側
      {c2, s2, 0.0f, (uint8_t) (seam2 ? 1 : 0)},                                // 在 t2 這條邊的順時針側
      {-sm, cm, r * cosf((t1 - t2) * 0.5f), 0},         // 在外緣弦的內側
      {sm, -cm, 0.0f, 0},                               // 在圓心前方(兩條邊的直線交集還含圓心對面那一塊)
  };
  const float xs[3] = {0.0f, r * s1, r * s2}, ys[3] = {0.0f, -r * c1, -r * c2};
  fill(T, hp, 4, bbox(xs, ys, 3, cx, cy), cx, cy, col, opa);
}

#if SWEEP_GRAIN
// 顆粒消融的扇形:掃描線(方位角 ang)後方 FAN_DEG 度。每個像素看「掃過多久」u(0 = 剛掃到、255 = 扇形
// 尾端):整體亮度隨 u 連續變暗(查表),並且每顆螢光有自己固定的壽命(座標雜湊),到了就熄滅。
// 顆粒跟著螢幕座標走、不跟掃描線走,所以看起來是停在原地消失,局部重畫也不會有接縫
struct Tone { uint32_t frb; uint16_t fg, a; };       // 前景色(565 展開)與透明度 0~256
inline Tone g_tone[64];                              // 索引 = u / 4
inline uint8_t g_gain[32];                           // 回波提亮的倍數 × 16,索引 = 最亮通道(0~31)
inline uint32_t speck(int x, int y) {                // 0~255,座標固定就固定
  uint32_t h = (uint32_t) (x / sweepfx::GRAIN_PX) * 374761393u + (uint32_t) (y / sweepfx::GRAIN_PX) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (h ^ (h >> 16)) & 0xFF;
}
inline void grain(const Target &T, int cx, int cy, float ang, float r) {
  static bool ready = false;
  if (!ready) {
    ready = true;
    for (int i = 0; i < 32; i++)                      // 拉到最亮,最多 3.5 倍(很淡的雨仍比大雨淡),至少 1.3 倍
      g_gain[i] = (uint8_t) lroundf(16.0f * fmaxf(1.3f, fminf(3.5f, 31.0f / LV_MAX(i, 1))));
    for (int i = 0; i < 64; i++) {
      const float u = i / 63.0f, t = u;
      const float a = sweepfx::GRAIN_OPA / (1.0f + u / 0.5f);   // P7:先快後慢地暗下去;到尾端時顆粒都已熄滅
      const lv_color_t c = lv_color_make((uint8_t) (0x50 * (1 - t)), (uint8_t) (0xFF - 0x60 * t), (uint8_t) (0xA0 - 0x60 * t));
      const uint16_t v = c565(c);
      g_tone[i] = {rb_of(v), (uint16_t) (v & 0x07E0u), (uint16_t) lroundf(a * 256.0f)};
    }
  }
  const float D = 3.14159265f / 180.0f, F = sweepfx::FAN_DEG * D, t1 = ang * D, t2 = t1 - F;
  const float s1 = sinf(t1), c1 = cosf(t1), s2 = sinf(t2), c2 = cosf(t2);
  // 外接矩形:圓心、兩端、以及落在扇形裡的正北 / 東 / 南 / 西
  float xs[7] = {0.0f, r * s1, r * s2}, ys[7] = {0.0f, -r * c1, -r * c2};
  int np = 3;
  for (int q = 0; q < 4; q++) {
    float d = fmodf(ang - q * 90.0f + 720.0f, 360.0f);
    if (d < sweepfx::FAN_DEG) { xs[np] = r * (q == 1 ? 1 : q == 3 ? -1 : 0); ys[np++] = r * (q == 0 ? -1 : q == 2 ? 1 : 0); }
  }
  lv_area_t box = bbox(xs, ys, np, cx, cy);
  box.x1 = LV_MAX(box.x1, T.clip.x1); box.y1 = LV_MAX(box.y1, T.clip.y1);
  box.x2 = LV_MIN(box.x2, T.clip.x2); box.y2 = LV_MIN(box.y2, T.clip.y2);
  if (box.x1 > box.x2 || box.y1 > box.y2) return;
  const int stride = T.stride;
  // 到掃描線的垂直距離 q = -c1·x - s1·y(後方為正);沿掃描線的距離 p = s1·x - c1·y。tan(角度) = q / p。
  // 16.16 定點;p 先乘 tan(FAN_DEG),商 × 255 就是 u(FAN_DEG 在 30° 以內 tan 與角度差不到 5%,看不出來)
  const float tf = tanf(F);
  const int32_t qa = (int32_t) lroundf(-c1 * 65536.0f), qb = (int32_t) lroundf(-s1 * 65536.0f);
  const int32_t pa = (int32_t) lroundf(s1 * tf * 65536.0f), pb = (int32_t) lroundf(-c1 * tf * 65536.0f);
  static constexpr int KEEP = (int) (sweepfx::GRAIN_KEEP * 255.0f), SOFT = (int) (sweepfx::GRAIN_SOFT * 255.0f) + 1;
  static constexpr int GP = sweepfx::GRAIN_PX;
  // 一個點的「掃過多久」→ 不透明度(0 = 熄滅)與色調索引;gx / gy 是相對圓心的座標
  auto life = [&](int32_t q, int32_t p, int gx, int gy, uint32_t &tone) -> uint32_t {
    if (p < 256 || (GP == 1 && q < 0)) return 0;
    const uint32_t u = q < 0 ? 0 : (uint32_t) (q >> 8) * 255u / (uint32_t) (p >> 8);
    if (u > 255) return 0;
    // 這顆的壽命:KEEP + SOFT 到 255 之間;快到壽命時在 SOFT 的時間內暗掉
    const int left = KEEP + (int) (speck(gx + 1024, gy + 1024) * (255 - KEEP - SOFT) >> 8) + SOFT - (int) u;
    if (left <= 0) return 0;
    tone = u;
    return left >= SOFT ? g_tone[u >> 2].a : g_tone[u >> 2].a * (uint32_t) left / SOFT;
  };
#if RADAR_CANVAS > 512
  // 一顆 GP×GP 像素只算一次(取左上角),同一列顆粒的各列像素共用;ga[] 的索引 = 顆粒的 x 編號
  static uint16_t ga[(RADAR_CANVAS + 8) / sweepfx::GRAIN_PX + 2];
  static uint8_t gu[(RADAR_CANVAS + 8) / sweepfx::GRAIN_PX + 2];
  const int G0 = (1024 - RADAR_CANVAS / 2 - 2) / GP;   // 最左邊那顆的編號
  int gy_cur = INT32_MIN, g1 = 0, g2 = -1;            // 目前這列已算好的範圍
#endif
  uint16_t *row = T.px + (box.y1 - T.area.y1) * stride + (cx - T.area.x1);
  for (int y = box.y1 - cy; y <= box.y2 - cy; y++, row += stride) {
    const float w2 = r * r - (float) y * y;
    if (w2 < 0) continue;
    const float w = sqrtf(w2);
    // 每列都要算,不用 fminf / fmaxf / floorf / ceilf(在 S3 上是函式呼叫,約佔繪圖時間 4%)
    float lo = (float) (box.x1 - cx), hi = (float) (box.x2 - cx);
    if (-w > lo) lo = -w;
    if (w < hi) hi = w;
    // 兩條邊:q ≥ 0(掃描線後方)、q ≤ p·tan(尾端前方 = c2·x + s2·y ≥ 0)
    auto cut = [&](float a, float k) {               // a·x + k ≥ 0
      if (fabsf(a) < 1e-5f) { if (k < 0) hi = lo - 1; return; }
      const float x = -k / a;
      if (a > 0) { if (x > lo) lo = x; } else if (x < hi) hi = x;
    };
    cut(-c1, -s1 * y);
    cut(c2, s2 * y);
    int x = (int) lo, xe = (int) hi;
    if ((float) x < lo) x++;                          // 往內取整
    if ((float) xe > hi) xe--;
    if (x > xe) continue;
#if RADAR_CANVAS > 512
    const int gy = (y + 1024) / GP, a1 = (x + 1024) / GP - G0, a2 = (xe + 1024) / GP - G0;
    auto calc = [&](int from, int to) {
      const int yy = gy * GP - 1024;
      int xx = (from + G0) * GP - 1024;
      int32_t q = qa * xx + qb * yy, p = pa * xx + pb * yy;
      for (int k = from; k <= to; k++, xx += GP, q += qa * GP, p += pa * GP) {
        uint32_t u = 0;
        ga[k] = (uint16_t) life(q, p, xx, yy, u);
        gu[k] = (uint8_t) u;
      }
    };
    if (gy != gy_cur || a1 > g2 + 1 || a2 < g1 - 1) { gy_cur = gy; g1 = a1; g2 = a2; calc(a1, a2); }
    else {
      if (a1 < g1) { calc(a1, g1 - 1); g1 = a1; }
      if (a2 > g2) { calc(g2 + 1, a2); g2 = a2; }
    }
#else
    int32_t q = qa * x + qb * y, p = pa * x + pb * y;
#endif
#if SWEEP_GRAIN_ECHO
    const uint8_t *rain = radar_bg::g_rain ? radar_bg::g_rain + (size_t) ((y + RADAR_CX) / ECHO_DS) * radar_bg::RAIN_STRIDE
                                           : nullptr;
#endif
    for (; x <= xe; x++) {
#if RADAR_CANVAS > 512
      const int k = (x + 1024) / GP - G0;
      uint32_t a = ga[k];
      const uint32_t u = gu[k];
#else
      uint32_t u = 0, a = life(q, p, x, y, u);
      q += qa; p += pa;
#endif
      if (!a) continue;
      const Tone &t = g_tone[u >> 2];
      const uint16_t bg = rd(row[x]);
#if SWEEP_GRAIN_ECHO
      // 底下有雨:往「同色相、最亮的那一階」混,顆粒熄滅後就是原色。蓋綠色會變濁,往白色混會發灰
      const int ex = (x + RADAR_CX) / ECHO_DS;
      if (rain && (rain[ex >> 3] >> (ex & 7) & 1)) {
        const uint32_t r5 = bg >> 11, g6 = (bg >> 5) & 0x3F, b5 = bg & 0x1F;
        const uint32_t k = g_gain[LV_MAX(LV_MAX(r5, b5), g6 >> 1)];
        const uint32_t w = u < 96 ? 2 + ((96 - u) >> 3) : 2;   // 剛掃到的一瞬間偏白(P7 的閃光),很快退回原色
        const uint32_t R = LV_MIN((r5 * k >> 4) + w, 31u), G = LV_MIN((g6 * k >> 4) + 2 * w, 63u),
                       B5 = LV_MIN((b5 * k >> 4) + w, 31u);
        a = LV_MIN(a * 3, 256u);
        wr(row[x], mix(((R << 16) | B5) * a, (G << 5) * a, 256 - a, bg));
        continue;
      }
#endif
      wr(row[x], mix(t.frb * a, t.fg * a, 256 - a, bg));
    }
  }
}
#endif

// 從圓心沿方位角 deg、長 len、寬 w 的直線(平頭,同 LVGL 的線)
inline void beam(const Target &T, int cx, int cy, float deg, float len, float w, lv_color_t col, lv_opa_t opa) {
  const float t = deg * 3.14159265f / 180.0f, s = sinf(t), c = cosf(t), h = w * 0.5f;
  // 沿線方向 u = (s, -c);離線的垂直距離 = c·x + s·y
  const HP hp[4] = {{-c, -s, h, 0}, {c, s, h, 0}, {s, -c, 0.0f, 0}, {-s, c, len, 0}};
  const float xs[4] = {c * h, -c * h, len * s + c * h, len * s - c * h};
  const float ys[4] = {s * h, -s * h, -len * c + s * h, -len * c - s * h};
  fill(T, hp, 4, bbox(xs, ys, 4, cx, cy), cx, cy, col, opa);
}
}  // namespace fxr
#endif

// 失效範圍的帶寬(偶數)、一個重畫區域的固定成本折合幾個像素(Bands::invalidate 分組用),
// 數值是白牌實測(見 Bands 的註解)。模擬器可用環境變數改(sim_host.h 的 SIM_BAND / SIM_AREA_PX)
#if defined(USE_HOST)
inline int g_band = 12, g_area_px = 3500;
#else
static constexpr int g_band = 12, g_area_px = 3500;
#endif

// g_coast 裡角度在 [a1, a2](0.1°,0 ≤ a1 ≤ a2 < 3600)的段,依序交給 f(g_coast 依角度排序)
template <typename F> inline void coast_range(int a1, int a2, F &&f) {
  auto it = std::lower_bound(g_coast.begin(), g_coast.end(), a1,
                             [](const CoastSeg &c, int v) { return (int) c.ang < v; });
  for (; it != g_coast.end() && (int) it->ang <= a2; ++it) f(*it);
}

// ---------------- 每幀的幾何(角度變了才重算)----------------
// draw_cb 每個失效區都會被叫一次(每幀幾次)。扇形外緣的點、距離環的弦只跟
// 掃描角有關,以前每個失效區各算一遍(每次幾十個 sin/cos),現在一幀只算一次。
struct Geo {
  static const int RP = 4;                              // 每段弧最多幾條弦
  float ang = NAN;
  int16_t sweep = -1;
  int fx[sweepfx::FAN_N + 1], fy[sweepfx::FAN_N + 1];   // 扇形外緣的點(畫布座標);[0] 也是掃描線端點
  lv_color_t fc[sweepfx::FAN_N];                        // 扇形各片的顏色 / 透明度(固定)
  lv_opa_t fo[sweepfx::FAN_N];
  lv_color_t rc[NB - 1];                                // 距離環各階的顏色(固定)
  int rn[NB - 1][4];                                    // 各階 × 各圈:弦數
  int16_t rx[NB - 1][4][RP + 1], ry[NB - 1][4][RP + 1];
  lv_area_t rb[NB - 1][4];                              // 這段弧的外接矩形(畫布座標,± 1px)
};
inline Geo g_geo;
inline const Geo &geo(float ang) {
  Geo &G = g_geo;
  if (G.sweep < 0) {
    for (int k = 0; k < sweepfx::FAN_N; k++) fan_style(k, G.fc[k], G.fo[k]);
    for (int k = 0; k < NB - 1; k++) {
      float b = BRIGHT[k];
      G.rc[k] = lv_color_make((uint8_t) (0x60 * b), (uint8_t) (0x60 + (0xFF - 0x60) * b),
                              (uint8_t) (0x30 + (0xA0 - 0x30) * b));
    }
  }
  if (G.ang == ang && G.sweep == g_sweep) return G;
  G.ang = ang;
  G.sweep = g_sweep;
  for (int k = 0; k <= sweepfx::FAN_N; k++) polar(ang - k * sweepfx::FAN_STEP, RADAR_R, G.fx[k], G.fy[k]);
  // 一定要 static:P4 的 GCC 14.2(esp-14.2.0_20260121)把區域常數陣列放在堆疊、卻漏掉寫入初值的指令,
  // 半徑變成堆疊裡的亂數,亮弧畫在隨機的位置(2026-12-23,看反組譯確認)
  static constexpr int RR[4] = {RADAR_CX, RADAR_CX * 3 / 4, RADAR_CX / 2, RADAR_CX / 4};
  for (int k = 0; k < NB - 1; k++) {
    float d1 = (g_sweep - BOUND[k + 1]) / 10.0f, d2 = (g_sweep - BOUND[k]) / 10.0f;
    int n = (int) ceilf(d2 - d1);
    n = LV_MAX(1, LV_MIN(n, Geo::RP));
    for (int r = 0; r < 4; r++) {
      int x, y;
      polar(d1, RR[r], x, y);
      lv_area_t &b = G.rb[k][r];
      b.x1 = b.x2 = x;
      b.y1 = b.y2 = y;
      G.rx[k][r][0] = x;
      G.ry[k][r][0] = y;
      for (int s = 1; s <= n; s++) {
        polar(d1 + (d2 - d1) * s / n, RR[r], x, y);
        G.rx[k][r][s] = x;
        G.ry[k][r][s] = y;
        b.x1 = LV_MIN(b.x1, x); b.y1 = LV_MIN(b.y1, y);
        b.x2 = LV_MAX(b.x2, x); b.y2 = LV_MAX(b.y2, y);
      }
      b.x1 -= 1; b.y1 -= 1; b.x2 += 1; b.y2 += 1;
      G.rn[k][r] = n;
    }
  }
  return G;
}

#ifdef PERF_SLOW_LOG
uint32_t g_diag_fx_us = 0;   // DIAG:這一幀 draw_cb 累計微秒
uint32_t g_diag_part[4] = {0, 0, 0, 0};   // DIAG:扇形 / 海岸線 / 距離環 / 掃描線
#define FX_PART_BEGIN int64_t _pt = esp_timer_get_time();
#define FX_PART_END(k) g_diag_part[k] += (uint32_t) (esp_timer_get_time() - _pt);
struct FxTimer {
  int64_t t0 = esp_timer_get_time();
  ~FxTimer() { g_diag_fx_us += (uint32_t) (esp_timer_get_time() - t0); }
};
#else
#define FX_PART_BEGIN
#define FX_PART_END(k)
#endif
inline void draw_cb(lv_event_t *e) {
#ifdef PERF_SLOW_LOG
  FxTimer _fx_t;
#endif
  lv_obj_t *o = (lv_obj_t *) lv_event_get_target(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
#if LVGL_VERSION_MAJOR >= 9
  lv_layer_t *ctx = lv_event_get_layer(e);
  const lv_area_t clip = ctx->_clip_area;
#else
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  const lv_area_t clip = *ctx->clip_area;
#endif
  const int ox = a.x1, oy = a.y1;                 // 畫布座標 → 螢幕座標
  const int cx = ox + RADAR_CX, cy = oy + RADAR_CX;
  const int cx1 = clip.x1 - ox, cy1 = clip.y1 - oy, cx2 = clip.x2 - ox, cy2 = clip.y2 - oy;   // clip(畫布座標)
  const Geo &G = geo(sweepfx::g_ang);

  // 1) 扇形(最底下)
  if (!g_static) {
    FX_PART_BEGIN
#ifdef FX_RASTER
    fxr::Target T;
    const bool direct = fxr::target(ctx, T);
#if SWEEP_GRAIN
    if (direct) fxr::grain(T, cx, cy, G.ang, RADAR_R);
    for (int k = 0; !direct && k < sweepfx::FAN_N; k++) {
#else
    for (int k = 0; k < sweepfx::FAN_N; k++) {
#endif
#else
    for (int k = 0; k < sweepfx::FAN_N; k++) {
#endif
      const int x0 = G.fx[k], y0 = G.fy[k], x1 = G.fx[k + 1], y1 = G.fy[k + 1];
      // 這片的外接矩形不在 clip 裡就跳過(每幀只失效交界附近,大部分的片都不在)
      if (LV_MAX(LV_MAX(RADAR_CX, x0), x1) < cx1 || LV_MIN(LV_MIN(RADAR_CX, x0), x1) > cx2 ||
          LV_MAX(LV_MAX(RADAR_CX, y0), y1) < cy1 || LV_MIN(LV_MIN(RADAR_CX, y0), y1) > cy2)
        continue;
#ifdef FX_RASTER
      if (direct) {
        fxr::wedge(T, cx, cy, G.ang - k * sweepfx::FAN_STEP, G.ang - (k + 1) * sweepfx::FAN_STEP, RADAR_R, G.fc[k],
                   G.fo[k], k > 0, k < sweepfx::FAN_N - 1);
        continue;
      }
#endif
#if LVGL_VERSION_MAJOR >= 9
      lv_draw_triangle_dsc_t d;
      lv_draw_triangle_dsc_init(&d);
      d.color = G.fc[k];
      d.opa = G.fo[k];
      d.p[0].x = cx; d.p[0].y = cy;
      d.p[1].x = ox + x0; d.p[1].y = oy + y0;
      d.p[2].x = ox + x1; d.p[2].y = oy + y1;
      lv_draw_triangle(ctx, &d);
#else
      lv_draw_rect_dsc_t d;
      lv_draw_rect_dsc_init(&d);
      d.bg_color = G.fc[k];
      d.bg_opa = G.fo[k];
      lv_point_t p[3] = {{(lv_coord_t) cx, (lv_coord_t) cy},
                         {(lv_coord_t) (ox + x0), (lv_coord_t) (oy + y0)},
                         {(lv_coord_t) (ox + x1), (lv_coord_t) (oy + y1)}};
      lv_draw_polygon(ctx, &d, p, 3);
#endif
    }
    FX_PART_END(0)
  }

  // 2) 海岸線:掃過後扇形範圍內亮(掃描線關掉時整條畫原色)
  {
  FX_PART_BEGIN
  auto seg = [&](const CoastSeg &c) {
    if (c.bx2 < cx1 || c.bx1 > cx2 || c.by2 < cy1 || c.by1 > cy2) return;
    int lv = 0;
    if (!g_static) {
      int d = (g_sweep - c.ang + 3600) % 3600;
      lv = level_of(d);
      if (lv >= NB - 1) return;   // 已經暗回底色:底圖裡就有
    }
    // 亮起時 4px,比底色(2px)粗,被掃到時看起來像浮出來
    fx_line(ctx, ox + c.x1, oy + c.y1, ox + c.x2, oy + c.y2, color_of(lv), 4, LV_OPA_COVER);
  };
  if (g_static) {
    for (const CoastSeg &c : g_coast) seg(c);
  } else {
    // 只有離掃描線 BOUND[NB-1] 內的段是亮的:二分搜尋那一段角度(以前每個失效區都把整份掃一遍)。
    // 順序跟整份掃一遍相同(角度由小到大),重疊的段誰蓋誰不變
    const int a1 = g_sweep - (BOUND[NB - 1] - 1);
    if (a1 >= 0) {
      coast_range(a1, g_sweep, seg);
    } else {
      coast_range(0, g_sweep, seg);
      coast_range(a1 + 3600, 3599, seg);
    }
  }
  FX_PART_END(1)
  }
  if (g_static) return;

  // 3) 距離環:真實 PPI 的距離環是視訊裡的電子脈衝,跟回波一樣被電子束畫亮、再暗回去。
  //    扇形範圍內那一小段弧畫亮一點(底圖裡是 0x006030)。十字線是刻度板,不亮。
  //    用每 1° 一段的短直線(弦)畫,不用 lv_draw_arc:LVGL 8 每次畫弧都要建圓形遮罩,
  //    遮罩快取只有 4 格、我們的半徑種類比這多,5B 上光這一項每幀 14–22ms。2° 的弧在最外圈
  //    也才十來個像素,弦跟弧差不到 0.1 像素。弦的端點見 geo()
  {
  FX_PART_BEGIN
  for (int k = 0; k < NB - 1; k++) {
    for (int r = 0; r < 4; r++) {
      // 這一圈這一段的外接矩形不在 clip 裡就跳過(大部分的段都不在)
      const lv_area_t &b = G.rb[k][r];
      if (b.x2 < cx1 || b.x1 > cx2 || b.y2 < cy1 || b.y1 > cy2) continue;
      for (int s = 0; s < G.rn[k][r]; s++)
        fx_line(ctx, ox + G.rx[k][r][s], oy + G.ry[k][r][s], ox + G.rx[k][r][s + 1], oy + G.ry[k][r][s + 1],
                G.rc[k], 1, LV_OPA_COVER);
    }
  }
  FX_PART_END(2)
  }

  // 4) 掃描線:光暈在下、亮芯在上(亮白綠;純白在實機上太白)
  {
  FX_PART_BEGIN
  bool done = false;
#ifdef FX_RASTER
  fxr::Target T;
  done = fxr::target(ctx, T);   // 海岸線 / 距離環走 LVGL 任務,重新確認都畫完了
  if (done) {
    fxr::beam(T, cx, cy, G.ang, RADAR_R, RS(8), lv_color_hex(0x00D070), 56);
    fxr::beam(T, cx, cy, G.ang, RADAR_R, 2, lv_color_hex(0x7CFFAC), 230);
  }
#endif
  if (!done) {
    const int tx = ox + G.fx[0], ty = oy + G.fy[0];
    fx_line(ctx, cx, cy, tx, ty, lv_color_hex(0x00D070), RS(8), (lv_opa_t) 56);
    fx_line(ctx, cx, cy, tx, ty, lv_color_hex(0x7CFFAC), 2, (lv_opa_t) 230);
  }
  FX_PART_END(3)
  }
}

// 蓋在底圖上、同位置同大小;z 順序緊貼底圖之上(航班、標籤在它上面)
inline void create(lv_obj_t *canvas) {
  if (g_obj) return;
  lv_obj_t *page = lv_obj_get_parent(canvas);
  g_obj = lv_obj_create(page);
  lv_obj_remove_style_all(g_obj);
  lv_obj_clear_flag(g_obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(g_obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(g_obj, lv_obj_get_x(canvas), lv_obj_get_y(canvas));
  lv_obj_set_size(g_obj, RADAR_CANVAS, RADAR_CANVAS);
  lv_obj_add_event_cb(g_obj, draw_cb, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_move_to_index(g_obj, 1);   // 0 = 底圖
}

// 掃描線開關:關掉時不畫掃描線 / 扇形,海岸線全部畫原色
inline void set_static(bool st) {
  if (g_static == st) return;
  g_static = st;
  if (g_obj) lv_obj_invalidate(g_obj);
}

// ---------------- 每幀要重畫的範圍 ----------------
// 扇形、海岸線、距離環的亮度都只跟「離掃描線幾度」分階有關,一階內部的像素不會變,會變的只有
// 各階交界(扇片每 FAN_STEP 一條,掃描線本身在 0°)上一幀到這一幀掃過的細楔形,外加邊距(掃描線光暈半寬、
// 抗鋸齒、座標取整)。海岸線是整段一起變色,另外把「這一幀換階的那幾段」的外接矩形加進去。
//
// 做法:沿扇形的大方向切成寬 g_band 的細帶(扇形偏南北切橫帶、偏東西切直帶),每帶記下它裡面要重畫
// 的那一段,再把相鄰的帶分組、每組一個外接矩形交給 LVGL。要分組是因為實機上區域數比像素數貴:白牌
// 量到每多一個重畫區域約 1.9ms、每個像素約 0.5µs。光是 LVGL 每個區域都要把螢幕的 361 個子物件(多半
// 是隱藏的航班槽位)走一遍就要約 0.5ms:物件都在 PSRAM,面板搬運中斷又一直把它們擠出快取。
// 2026-12-10 白牌 A/B(每 10 秒輪換,每幀平均):以前每個細楔形沿半徑每 48px 取外接矩形 → 25.5ms、
// 2.5 萬像素、3.4 個區域;細帶不分組 → 48.8ms、1.4 萬像素、19 個區域;細帶分組 → 19.2ms、2.0 萬像素、
// 2.5 個區域。帶界對齊螢幕座標 g_band 的倍數(偶數):ESPHome 把區域座標取成偶數後,相鄰兩組仍不重疊
// (重疊的話 LVGL 會再把它們併起來)。
struct Bands {
  static const int MAXB = RADAR_CANVAS / 8 + 2;
  bool rows;          // true = 橫帶(每帶固定幾列,記 x 範圍);false = 直帶
  int h, ph, n;       // 帶寬、畫布座標 0 在第 0 帶裡的位置、帶數
  int16_t lo[MAXB], hi[MAXB];
  Bands(bool r, int hh, int scr) : rows(r), h(hh) {
    ph = ((scr % h) + h) % h;
    n = LV_MIN((RADAR_CANVAS + ph + h - 1) / h, MAXB);
    for (int j = 0; j < n; j++) { lo[j] = 32767; hi[j] = -32768; }
  }
  int band(float a) const {
    int j = (int) floorf((a + ph) / h);
    return j < 0 ? 0 : (j >= n ? n - 1 : j);
  }
  void span(int j, float c1, float c2) {
    lo[j] = (int16_t) LV_MIN((int) lo[j], (int) floorf(c1));
    hi[j] = (int16_t) LV_MAX((int) hi[j], (int) ceilf(c2));
  }
  // 矩形(畫布座標,含邊界)
  void rect(int x1, int y1, int x2, int y2) {
    const int a1 = rows ? y1 : x1, a2 = rows ? y2 : x2;
    for (int j = band(a1); j <= band(a2); j++) span(j, rows ? x1 : y1, rows ? x2 : y2);
  }
  // 凸多邊形外擴 m 像素:每帶取「多邊形 ∩ 帶(兩側各加 m)」在另一軸的範圍,再加 m
  void poly(const float *x, const float *y, int k, int m) {
    const float *A = rows ? y : x, *C = rows ? x : y;
    float amin = A[0], amax = A[0];
    for (int i = 1; i < k; i++) { amin = fminf(amin, A[i]); amax = fmaxf(amax, A[i]); }
    for (int j = band(amin - m); j <= band(amax + m); j++) {
      const float s1 = j * h - ph - m - 0.5f, s2 = j * h - ph + h - 1 + m + 0.5f;
      float c1 = 1e9f, c2 = -1e9f;
      for (int i = 0; i < k; i++) {   // 每條邊落在帶裡的那一段
        const int i2 = (i + 1) % k;
        const float da = A[i2] - A[i];
        float t0 = 0.0f, t1 = 1.0f;
        if (fabsf(da) < 1e-6f) {
          if (A[i] < s1 || A[i] > s2) continue;
        } else {
          float u = (s1 - A[i]) / da, v = (s2 - A[i]) / da;
          if (u > v) std::swap(u, v);
          t0 = fmaxf(t0, u);
          t1 = fminf(t1, v);
          if (t0 > t1) continue;
        }
        const float e0 = C[i] + t0 * (C[i2] - C[i]), e1 = C[i] + t1 * (C[i2] - C[i]);
        c1 = fminf(c1, fminf(e0, e1));
        c2 = fmaxf(c2, fmaxf(e0, e1));
      }
      if (c1 <= c2) span(j, c1 - m - 1, c2 + m + 1);
    }
  }
  // 相鄰的帶分組後才交給 LVGL:實機量到每多一個重畫區域要多花約 1.9ms(LVGL 每個區域都要把整棵
  // 物件樹走一遍,物件都在 PSRAM),每個像素約 0.5µs —— 一個區域的固定成本約等於 3500 像素。
  // 動態規劃找「區域數 × g_area_px + 總像素」最小的分組(每組 = 連續幾條帶的外接矩形)。
  void invalidate(lv_obj_t *o, const lv_area_t &oa) const {
    int A1[MAXB], A2[MAXB], C1[MAXB], C2[MAXB], k = 0;   // 非空的帶:帶方向 / 另一方向的範圍(畫布座標)
    for (int j = 0; j < n; j++) {
      if (lo[j] > hi[j]) continue;
      const int a1 = LV_MAX(0, j * h - ph), a2 = LV_MIN(RADAR_CANVAS - 1, j * h - ph + h - 1);
      const int c1 = LV_MAX(0, (int) lo[j]), c2 = LV_MIN(RADAR_CANVAS - 1, (int) hi[j]);
      if (a1 > a2 || c1 > c2) continue;
      A1[k] = a1; A2[k] = a2; C1[k] = c1; C2[k] = c2;
      k++;
    }
    if (!k) return;
    int32_t best[MAXB + 1];
    int from[MAXB + 1];
    best[0] = 0;
    for (int i = 0; i < k; i++) {   // best[i+1]:前 i+1 條帶的最低成本,最後一組從 from[i+1] 開始
      best[i + 1] = INT32_MAX;
      int c1 = C1[i], c2 = C2[i];
      for (int s = i; s >= 0; s--) {
        c1 = LV_MIN(c1, C1[s]);
        c2 = LV_MAX(c2, C2[s]);
        const int32_t cost = best[s] + g_area_px + (int32_t) (A2[i] - A1[s] + 1) * (c2 - c1 + 1);
        if (cost < best[i + 1]) { best[i + 1] = cost; from[i + 1] = s; }
      }
    }
    lv_area_t out[MAXB];
    int m = 0;
    for (int e = k; e > 0; e = from[e]) {   // 從最後一組往回拆
      const int s = from[e];
      int c1 = C1[s], c2 = C2[s];
      for (int q = s + 1; q < e; q++) { c1 = LV_MIN(c1, C1[q]); c2 = LV_MAX(c2, C2[q]); }
      lv_area_t &t = out[m++];
      if (rows) { t.x1 = c1; t.x2 = c2; t.y1 = A1[s]; t.y2 = A2[e - 1]; }
      else { t.x1 = A1[s]; t.x2 = A2[e - 1]; t.y1 = c1; t.y2 = c2; }
      t.x1 += oa.x1; t.x2 += oa.x1;
      t.y1 += oa.y1; t.y2 += oa.y1;
    }
#if LVGL_VERSION_MAJOR < 9
    // 直接交給 _lv_inv_area:lv_obj_invalidate_area 會經過 lv_obj_area_is_visible →
    // lv_obj_get_transformed_area,LVGL 8.3+ 不論物件有沒有旋轉縮放都把區域四邊各加 5px(lv_obj_pos.c)
    lv_area_t vis = oa;   // 隱藏、不在目前畫面就不失效;被父物件裁掉的部分也不畫
    if (!lv_obj_area_is_visible(o, &vis)) return;
    lv_disp_t *disp = lv_obj_get_disp(o);
    for (int i = 0; i < m; i++) {
      lv_area_t t = out[i];
      if (_lv_area_intersect(&t, &t, &vis)) _lv_inv_area(disp, &t);
    }
#else
    for (int i = 0; i < m; i++) lv_obj_invalidate_area(o, &out[i]);
#endif
  }
};

inline void step(float prev, float cur) {
  const int ps = g_sweep;                       // 上一幀的掃描角(0.1°)
  g_sweep = (int16_t) ((int) (cur * 10.0f) % 3600);
  sweepfx::g_ang = cur;
  if (!g_obj || g_static) return;
  float d = cur - prev;
  while (d < 0) d += 360.0f;
  lv_area_t oa;
  lv_obj_get_coords(g_obj, &oa);
  if (d > 45.0f) {   // 跳太多(剛從暗螢幕回來、剛改轉速):整片重畫一次
    lv_obj_invalidate(g_obj);
    return;
  }
  const float DEG = 3.14159265f / 180.0f;
  const float mid = (prev + d * 0.5f - sweepfx::FAN_N * sweepfx::FAN_STEP * 0.5f) * DEG;
  // 扇形偏南北 → 橫帶。掃描線幾乎水平(±3°)時也用橫帶:LVGL 8 畫很平的線,
  // 遮罩結果跟這一段從哪個 x 起算有關,直帶把亮線切成好幾段,接縫處會錯一列
  const bool flat = fabsf(cosf(cur * DEG)) < 0.0523f;   // sin(3°)
  const bool rows = flat || fabsf(cosf(mid)) >= fabsf(sinf(mid));
  Bands B(rows, g_band, rows ? oa.y1 : oa.x1);
  if (flat) {   // 含掃描線的每條橫帶都涵蓋整條線(含光暈),每段起點才會跟整片重畫時一樣
    int ex, ey;
    polar(cur, RADAR_R, ex, ey);
    const int w = RS(8) + 2;
    B.rect(LV_MIN(RADAR_CX, ex) - w, LV_MIN(RADAR_CX, ey) - w, LV_MAX(RADAR_CX, ex) + w, LV_MAX(RADAR_CX, ey) + w);
  }
  // 1) 各階交界掃過的細楔形:三角形(圓心、外緣兩點),外緣半徑涵蓋最外圈距離環;角度前後各多 0.25°
  //    給掃描角取 0.1° 的誤差。邊距:掃描線 = 光暈半寬 + 抗鋸齒 + 取整;其餘 = 抗鋸齒 + 取整
  const float RO = RADAR_CX + 2;
  auto wedge = [&](float off, int m) {
    const float a0 = (prev - off - 0.25f) * DEG, a1 = (prev + d - off + 0.25f) * DEG;
    const float x[3] = {(float) RADAR_CX, RADAR_CX + RO * sinf(a0), RADAR_CX + RO * sinf(a1)};
    const float y[3] = {(float) RADAR_CX, RADAR_CX - RO * cosf(a0), RADAR_CX - RO * cosf(a1)};
    B.poly(x, y, 3, m);
  };
#if SWEEP_GRAIN
  {
    // 扇形裡每個像素每幀都可能變 → 整片都要重畫。外緣兩點推遠到弦剛好切齊圓弧
    wedge(0, RS(8) / 2 + 2);
    const float a0 = (prev - sweepfx::FAN_DEG - 0.25f) * DEG, a1 = (prev + d + 0.25f) * DEG;
    const float re = RO / cosf((a1 - a0) * 0.5f);
    const float x[3] = {(float) RADAR_CX, RADAR_CX + re * sinf(a0), RADAR_CX + re * sinf(a1)};
    const float y[3] = {(float) RADAR_CX, RADAR_CX - re * cosf(a0), RADAR_CX - re * cosf(a1)};
    B.poly(x, y, 3, 2);
  }
#else
  for (int b = 0; b <= sweepfx::FAN_N; b++) wedge(b * sweepfx::FAN_STEP, b == 0 ? RS(8) / 2 + 2 : 2);
#endif
  // 海岸線 / 距離環的分階一定落在扇片交界上(GLOW_AT),上面已經涵蓋
  // 2) 這一幀換了亮度階的海岸線段:角度在 (上一幀掃描角 − 交界, 這一幀掃描角 − 交界] 的段,
  //    整段一起變色 → 失效它的外接矩形(建表時已含亮線 4px 的範圍)
  int span = g_sweep - ps;
  if (span < 0) span += 3600;
  if (span > 0 && !g_coast.empty()) {
    auto add = [&](const CoastSeg &c) {
      if (c.bx2 < 0 || c.by2 < 0 || c.bx1 >= RADAR_CANVAS || c.by1 >= RADAR_CANVAS) return;
      B.rect(c.bx1, c.by1, c.bx2, c.by2);
    };
    for (int k = 0; k < NB; k++) {
      const int a1 = ((ps - BOUND[k] + 1) % 3600 + 3600) % 3600, a2 = a1 + span - 1;
      if (a2 < 3600) {
        coast_range(a1, a2, add);
      } else {
        coast_range(a1, 3599, add);
        coast_range(0, a2 - 3600, add);
      }
    }
  }
  B.invalidate(g_obj, oa);
}

}  // namespace coastfx

// ---------------- FL COLOR 圖例 ----------------
// 雷達方框右下角(圓外的空角落)直排五格高度色,高的在上;FL COLOR 開著才顯示。
// z 順序緊貼底圖之上:飛機標籤伸進這個角落時蓋在圖例上面,標籤仍看得清楚
namespace altleg {
inline lv_obj_t *g_box = nullptr;

inline void create(lv_obj_t *canvas, const lv_font_t *f) {
  if (g_box) return;
  g_box = lv_obj_create(lv_obj_get_parent(canvas));
  lv_obj_remove_style_all(g_box);
  lv_obj_clear_flag(g_box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(g_box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(g_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  const int lh = lv_font_get_line_height(f);
  const int pitch = lh * 85 / 100, sw = lh / 2;   // 行距略壓,800 版整塊約 90px 高
  static const char *T[6] = {"FL", "400+", "300", "200", "100", "<100"};
  for (int r = 0; r < 6; r++) {
    // 第 r 列對應第 5-r 段;顏色直接跟 alt_rgb 拿,色階只有一份
    uint32_t c = r == 0 ? 0x9AE6B4 : sweepfx::alt_rgb((5 - r) * 3048.0f + 1.0f);
    lv_obj_t *l = lv_label_create(g_box);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    lv_label_set_text(l, T[r]);
    lv_obj_set_pos(l, sw + RS(4), r * pitch);
    if (r == 0) continue;
    lv_obj_t *s = lv_obj_create(g_box);
    lv_obj_remove_style_all(s);
    lv_obj_set_size(s, sw, sw);
    lv_obj_set_style_bg_color(s, lv_color_hex(c), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_set_pos(s, 0, r * pitch + (lh - sw) / 2);
  }
  // 雷達方框是左上角 2×RS(240) 見方,右邊是資訊欄;貼齊它的右下角
  lv_obj_align(g_box, LV_ALIGN_BOTTOM_RIGHT, -(SCREEN_W - 2 * RS(240)) - RS(2), -(SCREEN_H - 2 * RS(240)) - RS(1));
  lv_obj_move_to_index(g_box, 1);   // 0 = 底圖;掃描效果物件、航班標記都在它上面
}

inline void show(bool on) {
  if (g_box) lvq::show(g_box, on);
}
}  // namespace altleg
