#include "gesture_engine.hpp"

#include <algorithm>
#include <cmath>

#include "orientation.hpp"

namespace wrisflick {
namespace {

wf_event make_event(wf_event_type type, int64_t t_ns, wf_direction dir = WF_DIR_NONE) {
  wf_event e;
  e.type = type;
  e.dir = dir;
  e.t_ns = t_ns;
  return e;
}

}  // namespace

double GestureEngine::interval_ratio(int64_t t_ns, int64_t ref_ns, bool& have_last,
                                     int64_t& last_ns) const {
  double ratio = 1.0;
  if (have_last && ref_ns > 0) {
    // Out-of-order or duplicate timestamps count as no time; a long gap
    // (e.g. the app was paused) counts as at most max_sample_gap_ns.
    const int64_t dt = std::clamp<int64_t>(t_ns - last_ns, 0, cfg_.max_sample_gap_ns);
    ratio = static_cast<double>(dt) / static_cast<double>(ref_ns);
  }
  have_last = true;
  last_ns = t_ns;
  return ratio;
}

void GestureEngine::calibrate() {
  base_pitch_ = ori_.pitch_smoothed;
  base_roll_ = ori_.roll_smoothed;
  // Fix #7: a new neutral pose starts a fresh aim, so the next tilt in any
  // direction (even the one aimed before) emits AIM.
  last_aim_ = WF_DIR_NONE;
}

bool GestureEngine::tilted_since(int64_t from_ns) const {
  if (ups_count_ == 0) return false;
  const double cos_limit = std::cos(static_cast<double>(cfg_.clench_max_tilt));
  // Oldest sample at or after from_ns is the reference; if none is that old,
  // the oldest kept sample is.
  const size_t oldest = (ups_next_ + ups_.size() - ups_count_) % ups_.size();
  size_t ref = oldest;
  for (size_t k = 0; k < ups_count_; ++k) {
    const size_t i = (oldest + k) % ups_.size();
    if (ups_[i].t_ns >= from_ns) {
      ref = i;
      break;
    }
  }
  const UpVector& a = ups_[ref].up;
  for (size_t k = 0; k < ups_count_; ++k) {
    const size_t i = (oldest + k) % ups_.size();
    if (ups_[i].t_ns < ups_[ref].t_ns) continue;
    const UpVector& b = ups_[i].up;
    const double dot = static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y +
                       static_cast<double>(a.z) * b.z;
    if (dot < cos_limit) return true;  // angle > clench_max_tilt
  }
  return false;
}

size_t GestureEngine::on_rotation(int64_t t_ns, float qx, float qy, float qz, float qw,
                                  wf_event* out) {
  // Phase 2.2: remember where "up" was, for the clench tilt gate.
  ups_[ups_next_] = UpSample{t_ns, up_from_quaternion(qx, qy, qz, qw)};
  ups_next_ = (ups_next_ + 1) % ups_.size();
  if (ups_count_ < ups_.size()) ++ups_count_;

  PitchRoll raw = pitch_roll_from_quaternion(qx, qy, qz, qw);
  // Fix #5: directions are relative to the screen as drawn. A UI turned 180
  // degrees about the screen normal maps device "up" (x, y, z) to (-x, -y, z),
  // which negates both pitch = asin(-up_y) and roll = atan2(-up_x, up_z) exactly.
  if (cfg_.display_rotation == 180) {
    raw.pitch = -raw.pitch;
    raw.roll = -raw.roll;
  }
  ori_.pitch = raw.pitch;
  ori_.roll = raw.roll;

  const double ratio = interval_ratio(t_ns, cfg_.orient_ref_ns, have_last_rot_, last_rot_ns_);

  // Exponential moving average; Kotlin: s += ALPHA * (raw - s).
  // Fix #4: ALPHA is per orient_ref_ns, so a sample after `ratio` reference
  // intervals uses 1 - (1 - ALPHA)^ratio (exactly ALPHA when ratio == 1).
  if (!orient_init_) {
    ori_.pitch_smoothed = raw.pitch;
    ori_.roll_smoothed = raw.roll;
    orient_init_ = true;
  } else {
    const float alpha = static_cast<float>(
        1.0 - std::pow(1.0 - static_cast<double>(cfg_.orient_alpha), ratio));
    ori_.pitch_smoothed += alpha * (raw.pitch - ori_.pitch_smoothed);
    ori_.roll_smoothed += alpha * (raw.roll - ori_.roll_smoothed);
  }

  const float d_pitch = ori_.pitch_smoothed - base_pitch_;
  const float d_roll = ori_.roll_smoothed - base_roll_;

  // Small movement: keep the current aim (dead zone).
  if (std::fabs(d_pitch) < cfg_.aim_dead_zone && std::fabs(d_roll) < cfg_.aim_dead_zone) return 0;

  wf_direction next = last_aim_;
  if (std::fabs(d_pitch) >= std::fabs(d_roll)) {  // vertical bend dominates
    if (d_pitch <= -cfg_.aim_thresh_pitch) {
      next = WF_DIR_UP;  // wrist extension
    } else if (d_pitch >= cfg_.aim_thresh_pitch) {
      next = WF_DIR_DOWN;  // wrist flexion
    }
  } else {  // horizontal bend dominates
    if (d_roll >= cfg_.aim_thresh_roll) {
      next = WF_DIR_RIGHT;
    } else if (d_roll <= -cfg_.aim_thresh_roll) {
      next = WF_DIR_LEFT;
    }
  }

  if (next == last_aim_) return 0;
  last_aim_ = next;
  out[0] = make_event(WF_EVT_AIM, t_ns, next);
  return 1;
}

size_t GestureEngine::on_accel(int64_t t_ns, float ax, float ay, float az, wf_event* out) {
  size_t n = 0;
  // Fix #4: shake energy and decay are per shake_ref_ns (1.0 at the reference rate).
  const double ratio = interval_ratio(t_ns, cfg_.shake_ref_ns, have_last_acc_, last_acc_ns_);
  // Kotlin's sqrt(Float) widens to double, takes the root, narrows to float;
  // the sum of squares is evaluated in float, left to right.
  const float sum = ax * ax + ay * ay + az * az;
  const float a_mag = static_cast<float>(std::sqrt(static_cast<double>(sum)));

  // --- Clench: a quick, strong bump ---
  if (!in_clench_window_ && t_ns >= clench_cooldown_until_ && a_mag > cfg_.clench_open) {
    in_clench_window_ = true;
    clench_start_ns_ = t_ns;
    clench_peak_ = a_mag;
  } else if (in_clench_window_) {
    clench_peak_ = std::max(clench_peak_, a_mag);
    const int64_t elapsed = t_ns - clench_start_ns_;
    const bool end_window = elapsed > cfg_.clench_window_ns || a_mag < cfg_.clench_close;
    if (end_window) {
      // A peak past the shake threshold means this bump was (part of) a shake,
      // not a clench (fix #1; v0 selected here too).
      // Phase 2.2 (when enabled): a jolt while the watch rotated is arm movement.
      const bool steady = cfg_.clench_max_tilt <= 0.f ||
                          !tilted_since(clench_start_ns_ - cfg_.clench_tilt_lookback_ns);
      if (clench_peak_ >= cfg_.clench_peak && clench_peak_ <= cfg_.shake_thresh && steady) {
        out[n++] = make_event(WF_EVT_SELECT, t_ns);
        clench_cooldown_until_ = t_ns + cfg_.clench_cooldown_ns;
      }
      in_clench_window_ = false;
      clench_peak_ = 0.f;
    }
  }

  // --- Shake: stronger, repeated movement ---
  const bool loud = a_mag > cfg_.shake_thresh;
  if (loud) last_loud_ns_ = t_ns;

  // Fix #3: one shake = one delete. After a DELETE, ignore the shake until
  // the wrist has been calm for shake_quiet_ns (v0 kept firing every few samples).
  if (shake_latched_) {
    if (!loud && t_ns - last_loud_ns_ >= cfg_.shake_quiet_ns) shake_latched_ = false;
    return n;
  }

  if (loud) {
    shake_energy_ += (a_mag - cfg_.shake_thresh) * static_cast<float>(ratio);
    if (shake_energy_ > cfg_.shake_energy) {
      out[n++] = make_event(WF_EVT_DELETE, t_ns);
      shake_energy_ = 0.f;
      shake_latched_ = true;
    }
  } else {
    shake_energy_ *= static_cast<float>(std::pow(static_cast<double>(cfg_.shake_decay), ratio));
  }
  return n;
}

}  // namespace wrisflick
