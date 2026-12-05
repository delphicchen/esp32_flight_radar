#pragma once
// esp_http_client → libcurl,外加錄製 / 重播(環境變數 SIM_HTTP):
//   live    照常連網(預設)
//   record  照常連網,每個回應依「方法 + 網址 + body」存成 $SIM_REC/<key>/<序號>.http
//   replay  不連網,照錄製順序回放;放完就一直給最後一份。沒錄過的請求回 -1(= 連不上)
// SIM_ECHO=http://127.0.0.1:8124:RainViewer 的請求改送到這裡(tools/sim_echo.py 的合成回波)
// 韌體只用 open → write → fetch_headers → get_status_code → read → close/cleanup 這條路,
// 這裡在 fetch_headers 時一次做完整個請求,read 從記憶體裡給。
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <curl/curl.h>
#include "esp_err.h"
#include "esphome/core/log.h"
#include "sim_env.h"

typedef enum {
  HTTP_METHOD_GET = 0,
  HTTP_METHOD_POST,
  HTTP_METHOD_PUT,
  HTTP_METHOD_PATCH,
  HTTP_METHOD_DELETE,
  HTTP_METHOD_HEAD,
} esp_http_client_method_t;

typedef enum {
  HTTP_EVENT_ERROR = 0,
  HTTP_EVENT_ON_CONNECTED,
  HTTP_EVENT_HEADERS_SENT,
  HTTP_EVENT_ON_HEADER,
  HTTP_EVENT_ON_DATA,
  HTTP_EVENT_ON_FINISH,
  HTTP_EVENT_DISCONNECTED,
  HTTP_EVENT_REDIRECT,
} esp_http_client_event_id_t;

struct esp_http_client;
typedef struct esp_http_client *esp_http_client_handle_t;

typedef struct esp_http_client_event {
  esp_http_client_event_id_t event_id;
  esp_http_client_handle_t client;
  void *data;
  int data_len;
  void *user_data;
  char *header_key;
  char *header_value;
} esp_http_client_event_t;

typedef esp_err_t (*http_event_handle_cb)(esp_http_client_event_t *evt);

typedef struct {
  const char *url;
  esp_http_client_method_t method;
  int timeout_ms;
  http_event_handle_cb event_handler;
  int buffer_size;
  int buffer_size_tx;
  void *user_data;
} esp_http_client_config_t;

struct esp_http_client {
  std::string url;
  esp_http_client_method_t method;
  long timeout_ms;
  http_event_handle_cb handler;
  void *user_data;
  std::vector<std::string> headers;
  std::string body_out;   // 要送出的
  std::string body_in;    // 收到的
  size_t pos = 0;
  int status = -1;
};

namespace simhttp {
static const char *const TAG = "sim_http";

inline int mode() {   // 0 live, 1 record, 2 replay
  static int m = [] {
    const char *v = getenv("SIM_HTTP");
    if (v && strcmp(v, "record") == 0) return 1;
    if (v && strcmp(v, "replay") == 0) return 2;
    return 0;
  }();
  return m;
}
inline std::mutex &lock() {
  static std::mutex m;
  return m;
}
// 目錄名:主機 + 路徑(看得懂是哪個 API)+ 整個請求的雜湊(查詢參數、body 不同就分開)
inline std::string key(const esp_http_client *c) {
  std::string all = std::to_string((int) c->method) + " " + c->url + "\n" + c->body_out;
  uint32_t h = 2166136261u;
  for (unsigned char ch : all) h = (h ^ ch) * 16777619u;
  std::string u = c->url;
  size_t s = u.find("://");
  if (s != std::string::npos) u = u.substr(s + 3);
  size_t q = u.find('?');
  if (q != std::string::npos) u = u.substr(0, q);
  std::string slug;
  for (char ch : u) slug += (isalnum((unsigned char) ch) || ch == '.' || ch == '-') ? ch : '_';
  if (slug.size() > 80) slug = slug.substr(0, 80);
  char hx[12];
  snprintf(hx, sizeof(hx), "-%08x", h);
  return slug + hx;
}
inline std::string file(const std::string &k, int seq) {
  char n[16];
  snprintf(n, sizeof(n), "/%05d.http", seq);
  return sim_dir("SIM_REC", "sim/rec") + "/" + k + n;
}
inline std::map<std::string, int> &counters() {
  static std::map<std::string, int> m;
  return m;
}
inline void save(const std::string &k, int status, const std::string &body) {
  std::lock_guard<std::mutex> lk(lock());
  int seq = counters()[k]++;
  sim_mkdirs(sim_dir("SIM_REC", "sim/rec") + "/" + k);
  FILE *fp = fopen(file(k, seq).c_str(), "wb");
  if (!fp) return;
  fprintf(fp, "%d\n", status);
  fwrite(body.data(), 1, body.size(), fp);
  fclose(fp);
}
inline bool load(const std::string &k, int &status, std::string &body) {
  std::lock_guard<std::mutex> lk(lock());
  int &seq = counters()[k];
  FILE *fp = fopen(file(k, seq).c_str(), "rb");
  if (fp) seq++;
  else if (seq > 0) fp = fopen(file(k, seq - 1).c_str(), "rb");   // 放完了:停在最後一份
  if (!fp) return false;
  if (fscanf(fp, "%d", &status) != 1) status = -1;
  fgetc(fp);   // 換行
  body.clear();
  char buf[8192];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) body.append(buf, n);
  fclose(fp);
  return true;
}

inline size_t on_body(char *p, size_t sz, size_t n, void *ud) {
  ((esp_http_client *) ud)->body_in.append(p, sz * n);
  return sz * n;
}
inline size_t on_header(char *p, size_t sz, size_t n, void *ud) {
  auto *c = (esp_http_client *) ud;
  std::string line(p, sz * n);
  size_t colon = line.find(':');
  if (c->handler && colon != std::string::npos) {
    std::string k = line.substr(0, colon), v = line.substr(colon + 1);
    while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);
    while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
    esp_http_client_event_t e{};
    e.event_id = HTTP_EVENT_ON_HEADER;
    e.client = c;
    e.user_data = c->user_data;
    e.header_key = (char *) k.c_str();
    e.header_value = (char *) v.c_str();
    c->handler(&e);
  }
  return sz * n;
}
inline void perform(esp_http_client *c) {
  static std::once_flag once;
  std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
  CURL *h = curl_easy_init();
  if (!h) return;
  // 合成回波:圖磚網址取自 metadata 的 host,所以只要改 metadata 這一個
  static const char RV[] = "https://api.rainviewer.com";
  const char *echo = getenv("SIM_ECHO");
  std::string url = c->url;
  if (echo && *echo && url.compare(0, sizeof(RV) - 1, RV) == 0) url = echo + url.substr(sizeof(RV) - 1);
  curl_easy_setopt(h, CURLOPT_URL, url.c_str());
  curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, c->timeout_ms);
  curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(h, CURLOPT_USERAGENT, "ESP32 HTTP Client/1.0");   // 跟實機一樣
  curl_easy_setopt(h, CURLOPT_ACCEPT_ENCODING, "");
  curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, on_body);
  curl_easy_setopt(h, CURLOPT_WRITEDATA, c);
  curl_easy_setopt(h, CURLOPT_HEADERFUNCTION, on_header);
  curl_easy_setopt(h, CURLOPT_HEADERDATA, c);
  if (c->method == HTTP_METHOD_POST) {
    curl_easy_setopt(h, CURLOPT_POST, 1L);
    curl_easy_setopt(h, CURLOPT_POSTFIELDS, c->body_out.c_str());
    curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE, (long) c->body_out.size());
  }
  struct curl_slist *hl = nullptr;
  for (auto &s : c->headers) hl = curl_slist_append(hl, s.c_str());
  if (hl) curl_easy_setopt(h, CURLOPT_HTTPHEADER, hl);
  CURLcode r = curl_easy_perform(h);
  long code = -1;
  if (r == CURLE_OK) curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &code);
  else ESP_LOGW(TAG, "%s -- %s", c->url.c_str(), curl_easy_strerror(r));
  c->status = (int) code;
  if (hl) curl_slist_free_all(hl);
  curl_easy_cleanup(h);
}
}  // namespace simhttp

inline esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg) {
  auto *c = new esp_http_client();
  c->url = cfg->url ? cfg->url : "";
  c->method = cfg->method;
  c->timeout_ms = cfg->timeout_ms > 0 ? cfg->timeout_ms : 5000;
  c->handler = cfg->event_handler;
  c->user_data = cfg->user_data;
  return c;
}
inline esp_err_t esp_http_client_set_header(esp_http_client_handle_t c, const char *k, const char *v) {
  c->headers.push_back(std::string(k) + ": " + v);
  return ESP_OK;
}
inline esp_err_t esp_http_client_set_url(esp_http_client_handle_t c, const char *url) {
  c->url = url;
  return ESP_OK;
}
inline esp_err_t esp_http_client_set_method(esp_http_client_handle_t c, esp_http_client_method_t m) {
  c->method = m;
  return ESP_OK;
}
inline esp_err_t esp_http_client_open(esp_http_client_handle_t c, int) {
  c->body_out.clear();
  c->body_in.clear();
  c->pos = 0;
  c->status = -1;
  return ESP_OK;
}
inline int esp_http_client_write(esp_http_client_handle_t c, const char *d, int len) {
  c->body_out.append(d, len);
  return len;
}
inline int64_t esp_http_client_fetch_headers(esp_http_client_handle_t c) {
  const int m = simhttp::mode();
  std::string k = simhttp::key(c);
  if (m == 2) {
    if (!simhttp::load(k, c->status, c->body_in)) {
      ESP_LOGW(simhttp::TAG, "replay: nothing recorded for %s", c->url.c_str());
      c->status = -1;
    }
  } else {
    simhttp::perform(c);
    if (m == 1 && c->status > 0) simhttp::save(k, c->status, c->body_in);
  }
  ESP_LOGD(simhttp::TAG, "%d %s (%u B)", c->status, c->url.c_str(), (unsigned) c->body_in.size());
  return (int64_t) c->body_in.size();
}
inline int esp_http_client_get_status_code(esp_http_client_handle_t c) { return c->status; }
inline int64_t esp_http_client_get_content_length(esp_http_client_handle_t c) { return (int64_t) c->body_in.size(); }
inline int esp_http_client_read(esp_http_client_handle_t c, char *buf, int len) {
  if (c->status < 0) return -1;
  size_t n = std::min((size_t) len, c->body_in.size() - c->pos);
  memcpy(buf, c->body_in.data() + c->pos, n);
  c->pos += n;
  return (int) n;
}
inline esp_err_t esp_http_client_close(esp_http_client_handle_t) { return ESP_OK; }
inline esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c) {
  delete c;
  return ESP_OK;
}
