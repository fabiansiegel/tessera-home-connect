#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <string>

namespace esphome::home_connect {

enum class Status { UNKNOWN, OFF, READY, RUNNING, PAUSED, DELAYED, ATTENTION, FINISHED, ERROR, ABORTING };
enum class Device { UNKNOWN, WASHER, DISHWASHER };

inline std::string normalize(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return value;
}

inline bool valid(const std::string &value) {
  return !value.empty() && value != "unknown" && value != "unavailable" && value != "none" && value != "null";
}

inline std::string suffix(const std::string &value) {
  const size_t dot = value.rfind('.');
  return dot == std::string::npos ? value : value.substr(dot + 1);
}

inline bool ends_with(const std::string &value, const std::string &end) {
  return value.size() >= end.size() && value.compare(value.size() - end.size(), end.size(), end) == 0;
}

inline Status operation(const std::string &raw) {
  const std::string s = suffix(normalize(raw));
  if (s == "run" || s == "running") return Status::RUNNING;
  if (s == "pause" || s == "paused") return Status::PAUSED;
  if (s == "delayedstart" || s == "delayed_start") return Status::DELAYED;
  if (s == "actionrequired" || s == "action_required") return Status::ATTENTION;
  if (s == "finished") return Status::FINISHED;
  if (s == "error") return Status::ERROR;
  if (s == "aborting") return Status::ABORTING;
  if (s == "ready") return Status::READY;
  if (s == "inactive" || s == "off" || s == "standby" || s == "mainsoff") return Status::OFF;
  return Status::UNKNOWN;
}

inline const char *status_key(Status s) {
  switch (s) {
    case Status::OFF: return "off";
    case Status::READY: return "ready";
    case Status::RUNNING: return "running";
    case Status::PAUSED: return "paused";
    case Status::DELAYED: return "delayed";
    case Status::ATTENTION: return "attention";
    case Status::FINISHED: return "finished";
    case Status::ERROR: return "error";
    case Status::ABORTING: return "aborting";
    default: return "unavailable";
  }
}

inline bool active(Status s) {
  return s == Status::RUNNING || s == Status::PAUSED || s == Status::DELAYED || s == Status::ATTENTION;
}

inline bool door_open(const std::string &raw) {
  const std::string s = suffix(normalize(raw));
  return s == "on" || s == "open" || s == "ajar";
}

inline bool low_supply(const std::string &raw) {
  const std::string s = suffix(normalize(raw));
  return s == "on" || s == "poor" || s == "empty" || s == "nearly_empty" || s == "nearlyempty" || s == "low";
}

inline bool message_attention(const std::string &raw) {
  const std::string msg = suffix(normalize(raw));
  return valid(msg) && msg != "software_update_available" && msg != "software_download_available" &&
         msg != "software_update_successful" && msg != "delayed_shutdown" && msg != "delayed_shutdown_canceled";
}

inline double number(const std::string &value) {
  const char *start = value.c_str();
  char *end = nullptr;
  const double v = std::strtod(start, &end);
  if (end == start || *end != '\0' || !std::isfinite(v)) return NAN;
  return v;
}

inline int remaining_seconds(const std::string &raw, const std::string &unit) {
  const double n = number(raw);
  if (!std::isfinite(n) || n < 0) return -1;
  double factor = 0;
  if (unit == "h" || unit == "hours" || unit == "hour") factor = 3600;
  else if (unit == "min" || unit == "minutes" || unit == "minute") factor = 60;
  else if (unit == "s" || unit == "seconds" || unit == "second") factor = 1;
  if (!factor || n * factor > 7 * 86400) return -1;
  return static_cast<int>(std::lround(n * factor));
}

inline int minutes_left(int seconds) { return seconds < 0 ? -1 : (seconds + 59) / 60; }

inline int progress_percent(const std::string &raw) {
  const double v = number(raw);
  return std::isfinite(v) && v >= 0 && v <= 100 ? static_cast<int>(std::lround(v)) : -1;
}

inline bool show_remaining(Status status, bool open, int seconds) {
  return active(status) && !open && seconds > 0;
}

inline Device infer_device(const std::string &program, const std::string &phase, bool washer_options, bool dishwasher_options) {
  const std::string p = normalize(program);
  if (p.find("laundrycare") != std::string::npos || (washer_options && !dishwasher_options)) return Device::WASHER;
  if (p.find("dishcare") != std::string::npos || (dishwasher_options && !washer_options)) return Device::DISHWASHER;
  const std::string f = suffix(normalize(phase));
  if (f == "spinningfinal" || f == "washing" || f == "detectingload") return Device::WASHER;
  if (f == "mainwash" || f == "finalrinse") return Device::DISHWASHER;
  return Device::UNKNOWN;
}

// Keep the estimate anchored to a new device reading. Repeated state messages
// with unchanged duration must not advance the estimate every second.
struct Deadline {
  int previous = -1;
  uint32_t end = 0;
  void update(Status status, bool open, int seconds, uint32_t now) {
    if (status != Status::RUNNING || open || seconds <= 0) {
      previous = -1;
      end = 0;
      return;
    }
    if (!now) return;
    if (previous != seconds || !end) {
      previous = seconds;
      end = now + static_cast<uint32_t>(seconds);
    }
  }
};

inline std::string program_token(const std::string &raw) {
  const std::string p = normalize(raw);
  const size_t marker = p.rfind("_program_");
  return marker != std::string::npos ? p.substr(marker + 9) : suffix(p);
}

struct Mapping { const char *value; const char *key; };
inline const char *program_key(const std::string &raw) {
  static constexpr Mapping values[] = {
    {"eco50","p_eco"}, {"auto2","p_auto"}, {"intensiv70","p_intensive"},
    {"quick45","p_quick45"}, {"quick65","p_quick65"}, {"machinecare","p_machinecare"},
    {"prerinse","p_prerinse"}, {"cotton","p_cotton"}, {"cotton_eco4060","p_cotton_eco"},
    {"cottoneco4060","p_cotton_eco"}, {"easycare","p_easycare"}, {"mix","p_mix"},
    {"wool","p_wool"}, {"delicatessilk","p_delicates"}, {"darkwash","p_dark"},
    {"towels","p_towels"}, {"spin","p_spin"}, {"drumclean","p_drumclean"},
    {"rinse","p_rinse"}, {"drain","p_drain"}, {"sensitive","p_sensitive"},
    {"shirtsblouses","p_shirts"}, {"sportfitness","p_sport"}, {"downduvet_duvet","p_duvet"},
    {"super153045_super1530","p_quick"}, {"mix_nightwash","p_night"}
  };
  const std::string v = program_token(raw);
  for (const auto &entry : values) if (v == entry.value) return entry.key;
  if (v.find("favorite_") == 0 || v.find("memory") == 0) return "p_favorite";
  return valid(v) ? "p_other" : "";
}

inline const char *phase_key(const std::string &raw) {
  static constexpr Mapping values[] = {
    {"prerinse","f_prerinse"}, {"mainwash","f_mainwash"}, {"finalrinse","f_finalrinse"},
    {"drying","f_drying"}, {"detectingload","f_load"}, {"detectingtextile","f_load"},
    {"prewash","f_prewash"}, {"heating","f_heating"}, {"washing","f_washing"},
    {"rinsing","f_rinsing"}, {"rinsingaquasensor","f_rinsing"}, {"rinseonly","f_rinsing"},
    {"rinsingsoftener","f_rinsing"}, {"spinningfinal","f_spin"}, {"intermediatespin","f_spin"},
    {"pumping","f_pump"}, {"cooldown","f_cooling"}, {"coolingdown","f_cooling"},
    {"soaking","f_soaking"}, {"steaming","f_steam"}, {"steamingactive","f_steam"},
    {"guardingwrinkle","f_anticrease"}
  };
  const std::string v = suffix(normalize(raw));
  for (const auto &entry : values) if (v == entry.value) return entry.key;
  return "";  // Never show raw or untranslated internal codes.
}

// These are phase families, never an estimate based on elapsed time.
inline int stage_for(Device device, const std::string &key) {
  if (device == Device::WASHER) {
    if (key == "f_washing" || key == "f_prewash") return 0;
    if (key == "f_rinsing") return 1;
    if (key == "f_spin") return 2;
  } else if (device == Device::DISHWASHER) {
    if (key == "f_mainwash" || key == "f_prerinse") return 0;
    if (key == "f_finalrinse" || key == "f_rinsing") return 1;
    if (key == "f_drying") return 2;
  }
  return -1;
}

inline bool moving(Status status, bool open, int stage, bool animate) {
  return animate && status == Status::RUNNING && !open && stage >= 0;
}
}  // namespace esphome::home_connect
