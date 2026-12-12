// Exhaustive check: the C++ decoder must give exactly the same raw expansion
// and candidate list as the Kotlin original for every code of length 1..7.
// Table: testdata/decoder/candidates.csv, written by
// tools/kotlin-reference/reference.sh from the app's own ArcDecoder.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "decoder.hpp"

namespace {

std::string join(const std::vector<std::string>& words) {
  std::string out;
  for (size_t i = 0; i < words.size(); ++i) {
    if (i > 0) out += '|';
    out += words[i];
  }
  return out;
}

}  // namespace

TEST(DecoderTable, MatchesKotlinForEveryCodeUpToLength7) {
  const std::string path = std::string(WF_TESTDATA_DIR) + "/decoder/candidates.csv";
  std::ifstream in(path);
  ASSERT_TRUE(in) << "cannot open " << path;

  std::string line;
  ASSERT_TRUE(std::getline(in, line));
  ASSERT_EQ(line, "# wrisflick-decoder-table v1");

  size_t rows = 0, mismatches = 0;
  bool header_seen = false;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (!header_seen) {
      ASSERT_EQ(line, "code,raw,candidates");
      header_seen = true;
      continue;
    }
    std::istringstream fields(line);
    std::string code, raw, candidates;
    std::getline(fields, code, ',');
    std::getline(fields, raw, ',');
    std::getline(fields, candidates);
    ++rows;

    const std::string got_raw = wrisflick::decoder::expand(code);
    const std::string got = join(wrisflick::decoder::candidates_for(code));
    if (got_raw != raw || got != candidates) {
      if (++mismatches <= 10) {
        ADD_FAILURE() << "code " << code << ": expected raw=" << raw << " candidates=" << candidates
                      << ", got raw=" << got_raw << " candidates=" << got;
      }
    }
  }
  EXPECT_EQ(rows, 21844u) << "table should cover 4 + 16 + ... + 4^7 codes";
  EXPECT_EQ(mismatches, 0u);
}
