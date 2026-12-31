#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::home_connect {
struct Illustration;
class HomeConnect : public Component, public tessera::Plugin {
 public:
  void setup() override;
  void loop() override;
  void on_interval(uint32_t now_ms) override;
  tessera::List<Illustration *> pictures;
  float get_setup_priority() const override { return setup_priority::DATA; }
};
}  // namespace esphome::home_connect
