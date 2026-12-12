#include "decoder.hpp"

#include <algorithm>
#include <array>
#include <unordered_map>

namespace wrisflick::decoder {
namespace {

constexpr std::array<std::string_view, 4> kGroups = {
    "ABCDEF",    // 0 UP
    "GHIJKL",    // 1 RIGHT
    "MNOPQR",    // 2 DOWN
    "STUVWXYZ",  // 3 LEFT
};

// Same words, same order as ArcDecoder.kt. Order matters: it decides which
// of several words sharing a code is offered first.
constexpr std::string_view kLexicon[] = {
    // greetings / basics
    "hello", "hey", "hi", "how", "are", "you", "good", "morning", "night",
    "thanks", "thank", "please", "ok", "okay", "yes", "no",
    // filler words
    "this", "that", "there", "here", "what", "when", "where", "who",
    "why", "which",
    // common verbs
    "go", "going", "come", "coming", "want", "need", "like", "love",
    "know", "think", "see", "say", "get", "make", "do",
    // short common words
    "me", "my", "we", "our", "they", "them", "it", "is", "was",
    "on", "in", "at", "for", "to", "from", "with", "about",
};

int clamp_group(int index) { return std::clamp(index, 0, static_cast<int>(kGroups.size()) - 1); }

using CodeMap = std::unordered_map<std::string, std::vector<std::string>>;

// Built once on first use; C++11 guarantees thread-safe initialization.
const CodeMap& code_to_words() {
  static const CodeMap map = [] {
    CodeMap m;
    for (std::string_view word : kLexicon) {
      std::string code = encode(word);
      if (!code.empty()) m[code].emplace_back(word);
    }
    return m;
  }();
  return map;
}

}  // namespace

std::string_view group(int index) { return kGroups[static_cast<size_t>(clamp_group(index))]; }

char token_for_group(int index) { return static_cast<char>('A' + clamp_group(index)); }

std::string expand(std::string_view code) {
  std::string out;
  out.reserve(code.size());
  for (char c : code) out += group(c - 'A').front();
  return out;
}

std::string encode(std::string_view word) {
  std::string out;
  out.reserve(word.size());
  for (char raw : word) {
    // Kotlin: word.uppercase(); non A..Z -> whole word skipped.
    const char ch = (raw >= 'a' && raw <= 'z') ? static_cast<char>(raw - 'a' + 'A') : raw;
    if (ch < 'A' || ch > 'Z') return "";
    int index = -1;
    for (int g = 0; g < static_cast<int>(kGroups.size()); ++g) {
      if (kGroups[static_cast<size_t>(g)].find(ch) != std::string_view::npos) {
        index = g;
        break;
      }
    }
    if (index < 0) return "";
    out += static_cast<char>('A' + index);
  }
  return out;
}

std::vector<std::string> candidates_for(std::string_view code) {
  if (code.empty()) return {};
  const auto& map = code_to_words();
  if (auto it = map.find(std::string(code)); it != map.end() && !it->second.empty()) {
    return it->second;
  }
  return {expand(code)};
}

}  // namespace wrisflick::decoder
