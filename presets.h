#pragma once
// 預設地點(discussion #18,PLAN_PRESETS.md 第一階段):6 組 lat/lon/range/名稱,存 NVS。
// 只存座標,不快取地圖 —— 切換後地圖照原本流程重新下載。
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "map_tiles.h"

namespace preset {

static const int N = 6;
static const int NAME_LEN = 16;              // 含結尾 0,最多 15 字
static const uint32_t MAGIC = 0x31535250;    // "PRS1"

struct Tab {
  uint32_t magic;
  float lat[N], lon[N];
  uint16_t rng[N];                           // km
  char name[N][NAME_LEN];                    // 空字串 = 這格沒用
};

inline Tab g_t;
inline esphome::ESPPreferenceObject g_pref;
// 各組的顯示字串("1 VHHH" / "1 ---"),[0] = "-"(目前座標不在任何一組)
inline char g_opt[N + 1][NAME_LEN + 4];
inline char g_dd[(N + 1) * (NAME_LEN + 4)];  // 面板下拉的選項("\n" 分隔,同 g_opt)
inline char g_list[N * (NAME_LEN + 6)];      // 網頁 Location Presets 一覽("1 VHHH, 2 ---, ...")

inline bool g_ready = false;              // load() + select 選項就緒後才同步 UI

inline bool used(int i) { return i >= 0 && i < N && g_t.name[i][0] != 0; }

inline void rebuild_strings() {
  snprintf(g_opt[0], sizeof(g_opt[0]), "-");
  for (int i = 0; i < N; i++) {
    if (used(i)) snprintf(g_opt[i + 1], sizeof(g_opt[i + 1]), "%d %s", i + 1, g_t.name[i]);
    else snprintf(g_opt[i + 1], sizeof(g_opt[i + 1]), "%d ---", i + 1);
  }
  snprintf(g_dd, sizeof(g_dd), "PRESET");   // 面板第 0 項當標題用,網頁仍是 "-"
  for (int i = 1; i <= N; i++) {
    strncat(g_dd, "\n", sizeof(g_dd) - strlen(g_dd) - 1);
    strncat(g_dd, g_opt[i], sizeof(g_dd) - strlen(g_dd) - 1);
  }
  g_list[0] = 0;
  for (int i = 1; i <= N; i++) {
    if (i > 1) strncat(g_list, ", ", sizeof(g_list) - strlen(g_list) - 1);
    strncat(g_list, g_opt[i], sizeof(g_list) - strlen(g_list) - 1);
  }
}

inline void load() {
  g_pref = esphome::global_preferences->make_preference<Tab>(esphome::fnv1_hash("loc_presets_v1"));
  if (!g_pref.load(&g_t) || g_t.magic != MAGIC) {
    memset(&g_t, 0, sizeof(g_t));
    g_t.magic = MAGIC;
  }
  for (int i = 0; i < N; i++) g_t.name[i][NAME_LEN - 1] = 0;
  rebuild_strings();
}

inline void save() {
  g_pref.save(&g_t);
  // ESPHome 預設 1 分鐘才寫 flash,存完馬上斷電/重開會整組遺失 → 立刻寫(很少存,不傷 flash)
  esphome::global_preferences->sync();
  rebuild_strings();
}

// 目前座標符合哪一組(-1 = 都不符)。差 0.0002 度內、半徑相同就算
inline int match(float lat, float lon, float rng) {
  for (int i = 0; i < N; i++)
    if (used(i) && fabsf(g_t.lat[i] - lat) < 0.0002f && fabsf(g_t.lon[i] - lon) < 0.0002f &&
        (int) lroundf(rng) == (int) g_t.rng[i])
      return i;
  return -1;
}

inline int first_free() {
  for (int i = 0; i < N; i++) if (!used(i)) return i;
  return -1;
}

// 自動名稱:50 km 內最近的機場 ICAO(只有目前地圖範圍內的機場),否則用座標
inline void auto_name(float lat, float lon, char *out) {
  const float kx = 111.32f * cosf(lat * 3.14159265f / 180.0f), ky = 110.574f;
  float best = 50.0f * 50.0f;
  const char *icao = nullptr;
  for (const auto &a : maptiles::AIRPORTS) {
    float dx = (a.lon - lon) * kx, dy = (a.lat - lat) * ky;
    float d2 = dx * dx + dy * dy;
    if (d2 < best && a.icao[0]) { best = d2; icao = a.icao; }
  }
  if (icao) snprintf(out, NAME_LEN, "%.4s", icao);
  else snprintf(out, NAME_LEN, "%.2f%c %.2f%c", fabsf(lat), lat >= 0 ? 'N' : 'S',
                fabsf(lon), lon >= 0 ? 'E' : 'W');
}

// 存進第 i 組;name 為空 = 自動命名(覆寫既有那組時保留原名)
inline void put(int i, float lat, float lon, float rng, const char *name = nullptr) {
  if (i < 0 || i >= N) return;
  bool keep = used(i) && (!name || !name[0]);
  g_t.lat[i] = lat;
  g_t.lon[i] = lon;
  g_t.rng[i] = (uint16_t) lroundf(rng);
  if (name && name[0]) snprintf(g_t.name[i], NAME_LEN, "%s", name);
  else if (!keep) auto_name(lat, lon, g_t.name[i]);
  save();
}

inline void del(int i) {
  if (i < 0 || i >= N) return;
  g_t.name[i][0] = 0;
  save();
}

// 改名:去掉前後空白;空字串 = 刪除
inline void rename(int i, const std::string &s) {
  if (!used(i)) return;
  size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  if (a == std::string::npos) { del(i); return; }
  std::string t = s.substr(a, b - a + 1);
  if (t.size() > NAME_LEN - 1) {   // 截斷時退到 UTF-8 字元邊界,免得網頁出現半個中文字
    size_t n = NAME_LEN - 1;
    while (n > 0 && ((uint8_t) t[n] & 0xC0) == 0x80) n--;
    t.resize(n);
  }
  snprintf(g_t.name[i], NAME_LEN, "%s", t.c_str());
  save();
}

}  // namespace preset
