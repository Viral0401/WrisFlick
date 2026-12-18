// C API entry points. Each function is a thin shim: check arguments, call
// the engine, and make sure no C++ exception escapes into C, JNI or Swift.
//
// Both engines are ports of the Kotlin prototype (steps 1.4-1.5), verified
// against its outputs with replay traces.
#include "wrisflick/wrisflick.h"

#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "gesture_engine.hpp"
#include "session.hpp"
#include "text_engine.hpp"

struct wf_gesture {
  explicit wf_gesture(const wf_gesture_config& cfg) : engine(cfg) {}
  wrisflick::GestureEngine engine;
};

struct wf_text {
  wrisflick::TextEngine engine;
};

struct wf_session {
  explicit wf_session(const wf_gesture_config& cfg) : gesture(cfg) {}
  wf_gesture gesture;  // borrowed out by wf_session_gesture
  wf_text text;        // borrowed out by wf_session_text
  wrisflick::SessionGlue glue;
};

namespace {

// snprintf-style copy: writes at most `cap` bytes including the NUL and
// returns the full length of `s`.
size_t copy_out(const std::string& s, char* buf, size_t cap) {
  if (buf != nullptr && cap > 0) {
    const size_t n = s.size() < cap - 1 ? s.size() : cap - 1;
    std::memcpy(buf, s.data(), n);
    buf[n] = '\0';
  }
  return s.size();
}

bool valid_group(wf_direction dir) { return dir >= WF_DIR_UP && dir <= WF_DIR_LEFT; }

// Run an engine action; nothing may throw across the C boundary. On an
// exception (only possible from allocation) the state is left as it was.
template <typename F>
void guarded(wf_text* t, F&& action) {
  if (t == nullptr) return;
  try {
    action(t->engine);
  } catch (...) {
  }
}

bool can_take_events(const wf_event* out, size_t cap) {
  return out != nullptr && cap >= WF_MAX_EVENTS_PER_SAMPLE;
}

// Getters that build a string can in theory fail to allocate; report "" then.
template <typename F>
size_t copy_string(const wf_text* t, char* buf, size_t cap, F&& get) {
  if (t == nullptr) return copy_out(std::string(), buf, cap);
  try {
    return copy_out(get(t->engine), buf, cap);
  } catch (...) {
    return copy_out(std::string(), buf, cap);
  }
}

// Text actions can allocate; on failure the engine state is unchanged and
// the error is reported instead of an exception crossing into C.
template <typename Feed>
int session_feed(wf_session* s, wf_event* out, size_t cap, Feed&& feed) {
  if (s == nullptr || !can_take_events(out, cap)) return WF_ERR_INVALID_ARG;
  try {
    const size_t n = feed();
    return static_cast<int>(s->glue.apply(out, n, s->text.engine));
  } catch (...) {
    return WF_ERR_INTERNAL;
  }
}

}  // namespace

extern "C" {

uint32_t wf_api_version(void) { return WF_API_VERSION; }

const char* wf_group_letters(wf_direction dir) {
  switch (dir) {
    case WF_DIR_UP: return "ABCDEF";
    case WF_DIR_RIGHT: return "GHIJKL";
    case WF_DIR_DOWN: return "MNOPQR";
    case WF_DIR_LEFT: return "STUVWXYZ";
    default: return "";
  }
}

/* ---------------------------------------------------------------- gesture */

void wf_gesture_config_default(wf_gesture_config* out) {
  if (out == nullptr) return;
  out->orient_alpha = 0.25f;
  out->aim_thresh_pitch = 0.12f;
  out->aim_thresh_roll = 0.12f;
  out->aim_dead_zone = 0.06f;
  out->clench_open = 10.0f;
  out->clench_peak = 14.0f;
  out->clench_close = 9.0f;
  out->clench_window_ns = 150000000;
  out->clench_cooldown_ns = 300000000;
  out->clench_max_tilt = 0.0f;  // off: v0 behavior unless a preset enables it
  out->clench_tilt_lookback_ns = 150000000;
  out->shake_thresh = 16.0f;
  out->shake_energy = 18.0f;
  out->shake_decay = 0.9f;
  out->shake_quiet_ns = 300000000;
  out->orient_ref_ns = 10000000;
  out->shake_ref_ns = 20000000;
  out->max_sample_gap_ns = 25000000;
  out->display_rotation = 0;
}

void wf_gesture_config_watchos(wf_gesture_config* out) {
  if (out == nullptr) return;
  wf_gesture_config_default(out);
  // Tuned on guided_ultra2_1 (clench 1/10 -> 8/10, shake 6/6, false
  // triggers 6 -> 2). One session so far: validate on new recordings.
  out->clench_open = 11.0f;
  out->clench_peak = 12.0f;
  out->clench_max_tilt = 0.045f;  // about 2.6 degrees
}

wf_gesture* wf_gesture_create(const wf_gesture_config* cfg) {
  wf_gesture_config c;
  if (cfg != nullptr) {
    c = *cfg;
  } else {
    wf_gesture_config_default(&c);
  }
  return new (std::nothrow) wf_gesture(c);
}

void wf_gesture_destroy(wf_gesture* g) { delete g; }

void wf_gesture_calibrate(wf_gesture* g) {
  if (g != nullptr) g->engine.calibrate();
}

// The gesture engine never allocates or throws, so no try/catch is needed here.
int wf_gesture_feed_rotation(wf_gesture* g, int64_t t_ns, float qx, float qy, float qz, float qw,
                             wf_event* out, size_t cap) {
  if (g == nullptr || !can_take_events(out, cap)) return WF_ERR_INVALID_ARG;
  return static_cast<int>(g->engine.on_rotation(t_ns, qx, qy, qz, qw, out));
}

int wf_gesture_feed_accel(wf_gesture* g, int64_t t_ns, float ax, float ay, float az,
                          wf_event* out, size_t cap) {
  if (g == nullptr || !can_take_events(out, cap)) return WF_ERR_INVALID_ARG;
  return static_cast<int>(g->engine.on_accel(t_ns, ax, ay, az, out));
}

int wf_gesture_orientation(const wf_gesture* g, wf_orientation* out) {
  if (g == nullptr || out == nullptr) return WF_ERR_INVALID_ARG;
  *out = g->engine.orientation();
  return WF_OK;
}

/* ---------------------------------------------------------------- text */

wf_text* wf_text_create(void) {
  try {
    return new wf_text{};
  } catch (...) {
    return nullptr;
  }
}

void wf_text_destroy(wf_text* t) { delete t; }

void wf_text_select(wf_text* t, wf_direction dir, int64_t t_ns) {
  if (!valid_group(dir)) return;
  guarded(t, [&](wrisflick::TextEngine& e) { e.select(dir, wrisflick::ms_from_ns(t_ns)); });
}

void wf_text_delete_word(wf_text* t, int64_t t_ns) {
  guarded(t, [&](wrisflick::TextEngine& e) { e.delete_word(wrisflick::ms_from_ns(t_ns)); });
}

void wf_text_cycle(wf_text* t, int delta) {
  guarded(t, [&](wrisflick::TextEngine& e) { e.cycle(delta); });
}

void wf_text_commit(wf_text* t, int64_t t_ns) {
  guarded(t, [&](wrisflick::TextEngine& e) { e.commit(wrisflick::ms_from_ns(t_ns)); });
}

void wf_text_finish(wf_text* t, int64_t t_ns) {
  guarded(t, [&](wrisflick::TextEngine& e) { e.finish(wrisflick::ms_from_ns(t_ns)); });
}

size_t wf_text_committed(const wf_text* t, char* buf, size_t cap) {
  return copy_string(t, buf, cap, [](const wrisflick::TextEngine& e) { return e.state().typed; });
}

size_t wf_text_code(const wf_text* t, char* buf, size_t cap) {
  return copy_string(t, buf, cap, [](const wrisflick::TextEngine& e) { return e.state().code; });
}

size_t wf_text_raw(const wf_text* t, char* buf, size_t cap) {
  return copy_string(t, buf, cap, [](const wrisflick::TextEngine& e) { return e.raw(); });
}

size_t wf_text_predicted(const wf_text* t, char* buf, size_t cap) {
  return copy_string(t, buf, cap, [](const wrisflick::TextEngine& e) { return e.predicted(); });
}

size_t wf_text_candidate_count(const wf_text* t) {
  return t != nullptr ? t->engine.state().candidates.size() : 0;
}

size_t wf_text_candidate(const wf_text* t, size_t i, char* buf, size_t cap) {
  if (t == nullptr || i >= t->engine.state().candidates.size()) return copy_out(std::string(), buf, cap);
  return copy_out(t->engine.state().candidates[i], buf, cap);
}

size_t wf_text_selected(const wf_text* t) { return t != nullptr ? t->engine.state().selected : 0; }

int wf_text_get_stats(const wf_text* t, wf_text_stats* out) {
  if (t == nullptr || out == nullptr) return WF_ERR_INVALID_ARG;
  const auto& s = t->engine.state();
  out->selects = s.selects;
  out->deletes = s.deletes;
  out->commits = s.commits;
  out->start_ms = s.start_ms.value_or(-1);
  out->end_ms = s.end_ms.value_or(-1);
  return WF_OK;
}

double wf_text_wpm(const wf_text* t) { return t != nullptr ? t->engine.wpm() : 0.0; }

/* ---------------------------------------------------------------- session */

wf_session* wf_session_create(const wf_gesture_config* cfg) {
  wf_gesture_config c;
  if (cfg != nullptr) {
    c = *cfg;
  } else {
    wf_gesture_config_default(&c);
  }
  return new (std::nothrow) wf_session(c);
}

void wf_session_destroy(wf_session* s) { delete s; }

wf_gesture* wf_session_gesture(wf_session* s) { return s != nullptr ? &s->gesture : nullptr; }

wf_text* wf_session_text(wf_session* s) { return s != nullptr ? &s->text : nullptr; }

void wf_session_calibrate(wf_session* s) {
  if (s != nullptr) s->glue.calibrate(s->gesture.engine);
}

int wf_session_is_calibrated(const wf_session* s) {
  return s != nullptr && s->glue.calibrated() ? 1 : 0;
}

wf_direction wf_session_aim(const wf_session* s) { return s != nullptr ? s->glue.aim() : WF_DIR_NONE; }

int wf_session_feed_rotation(wf_session* s, int64_t t_ns, float qx, float qy, float qz, float qw,
                             wf_event* out, size_t cap) {
  return session_feed(s, out, cap, [&] { return s->gesture.engine.on_rotation(t_ns, qx, qy, qz, qw, out); });
}

int wf_session_feed_accel(wf_session* s, int64_t t_ns, float ax, float ay, float az,
                          wf_event* out, size_t cap) {
  return session_feed(s, out, cap, [&] { return s->gesture.engine.on_accel(t_ns, ax, ay, az, out); });
}

}  // extern "C"
