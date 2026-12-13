// wf_replay: replays a trace through the core's public C API and writes the
// outputs in the expected-file format, so they can be compared with the Kotlin
// reference (tools/expected/compare_expected.py).
//
//   wf_replay <in.trace.csv> <out.csv>                          full replay
//   wf_replay <in.trace.csv> <out.csv> --gestures-from <exp>    text engine only
//
// Full replay: every sensor sample goes to the C++ gesture engine, its
// events drive the C++ text engine, and every output row (AIM, ORI, SELECT,
// DELETE, STATE, SUMMARY) is produced by C++.
//
// Text-only (--gestures-from): AIM/SELECT/DELETE/ORI rows are copied from a
// Kotlin expected file instead of computed, so a failure can be pinned on the
// text engine alone.
//
// Screen logic mirrors tools/kotlin-reference/src/Reference.kt and the replay
// rules in docs/trace-format.md. Only the public C API is used, exactly as
// the watch apps use it.
#include <cstdio>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "csv.hpp"
#include "wrisflick/wrisflick.h"

namespace {

using wfreplay::Row;

enum class Screen { Calibration, Typing, Done };

// Everything the Kotlin TypingState data class compares, read through the API.
struct Snapshot {
  std::string typed, code;
  std::vector<std::string> candidates;
  size_t selected = 0;
  wf_text_stats stats{};

  bool operator==(const Snapshot& o) const {
    return typed == o.typed && code == o.code && candidates == o.candidates &&
           selected == o.selected && stats.selects == o.stats.selects &&
           stats.deletes == o.stats.deletes && stats.commits == o.stats.commits &&
           stats.start_ms == o.stats.start_ms && stats.end_ms == o.stats.end_ms;
  }
};

std::string read_string(size_t (*get)(const wf_text*, char*, size_t), const wf_text* t) {
  std::string s(get(t, nullptr, 0), '\0');
  if (!s.empty()) get(t, s.data(), s.size() + 1);
  return s;
}

Snapshot snapshot(const wf_text* t) {
  Snapshot s;
  s.typed = read_string(wf_text_committed, t);
  s.code = read_string(wf_text_code, t);
  for (size_t i = 0; i < wf_text_candidate_count(t); ++i) {
    std::string c(wf_text_candidate(t, i, nullptr, 0), '\0');
    wf_text_candidate(t, i, c.data(), c.size() + 1);
    s.candidates.push_back(c);
  }
  s.selected = wf_text_selected(t);
  wf_text_get_stats(t, &s.stats);
  return s;
}

const char* dir_name(wf_direction d) {
  switch (d) {
    case WF_DIR_UP: return "UP";
    case WF_DIR_RIGHT: return "RIGHT";
    case WF_DIR_DOWN: return "DOWN";
    case WF_DIR_LEFT: return "LEFT";
    default: return "NONE";
  }
}

// %.9g: enough digits to round-trip any float exactly.
std::string fmt(float v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.9g", static_cast<double>(v));
  return buf;
}

float to_float(const Row& r, size_t i) {
  try {
    return std::stof(r.f[i]);  // strtof: parses straight to float32, as the spec requires
  } catch (const std::exception&) {
    throw std::runtime_error("trace line " + std::to_string(r.line) + ": bad number '" + r.f[i] + "'");
  }
}

class Replay {
 public:
  // `kotlin_gestures` set => text-only mode.
  Replay(std::optional<std::vector<Row>> kotlin_gestures, const std::string& trace_name,
         const wf_gesture_config& cfg)
      : kotlin_(std::move(kotlin_gestures)),
        gesture_(wf_gesture_create(&cfg), wf_gesture_destroy),
        text_(wf_text_create(), wf_text_destroy) {
    if (!gesture_ || !text_) throw std::runtime_error("engine creation failed");
    last_ = snapshot(text_.get());
    out_ += "# wrisflick-expected v1\n# trace=" + trace_name + "\n# producer=cpp-core\n";
    out_ += "t_ns,event,a0,a1,a2,a3\n";
  }

  void process(const Row& r) {
    t_ = r.t();
    const std::string& kind = r.f[1];
    if (kotlin_) skip_kotlin_states();
    if (kind == "ROT" || kind == "ACC") {
      if (screen_ == Screen::Done) return;  // LONG_PRESS stopped the sensors
      if (kotlin_) {
        copy_kotlin(kind == "ROT");
      } else if (kind == "ROT") {
        rotation(r);
      } else {
        acceleration(r);
      }
    } else if (kind == "UI") {
      ui(r.f[2], r.f[3]);
    }
    // NOTE and unknown kinds are ignored (allowed by the spec).
  }

  std::string finish() {
    if (kotlin_) {
      skip_kotlin_states();
      if (cursor_ < kotlin_->size() && (*kotlin_)[cursor_].f[1] == "SUMMARY") ++cursor_;
      if (cursor_ != kotlin_->size()) {
        throw std::runtime_error("Kotlin row at line " + std::to_string((*kotlin_)[cursor_].line) +
                                 " was never consumed (trace and expected file out of step)");
      }
    }
    const auto& s = last_.stats;
    const std::string start = s.start_ms >= 0 ? std::to_string(s.start_ms) : "";
    const std::string end = s.end_ms >= 0 ? std::to_string(s.end_ms) : "";
    row("SUMMARY", {std::to_string(s.selects), std::to_string(s.deletes), std::to_string(s.commits),
                    start + "-" + end});
    return out_;
  }

 private:
  // ---- full mode: C++ gesture engine -----------------------------------
  void rotation(const Row& r) {
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    const int n = wf_gesture_feed_rotation(gesture_.get(), t_, to_float(r, 2), to_float(r, 3),
                                           to_float(r, 4), to_float(r, 5), ev, WF_MAX_EVENTS_PER_SAMPLE);
    handle(ev, n);
    wf_orientation o;
    wf_gesture_orientation(gesture_.get(), &o);
    row("ORI", {fmt(o.pitch), fmt(o.roll), fmt(o.pitch_smoothed), fmt(o.roll_smoothed)});
  }

  void acceleration(const Row& r) {
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    const int n = wf_gesture_feed_accel(gesture_.get(), t_, to_float(r, 2), to_float(r, 3),
                                        to_float(r, 4), ev, WF_MAX_EVENTS_PER_SAMPLE);
    handle(ev, n);
  }

  void handle(const wf_event* ev, int n) {
    if (n < 0) throw std::runtime_error("feed failed with status " + std::to_string(n));
    for (int i = 0; i < n; ++i) {
      switch (ev[i].type) {
        case WF_EVT_AIM:
          hi_ = ev[i].dir;  // the app highlights the aimed group
          row("AIM", {dir_name(ev[i].dir), std::to_string(ev[i].dir)});
          break;
        case WF_EVT_SELECT:
          row("SELECT", {});
          wf_text_select(text_.get(), hi_, t_);
          emit_state_if_changed();
          break;
        case WF_EVT_DELETE:
          row("DELETE", {});
          wf_text_delete_word(text_.get(), t_);
          emit_state_if_changed();
          break;
        default:
          throw std::runtime_error("unknown event type " + std::to_string(ev[i].type));
      }
    }
  }

  // ---- text-only mode: gesture rows from the Kotlin file ---------------
  void copy_kotlin(bool rotation_row) {
    auto& k = *kotlin_;
    while (cursor_ < k.size() && k[cursor_].t() == t_) {
      const Row& g = k[cursor_];
      const std::string& e = g.f[1];
      if (rotation_row && e != "AIM" && e != "ORI") break;
      if (!rotation_row && e != "SELECT" && e != "DELETE" && e != "STATE") break;
      ++cursor_;
      if (e == "STATE") continue;  // ours is computed instead
      for (size_t i = 0; i < g.f.size(); ++i) out_ += (i ? "," : "") + g.f[i];
      out_ += '\n';
      if (e == "AIM") hi_ = std::stoi(g.f[3]);
      if (e == "SELECT") { wf_text_select(text_.get(), hi_, t_); emit_state_if_changed(); }
      if (e == "DELETE") { wf_text_delete_word(text_.get(), t_); emit_state_if_changed(); }
    }
  }

  void skip_kotlin_states() {
    while (cursor_ < kotlin_->size() && (*kotlin_)[cursor_].f[1] == "STATE") ++cursor_;
  }

  // ---- shared -----------------------------------------------------------
  void ui(const std::string& action, const std::string& arg) {
    if (action == "CALIBRATE") {
      if (screen_ == Screen::Done) return;
      wf_gesture_calibrate(gesture_.get());  // also a plain recalibration while typing
      if (screen_ == Screen::Calibration) screen_ = Screen::Typing;
      return;
    }
    if (screen_ != Screen::Typing) return;
    if (action == "TAP") {
      wf_text_commit(text_.get(), t_);
    } else if (action == "CROWN") {
      wf_text_cycle(text_.get(), std::stoi(arg) > 0 ? 1 : -1);
    } else if (action == "LONG_PRESS") {
      wf_text_finish(text_.get(), t_);
      screen_ = Screen::Done;
    }
    emit_state_if_changed();
  }

  void row(const char* event, std::vector<std::string> args) {
    out_ += std::to_string(t_) + "," + event;
    args.resize(4);
    for (const auto& a : args) out_ += "," + a;
    out_ += '\n';
  }

  void emit_state_if_changed() {
    Snapshot now = snapshot(text_.get());
    if (now == last_) return;
    last_ = std::move(now);
    std::string cands;
    for (size_t i = 0; i < last_.candidates.size(); ++i) cands += (i ? "|" : "") + last_.candidates[i];
    row("STATE", {last_.typed, last_.code, cands, std::to_string(last_.selected)});
  }

  std::optional<std::vector<Row>> kotlin_;
  size_t cursor_ = 0;
  std::unique_ptr<wf_gesture, void (*)(wf_gesture*)> gesture_;
  std::unique_ptr<wf_text, void (*)(wf_text*)> text_;
  Snapshot last_;
  Screen screen_ = Screen::Calibration;
  wf_direction hi_ = WF_DIR_UP;  // v0: the ring highlights UP before any aim
  long long t_ = 0;
  std::string out_;
};

// Engine settings a trace's metadata can carry (docs/trace-format.md).
wf_gesture_config config_from(const wfreplay::Metadata& meta) {
  wf_gesture_config cfg;
  wf_gesture_config_default(&cfg);
  for (const auto& [key, value] : meta) {
    if (key == "display_rotation") {
      if (value != "0" && value != "180") throw std::runtime_error("display_rotation must be 0 or 180");
      cfg.display_rotation = std::stoi(value);
    }
  }
  return cfg;
}

std::string basename(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

int main(int argc, char** argv) {
  const bool text_only = argc == 5 && std::string(argv[3]) == "--gestures-from";
  if (argc != 3 && !text_only) {
    std::cerr << "usage: wf_replay <in.trace.csv> <out.csv> [--gestures-from <kotlin.expected.csv>]\n";
    return 2;
  }
  try {
    wfreplay::Metadata meta;
    const auto trace = wfreplay::read_trace(argv[1], &meta);
    std::optional<std::vector<Row>> kotlin;
    if (text_only) kotlin = wfreplay::read_expected(argv[4]);
    Replay replay(std::move(kotlin), basename(argv[1]), config_from(meta));
    for (const auto& r : trace) replay.process(r);
    const std::string out = replay.finish();
    std::FILE* f = std::fopen(argv[2], "wb");
    if (f == nullptr || std::fwrite(out.data(), 1, out.size(), f) != out.size() || std::fclose(f) != 0) {
      std::cerr << "wf_replay: cannot write " << argv[2] << "\n";
      return 2;
    }
  } catch (const std::exception& e) {
    std::cerr << "wf_replay: " << e.what() << "\n";
    return 2;
  }
  return 0;
}
