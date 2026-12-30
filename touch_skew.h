#pragma once
// 電阻式觸控的斜率補正(boards/sunton_4827s043r.yaml)。
//
// 這片電阻膜的兩軸會互相影響:沿著螢幕上緣從左滑到右,y 的原始值也會變約 150(約 12px)。
// ESPHome 的 calibration 只有每軸的最小 / 最大值,補不了。這裡用連結器的 --wrap 在換算座標前先修正原始值,
// 所以 log 裡的 raw 是「修正後」的值。TOUCH_SKEW_X / TOUCH_SKEW_Y 的單位是千分之一,都設 0 就是不修正。
// 需要 build_flags:-Wl,--wrap=_ZN7esphome11touchscreen11Touchscreen23add_raw_touch_position_Ehsss
#include "esphome/components/touchscreen/touchscreen.h"

extern "C" void __real__ZN7esphome11touchscreen11Touchscreen23add_raw_touch_position_Ehsss(
    esphome::touchscreen::Touchscreen *self, uint8_t id, int16_t x, int16_t y, int16_t z);
extern "C" void __wrap__ZN7esphome11touchscreen11Touchscreen23add_raw_touch_position_Ehsss(
    esphome::touchscreen::Touchscreen *self, uint8_t id, int16_t x, int16_t y, int16_t z) {
  const int cx = x + TOUCH_SKEW_X * (y - 2048) / 1000;
  const int cy = y + TOUCH_SKEW_Y * (x - 2048) / 1000;
  __real__ZN7esphome11touchscreen11Touchscreen23add_raw_touch_position_Ehsss(self, id, (int16_t) cx, (int16_t) cy, z);
}
