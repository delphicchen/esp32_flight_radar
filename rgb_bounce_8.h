#pragma once
// 只給高度不是 10 的倍數的 RGB 面板用(boards/sunton_4827s043r.yaml,480x272)。
//
// ESPHome 的 rpi_dpi_rgb 把 bounce buffer 寫死成「寬 × 10 行」,而 ESP-IDF 要求整個畫面是它的整數倍。
// 272 不能被 10 整除,esp_lcd_new_rgb_panel() 會回 ESP_ERR_INVALID_ARG(frame buffer size must be
// multiple of bounce buffer size),畫面全黑。這裡用連結器的 --wrap 在呼叫前改成 8 行(272 = 34 × 8)。
// 需要 build_flags:-Wl,--wrap=esp_lcd_new_rgb_panel
#include <esp_lcd_panel_rgb.h>

static_assert(SCREEN_H % 8 == 0, "bounce buffer is 8 rows; the panel height must be a multiple of 8");

extern "C" esp_err_t __real_esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *cfg, esp_lcd_panel_handle_t *out);
extern "C" esp_err_t __wrap_esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t *cfg, esp_lcd_panel_handle_t *out) {
  esp_lcd_rgb_panel_config_t c = *cfg;
  c.bounce_buffer_size_px = c.timings.h_res * 8;
  return __real_esp_lcd_new_rgb_panel(&c, out);
}
