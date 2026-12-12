// C API entry points. Each function is a thin shim: check arguments, call
// the engine, and make sure no C++ exception escapes into C, JNI or Swift.
//
// Step 1.3 status: the API contract (handles, defaults, NULL safety,
// buffers) is real; the behavior is not ported yet. Feeding samples produces no
// events (step 1.5) and text actions don't change the state (step 1.4).
#include "wrisflick/wrisflick.h"

#include <cstring>
#include <new>
#include <string>
#include <vector>

struct wf_gesture {
  wf_gesture_config cfg;
  wf_orientation orientation{};
};

struct wf_text {
  std::string committed;
  std::string code;
  std::vector<std::string> candidates;
  size_t selected = 0;
  wf_text_stats stats{0, 0, 0, -1, -1};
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

bool can_take_events(const wf_event* out, size_t cap) {
  return out != nullptr && cap >= WF_MAX_EVENTS_PER_SAMPLE;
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
  out->shake_thresh = 16.0f;
  out->shake_energy = 18.0f;
  out->shake_decay = 0.9f;
}

wf_gesture* wf_gesture_create(const wf_gesture_config* cfg) {
  auto* g = new (std::nothrow) wf_gesture{};
  if (g == nullptr) return nullptr;
  if (cfg != nullptr) {
    g->cfg = *cfg;
  } else {
    wf_gesture_config_default(&g->cfg);
  }
  return g;
}

void wf_gesture_destroy(wf_gesture* g) { delete g; }

void wf_gesture_calibrate(wf_gesture* /*g*/) {
  // Ported in step 1.5.
}

int wf_gesture_feed_rotation(wf_gesture* g, int64_t /*t_ns*/,
                             float /*qx*/, float /*qy*/, float /*qz*/, float /*qw*/,
                             wf_event* out, size_t cap) {
  if (g == nullptr || !can_take_events(out, cap)) return WF_ERR_INVALID_ARG;
  return 0;  // Ported in step 1.5.
}

int wf_gesture_feed_accel(wf_gesture* g, int64_t /*t_ns*/,
                          float /*ax*/, float /*ay*/, float /*az*/,
                          wf_event* out, size_t cap) {
  if (g == nullptr || !can_take_events(out, cap)) return WF_ERR_INVALID_ARG;
  return 0;  // Ported in step 1.5.
}

int wf_gesture_orientation(const wf_gesture* g, wf_orientation* out) {
  if (g == nullptr || out == nullptr) return WF_ERR_INVALID_ARG;
  *out = g->orientation;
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

// Actions are ported in step 1.4.
void wf_text_select(wf_text* /*t*/, wf_direction /*dir*/, int64_t /*t_ns*/) {}
void wf_text_delete_word(wf_text* /*t*/, int64_t /*t_ns*/) {}
void wf_text_cycle(wf_text* /*t*/, int /*delta*/) {}
void wf_text_commit(wf_text* /*t*/, int64_t /*t_ns*/) {}
void wf_text_finish(wf_text* /*t*/, int64_t /*t_ns*/) {}

size_t wf_text_committed(const wf_text* t, char* buf, size_t cap) {
  return copy_out(t != nullptr ? t->committed : std::string(), buf, cap);
}

size_t wf_text_code(const wf_text* t, char* buf, size_t cap) {
  return copy_out(t != nullptr ? t->code : std::string(), buf, cap);
}

size_t wf_text_raw(const wf_text* /*t*/, char* buf, size_t cap) {
  return copy_out(std::string(), buf, cap);  // Ported in step 1.4.
}

size_t wf_text_candidate_count(const wf_text* t) {
  return t != nullptr ? t->candidates.size() : 0;
}

size_t wf_text_candidate(const wf_text* t, size_t i, char* buf, size_t cap) {
  if (t == nullptr || i >= t->candidates.size()) return copy_out(std::string(), buf, cap);
  return copy_out(t->candidates[i], buf, cap);
}

size_t wf_text_selected(const wf_text* t) { return t != nullptr ? t->selected : 0; }

int wf_text_get_stats(const wf_text* t, wf_text_stats* out) {
  if (t == nullptr || out == nullptr) return WF_ERR_INVALID_ARG;
  *out = t->stats;
  return WF_OK;
}

double wf_text_wpm(const wf_text* /*t*/) { return 0.0; }  // Ported in step 1.4.

}  // extern "C"
