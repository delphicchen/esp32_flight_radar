// 鬧鐘:ESP32 做排程與 UI,發聲有兩條路——Home Assistant 的喇叭
// (media_player.play_media),或板載 I2S 喇叭(見下方 RADAR_LOCAL_SPK)。
// 每組鬧鐘打包進一個 uint32_t:
//   bit0      : enabled
//   bit1..7   : 星期遮罩(bit1=Sun … bit7=Sat,週日起算);全部沒選 = 只響一次(同手機鬧鐘)
//   bit8..12  : 時 (0-23)
//   bit13..18 : 分 (0-59)
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// 板載喇叭:有音訊硬體的板子在 boards/*.yaml 加 -DRADAR_LOCAL_SPK=1 打開,
// 鬧鐘設定頁的 SPKR 清單才會多出 LOCAL SPEAKER 這一項。沒有的板子維持 0。
// 兩種板子都要提供 local_ring_start / local_ring_stop 兩個 script(沒喇叭的
// 是空實作),common/core.yaml 才能無條件呼叫。
#ifndef RADAR_LOCAL_SPK
#define RADAR_LOCAL_SPK 0
#endif

namespace alarmpk {

// 選到板載喇叭時寫進 Alarm Speaker 文字實體的哨兵值。
// HA 的 entity_id 一定是 "media_player.xxx" 這種含點的字串,不會與它相撞。
inline constexpr const char *LOCAL_SPK_ID   = "local";
#ifdef RADAR_USB_SPK
inline constexpr const char *LOCAL_SPK_NAME = "USB SPEAKER";     // 外接 USB 音效卡(usb_spk.h)
#else
inline constexpr const char *LOCAL_SPK_NAME = "LOCAL SPEAKER";
#endif

inline bool is_local_spk(const std::string &s) { return s == LOCAL_SPK_ID; }

inline bool     en(uint32_t a)  { return a & 1u; }
inline uint8_t  dow(uint32_t a) { return (a >> 1) & 0x7Fu; }
inline int      hh(uint32_t a)  { return (a >> 8) & 0x1Fu; }
inline int      mm(uint32_t a)  { return (a >> 13) & 0x3Fu; }

inline uint32_t pack(bool e, uint8_t d, int h, int m) {
  return (e ? 1u : 0u) | ((uint32_t)(d & 0x7F) << 1) |
         ((uint32_t)(h & 0x1F) << 8) | ((uint32_t)(m & 0x3F) << 13);
}

inline uint32_t set_en(uint32_t a, bool e) { return pack(e, dow(a), hh(a), mm(a)); }
inline uint32_t toggle_en(uint32_t a)      { return set_en(a, !en(a)); }
inline uint32_t add_h(uint32_t a, int d)   { return pack(en(a), dow(a), (hh(a) + d + 24) % 24, mm(a)); }
inline uint32_t add_m(uint32_t a, int d)   { return pack(en(a), dow(a), hh(a), (mm(a) + d + 60) % 60); }
inline uint32_t set_h(uint32_t a, int h)   { return pack(en(a), dow(a), h, mm(a)); }
inline uint32_t set_m(uint32_t a, int m)   { return pack(en(a), dow(a), hh(a), m); }
// k=0..6,週日起算(0=Sun … 6=Sat)—— 與 day_on()、iso_today() 同一套索引,
// 也與鬧鐘設定頁 DAYS 的 SU…SA 按鈕、列表的 S M T W T F S 順序一致。改成週一起算會讓鬧鐘整整早響一天。
inline uint32_t toggle_day(uint32_t a, int k) {
  return pack(en(a), dow(a) ^ (uint8_t)(1u << k), hh(a), mm(a));
}
inline bool day_on(uint32_t a, int k) { return (dow(a) >> k) & 1u; }
// 一天都沒選 = 只響一次:下一次到這個時間就響,響了就自動關掉(common/core.yaml 的每分鐘檢查)
inline bool once(uint32_t a) { return dow(a) == 0; }

// ESPHome day_of_week:1=週日 … 7=週六 → 週日起算 index:週日=0 … 週六=6
inline int iso_today(int day_of_week) { return day_of_week - 1; }

// 是否此刻該響
inline bool due(uint32_t a, int hour, int minute, int iso) {
  return en(a) && hh(a) == hour && mm(a) == minute && (once(a) || ((dow(a) >> iso) & 1u));
}

// 從現在(wd = 週日起算的星期、時、分)到這組下次響還有幾分鐘;沒啟用 → -1。
// 時鐘頁 ALARM 卡片的 NEXT 標示用。
inline int mins_until(uint32_t a, int wd, int hour, int minute) {
  if (!en(a)) return -1;
  const int now = hour * 60 + minute;
  if (once(a)) {   // 今天還沒到就今天,過了就明天
    const int m = hh(a) * 60 + mm(a) - now;
    return m > 0 ? m : m + 1440;
  }
  for (int d = 0; d <= 7; d++) {          // d = 7:今天已過 → 下週同一天
    if (!day_on(a, (wd + d) % 7)) continue;
    int m = d * 1440 + hh(a) * 60 + mm(a) - now;
    if (m > 0) return m;
  }
  return -1;
}

// ---- 每組鬧鐘的聲音(PLAN_ALARM.md):DEFAULT / MUSIC / VOICE 三選一 ----
// 與 Alarm N Sound 選單的選項順序一致
enum Sound : int { SND_DEFAULT = 0, SND_MUSIC = 1, SND_VOICE = 2 };

// UTF-8 安全截斷:不切在多位元組字元中間(存進固定長度欄位用)
inline std::string utf8_cut(const std::string &s, size_t max) {
  if (s.size() <= max) return s;
  size_t n = max;
  while (n > 0 && (((unsigned char) s[n]) & 0xC0) == 0x80) n--;
  return s.substr(0, n);
}
// MUSIC 沒記到曲名時(舊資料、手填網址)的顯示名稱:網址最後一段,去掉查詢字串
inline std::string media_tail(const std::string &media) {
  std::string t = media.substr(0, media.find('?'));
  while (!t.empty() && t.back() == '/') t.pop_back();
  size_t k = t.rfind('/');
  return k == std::string::npos ? t : t.substr(k + 1);
}

// ---- VOICE:響鈴時由裝置組出播報內容,交給 HA 的 tts.speak ----
// 播報項目(每組鬧鐘的位元,存在 alarm_ui.h 的表)
enum VoiceItem : int { V_TIME = 1, V_WX = 2, V_SENSORS = 4, V_FLIGHTS = 8 };
struct SpokenReading { std::string name, unit; float value; int decimals; };

// 單位改成念得出來的字;沒列到的照原樣交給 TTS
inline std::string spoken_unit(const std::string &u, bool zh) {
  if (u == "\u00b0C" || u == "\u00b0F") return zh ? "度" : " degrees";
  if (u == "%") return zh ? "%" : " percent";
  if (u == "W") return zh ? "瓦" : " watts";
  if (u == "kW") return zh ? "千瓦" : " kilowatts";
  if (u == "lx") return zh ? "勒克斯" : " lux";
  return u.empty() ? "" : " " + u;
}

// zh:中文播報(TTS Language 以 zh 開頭);否則英文。temp 已依使用者的單位制換算好。
inline std::string voice_msg(bool zh, int items, int hour, int minute,
                             bool wx_ok, float temp, float hum, bool imperial,
                             const std::vector<SpokenReading> &sensors, int aircraft) {
  char b[160];
  std::string m;
  if (zh) m = hour >= 5 && hour < 11 ? "早安。" : hour >= 11 && hour < 18 ? "午安。" : "晚安。";
  else m = hour >= 5 && hour < 12 ? "Good morning. " : hour >= 12 && hour < 18 ? "Good afternoon. "
                                                                             : "Good evening. ";
  if (items & V_TIME) {
    if (zh) snprintf(b, sizeof(b), minute ? "現在 %d 點 %02d 分。" : "現在 %d 點整。", hour, minute);
    else snprintf(b, sizeof(b), "It's %d:%02d. ", hour, minute);
    m += b;
  }
  if ((items & V_WX) && wx_ok) {
    if (zh) snprintf(b, sizeof(b), "外面%s %.0f 度，濕度 %.0f%%。", imperial ? "華氏" : "", temp, hum);
    else snprintf(b, sizeof(b), "Outside it's %.0f degrees, humidity %.0f percent. ", temp, hum);
    m += b;
  }
  if (items & V_SENSORS) {
    for (auto &r : sensors) {
      if (std::isnan(r.value)) continue;
      snprintf(b, sizeof(b), "%.*f", r.decimals, r.value);
      m += r.name + " " + b + spoken_unit(r.unit, zh) + (zh ? "。" : ". ");
    }
  }
  if (items & V_FLIGHTS) {
    if (zh) snprintf(b, sizeof(b), aircraft > 0 ? "雷達上有 %d 架飛機。" : "雷達上目前沒有飛機。", aircraft);
    else if (aircraft == 1) snprintf(b, sizeof(b), "One aircraft on radar.");
    else snprintf(b, sizeof(b), aircraft > 0 ? "%d aircraft on radar." : "No aircraft on radar.", aircraft);
    m += b;
  }
  while (!m.empty() && m.back() == ' ') m.pop_back();
  return m;
}

}  // namespace alarmpk
