// Typing state machine. C++ port of android/.../logic/TypingState.kt.
// Intentional changes from v0 are listed in docs/behavior-changes.md.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wrisflick {

/// floor(t_ns / 1e6): the replay rule for session times (also for negative t).
int64_t ms_from_ns(int64_t t_ns);

struct TextState {
  std::string typed;                    // committed words, single spaces
  std::string code;                     // word in progress, tokens 'A'..'D'
  std::vector<std::string> candidates;  // for `code`
  size_t selected = 0;                  // index into candidates
  std::optional<int64_t> start_ms;
  std::optional<int64_t> end_ms;
  int32_t selects = 0;
  int32_t deletes = 0;
  int32_t commits = 0;

  bool operator==(const TextState& o) const;
  bool operator!=(const TextState& o) const { return !(*this == o); }
};

class TextEngine {
 public:
  const TextState& state() const { return s_; }

  void select(int group, int64_t now_ms);  // clench: group 0..3 (clamped)
  void delete_word(int64_t now_ms);        // shake: word in progress, else last word
  void cycle(int delta);                   // crown
  void commit(int64_t now_ms);             // tap
  void finish(int64_t now_ms);             // long press (end time stays at last commit)

  std::string raw() const;        // first-letter expansion of `code`
  std::string predicted() const;  // word shown for the word in progress
  double wpm() const;

 private:
  void ensure_started(int64_t now_ms);
  TextState s_;
};

}  // namespace wrisflick
