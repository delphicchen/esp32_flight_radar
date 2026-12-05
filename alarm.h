// 鬧鐘:ESP32 做排程與 UI,發聲有兩條路——Home Assistant 的喇叭
// (media_player.play_media),或板載 I2S 喇叭(見下方 RADAR_LOCAL_SPK)。
// 每組鬧鐘打包進一個 uint32_t:
//   bit0      : enabled
//   bit1..7   : 星期遮罩(bit1=Sun … bit7=Sat,週日起算)
//   bit8..12  : 時 (0-23)
//   bit13..18 : 分 (0-59)
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// 板載喇叭:有音訊硬體的板子在 boards/*.yaml 加 -DRADAR_LOCAL_SPK=1 打開,
// 鬧鐘頁的喇叭下拉才會多出 LOCAL SPEAKER 這一項。沒有的板子維持 0。
// 兩種板子都要提供 local_ring_start / local_ring_stop 兩個 script(沒喇叭的
// 是空實作),common/core.yaml 才能無條件呼叫。
#ifndef RADAR_LOCAL_SPK
#define RADAR_LOCAL_SPK 0
#endif

namespace alarmpk {

// 選到板載喇叭時寫進 Alarm Speaker 文字實體的哨兵值。
// HA 的 entity_id 一定是 "media_player.xxx" 這種含點的字串,不會與它相撞。
inline constexpr const char *LOCAL_SPK_ID   = "local";
inline constexpr const char *LOCAL_SPK_NAME = "LOCAL SPEAKER";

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
// 也與鬧鐘頁上 Su…Sa 的按鈕順序一致。改成週一起算會讓鬧鐘整整早響一天。
inline uint32_t toggle_day(uint32_t a, int k) {
  return pack(en(a), dow(a) ^ (uint8_t)(1u << k), hh(a), mm(a));
}
inline bool day_on(uint32_t a, int k) { return (dow(a) >> k) & 1u; }

// ESPHome day_of_week:1=週日 … 7=週六 → 週日起算 index:週日=0 … 週六=6
inline int iso_today(int day_of_week) { return day_of_week - 1; }

// 是否此刻該響
inline bool due(uint32_t a, int hour, int minute, int iso) {
  return en(a) && hh(a) == hour && mm(a) == minute && ((dow(a) >> iso) & 1u);
}

// ---- 每組鬧鐘的聲音(PLAN_ALARM.md):DEFAULT / MUSIC / VOICE 三選一 ----
// 與 Alarm N Sound 選單的選項順序一致
enum Sound : int { SND_DEFAULT = 0, SND_MUSIC = 1, SND_VOICE = 2 };

// MUSIC 挑選時順帶記下的媒體類型與曲名,存在 Alarm N Media Meta(內部文字實體):
//   "<media_content_type>\t<曲名>\t<media_content_id 的 FNV-1a 雜湊,8 位十六進位>"
// 雜湊用來認出 Media 是否被網頁 / HA 手動改過:對不上就不採用(類型當 music、曲名取網址最後一段),
// 不會拿舊曲目的類型去播新網址。
inline uint32_t fnv1a(const std::string &s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) { h ^= c; h *= 16777619u; }
  return h;
}
// UTF-8 安全截斷:不切在多位元組字元中間
inline std::string utf8_cut(const std::string &s, size_t max) {
  if (s.size() <= max) return s;
  size_t n = max;
  while (n > 0 && (((unsigned char) s[n]) & 0xC0) == 0x80) n--;
  return s.substr(0, n);
}
inline std::string meta_pack(const std::string &type, const std::string &title, const std::string &media) {
  char h[12];
  snprintf(h, sizeof(h), "%08x", (unsigned) fnv1a(media));
  return utf8_cut(type, 40) + "\t" + utf8_cut(title, 150) + "\t" + h;
}
struct MediaMeta { std::string type, title; };
inline MediaMeta meta_get(const std::string &meta, const std::string &media) {
  MediaMeta m;
  size_t a = meta.find('\t'), b = a == std::string::npos ? a : meta.find('\t', a + 1);
  char h[12];
  snprintf(h, sizeof(h), "%08x", (unsigned) fnv1a(media));
  if (b != std::string::npos && meta.compare(b + 1, std::string::npos, h) == 0) {
    m.type = meta.substr(0, a);
    m.title = meta.substr(a + 1, b - a - 1);
  }
  if (m.type.empty()) m.type = "music";
  if (m.title.empty()) {                          // 網址最後一段(去掉查詢字串)
    std::string t = media.substr(0, media.find('?'));
    while (!t.empty() && t.back() == '/') t.pop_back();
    size_t k = t.rfind('/');
    m.title = k == std::string::npos ? t : t.substr(k + 1);
  }
  return m;
}

// ---- VOICE:響鈴時由裝置組出播報內容,交給 HA 的 tts.speak ----
// 播報項目(Alarm N Voice 的位元)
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
