// Unit tests for the decoder port. The exhaustive comparison against the
// Kotlin original lives in decoder_golden_test.cpp.
#include <gtest/gtest.h>

#include "decoder.hpp"

using namespace wrisflick::decoder;
using Words = std::vector<std::string>;

TEST(Decoder, GroupsAndTokens) {
  EXPECT_EQ(group(0), "ABCDEF");
  EXPECT_EQ(group(3), "STUVWXYZ");
  EXPECT_EQ(token_for_group(1), 'B');
  // Kotlin coerceIn(0, 3): out-of-range indexes clamp instead of failing.
  EXPECT_EQ(token_for_group(-1), 'A');
  EXPECT_EQ(token_for_group(9), 'D');
}

TEST(Decoder, EncodeMapsEachLetterToItsGroupToken) {
  EXPECT_EQ(encode("hello"), "BABBC");
  EXPECT_EQ(encode("HeLLo"), "BABBC");
  EXPECT_EQ(encode("zz"), "DD");
  EXPECT_EQ(encode("it's"), "");  // non-letters: word skipped
  EXPECT_EQ(encode(""), "");
}

TEST(Decoder, ExpandUsesFirstLetterOfEachGroup) {
  EXPECT_EQ(expand("BABBC"), "GAGGM");
  EXPECT_EQ(expand("D"), "S");
  EXPECT_EQ(expand(""), "");
}

TEST(Decoder, ExactMatchReturnsWordsInLexiconOrder) {
  EXPECT_EQ(candidates_for("BABBC"), (Words{"hello"}));
  // "go" and "in" share BC; "go" comes first in the lexicon.
  EXPECT_EQ(candidates_for("BC"), (Words{"go", "in"}));
}

TEST(Decoder, NoMatchFallsBackToRawExpansion) {
  EXPECT_EQ(candidates_for("CCC"), (Words{"MMM"}));
  // A token past 'D' clamps to group 3, like Kotlin's coerceIn: "BAG" -> "GAS".
  EXPECT_EQ(candidates_for("BAG"), (Words{"GAS"}));
  EXPECT_EQ(candidates_for("BABB"), (Words{"GAGG"}));  // no prefix completion in v0
  EXPECT_EQ(candidates_for(""), Words{});
}
