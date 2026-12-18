// Tests for the C API contract: handles, defaults, NULL safety, buffers.
// Behavior (gestures, typing) is tested against replay traces from step 1.4 on.
#include <gtest/gtest.h>

#include <set>
#include <string>

#include "wrisflick/wrisflick.h"

static_assert(sizeof(wf_direction) == 4 && sizeof(wf_event_type) == 4 && sizeof(wf_status) == 4,
              "API enumerations are fixed 32-bit");

TEST(Api, LibraryVersionMatchesHeader) {
  EXPECT_EQ(wf_api_version(), static_cast<uint32_t>(WF_API_VERSION));
}

// The direction values are used as ring indexes on both platforms.
static_assert(WF_DIR_UP == 0 && WF_DIR_RIGHT == 1 && WF_DIR_DOWN == 2 && WF_DIR_LEFT == 3,
              "directions must match arc indexes 0..3");

TEST(Api, GroupsCoverTheAlphabetExactlyOnce) {
  std::string all;
  for (wf_direction d = WF_DIR_UP; d <= WF_DIR_LEFT; ++d) all += wf_group_letters(d);
  EXPECT_EQ(all, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
  EXPECT_STREQ(wf_group_letters(WF_DIR_NONE), "");
  // Any int32 is a legal argument (no undefined behavior); UBSan checks this.
  EXPECT_STREQ(wf_group_letters(42), "");
  EXPECT_STREQ(wf_group_letters(-7), "");
}

// Must equal the constants in android/.../logic/GestureLogic.kt exactly:
// the port has to start from the same numbers.
TEST(GestureConfig, DefaultsMatchTheKotlinPrototype) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  EXPECT_EQ(c.orient_alpha, 0.25f);
  EXPECT_EQ(c.aim_thresh_pitch, 0.12f);
  EXPECT_EQ(c.aim_thresh_roll, 0.12f);
  EXPECT_EQ(c.aim_dead_zone, 0.06f);
  EXPECT_EQ(c.clench_open, 10.0f);
  EXPECT_EQ(c.clench_peak, 14.0f);
  EXPECT_EQ(c.clench_close, 9.0f);
  EXPECT_EQ(c.clench_window_ns, 150000000);
  EXPECT_EQ(c.clench_cooldown_ns, 300000000);
  EXPECT_EQ(c.shake_thresh, 16.0f);
  EXPECT_EQ(c.shake_energy, 18.0f);
  EXPECT_EQ(c.shake_decay, 0.9f);
  // Added in 1C (not in the prototype): one shake = one delete.
  EXPECT_EQ(c.shake_quiet_ns, 300000000);
  // Added in 1C: the intervals the per-sample constants above refer to, and
  // the gap clamp. At these intervals the filters are exactly v0's.
  EXPECT_EQ(c.orient_ref_ns, 10000000);
  EXPECT_EQ(c.shake_ref_ns, 20000000);
  EXPECT_EQ(c.max_sample_gap_ns, 25000000);
  EXPECT_EQ(c.display_rotation, 0);
  EXPECT_EQ(c.clench_max_tilt, 0.0f);  // tilt gate off by default
  EXPECT_EQ(c.clench_tilt_lookback_ns, 150000000);
  wf_gesture_config_default(nullptr);  // must not crash
}

TEST(Gesture, CreateDestroyWithDefaultsAndCustomConfig) {
  wf_gesture* a = wf_gesture_create(nullptr);
  ASSERT_NE(a, nullptr);
  wf_gesture_destroy(a);

  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.aim_thresh_pitch = 0.2f;
  wf_gesture* b = wf_gesture_create(&c);
  ASSERT_NE(b, nullptr);
  wf_gesture_destroy(b);
  wf_gesture_destroy(nullptr);
}

TEST(Gesture, FeedRejectsMissingOrSmallEventBuffers) {
  wf_gesture* g = wf_gesture_create(nullptr);
  wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
  EXPECT_EQ(wf_gesture_feed_rotation(g, 0, 0, 0, 0, 1, nullptr, WF_MAX_EVENTS_PER_SAMPLE), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_gesture_feed_rotation(g, 0, 0, 0, 0, 1, ev, WF_MAX_EVENTS_PER_SAMPLE - 1), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_gesture_feed_accel(g, 0, 0, 0, 9.81f, ev, 1), WF_ERR_INVALID_ARG);

  const int n = wf_gesture_feed_accel(g, 0, 0, 0, 9.81f, ev, WF_MAX_EVENTS_PER_SAMPLE);
  EXPECT_GE(n, 0);
  EXPECT_LE(n, WF_MAX_EVENTS_PER_SAMPLE);
  wf_gesture_destroy(g);
}

TEST(Gesture, NullHandleIsSafe) {
  wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
  wf_orientation o;
  wf_gesture_calibrate(nullptr);
  EXPECT_EQ(wf_gesture_feed_rotation(nullptr, 0, 0, 0, 0, 1, ev, WF_MAX_EVENTS_PER_SAMPLE), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_gesture_feed_accel(nullptr, 0, 0, 0, 9.81f, ev, WF_MAX_EVENTS_PER_SAMPLE), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_gesture_orientation(nullptr, &o), WF_ERR_INVALID_ARG);
}

TEST(Gesture, OrientationNeedsAnOutput) {
  wf_gesture* g = wf_gesture_create(nullptr);
  wf_orientation o;
  EXPECT_EQ(wf_gesture_orientation(g, nullptr), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_gesture_orientation(g, &o), WF_OK);
  wf_gesture_destroy(g);
}

TEST(Text, FreshEngineIsEmpty) {
  wf_text* t = wf_text_create();
  ASSERT_NE(t, nullptr);
  char buf[32] = "garbage";
  EXPECT_EQ(wf_text_committed(t, buf, sizeof buf), 0u);
  EXPECT_STREQ(buf, "");
  EXPECT_EQ(wf_text_code(t, buf, sizeof buf), 0u);
  EXPECT_EQ(wf_text_raw(t, buf, sizeof buf), 0u);
  EXPECT_EQ(wf_text_candidate_count(t), 0u);
  EXPECT_EQ(wf_text_selected(t), 0u);
  EXPECT_EQ(wf_text_wpm(t), 0.0);

  wf_text_stats s;
  ASSERT_EQ(wf_text_get_stats(t, &s), WF_OK);
  EXPECT_EQ(s.selects, 0);
  EXPECT_EQ(s.deletes, 0);
  EXPECT_EQ(s.commits, 0);
  EXPECT_EQ(s.start_ms, -1);
  EXPECT_EQ(s.end_ms, -1);
  wf_text_destroy(t);
}

TEST(Text, OutOfRangeCandidateIsEmptyString) {
  wf_text* t = wf_text_create();
  char buf[8] = "x";
  EXPECT_EQ(wf_text_candidate(t, 99, buf, sizeof buf), 0u);
  EXPECT_STREQ(buf, "");
  wf_text_destroy(t);
}

TEST(Text, GettersAcceptNoBufferToQueryLength) {
  wf_text* t = wf_text_create();
  EXPECT_EQ(wf_text_committed(t, nullptr, 0), 0u);
  EXPECT_EQ(wf_text_committed(t, nullptr, 16), 0u);  // NULL buffer is never written
  wf_text_destroy(t);
}

TEST(Text, NullHandleIsSafe) {
  char buf[8] = "x";
  wf_text_stats s;
  wf_text_select(nullptr, WF_DIR_UP, 0);
  wf_text_delete_word(nullptr, 0);
  wf_text_cycle(nullptr, 1);
  wf_text_commit(nullptr, 0);
  wf_text_finish(nullptr, 0);
  EXPECT_EQ(wf_text_committed(nullptr, buf, sizeof buf), 0u);
  EXPECT_STREQ(buf, "");
  EXPECT_EQ(wf_text_candidate_count(nullptr), 0u);
  EXPECT_EQ(wf_text_get_stats(nullptr, &s), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_text_wpm(nullptr), 0.0);
  wf_text_destroy(nullptr);
}

TEST(GestureConfig, WatchosPresetIsTheDefaultsPlusTheTunedClenchSettings) {
  wf_gesture_config d, w;
  wf_gesture_config_default(&d);
  wf_gesture_config_watchos(&w);
  EXPECT_EQ(w.clench_open, 11.0f);
  EXPECT_EQ(w.clench_peak, 12.0f);
  EXPECT_EQ(w.clench_max_tilt, 0.045f);
  // Everything else is unchanged. (Compared field by field: memcmp would
  // also compare the struct's padding bytes, whose contents are undefined.)
  EXPECT_EQ(w.orient_alpha, d.orient_alpha);
  EXPECT_EQ(w.aim_thresh_pitch, d.aim_thresh_pitch);
  EXPECT_EQ(w.aim_thresh_roll, d.aim_thresh_roll);
  EXPECT_EQ(w.aim_dead_zone, d.aim_dead_zone);
  EXPECT_EQ(w.clench_close, d.clench_close);
  EXPECT_EQ(w.clench_window_ns, d.clench_window_ns);
  EXPECT_EQ(w.clench_cooldown_ns, d.clench_cooldown_ns);
  EXPECT_EQ(w.clench_tilt_lookback_ns, d.clench_tilt_lookback_ns);
  EXPECT_EQ(w.shake_thresh, d.shake_thresh);
  EXPECT_EQ(w.shake_energy, d.shake_energy);
  EXPECT_EQ(w.shake_decay, d.shake_decay);
  EXPECT_EQ(w.shake_quiet_ns, d.shake_quiet_ns);
  EXPECT_EQ(w.orient_ref_ns, d.orient_ref_ns);
  EXPECT_EQ(w.shake_ref_ns, d.shake_ref_ns);
  EXPECT_EQ(w.max_sample_gap_ns, d.max_sample_gap_ns);
  EXPECT_EQ(w.display_rotation, d.display_rotation);
  wf_gesture_config_watchos(nullptr);  // must not crash
}
