// Word decoder: maps group-token codes ("BABBC") to candidate words.
// C++ port of android/.../logic/ArcDecoder.kt (v0 behavior, exact).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace wrisflick::decoder {

/// Letters of group 0..3 (UP, RIGHT, DOWN, LEFT).
std::string_view group(int index);

/// Token for a group: 'A' + index, with index clamped to 0..3 (as Kotlin's coerceIn).
char token_for_group(int index);

/// First letter of each token's group: "BA" -> "GA". Tokens outside 'A'..'D' are clamped.
std::string expand(std::string_view code);

/// Code for a word ("hello" -> "BABBC"); "" if it contains anything but letters.
std::string encode(std::string_view word);

/// Words whose code equals `code`, in lexicon order; otherwise {expand(code)}.
/// Empty code -> empty list.
std::vector<std::string> candidates_for(std::string_view code);

}  // namespace wrisflick::decoder
