#include "text_engine.hpp"

#include <algorithm>

#include "decoder.hpp"

namespace wrisflick {

int64_t ms_from_ns(int64_t t_ns) {
  int64_t q = t_ns / 1000000;
  if (t_ns % 1000000 != 0 && t_ns < 0) --q;  // C++ truncates toward zero; we need floor
  return q;
}

bool TextState::operator==(const TextState& o) const {
  return typed == o.typed && code == o.code && candidates == o.candidates &&
         selected == o.selected && start_ms == o.start_ms && end_ms == o.end_ms &&
         selects == o.selects && deletes == o.deletes && commits == o.commits;
}

void TextEngine::ensure_started(int64_t now_ms) {
  if (!s_.start_ms) s_.start_ms = now_ms;
}

void TextEngine::select(int group, int64_t now_ms) {
  ensure_started(now_ms);
  s_.code += decoder::token_for_group(group);
  s_.candidates = decoder::candidates_for(s_.code);
  s_.selected = 0;
  s_.selects += 1;
}

void TextEngine::delete_word(int64_t now_ms) {
  ensure_started(now_ms);
  s_.deletes += 1;
  // Fix #2: a word in progress is cleared on its own; the committed text is
  // only touched when nothing is in progress. (v0 did both at once.)
  if (!s_.code.empty()) {
    s_.code.clear();
    s_.candidates.clear();
    s_.selected = 0;
    return;
  }
  // Remove the last committed word. Kotlin v0:
  // typed.trimEnd().split(" ").dropLast(1).joinToString(" "),
  // i.e. everything before the last space of the trimmed text.
  std::string t = s_.typed;
  while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\n' ||
                        t.back() == '\r' || t.back() == '\f' || t.back() == '\v')) {
    t.pop_back();
  }
  const size_t last_space = t.rfind(' ');
  s_.typed = last_space == std::string::npos ? std::string() : t.substr(0, last_space);
}

void TextEngine::cycle(int delta) {
  if (s_.candidates.empty()) return;
  const auto n = static_cast<int64_t>(s_.candidates.size());
  int64_t i = (static_cast<int64_t>(s_.selected) + delta) % n;
  if (i < 0) i += n;  // Kotlin Int.mod: result has the divisor's sign
  s_.selected = static_cast<size_t>(i);
}

void TextEngine::commit(int64_t now_ms) {
  if (s_.code.empty() && s_.candidates.empty()) return;
  ensure_started(now_ms);
  const std::string word =
      s_.selected < s_.candidates.size() ? s_.candidates[s_.selected] : decoder::expand(s_.code);
  if (!s_.typed.empty()) s_.typed += ' ';
  s_.typed += word;
  s_.code.clear();
  s_.candidates.clear();
  s_.selected = 0;
  s_.commits += 1;
  s_.end_ms = now_ms;
}

void TextEngine::finish(int64_t /*now_ms*/) {
  // Fix #8: the session ends at the last commit (set in commit()); v0 moved
  // the end to the long press, so idle time before finishing lowered WPM.
}

std::string TextEngine::raw() const { return s_.code.empty() ? std::string() : decoder::expand(s_.code); }

std::string TextEngine::predicted() const {
  if (!s_.candidates.empty()) {
    return s_.candidates[std::min(s_.selected, s_.candidates.size() - 1)];
  }
  return raw();
}

double TextEngine::wpm() const {
  double seconds = 0.0;
  if (s_.start_ms && s_.end_ms && *s_.end_ms > *s_.start_ms) {
    seconds = static_cast<double>(*s_.end_ms - *s_.start_ms) / 1000.0;
  }
  const auto chars = static_cast<int64_t>(s_.typed.size());
  if (seconds > 0.0 && chars > 1) return (static_cast<double>(chars - 1) / seconds) * (60.0 / 5.0);
  return 0.0;
}

}  // namespace wrisflick
