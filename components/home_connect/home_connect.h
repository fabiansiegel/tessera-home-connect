#pragma once
#include "esphome/core/component.h"
#include "model.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::home_connect {
struct Illustration;
// Only value types cross the tile/card boundary. Never retain JSON or a tile pointer.
struct Settings {
  Device device = Device::UNKNOWN;
  bool animate=true, program=true, phase=true, progress=true, end=true, warnings=true;
  char unit[8] = "auto";
  bool has_connection=false;
  int positions[4] = {-1,-1,-1,-1};
  Deadline deadline;
};
class HomeConnect : public Component, public tessera::Plugin {
 public:
  Settings detail;
  void setup() override;
  void loop() override;
  void on_interval(uint32_t now_ms) override;
  tessera::List<Illustration *> pictures;
  float get_setup_priority() const override { return setup_priority::DATA; }
};
}  // namespace esphome::home_connect
