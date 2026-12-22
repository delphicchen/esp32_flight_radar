#pragma once
// ESP32-P4:軟體重啟改成「整個數位核心重設」。
//
// esp_restart() 在 P4 上只重設 CPU 和一部分周邊(reset reason 0xc = SW_CPU_RESET)。OTA 後這樣重開,
// 偶爾會停在等 ESP32-C6(esp-hosted / SDIO)連線,之後每次軟體重開都一樣卡;插 USB 觸發的重設
// (整個數位核心)則每次都救得回來(2026-12-21/22,Waveshare 7B)。所以在 esp_restart 的最後一步
// 改由 RTC 看門狗做系統重設。當機(panic)重開不走 shutdown handler,仍是原本的 CPU 重設。
//
// 用 constructor 註冊:shutdown handler 是後註冊的先執行,最早註冊 = 最後執行,Wi-Fi 等元件先收尾。
#include "sdkconfig.h"
#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_system.h"
#include "hal/wdt_hal.h"
#include "soc/rtc.h"

static void p4_core_reset() {
  wdt_hal_context_t ctx;
  wdt_hal_init(&ctx, WDT_RWDT, 0, false);
  const uint32_t ticks = rtc_clk_slow_freq_get_hz() / 50;   // 20 ms
  wdt_hal_write_protect_disable(&ctx);
  wdt_hal_config_stage(&ctx, WDT_STAGE0, ticks, WDT_STAGE_ACTION_RESET_SYSTEM);
  wdt_hal_enable(&ctx);
  wdt_hal_write_protect_enable(&ctx);
  // 等重設。萬一 1 秒內沒發生就返回,讓 esp_restart 走原本的路
  esp_rom_delay_us(1000000);
}

__attribute__((constructor)) static void p4_restart_register() {
  esp_register_shutdown_handler(p4_core_reset);
}
#endif
