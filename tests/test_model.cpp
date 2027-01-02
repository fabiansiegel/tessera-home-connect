// Reproduce the ESPHome helpers.h macro in standalone builds.
#ifndef HOT
#define HOT __attribute__((hot))
#endif

#include "../components/home_connect/model.h"
#include <cassert>
#include <iostream>
using namespace esphome::home_connect;

int main() {
  assert(operation("run") == Status::RUNNING);
  assert(operation("BSH.Common.EnumType.OperationState.Run") == Status::RUNNING);
  assert(operation("pause") == Status::PAUSED);
  assert(operation("delayedstart") == Status::DELAYED);
  assert(operation("actionrequired") == Status::ATTENTION);
  assert(operation("finished") == Status::FINISHED);
  assert(operation("inactive") == Status::OFF);
  assert(operation("error") == Status::ERROR);
  assert(operation("unavailable") == Status::UNKNOWN);
  assert(operation("unexpected") == Status::UNKNOWN);
  assert(remaining_seconds("3.75", "h") == 13500);
  assert(remaining_seconds("25", "min") == 1500);
  assert(remaining_seconds("65", "s") == 65);
  assert(remaining_seconds("0", "h") == 0);
  assert(remaining_seconds("0.001", "h") == 4);
  assert(remaining_seconds("-1", "h") == -1);
  assert(remaining_seconds("unavailable", "h") == -1);
  assert(remaining_seconds("unknown", "h") == -1);
  assert(remaining_seconds("2", "") == -1);
  assert(remaining_seconds("nan", "h") == -1);
  assert(remaining_seconds("inf", "h") == -1);
  assert(remaining_seconds("3x", "h") == -1);
  assert(remaining_seconds("1e20", "h") == -1);
  assert(minutes_left(13500) == 225);
  assert(minutes_left(1) == 1);
  assert(minutes_left(0) == 0);
  assert(minutes_left(-1) == -1);
  assert(progress_percent("20.3") == 20);
  assert(progress_percent("100") == 100);
  assert(progress_percent("101") == -1);
  assert(progress_percent("unavailable") == -1);
  assert(door_open("on"));
  assert(door_open("ajar"));
  assert(door_open("BSH.Common.EnumType.DoorState.Open"));
  assert(!door_open("locked"));
  assert(!door_open("off"));
  assert(!door_open("unavailable"));
  assert(low_supply("nearly_empty"));
  assert(low_supply("poor"));
  assert(low_supply("on"));
  assert(!low_supply("full"));
  assert(!low_supply("unknown"));
  assert(message_attention("low_water_pressure"));
  assert(!message_attention("none"));
  assert(!message_attention("software_update_available"));
  assert(show_remaining(Status::RUNNING, false, 1));
  assert(show_remaining(Status::PAUSED, false, 60));
  assert(!show_remaining(Status::RUNNING, true, 600));
  assert(!show_remaining(Status::OFF, false, 600));
  assert(!show_remaining(Status::UNKNOWN, false, 600));
  assert(!show_remaining(Status::FINISHED, false, 600));
  assert(!show_remaining(Status::RUNNING, false, 0));
  assert(zone_state("residuelheat") == ZoneState::RESIDUAL_HEAT);
  assert(zone_state("ResidualHeat") == ZoneState::RESIDUAL_HEAT);
  assert(zone_state("off") == ZoneState::OFF);
  assert(zone_state("notselectable") == ZoneState::BLOCKED);
  assert(zone_state("unknown") == ZoneState::UNKNOWN);
  assert(zone_state("active") == ZoneState::ACTIVE);
  for (int i=10; i<=90; i+=5) assert(power_level(std::to_string(i))==i);
  for (auto raw : {"off","95","00","90W","5","75.0","unknown",""}) assert(power_level(raw)==0);
  assert(power_level("keepwarm")==-1);
  assert(power_level("boost1")==-2);
  assert(power_level("boost2")==-3);
  assert(binary_value("off")==0 && binary_value("on")==1 && binary_value("unavailable")==-1);
  int slots[]={0,1,2,3};
  do { assert(mapped(slots)); } while (std::next_permutation(slots,slots+4));
  for (int i : {-1,1,2,3,4}) { slots[0]=i; assert(!mapped(slots)); }
  Hob hob;
  assert(std::string(hob.summary())=="unavailable");
  hob.power=0;
  for (auto &z : hob.zones) z.state=ZoneState::OFF;
  assert(std::string(hob.summary())=="off");
  hob.zones[1].state=ZoneState::RESIDUAL_HEAT;
  assert(std::string(hob.summary())=="residual");
  hob.zones[2].state=ZoneState::ACTIVE;
  assert(hob.count(ZoneState::ACTIVE)==1 && std::string(hob.summary())=="residual");
  hob.connection=0;
  assert(std::string(hob.summary())=="unavailable");
  assert(std::string(program_key("dishcare_dishwasher_program_eco50")) == "p_eco");
  assert(std::string(program_key("LaundryCare.Washer.Program.Cotton")) == "p_cotton");
  assert(std::string(program_key("laundrycare_washer_program_cotton_eco4060")) == "p_cotton_eco");
  assert(std::string(program_key("unknown")) == "");
  assert(std::string(program_key("some_new_program")) == "p_other");
  assert(std::string(phase_key("mainwash")) == "f_mainwash");
  assert(std::string(phase_key("spinningfinal")) == "f_spin");
  assert(std::string(phase_key("unknown")) == "");

  Deadline d;
  d.update(Status::RUNNING, false, 600, 0);
  assert(d.end == 0);
  d.update(Status::RUNNING, false, 600, 100000);
  assert(d.end == 100600);
  d.update(Status::RUNNING, false, 600, 100010);
  assert(d.end == 100600);  // Same reading does not drift.
  d.update(Status::RUNNING, false, 540, 100060);
  assert(d.end == 100600);
  d.update(Status::PAUSED, false, 540, 100070);
  assert(d.end == 0);
  d.update(Status::RUNNING, false, 540, 100090);
  assert(d.end == 100630);
  d.update(Status::RUNNING, true, 540, 100100);
  assert(d.end == 0);
  d.update(Status::FINISHED, false, 540, 100100);
  assert(d.end == 0);
  assert(stage_for(Device::WASHER, phase_key("washing")) == 0);
  assert(stage_for(Device::WASHER, phase_key("rinsing")) == 1);
  assert(stage_for(Device::WASHER, phase_key("spinningfinal")) == 2);
  assert(stage_for(Device::DISHWASHER, phase_key("mainwash")) == 0);
  assert(stage_for(Device::DISHWASHER, phase_key("finalrinse")) == 1);
  assert(stage_for(Device::DISHWASHER, phase_key("drying")) == 2);
  assert(stage_for(Device::UNKNOWN, "f_spin") == -1);
  assert(stage_for(Device::WASHER, "f_drying") == -1);
  assert(moving(Status::RUNNING, false, 1, true));
  assert(!moving(Status::RUNNING, true, 1, true));
  assert(!moving(Status::RUNNING, false, 1, false));
  assert(!moving(Status::RUNNING, false, -1, true));
  for (auto s : {Status::PAUSED, Status::UNKNOWN, Status::ERROR, Status::FINISHED, Status::DELAYED})
    assert(!moving(s, false, 1, true));
  std::cout << "Model tests passed\n";
}
