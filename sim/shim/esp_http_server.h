#pragma once
// 截圖用的 :8081 伺服器只在 RADAR_DISPLAY_RGB 編進去;模擬器改用 sim_host.h 直接存 PNG。
// 這裡只放型別,讓無條件的 #include 編得過。
#include "esp_err.h"
typedef void *httpd_handle_t;
typedef struct httpd_req httpd_req_t;
typedef enum { HTTP_GET = 1, HTTP_POST = 3 } httpd_method_t;
typedef struct {
  unsigned server_port, ctrl_port, max_open_sockets;
  bool lru_purge_enable;
} httpd_config_t;
typedef struct {
  const char *uri;
  httpd_method_t method;
  esp_err_t (*handler)(httpd_req_t *r);
  void *user_ctx;
} httpd_uri_t;
#define HTTPD_DEFAULT_CONFIG() httpd_config_t{80, 32768, 7, false}
inline esp_err_t httpd_start(httpd_handle_t *, const httpd_config_t *) { return ESP_FAIL; }
inline esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t *) { return ESP_FAIL; }
inline esp_err_t httpd_resp_set_type(httpd_req_t *, const char *) { return ESP_FAIL; }
inline esp_err_t httpd_resp_send_chunk(httpd_req_t *, const char *, long) { return ESP_FAIL; }
inline esp_err_t httpd_resp_send_404(httpd_req_t *) { return ESP_FAIL; }
inline size_t httpd_req_get_hdr_value_len(httpd_req_t *, const char *) { return 0; }
inline esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *, const char *, char *, size_t) { return ESP_FAIL; }
inline esp_err_t httpd_resp_set_status(httpd_req_t *, const char *) { return ESP_FAIL; }
inline esp_err_t httpd_resp_set_hdr(httpd_req_t *, const char *, const char *) { return ESP_FAIL; }
inline esp_err_t httpd_resp_send(httpd_req_t *, const char *, long) { return ESP_FAIL; }
