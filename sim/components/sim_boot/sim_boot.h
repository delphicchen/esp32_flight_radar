#pragma once
// 見 __init__.py:setup priority -50,比 core 的 on_boot(-100)早、比所有實體還原設定晚
#include "esphome/core/component.h"

void sim_boot();   // sim/sim_host.h

namespace esphome {
namespace sim_boot {
class SimBoot : public Component {
 public:
  float get_setup_priority() const override { return -50.0f; }
  void setup() override { ::sim_boot(); }
};
}  // namespace sim_boot
}  // namespace esphome
