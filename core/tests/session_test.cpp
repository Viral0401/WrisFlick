// wf_session: calibration state, the highlighted group, and gesture events
// applied to the text engine, through the public C API.
#include <gtest/gtest.h>

#include <cmath>
#include <string>

#include "wrisflick/wrisflick.h"

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;
constexpr int64_t kMs = 1000000;
constexpr float kG = 9.80665f;

class Session : public ::testing::Test {
 protected:
  void SetUp() override { s = wf_session_create(nullptr); ASSERT_NE(s, nullptr); }
  void TearDown() override { wf_session_destroy(s); }

  // Single-axis tilt (see orientation_test.cpp): pitch via X, roll via Y.
  int tilt(double pitch_deg, double roll_deg, int samples = 30) {
    const double a = (pitch_deg != 0 ? -pitch_deg : roll_deg) * kDeg;
    const float sn = static_cast<float>(std::sin(a / 2)), cs = static_cast<float>(std::cos(a / 2));
    const float qx = pitch_deg != 0 ? sn : 0.f, qy = pitch_deg != 0 ? 0.f : sn;
    int events = 0;
    for (int i = 0; i < samples; ++i) {
      t += 10 * kMs;
      wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
      events += wf_session_feed_rotation(s, t, qx, qy, 0.f, cs, ev, WF_MAX_EVENTS_PER_SAMPLE);
    }
    return events;
  }

  // A clench (open, peak 15, close); returns how many events came back.
  int clench() {
    int events = 0;
    for (float m : {kG, 15.f, 7.5f}) {
      t += 20 * kMs;
      wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
      events += wf_session_feed_accel(s, t, 0.f, 0.f, m, ev, WF_MAX_EVENTS_PER_SAMPLE);
    }
    t += 400 * kMs;  // past the clench cooldown
    return events;
  }

  std::string code() {
    char buf[32];
    wf_text_code(wf_session_text(s), buf, sizeof buf);
    return buf;
  }

  wf_session* s = nullptr;
  int64_t t = 0;
};

}  // namespace

TEST_F(Session, BorrowedEnginesAreStableAndUsable) {
  wf_gesture* g = wf_session_gesture(s);
  wf_text* x = wf_session_text(s);
  ASSERT_NE(g, nullptr);
  ASSERT_NE(x, nullptr);
  EXPECT_EQ(wf_session_gesture(s), g);
  EXPECT_EQ(wf_session_text(s), x);
  wf_orientation o;
  EXPECT_EQ(wf_gesture_orientation(g, &o), WF_OK);
}

TEST_F(Session, NullSessionIsSafe) {
  wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
  wf_session_destroy(nullptr);
  wf_session_calibrate(nullptr);
  EXPECT_EQ(wf_session_gesture(nullptr), nullptr);
  EXPECT_EQ(wf_session_text(nullptr), nullptr);
  EXPECT_EQ(wf_session_is_calibrated(nullptr), 0);
  EXPECT_EQ(wf_session_aim(nullptr), WF_DIR_NONE);
  EXPECT_EQ(wf_session_feed_accel(nullptr, 0, 0, 0, kG, ev, WF_MAX_EVENTS_PER_SAMPLE), WF_ERR_INVALID_ARG);
  EXPECT_EQ(wf_session_feed_rotation(s, 0, 0, 0, 0, 1, ev, 1), WF_ERR_INVALID_ARG);
}

TEST_F(Session, CalibrateMarksTheSessionCalibrated) {
  EXPECT_EQ(wf_session_is_calibrated(s), 0);
  tilt(0, 0);
  wf_session_calibrate(s);
  EXPECT_EQ(wf_session_is_calibrated(s), 1);
}

TEST_F(Session, AimMovesTheHighlightAndClenchTypesThatGroup) {
  tilt(0, 0);
  wf_session_calibrate(s);
  EXPECT_EQ(tilt(0, 10), 1);  // one AIM event returned
  EXPECT_EQ(wf_session_aim(s), WF_DIR_RIGHT);
  EXPECT_EQ(clench(), 1);     // one SELECT event returned, already applied
  EXPECT_EQ(code(), "B");
  tilt(-10, 0);
  clench();
  EXPECT_EQ(code(), "BA");
}

TEST_F(Session, ShakeDeletesThroughTheSession) {
  tilt(0, 0);
  wf_session_calibrate(s);
  tilt(0, 10);
  clench();
  ASSERT_EQ(code(), "B");
  for (float m : {25.f, 25.f, 25.f, 7.5f}) {
    t += 20 * kMs;
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    wf_session_feed_accel(s, t, 0.f, 0.f, m, ev, WF_MAX_EVENTS_PER_SAMPLE);
  }
  EXPECT_EQ(code(), "");
}

// v0 rule (fix #7 changes it): before any aim the highlight is UP, so a
// clench types the UP group.
TEST_F(Session, ClenchBeforeAnyAimTypesUp_v0) {
  tilt(0, 0);
  wf_session_calibrate(s);
  EXPECT_EQ(wf_session_aim(s), WF_DIR_UP);
  clench();
  EXPECT_EQ(code(), "A");
}

// Fix #6: before calibration, SELECT and DELETE don't touch the text (and
// don't start the session clock). v0 typed on the calibration screen.
TEST_F(Session, SelectBeforeCalibrationIsIgnored) {
  tilt(0, 0);
  EXPECT_EQ(clench(), 0);  // not returned: the session ignored it
  EXPECT_EQ(code(), "");
  wf_text_stats st;
  wf_text_get_stats(wf_session_text(s), &st);
  EXPECT_EQ(st.selects, 0);
  EXPECT_EQ(st.start_ms, -1);
}

TEST_F(Session, DeleteBeforeCalibrationIsIgnored) {
  int returned = 0;
  for (float m : {25.f, 25.f, 25.f, 7.5f}) {
    t += 20 * kMs;
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    returned += wf_session_feed_accel(s, t, 0.f, 0.f, m, ev, WF_MAX_EVENTS_PER_SAMPLE);
  }
  EXPECT_EQ(returned, 0);
  wf_text_stats st;
  wf_text_get_stats(wf_session_text(s), &st);
  EXPECT_EQ(st.deletes, 0);
}

TEST_F(Session, GesturesWorkOnceCalibrated) {
  tilt(0, 0);
  clench();  // ignored
  wf_session_calibrate(s);
  EXPECT_EQ(clench(), 1);
  EXPECT_FALSE(code().empty());
}
