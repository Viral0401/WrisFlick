// Name-based access to wf_gesture_config for tools (tuning sweeps, replay):
// "--set clench_peak=12.5" sets the field by its C name.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#include "wrisflick/wrisflick.h"

namespace wfreplay {

inline void set_config_field(wf_gesture_config& c, const std::string& assignment) {
  const size_t eq = assignment.find('=');
  if (eq == std::string::npos) throw std::runtime_error("--set needs name=value, got " + assignment);
  const std::string name = assignment.substr(0, eq);
  const std::string value = assignment.substr(eq + 1);
  auto f = [&](float& field) { field = std::stof(value); };
  auto i64 = [&](int64_t& field) { field = std::stoll(value); };
  auto i32 = [&](int32_t& field) { field = static_cast<int32_t>(std::stol(value)); };
#define WF_FIELD(kind, field) \
  if (name == #field) return kind(c.field);
  WF_FIELD(f, orient_alpha)
  WF_FIELD(f, aim_thresh_pitch)
  WF_FIELD(f, aim_thresh_roll)
  WF_FIELD(f, aim_dead_zone)
  WF_FIELD(f, clench_open)
  WF_FIELD(f, clench_peak)
  WF_FIELD(f, clench_close)
  WF_FIELD(i64, clench_window_ns)
  WF_FIELD(i64, clench_cooldown_ns)
  WF_FIELD(f, clench_max_tilt)
  WF_FIELD(i64, clench_tilt_lookback_ns)
  WF_FIELD(f, shake_thresh)
  WF_FIELD(f, shake_energy)
  WF_FIELD(f, shake_decay)
  WF_FIELD(i64, shake_quiet_ns)
  WF_FIELD(i64, orient_ref_ns)
  WF_FIELD(i64, shake_ref_ns)
  WF_FIELD(i64, max_sample_gap_ns)
  WF_FIELD(i32, display_rotation)
#undef WF_FIELD
  throw std::runtime_error("unknown config field " + name);
}

inline void apply_preset(wf_gesture_config& c, const std::string& name) {
  if (name == "default") {
    wf_gesture_config_default(&c);
  } else if (name == "watchos") {
    wf_gesture_config_watchos(&c);
  } else {
    throw std::runtime_error("unknown preset " + name);
  }
}

}  // namespace wfreplay
