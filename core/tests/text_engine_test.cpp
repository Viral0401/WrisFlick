// Text engine behavior, through the public C API (as the apps use it).
// These pin v0 behavior, the Kotlin prototype's, including its quirks; the
// bug-fix step changes them deliberately, one test at a time.
#include <gtest/gtest.h>

#include <string>

#include "text_engine.hpp"
#include "wrisflick/wrisflick.h"

namespace {

constexpr int64_t kMs = 1000000;  // ns per ms

class TextActions : public ::testing::Test {
 protected:
  void SetUp() override { t = wf_text_create(); ASSERT_NE(t, nullptr); }
  void TearDown() override { wf_text_destroy(t); }

  std::string committed() const { return get(wf_text_committed); }
  std::string code() const { return get(wf_text_code); }
  std::string raw() const { return get(wf_text_raw); }
  std::string predicted() const { return get(wf_text_predicted); }
  std::string candidates() const {
    std::string out;
    char buf[64];
    for (size_t i = 0; i < wf_text_candidate_count(t); ++i) {
      wf_text_candidate(t, i, buf, sizeof buf);
      out += (i ? "|" : "") + std::string(buf);
    }
    return out;
  }
  wf_text_stats stats() const {
    wf_text_stats s;
    wf_text_get_stats(t, &s);
    return s;
  }
  // Type a code like "BABBC" (tokens A..D = groups 0..3).
  void type(const std::string& c, int64_t t_ns = 0) {
    for (char ch : c) wf_text_select(t, ch - 'A', t_ns);
  }

  wf_text* t = nullptr;

 private:
  template <typename F>
  std::string get(F f) const {
    char buf[128];
    f(t, buf, sizeof buf);
    return buf;
  }
};

}  // namespace

TEST_F(TextActions, SelectBuildsCodeAndCandidates) {
  type("BABB");
  EXPECT_EQ(code(), "BABB");
  EXPECT_EQ(raw(), "GAGG");
  EXPECT_EQ(candidates(), "GAGG");  // no match: raw expansion is the only candidate
  type("C");
  EXPECT_EQ(candidates(), "hello");
  EXPECT_EQ(predicted(), "hello");
  EXPECT_EQ(stats().selects, 5);
}

TEST_F(TextActions, OutOfRangeDirectionIsIgnored) {
  wf_text_select(t, WF_DIR_NONE, 0);
  wf_text_select(t, 7, 0);
  EXPECT_EQ(code(), "");
  EXPECT_EQ(stats().selects, 0);
}

TEST_F(TextActions, CommitAppendsSelectedCandidateWithSingleSpaces) {
  type("BABBC");
  wf_text_commit(t, 0);
  type("BC");
  EXPECT_EQ(candidates(), "go|in");
  wf_text_cycle(t, 1);
  EXPECT_EQ(predicted(), "in");
  wf_text_commit(t, 0);
  EXPECT_EQ(committed(), "hello in");
  EXPECT_EQ(code(), "");
  EXPECT_EQ(wf_text_candidate_count(t), 0u);
  EXPECT_EQ(stats().commits, 2);
}

TEST_F(TextActions, CommitWithNothingTypedDoesNothing) {
  wf_text_commit(t, 5 * kMs);
  EXPECT_EQ(stats().commits, 0);
  EXPECT_EQ(stats().start_ms, -1);  // doesn't even start the session
}

TEST_F(TextActions, CycleWrapsBothWays) {
  type("BC");  // go | in
  wf_text_cycle(t, -1);
  EXPECT_EQ(wf_text_selected(t), 1u);
  wf_text_cycle(t, 1);
  EXPECT_EQ(wf_text_selected(t), 0u);
  wf_text_cycle(t, 5);
  EXPECT_EQ(wf_text_selected(t), 1u);
}

TEST_F(TextActions, CycleWithoutCandidatesIsNoOp) {
  wf_text_cycle(t, 1);
  EXPECT_EQ(wf_text_selected(t), 0u);
}

// Fix #2: with a word in progress, delete clears only that word. (v0 also
// removed the previous committed word, so correcting a typo lost good text.)
TEST_F(TextActions, DeleteWithWordInProgressClearsOnlyThatWord) {
  type("BABBC");
  wf_text_commit(t, 0);
  type("BC");
  wf_text_delete_word(t, 0);
  EXPECT_EQ(committed(), "hello");
  EXPECT_EQ(code(), "");
  EXPECT_EQ(wf_text_candidate_count(t), 0u);
  EXPECT_EQ(stats().deletes, 1);
}

TEST_F(TextActions, DeleteWithNothingInProgressRemovesLastCommittedWord) {
  type("BABBC");
  wf_text_commit(t, 0);
  type("BC");
  wf_text_cycle(t, 1);
  wf_text_commit(t, 0);  // "hello in"
  wf_text_delete_word(t, 0);
  EXPECT_EQ(committed(), "hello");
  wf_text_delete_word(t, 0);
  EXPECT_EQ(committed(), "");
  EXPECT_EQ(stats().deletes, 2);
}

TEST_F(TextActions, DeleteClearsSelectionOfWordInProgress) {
  type("BC");
  wf_text_cycle(t, 1);
  wf_text_delete_word(t, 0);
  EXPECT_EQ(wf_text_selected(t), 0u);
  EXPECT_EQ(predicted(), "");
}

TEST_F(TextActions, DeleteWordOnEmptyTextStillCounts) {
  wf_text_delete_word(t, 7 * kMs);
  EXPECT_EQ(committed(), "");
  EXPECT_EQ(stats().deletes, 1);
  EXPECT_EQ(stats().start_ms, 7);
}

TEST_F(TextActions, SessionTimesUseFloorMilliseconds) {
  type("B", 1999999);  // 1.999999 ms -> 1 ms
  wf_text_commit(t, 5999999);  // -> 5 ms
  EXPECT_EQ(stats().start_ms, 1);
  EXPECT_EQ(stats().end_ms, 5);
  EXPECT_EQ(wrisflick::ms_from_ns(-1), -1);  // floor, not truncation
  EXPECT_EQ(wrisflick::ms_from_ns(-1000000), -1);
}

TEST_F(TextActions, FinishBeforeAnyInputLeavesSessionUnset) {
  wf_text_finish(t, 10 * kMs);
  EXPECT_EQ(stats().end_ms, -1);
}

TEST_F(TextActions, WpmMatchesStandardFormula) {
  type("BABBC", 0);
  wf_text_commit(t, 0);
  type("BC", 0);
  wf_text_cycle(t, 1);
  wf_text_commit(t, 6000 * kMs);  // "hello in": 8 chars in 6 s
  EXPECT_DOUBLE_EQ(wf_text_wpm(t), (7.0 / 6.0) * 12.0);
}

TEST_F(TextActions, WpmIsZeroWhenUndefined) {
  EXPECT_EQ(wf_text_wpm(t), 0.0);  // no session
  type("A", 0);
  wf_text_commit(t, 0);  // one char, zero duration
  EXPECT_EQ(wf_text_wpm(t), 0.0);
}

TEST_F(TextActions, StringGettersTruncateAndReportFullLength) {
  type("BABBC");
  wf_text_commit(t, 0);  // committed = "hello"
  char small[3] = {'x', 'x', 'x'};
  EXPECT_EQ(wf_text_committed(t, small, sizeof small), 5u);
  EXPECT_STREQ(small, "he");  // cap 3 = 2 chars + NUL
  EXPECT_EQ(wf_text_committed(t, nullptr, 0), 5u);
}

// Fix #8: the session (and WPM) ends at the last commit. v0 moved the end to
// the long press, so idle time before finishing lowered WPM.
TEST_F(TextActions, FinishKeepsTheEndAtTheLastCommit) {
  type("BABBC", 0);
  wf_text_commit(t, 2000 * kMs);
  wf_text_finish(t, 9000 * kMs);  // 7 s of idle before the long press
  EXPECT_EQ(stats().end_ms, 2000);
  EXPECT_DOUBLE_EQ(wf_text_wpm(t), (4.0 / 2.0) * 12.0);  // "hello": 5 chars in 2 s
}
