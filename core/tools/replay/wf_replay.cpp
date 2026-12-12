// wf_replay: replays a trace through the core's public C API and writes the
// outputs in the expected-file format, so they can be compared with the Kotlin
// reference (tools/expected/compare_expected.py).
//
//   wf_replay <in.trace.csv> <out.csv> --gestures-from <kotlin.expected.csv>
//
// Step 1.4 mode (--gestures-from): the gesture engine isn't ported yet, so
// AIM/SELECT/DELETE/ORI rows are taken from the Kotlin expected file (copied
// through unchanged) and drive the C++ *text engine*; every STATE and the
// SUMMARY row are produced by C++. Step 1.5 adds a mode where the C++
// gesture engine produces those rows from the sensor samples too.
//
// The screen logic mirrors tools/kotlin-reference/src/Reference.kt and the
// replay rules in docs/trace-format.md.
#include <cstdio>
#include <iostream>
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

class Replay {
 public:
  Replay(std::vector<Row> gestures, std::string trace_name)
      : gestures_(std::move(gestures)), text_(wf_text_create()), last_(snapshot(text_)) {
    if (text_ == nullptr) throw std::runtime_error("wf_text_create failed");
    out_ += "# wrisflick-expected v1\n# trace=" + trace_name + "\n# producer=cpp-core\n";
    out_ += "t_ns,event,a0,a1,a2,a3\n";
  }
  ~Replay() { wf_text_destroy(text_); }
  Replay(const Replay&) = delete;
  Replay& operator=(const Replay&) = delete;

  void process(const Row& r) {
    const long long t = r.t();
    const std::string& kind = r.f[1];
    skip_kotlin_states();
    if (kind == "ROT") {
      if (screen_ == Screen::Done) return;
      while (next_is(t, {"AIM", "ORI"})) {
        const Row& g = gestures_[cursor_++];
        if (g.f[1] == "AIM") hi_ = std::stoi(g.f[3]);
        copy(g);
      }
    } else if (kind == "ACC") {
      if (screen_ == Screen::Done) return;
      while (next_is(t, {"SELECT", "DELETE", "STATE"})) {
        const Row& g = gestures_[cursor_++];
        if (g.f[1] == "STATE") continue;  // ours is computed below
        copy(g);
        if (g.f[1] == "SELECT") {
          wf_text_select(text_, hi_, t);
        } else {
          wf_text_delete_word(text_, t);
        }
        emit_state_if_changed(t);
      }
    } else if (kind == "UI") {
      ui(t, r.f[2], r.f[3]);
    } else if (kind != "NOTE") {
      // Unknown kinds are allowed by the spec and ignored.
    }
  }

  std::string finish() {
    skip_kotlin_states();
    if (cursor_ < gestures_.size() && gestures_[cursor_].f[1] == "SUMMARY") ++cursor_;
    if (cursor_ != gestures_.size()) {
      throw std::runtime_error("gesture row at expected line " + std::to_string(gestures_[cursor_].line) +
                               " was never consumed (trace and expected file out of step)");
    }
    const auto& s = last_.stats;
    const std::string start = s.start_ms >= 0 ? std::to_string(s.start_ms) : "";
    const std::string end = s.end_ms >= 0 ? std::to_string(s.end_ms) : "";
    row(last_t_, "SUMMARY", {std::to_string(s.selects), std::to_string(s.deletes),
                             std::to_string(s.commits), start + "-" + end});
    return out_;
  }

  void set_last_t(long long t) { last_t_ = t; }

 private:
  void ui(long long t, const std::string& action, const std::string& arg) {
    if (action == "CALIBRATE") {
      if (screen_ == Screen::Calibration) screen_ = Screen::Typing;
      return;  // calibration itself belongs to the gesture engine (step 1.5)
    }
    if (screen_ != Screen::Typing) return;
    if (action == "TAP") {
      wf_text_commit(text_, t);
    } else if (action == "CROWN") {
      wf_text_cycle(text_, std::stoi(arg) > 0 ? 1 : -1);
    } else if (action == "LONG_PRESS") {
      wf_text_finish(text_, t);
      screen_ = Screen::Done;
    }
    emit_state_if_changed(t);
  }

  bool next_is(long long t, std::initializer_list<const char*> events) const {
    if (cursor_ >= gestures_.size() || gestures_[cursor_].t() != t) return false;
    for (const char* e : events) {
      if (gestures_[cursor_].f[1] == e) return true;
    }
    return false;
  }

  void skip_kotlin_states() {
    while (cursor_ < gestures_.size() && gestures_[cursor_].f[1] == "STATE") ++cursor_;
  }

  void copy(const Row& g) {
    for (size_t i = 0; i < g.f.size(); ++i) out_ += (i ? "," : "") + g.f[i];
    out_ += '\n';
  }

  void row(long long t, const char* event, std::vector<std::string> args) {
    out_ += std::to_string(t) + "," + event;
    args.resize(4);
    for (const auto& a : args) out_ += "," + a;
    out_ += '\n';
  }

  void emit_state_if_changed(long long t) {
    Snapshot now = snapshot(text_);
    if (now == last_) return;
    last_ = std::move(now);
    std::string cands;
    for (size_t i = 0; i < last_.candidates.size(); ++i) cands += (i ? "|" : "") + last_.candidates[i];
    row(t, "STATE", {last_.typed, last_.code, cands, std::to_string(last_.selected)});
  }

  std::vector<Row> gestures_;
  size_t cursor_ = 0;
  wf_text* text_;
  Snapshot last_;
  Screen screen_ = Screen::Calibration;
  wf_direction hi_ = WF_DIR_UP;  // v0: the ring starts highlighting UP before any aim
  long long last_t_ = 0;
  std::string out_;
};

std::string basename(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5 || std::string(argv[3]) != "--gestures-from") {
    std::cerr << "usage: wf_replay <in.trace.csv> <out.csv> --gestures-from <kotlin.expected.csv>\n";
    return 2;
  }
  try {
    const auto trace = wfreplay::read_trace(argv[1]);
    Replay replay(wfreplay::read_expected(argv[4]), basename(argv[1]));
    for (const auto& r : trace) {
      replay.set_last_t(r.t());
      replay.process(r);
    }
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
