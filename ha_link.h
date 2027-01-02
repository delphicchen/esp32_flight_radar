#pragma once
// Home Assistant 連線:讀狀態、執行動作、列清單,全部走 ESPHome 原生 API(HA 主動連進來的那條連線)。
// 不用 HA 的 REST API,所以不需要 HA URL / 長期權杖,也不碰只給管理員用的 /api/template。
//
// 狀態   等同 yaml 的 `platform: homeassistant`,但那個寫法的 entity_id 在編譯時就固定了。這裡直接呼叫它底下的
//        APIServer::subscribe_home_assistant_state(),實體 ID 放在自己的緩衝區 → 執行中可以換(Control N、
//        HA Sensor N、鬧鐘喇叭)。HA 一有變化就推過來,不輪詢。
// 動作   等同 yaml 的 `homeassistant.action`(同一個訊息),用 C++ 送是因為每種操作的 data 欄位不同,
//        而且要知道成功 / 失敗。HA 裝置頁要打開「允許裝置執行 Home Assistant 動作」,沒開 HA 不會回應。
// 清單   (挑選實體、喇叭、TTS)裝置呼叫自己的動作 ha_text(core.yaml 的 api: actions:),文字欄位用 data_template,
//        HA 渲染好再送回來。原生 API 一則訊息有上限,所以分頁拿。
// 媒體庫 media_player.browse_media 的回應用 response_template 縮成精簡的文字。
//
// 全部在主迴圈。HA 的回應在 API 收訊息的當下進來,會動到畫面的處理一律排到 tick()(yaml 每 100ms 呼叫)。
#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <utility>
#include <vector>
#include "esp_heap_caps.h"
#include "esphome/components/api/api_server.h"
#include "esphome/components/api/homeassistant_service.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#if !defined(USE_API_HOMEASSISTANT_STATES) || !defined(USE_API_HOMEASSISTANT_SERVICES) || \
    !defined(USE_API_HOMEASSISTANT_ACTION_RESPONSES_JSON)
#error "ha_link.h needs api: homeassistant_states: true and one homeassistant.action with capture_response (core.yaml)"
#endif

namespace halink {
using esphome::StringRef;
using esphome::millis;
namespace api = esphome::api;

// 清單 / 瀏覽的結果碼(200 = 好;畫面上的文字見 status_text)
enum : int { ST_OK = 200, ST_OFFLINE = -1, ST_BUSY = -2, ST_NOREPLY = -3, ST_ERROR = -4, ST_SAME_NAME = -5 };
inline const char *status_text(int st) {
  switch (st) {
    case ST_OFFLINE: return "HA NOT CONNECTED";
    case ST_NOREPLY: return "NO REPLY - ALLOW ACTIONS IN HA";
    case ST_BUSY: return "BUSY";
    case ST_SAME_NAME: return "2 RADARS WITH THE SAME NAME";
    default: return "HA RETURNED AN ERROR";
  }
}

// HA 連著、而且訂閱了狀態(ESPHome 的 log 連線不算)
inline bool ok() {
  return api::global_api_server != nullptr && api::global_api_server->is_connected_with_state_subscription();
}

// 目前的 API 連線。ESPHome 2026.6 起有 active_clients();之前的 clients_ 是 protected,用衍生類別取
template<typename Server> struct ClientsOf : Server {
  static auto &get(Server *s) { return s->*(&ClientsOf::clients_); }
};
template<typename Server, typename F> inline void each_client(Server *s, F &&f) {
  if constexpr (requires { s->active_clients(); }) {
    for (auto &c : s->active_clients()) if (c) f(*c);
  } else {
    for (auto &c : ClientsOf<Server>::get(s)) if (c) f(*c);
  }
}

// 要放進訂閱、HA 模板的名稱只收 entity_id 的字元
inline bool ent_ok(const std::string &id) {
  if (id.empty() || id.size() > 255 || id.find('.') == std::string::npos) return false;
  for (unsigned char c : id) if (!(isalnum(c) || c == '_' || c == '.')) return false;
  return true;
}

inline std::vector<std::function<void()>> g_later;   // 收訊息途中排下來的事,tick() 執行

// ================= 狀態訂閱 =================
// 一個「目標」= 一個實體的 state + 幾個屬性。訂閱存的是指標,所以緩衝區配置後不搬家、不釋放;
// 換實體 = 改緩衝區內容 + 告訴 HA(ESPHome 只在 HA 剛連上時送訂閱)。
static constexpr int CTL_N = 6, SENS_N = 4;
enum : int { T_CTL = 0, T_SENS = CTL_N, T_SPK = CTL_N + SENS_N, T_N };
static constexpr int SUB_MAX = 12;             // state + 最多 11 個屬性(燈 9、空調 7)
static constexpr uint32_t MISSING_MS = 5000;   // 訂閱後這麼久都沒收到 state = HA 沒有這個實體

struct Sub {
  char attr[24];        // 屬性名稱;[0] 是 state,不用。"-" = 換了種類的實體、這一格用不到(HA 找不到就不會送)
  std::string val;
  bool got = false;     // 收過
  bool tell = false;    // 改過、還沒告訴 HA
};
struct Target {
  char ent[256];
  Sub s[SUB_MAX];
  int reg = 0;          // 已向 APIServer 登記幾個(只增不減)
  uint32_t t_set = 0, t_first = 0, t_rx = 0;   // 換實體的時間;這一批更新的第一則、最後一則
  bool dirty = false;
};
inline Target *g_tgt[T_N] = {};
inline uint32_t g_up_ms = 0;    // HA 連上的時間
inline bool g_up = false;       // 上次 tick() 看到的連線狀態

// 各種實體要讀的屬性(ctl_line 用;沒有的 HA 不會送)
inline const std::vector<const char *> &attrs_of(const std::string &id) {
  static const std::vector<const char *>
      LIGHT = {"friendly_name", "brightness", "supported_features", "supported_color_modes", "color_temp_kelvin",
               "min_color_temp_kelvin", "max_color_temp_kelvin", "effect_list", "effect"},
      COVER = {"friendly_name", "current_position", "supported_features"},
      CLIMATE = {"friendly_name", "current_temperature", "temperature", "hvac_modes", "min_temp", "max_temp",
                 "target_temp_step"},
      FAN = {"friendly_name", "percentage", "percentage_step", "oscillating", "supported_features"},
      SENSOR = {"friendly_name", "unit_of_measurement"},
      NAME = {"friendly_name"}, NONE = {};
  const std::string d = id.substr(0, id.find('.'));
  return d == "light" ? LIGHT : d == "cover" ? COVER : d == "climate" ? CLIMATE : d == "fan" ? FAN
       : d == "sensor" ? SENSOR : d == "media_player" ? NONE : NAME;
}

inline void on_state(int t, int k, StringRef v) {
  Target &g = *g_tgt[t];
  g.s[k].val.assign(v.c_str(), v.size());
  g.s[k].got = true;
  g.t_rx = millis();
  if (!g.dirty) g.t_first = g.t_rx;
  g.dirty = true;
}

// 第 t 個目標改看 id(空字串 / 不合法 = 不看)。同一個就不動,可以一直呼叫
inline void watch(int t, const std::string &want) {
  const std::string id = ent_ok(want) ? want : std::string();
  Target *&g = g_tgt[t];
  if (g == nullptr) {
    if (id.empty() || api::global_api_server == nullptr) return;   // 沒用到的格子不佔記憶體
    void *m = heap_caps_malloc(sizeof(Target), MALLOC_CAP_SPIRAM);
    g = m ? new (m) Target() : new Target();
    g->ent[0] = 0;
  }
  if (id == g->ent) return;
  memcpy(g->ent, id.c_str(), id.size() + 1);
  const auto &at = attrs_of(id);
  int n = 1 + (int) at.size();
  if (n > SUB_MAX) n = SUB_MAX;
  for (int k = 0; k < SUB_MAX; k++) {
    Sub &s = g->s[k];
    strncpy(s.attr, k >= 1 && k < n ? at[k - 1] : "-", sizeof(s.attr) - 1);
    s.attr[sizeof(s.attr) - 1] = 0;
    s.val.clear();
    s.got = false;
    s.tell = !id.empty() && k < n;
  }
  g->t_set = millis();
  g->dirty = false;
  if (id.empty()) return;
  for (; g->reg < n; g->reg++) {
    const int k = g->reg;
    api::global_api_server->subscribe_home_assistant_state(
        g->ent, k == 0 ? nullptr : g->s[k].attr, std::function<void(StringRef)>([t, k](StringRef v) { on_state(t, k, v); }));
  }
}

// 把改過的訂閱告訴已經連著的 HA;送不出去(TCP 滿)就留到下一輪。
// 沒有連線時不用送:HA 連上時 ESPHome 會把整份訂閱送一次
inline void tell_ha() {
  auto *srv = api::global_api_server;
  for (auto *g : g_tgt) {
    if (g == nullptr) continue;
    for (int k = 0; k < g->reg; k++) {
      if (!g->s[k].tell) continue;
      api::SubscribeHomeAssistantStateResponse m;
      m.entity_id = StringRef(g->ent);
      m.attribute = k == 0 ? StringRef("") : StringRef(g->s[k].attr);
      m.once = false;
      bool sent = true;
      each_client(srv, [&](auto &c) { if (c.is_authenticated() && !c.send_message(m)) sent = false; });
      if (!sent) return;
      g->s[k].tell = false;
    }
  }
}

// 屬性的值;沒有、或 HA 說被移除("None")= 空字串
inline std::string attr(int t, const char *name) {
  const Target *g = g_tgt[t];
  if (g != nullptr)
    for (int k = 1; k < g->reg; k++)
      if (strcmp(g->s[k].attr, name) == 0) return g->s[k].val == "None" ? std::string() : g->s[k].val;
  return std::string();
}
// 目前的 state。空字串 = 還沒收到;"unknown" = HA 沒有這個實體(或被移除)
inline std::string state(int t) {
  const Target *g = g_tgt[t];
  if (g == nullptr || !g->ent[0] || !g_up) return std::string();
  if (g->s[0].got) return g->s[0].val == "None" ? std::string("unknown") : g->s[0].val;
  const uint32_t now = millis();
  return now - g->t_set > MISSING_MS && now - g_up_ms > MISSING_MS ? std::string("unknown") : std::string();
}

inline void utf8_add(std::string &o, uint32_t c) {
  if (c < 0x80) o += (char) c;
  else if (c < 0x800) { o += (char) (0xC0 | (c >> 6)); o += (char) (0x80 | (c & 0x3F)); }
  else if (c < 0x10000) {
    o += (char) (0xE0 | (c >> 12)); o += (char) (0x80 | ((c >> 6) & 0x3F)); o += (char) (0x80 | (c & 0x3F));
  } else {
    o += (char) (0xF0 | (c >> 18)); o += (char) (0x80 | ((c >> 12) & 0x3F));
    o += (char) (0x80 | ((c >> 6) & 0x3F)); o += (char) (0x80 | (c & 0x3F));
  }
}
// 清單屬性是 Python 的 str(list),例:['off', 'cool']、[<HVACMode.OFF: 'off'>, …]、["Don't"]
// → 取出引號裡的字,用 sep 接起來
inline std::string py_list(const std::string &v, char sep) {
  std::string o;
  bool first = true;
  for (size_t p = 0; p < v.size(); p++) {
    const char q = v[p];
    if (q != '\'' && q != '"') continue;
    if (!first) o += sep;
    first = false;
    for (p++; p < v.size() && v[p] != q; p++) {
      if (v[p] != '\\' || p + 1 >= v.size()) { o += v[p]; continue; }
      const char e = v[++p];
      const int n = e == 'x' ? 2 : e == 'u' ? 4 : e == 'U' ? 8 : 0;
      if (n) { utf8_add(o, (uint32_t) strtoul(v.substr(p + 1, n).c_str(), nullptr, 16)); p += n; }
      else o += e == 'n' || e == 't' || e == 'r' ? ' ' : e;
    }
  }
  return o;
}
inline std::string clean(std::string s) {   // 欄位分隔用 |,一筆一行
  for (auto &c : s) { if (c == '|') c = '/'; else if (c == '\n' || c == '\r') c = ' '; }
  return s;
}

// 控制實體的一行,欄位順序見 ctrl::apply();還沒收到狀態 = 空字串
inline std::string ctl_line(int i) {
  const int t = T_CTL + i;
  const std::string st = state(t);
  if (st.empty()) return st;
  const std::string id = g_tgt[t]->ent, nm = attr(t, "friendly_name"), osc = attr(t, "oscillating");
  std::string o = id + "|" + clean(nm.empty() ? id : nm) + "|" + clean(st);
  for (auto *a : {"brightness", "current_position", "current_temperature", "temperature"}) o += "|" + attr(t, a);
  o += "|" + clean(py_list(attr(t, "hvac_modes"), ','));
  for (auto *a : {"min_temp", "max_temp", "target_temp_step", "percentage", "percentage_step"}) o += "|" + attr(t, a);
  o += osc == "on" ? "|True" : osc == "off" ? "|False" : "|";
  o += "|" + attr(t, "supported_features") + "|" + py_list(attr(t, "supported_color_modes"), ',');
  for (auto *a : {"color_temp_kelvin", "min_color_temp_kelvin", "max_color_temp_kelvin"}) o += "|" + attr(t, a);
  o += "|" + clean(py_list(attr(t, "effect_list"), ';')) + "|" + clean(attr(t, "effect"));
  return o;
}
// HA 感測器的一行:entity_id|name|unit|state(格式同清單)
inline std::string sens_line(int i) {
  const int t = T_SENS + i;
  const std::string st = state(t);
  if (st.empty()) return st;
  const std::string id = g_tgt[t]->ent, nm = attr(t, "friendly_name");
  return id + "|" + clean(nm.empty() ? id : nm) + "|" + clean(attr(t, "unit_of_measurement")) + "|" + clean(st);
}

// ================= 動作 =================
using KV = std::vector<std::pair<std::string, std::string>>;
// ok = HA 做完了;timeout = 時間到都沒回(沒開權限、連線斷了、或動作太久)。json 只有 want_resp 才有
struct Reply { bool ok, timeout; std::string err, text; };
using Done = std::function<void(const Reply &)>;

struct Wait { uint32_t id, t0, limit; };
inline std::vector<Wait> g_wait;
inline uint32_t g_call_id = 0x40000000;   // yaml 的 homeassistant.action 從 1 開始編號,避開它
inline bool g_allowed = false;            // 這次連線 HA 回應過動作 = 權限有開

// 送一個動作。false = 沒送(HA 沒連、或 TCP 正滿),done 不會被呼叫
inline bool call(const std::string &action, const KV &data, const KV &tmpl, uint32_t limit_ms, Done done,
                 const char *resp_tmpl = nullptr) {
  auto *srv = api::global_api_server;
  if (!ok()) return false;
  bool room = true;
  each_client(srv, [&](auto &c) { if (c.is_authenticated() && !c.try_to_clear_buffer(false)) room = false; });
  if (!room) return false;
  api::HomeassistantActionRequest m;
  m.service = StringRef(action.c_str(), action.size());
  auto fill = [](auto &dst, const KV &src) {
    dst.init(src.size());
    for (auto &p : src) {
      auto &e = dst.emplace_back();
      e.key = StringRef(p.first.c_str(), p.first.size());
      e.value = StringRef(p.second.c_str(), p.second.size());
    }
  };
  fill(m.data, data);
  fill(m.data_template, tmpl);
  const uint32_t id = g_call_id++;
  m.call_id = id;
  if (resp_tmpl != nullptr) {
    m.wants_response = true;
    m.response_template = StringRef(resp_tmpl);
  }
  g_wait.push_back({id, millis(), limit_ms});
  srv->register_action_response_callback(id, [id, done](const api::ActionResponse &r) {
    Reply p{r.is_success(), true, std::string(r.get_error_message().c_str(), r.get_error_message().size()), ""};
    for (size_t k = 0; k < g_wait.size(); k++)
      if (g_wait[k].id == id) { p.timeout = false; g_wait.erase(g_wait.begin() + k); break; }   // 逾時的先被 tick() 拿掉
    if (!p.timeout) {
      g_allowed = true;
      JsonObjectConst j = r.get_json();
      if (!j.isNull() && j["response"].is<const char *>()) p.text = j["response"].as<const char *>();
    }
    if (done) g_later.push_back([done, p]() { done(p); });
  });
  srv->send_homeassistant_action(m);
  return true;
}

inline std::string self_action() {   // HA 給裝置動作取的名字:esphome.<裝置名稱,- 換成 _>_ha_text
  std::string n = esphome::App.get_name().c_str();
  for (auto &c : n) if (c == '-') c = '_';
  return "esphome." + n + "_ha_text";
}
// 確認 HA 肯不肯執行動作(結果看 g_allowed;這次連線已經知道可以就不送)
inline void ping() {
  if (!g_allowed) call(self_action(), {{"req", "0"}, {"part", ""}}, {}, 4000, nullptr);
}

// ================= 清單(分頁)=================
enum Kind : int { L_SENS = 0, L_CTL, L_SPK, L_TTS, L_N };
static constexpr int LIST_MAX = 400;     // 每份清單最多幾筆
static constexpr int PAGE_BYTES = 5000;  // 一頁多大(原生 API 一則訊息上限 32 KB;小一點不吃連續記憶體)
using ListDone = std::function<void(const std::string &raw, int status)>;
struct Fetch {
  int req = 0;          // 目前這一頁的編號;0 = 沒在抓
  int from = 0;         // 這一頁從第幾筆開始
  std::string buf;
  ListDone done;
};
inline Fetch g_fetch[L_N];
inline int g_req = 0;

// {% for e in <哪些> %}、條件、每筆一行(行內不能有 | 以外的分隔)
struct ListTpl { const char *from, *cond, *line; };
#define HA_NAME "(e.name | string | replace('|','/') | replace('\n',' '))"
static const ListTpl LIST_TPL[L_N] = {
    // #24 感測器:有單位、數值是數字
    {"states.sensor | sort(attribute='name')",
     "e.state | is_number and e.attributes.unit_of_measurement is defined",
     "e.entity_id ~ '|' ~ " HA_NAME " ~ '|' ~ e.attributes.unit_of_measurement ~ '|' ~ e.state ~ '|' ~ "
     "(e.attributes.device_class | default('', true))"},
    // CTRL:開關 / 自動化動輒上百個,排在後面(各組內依名稱),超過上限時才不會擠掉燈、窗簾、空調、風扇
    {"(((states.light | list) + (states.cover | list) + (states.climate | list) + (states.fan | list))"
     " | sort(attribute='name') | list)"
     " + ((states.script | list) | sort(attribute='name') | list)"
     " + ((states.automation | list) | sort(attribute='name') | list)"
     " + ((states.switch | list) | sort(attribute='name') | list)",
     "true", "e.entity_id ~ '|' ~ " HA_NAME " ~ '|' ~ e.state"},
    {"states.media_player", "true", "e.entity_id ~ '|' ~ " HA_NAME},
    {"states.tts", "true", "e.entity_id ~ '|' ~ " HA_NAME},
};
#undef HA_NAME

// 一頁的模板:開頭 ~(免得 HA 把結果當成數字 / 清單解析),每筆一行,最後 ">下一頁從第幾筆"(0 = 沒有了)
inline std::string page_tpl(Kind k, int from) {
  const ListTpl &t = LIST_TPL[k];
  return std::string("~\n{% set ns = namespace(n=0, b=0, next=0) %}{% for e in ") + t.from + " %}{% if ns.n < " +
         std::to_string(LIST_MAX) + " and ns.next == 0 and (" + t.cond + ") %}{% set ns.n = ns.n + 1 %}{% if ns.n > " +
         std::to_string(from) + " %}{% set l = " + t.line + " %}{% set ns.b = ns.b + (l.encode('utf-8') | length) + 1 %}" +
         "{% if ns.b > " + std::to_string(PAGE_BYTES) + " %}{% set ns.next = ns.n - 1 %}{% else %}{{ l }}\n" +
         "{% endif %}{% endif %}{% endif %}{% endfor %}>{{ ns.next }}";
}

inline void list_end(int k, int st) {
  Fetch &f = g_fetch[k];
  f.req = 0;
  std::string raw = std::move(f.buf);
  f.buf.clear();
  if (st != ST_OK) raw.clear();
  ESP_LOGI("halink", "list %d: %s (%u bytes)", k, st == ST_OK ? "ok" : status_text(st), (unsigned) raw.size());
  if (f.done) g_later.push_back([d = f.done, raw = std::move(raw), st]() { d(raw, st); });
}

inline void list_page(int k) {
  Fetch &f = g_fetch[k];
  const int req = f.req = ++g_req;
  const bool sent = call(self_action(), {{"req", std::to_string(req)}}, {{"part", page_tpl((Kind) k, f.from)}}, 8000,
                         [k, req](const Reply &r) {
                           if (g_fetch[k].req != req) return;   // 這一頁已經到了
                           // 做完了卻沒收到文字:文字一定比「做完了」先到,所以是送到另一台同名的雷達去了
                           // (HA 用裝置名稱取動作名,同名時後登記的那台蓋掉前一台)→ 打開 Unique Device Name
                           if (!r.timeout) ESP_LOGW("halink", "list %d: %s", k, r.ok ? "no text, another device uses this name" : r.err.c_str());
                           list_end(k, r.timeout ? ST_NOREPLY : r.ok ? ST_SAME_NAME : ST_ERROR);
                         });
  if (!sent) list_end(k, ok() ? ST_BUSY : ST_OFFLINE);
}

// 要一份清單;結果(每行一筆,欄位用 | 分隔)在之後的 tick() 交給 done。重複要 = 重來
inline void list(Kind k, ListDone done) {
  Fetch &f = g_fetch[k];
  f.from = 0;
  f.buf.clear();
  f.done = std::move(done);
  list_page(k);
}

// core.yaml 的 api 動作 ha_text:HA 把渲染好的一頁送回來。std::string / StringRef 都收(各版 ESPHome 不同)
template<typename Str> inline void on_text(int req, const Str &part) {
  g_allowed = true;       // HA 執行了我們要的動作
  if (req <= 0) return;   // ping()
  for (int k = 0; k < L_N; k++) {
    Fetch &f = g_fetch[k];
    if (f.req != req) continue;
    const std::string s(part.c_str(), part.size());
    const size_t a = s.find('\n'), b = s.rfind('>');
    if (s.empty() || s[0] != '~' || a == std::string::npos || b == std::string::npos || b <= a) {
      ESP_LOGW("halink", "list %d: unexpected text (%u bytes)", k, (unsigned) s.size());
      g_later.push_back([k, req]() { if (g_fetch[k].req == req) list_end(k, ST_ERROR); });
      return;
    }
    f.buf.append(s, a + 1, b - a - 1);
    const int next = atoi(s.c_str() + b + 1);
    if (next > f.from) {
      f.from = next;
      f.req = -1;           // 這一頁收到了;下一頁等 tick() 再要
      g_later.push_back([k]() { if (g_fetch[k].req == -1) list_page(k); });
    } else {
      list_end(k, ST_OK);
    }
    return;
  }
}

// ================= 媒體庫(鬧鐘 MUSIC 的 SCAN)=================
struct MediaItem {
  std::string title, cls, id, type;   // media_class / media_content_id / media_content_type
  bool play = false, expand = false;  // can_play / can_expand
};
struct Browse {
  std::vector<MediaItem> items;
  std::string title, req;   // 這一層的標題;這次要的 media_content_id(UI 對得上才收,丟掉過時的結果)
  int more = 0;             // 沒列出來的筆數
  int status = ST_OFFLINE;
};
// 每層最多 50 筆 / 12000 bytes(大曲庫一層可達數百 KB);欄位用 \x1f 分隔,一筆一行
static const char *const BROWSE_TPL =
    "{% macro c(v) %}{{ (v if v is not none else '') | string | replace('\n',' ') | replace('\x1f',' ') }}{% endmacro %}"
    "{% set b = response.values() | first %}{% set ch = b.children or [] %}{% set ns = namespace(b=0) %}"
    "~{{ c(b.title) }}\x1f{{ ch | length }}\n"
    "{% for m in ch[:50] %}"
    "{% set l = c(m.title) ~ '\x1f' ~ c(m.media_class) ~ '\x1f' ~ c(m.media_content_id) ~ '\x1f' ~ "
    "c(m.media_content_type) ~ '\x1f' ~ ('1' if m.can_play else '0') ~ ('1' if m.can_expand else '0') %}"
    "{% set ns.b = ns.b + (l.encode('utf-8') | length) + 1 %}"
    "{% if ns.b <= 12000 %}{{ l }}\n{% endif %}{% endfor %}>";

inline std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> v;
  for (size_t a = 0;;) {
    const size_t q = s.find(sep, a);
    v.push_back(s.substr(a, q == std::string::npos ? q : q - a));
    if (q == std::string::npos) return v;
    a = q + 1;
  }
}

// 瀏覽喇叭 spk 的媒體庫,cid 空 = 最上層。結果在之後的 tick() 交給 done
inline void browse(const std::string &spk, const std::string &cid, const std::string &ctype,
                   std::function<void(Browse &)> done) {
  KV d{{"entity_id", spk}};
  if (!cid.empty()) d.push_back({"media_content_id", cid});
  if (!ctype.empty()) d.push_back({"media_content_type", ctype});
  const bool sent = call("media_player.browse_media", d, {}, 20000, [spk, cid, done](const Reply &r) {
    Browse b;
    b.req = cid;
    b.status = r.timeout ? (g_allowed ? ST_ERROR : ST_NOREPLY) : ST_ERROR;
    auto ln = split(r.text, '\n');
    if (r.ok && ln.size() >= 2 && !ln[0].empty() && ln[0][0] == '~' && ln.back() == ">") {
      auto h = split(ln[0].substr(1), '\x1f');
      b.title = h[0];
      for (size_t k = 1; k + 1 < ln.size(); k++) {
        auto f = split(ln[k], '\x1f');
        if (f.size() < 5 || f[4].size() < 2) continue;
        MediaItem it;
        it.title = f[0]; it.cls = f[1]; it.id = f[2]; it.type = f[3];
        it.play = f[4][0] == '1'; it.expand = f[4][1] == '1';
        b.items.push_back(std::move(it));
      }
      b.more = h.size() > 1 ? atoi(h[1].c_str()) - (int) b.items.size() : 0;
      b.status = ST_OK;
    }
    ESP_LOGI("halink", "browse %s [%s]: %s, %d items +%d%s%s", spk.c_str(), cid.empty() ? "root" : cid.c_str(),
             b.status == ST_OK ? b.title.c_str() : status_text(b.status), (int) b.items.size(), b.more,
             r.err.empty() ? "" : " | ", r.err.c_str());
    done(b);
  }, BROWSE_TPL);
  if (!sent) {
    Browse b;
    b.req = cid;
    b.status = ok() ? ST_BUSY : ST_OFFLINE;
    g_later.push_back([done, b]() mutable { done(b); });
  }
}

// ================= 主迴圈 =================
// 每 100ms。回傳 true = HA 連上 / 斷線了(呼叫端更新提示)
inline bool tick() {
  auto *srv = api::global_api_server;
  if (srv == nullptr) return false;
  const uint32_t now = millis();
  const bool up = ok(), edge = up != g_up;
  if (edge) {
    g_up = up;
    if (up) {
      g_up_ms = now;
    } else {   // 斷線:舊的值不能再當真;重新連上時 HA 會整份重送
      g_allowed = false;
      for (auto *g : g_tgt)
        if (g) for (auto &s : g->s) { s.got = false; s.val.clear(); }
    }
  }
  tell_ha();
  for (size_t k = 0; k < g_wait.size();) {
    if (now - g_wait[k].t0 < g_wait[k].limit) { k++; continue; }
    const uint32_t id = g_wait[k].id;
    g_wait.erase(g_wait.begin() + k);
    srv->handle_action_response(id, false, StringRef("no reply"));   // 走同一個回呼,ESPHome 那邊的登記也一起清掉
  }
  auto run = std::move(g_later);
  g_later.clear();
  for (auto &f : run) f();
  return edge;
}

// 第 t 個目標有新資料:屬性是一則一則送來的,靜下來 150ms(最多等 1 秒)才算,畫面一次更新完
inline bool changed(int t) {
  Target *g = g_tgt[t];
  if (g == nullptr || !g->dirty || !g->s[0].got) return false;
  if (millis() - g->t_rx < 150 && millis() - g->t_first < 1000) return false;
  g->dirty = false;
  return true;
}

}  // namespace halink
