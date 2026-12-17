// Adapters so the same source builds on ESPHome 2026.6.x and 2026.12.x.
//   - RealTimeClock::set_timezone(const char *) is gone in 2026.12: zones are parsed at
//     codegen time, so a runtime change has to fill in a time::ParsedTimezone itself.
//   - WiFiComponent::wifi_ssid() was deprecated in 2026.3 (removal due in 2026.9) in favour
//     of wifi_ssid_to().
// COMPAT_TZ_TEST leaves only the timezone parser, so it can be tested on a PC.
#pragma once
#include <cstdint>
#include <string>
#include "esphome/core/defines.h"
#include "esphome/components/time/posix_tz.h"
#ifndef COMPAT_TZ_TEST
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/log.h"
#endif

namespace compat {

namespace detail {
inline bool is_digit(char c) { return c >= '0' && c <= '9'; }

// "CST" or "<+0530>"
inline bool skip_name(const char *&p) {
  const char *s = p;
  if (*p == '<') {
    while (*p && *p != '>') p++;
    if (*p != '>') return false;
    p++;
    return p - s > 2;
  }
  while ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) p++;
  return p - s >= 3;
}

inline bool read_uint(const char *&p, int max, int &out) {
  if (!is_digit(*p)) return false;
  int v = 0;
  while (is_digit(*p)) {
    v = v * 10 + (*p++ - '0');
    if (v > max) return false;
  }
  out = v;
  return true;
}

// [+-]hh[:mm[:ss]] -> seconds. Hours go up to 167 in transition times (RFC 8536).
inline bool read_time(const char *&p, int32_t &out) {
  int sign = 1, h = 0, m = 0, s = 0;
  if (*p == '+' || *p == '-') sign = *p++ == '-' ? -1 : 1;
  if (!read_uint(p, 167, h)) return false;
  if (*p == ':') {
    if (!read_uint(++p, 59, m)) return false;
    if (*p == ':' && !read_uint(++p, 59, s)) return false;
  }
  out = sign * (h * 3600 + m * 60 + s);
  return true;
}

// Mm.w.d[/time], Jn[/time] or n[/time]
inline bool read_rule(const char *&p, esphome::time::DSTRule &r) {
  using esphome::time::DSTRuleType;
  int a = 0, b = 0, c = 0;
  if (*p == 'M') {
    if (!read_uint(++p, 12, a) || a < 1 || *p != '.') return false;
    if (!read_uint(++p, 5, b) || b < 1 || *p != '.') return false;
    if (!read_uint(++p, 6, c)) return false;
    r.type = DSTRuleType::MONTH_WEEK_DAY;
    r.month = a;
    r.week = b;
    r.day_of_week = c;
  } else if (*p == 'J') {
    if (!read_uint(++p, 365, a) || a < 1) return false;
    r.type = DSTRuleType::JULIAN_NO_LEAP;
    r.day = a;
  } else {
    if (!read_uint(p, 365, a)) return false;
    r.type = DSTRuleType::DAY_OF_YEAR;
    r.day = a;
  }
  r.time_seconds = 7200;
  return *p != '/' || read_time(++p, r.time_seconds);
}
}  // namespace detail

inline bool read_posix_tz(const char *p, esphome::time::ParsedTimezone &out) {
  esphome::time::ParsedTimezone tz{};
  if (p == nullptr || !detail::skip_name(p) || !detail::read_time(p, tz.std_offset_seconds)) return false;
  tz.dst_offset_seconds = tz.std_offset_seconds;
  if (*p) {
    if (!detail::skip_name(p)) return false;
    tz.dst_offset_seconds = tz.std_offset_seconds - 3600;   // POSIX default: one hour ahead
    if (*p != ',' && !detail::read_time(p, tz.dst_offset_seconds)) return false;
    if (*p != ',' || !detail::read_rule(++p, tz.dst_start)) return false;
    if (*p != ',' || !detail::read_rule(++p, tz.dst_end)) return false;
    if (*p) return false;
  }
  out = tz;
  return true;
}

#ifndef COMPAT_TZ_TEST
inline void set_timezone(const char *posix) {
  esphome::time::ParsedTimezone tz{};
  if (!read_posix_tz(posix, tz)) {
    ESP_LOGW("compat", "bad timezone '%s', keeping the current one", posix ? posix : "");
    return;
  }
  esphome::time::set_global_tz(tz);
}

inline std::string wifi_ssid() {
  char buf[esphome::wifi::SSID_BUFFER_SIZE];
  return esphome::wifi::global_wifi_component->wifi_ssid_to(buf);
}
#endif

}  // namespace compat
