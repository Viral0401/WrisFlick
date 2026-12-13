// Gesture recognition: orientation -> aim (4 groups), accelerometer ->
// clench (SELECT) and shake (DELETE). C++ port of
// android/.../logic/GestureLogic.kt (v0 behavior, exact).
//
// Float fidelity: all state and arithmetic are 32-bit float in Kotlin's
// operation order; the library is built with -ffp-contract=off and without
// fast-math, so results match the JVM bit for bit (asin/atan2 aside, which
// the 1e-6 rad comparison tolerance covers).
#pragma once

#include <cstddef>
#include <cstdint>

#include "wrisflick/wrisflick.h"

namespace wrisflick {

class GestureEngine {
 public:
  explicit GestureEngine(const wf_gesture_config& cfg) : cfg_(cfg) {}

  /// Neutral pose := current smoothed pose.
  void calibrate();

  /// Each writes its events to `out` (room for WF_MAX_EVENTS_PER_SAMPLE) and
  /// returns how many: rotation emits at most 1 (AIM), accel at most 2.
  size_t on_rotation(int64_t t_ns, float qx, float qy, float qz, float qw, wf_event* out);
  size_t on_accel(int64_t t_ns, float ax, float ay, float az, wf_event* out);

  wf_orientation orientation() const { return ori_; }

 private:
  wf_gesture_config cfg_;

  // Orientation (radians)
  wf_orientation ori_{};  // raw + smoothed pitch/roll
  bool orient_init_ = false;
  float base_pitch_ = 0.f;
  float base_roll_ = 0.f;
  wf_direction last_aim_ = WF_DIR_NONE;  // Kotlin's NEUTRAL; never emitted

  // Clench
  bool in_clench_window_ = false;
  int64_t clench_start_ns_ = 0;
  float clench_peak_ = 0.f;
  int64_t clench_cooldown_until_ = 0;

  // Shake
  float shake_energy_ = 0.f;
  bool shake_latched_ = false;      // a DELETE fired; waiting for calm (fix #3)
  int64_t last_loud_ns_ = 0;        // last sample with |a| above shake_thresh
};

}  // namespace wrisflick
