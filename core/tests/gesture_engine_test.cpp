// Gesture engine behavior through the public C API. These pin v0 (the
// Kotlin prototype's) behavior, quirks included; the replay tests compare
// against the Kotlin reference on whole traces.
#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "wrisflick/wrisflick.h"

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;
constexpr int64_t kMs = 1000000;
constexpr float kG = 9.80665f;

class Gestures : public ::testing::Test {
 protected:
  void SetUp() override { g = wf_gesture_create(nullptr); ASSERT_NE(g, nullptr); }
  void TearDown() override { wf_gesture_destroy(g); }

  // Pitch/roll pose as a quaternion: rotation about X gives pitch = -angle,
  // rotation about Y gives roll = +angle (see orientation_test.cpp).
  std::vector<wf_event> pose(double pitch_deg, double roll_deg, int samples = 30,
                             int64_t step = 10 * kMs) {
    const double ax = -pitch_deg * kDeg, ay = roll_deg * kDeg;
    // Compose X then Y rotations (small angles; order doesn't matter here).
    const double cx = std::cos(ax / 2), sx = std::sin(ax / 2), cy = std::cos(ay / 2), sy = std::sin(ay / 2);
    const float qx = static_cast<float>(sx * cy), qy = static_cast<float>(cx * sy);
    const float qz = static_cast<float>(-sx * sy), qw = static_cast<float>(cx * cy);
    std::vector<wf_event> all;
    for (int i = 0; i < samples; ++i) {
      t += step;
      wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
      const int n = wf_gesture_feed_rotation(g, t, qx, qy, qz, qw, ev, WF_MAX_EVENTS_PER_SAMPLE);
      EXPECT_GE(n, 0);
      all.insert(all.end(), ev, ev + n);
    }
    return all;
  }

  // Accelerometer samples of the given magnitudes along +Z, `step` apart.
  std::vector<wf_event> accel(std::initializer_list<float> mags, int64_t step = 20 * kMs) {
    std::vector<wf_event> all;
    for (float m : mags) {
      t += step;
      wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
      const int n = wf_gesture_feed_accel(g, t, 0.f, 0.f, m, ev, WF_MAX_EVENTS_PER_SAMPLE);
      EXPECT_GE(n, 0);
      all.insert(all.end(), ev, ev + n);
    }
    return all;
  }

  static int count(const std::vector<wf_event>& ev, wf_event_type type) {
    int c = 0;
    for (const auto& e : ev) c += e.type == type;
    return c;
  }

  wf_gesture* g = nullptr;
  int64_t t = 0;
};

}  // namespace

TEST_F(Gestures, StillWristProducesNoEvents) {
  EXPECT_TRUE(pose(0, 0).empty());
  wf_gesture_calibrate(g);
  EXPECT_TRUE(pose(2, -2).empty());  // inside the 3.4 degree dead zone
  EXPECT_TRUE(accel({kG, kG, kG}).empty());
}

TEST_F(Gestures, TiltPastThresholdAimsOnceInEachDirection) {
  pose(0, 0);
  wf_gesture_calibrate(g);
  const struct { double p, r; wf_direction dir; } cases[] = {
      {-10, 0, WF_DIR_UP}, {0, 10, WF_DIR_RIGHT}, {10, 0, WF_DIR_DOWN}, {0, -10, WF_DIR_LEFT}};
  for (const auto& c : cases) {
    const auto ev = pose(c.p, c.r);
    ASSERT_EQ(ev.size(), 1u) << "pitch " << c.p << " roll " << c.r;
    EXPECT_EQ(ev[0].type, WF_EVT_AIM);
    EXPECT_EQ(ev[0].dir, c.dir);
  }
}

TEST_F(Gestures, AimIsStickyInHysteresisBandAndDeadZone) {
  pose(0, 0);
  wf_gesture_calibrate(g);
  ASSERT_EQ(pose(-10, 0).size(), 1u);  // UP
  EXPECT_TRUE(pose(0, 0).empty());     // back to neutral: still UP (no event)
  EXPECT_TRUE(pose(0, 5.5).empty());   // past dead zone, below threshold: still UP
}

TEST_F(Gestures, LargerAxisWins) {
  pose(0, 0);
  wf_gesture_calibrate(g);
  const auto ev = pose(-9, 8);
  ASSERT_EQ(ev.size(), 1u);
  EXPECT_EQ(ev[0].dir, WF_DIR_UP);
}

TEST_F(Gestures, CalibrateMovesNeutral) {
  pose(-10, 0);  // first sample initialises the filter
  wf_gesture_calibrate(g);
  EXPECT_TRUE(pose(-10, 0).empty());  // tilted pose is now neutral
  const auto ev = pose(0, 0);         // relative +10 degrees of pitch
  ASSERT_EQ(ev.size(), 1u);
  EXPECT_EQ(ev[0].dir, WF_DIR_DOWN);
}

TEST_F(Gestures, OrientationReportsRawAndSmoothed) {
  pose(0, 0, 1);
  pose(-10, 0, 1);  // one sample: smoothed moves 25% of the way
  wf_orientation o;
  ASSERT_EQ(wf_gesture_orientation(g, &o), WF_OK);
  EXPECT_NEAR(o.pitch, -10 * kDeg, 1e-6);
  EXPECT_NEAR(o.pitch_smoothed, 0.25 * (-10 * kDeg), 1e-6);
}

TEST_F(Gestures, ClenchSelectsWhenWindowClosesThenCoolsDown) {
  auto ev = accel({kG, 15.f, 7.5f});  // open > 10, peak >= 14, close < 9
  ASSERT_EQ(count(ev, WF_EVT_SELECT), 1);
  EXPECT_EQ(ev.back().t_ns, t);  // fires on the closing sample
  ev = accel({15.f, 7.5f});        // 40 ms later: inside the 300 ms cooldown
  EXPECT_EQ(count(ev, WF_EVT_SELECT), 0);
  accel({kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG});  // let the cooldown pass
  ev = accel({15.f, 7.5f});
  EXPECT_EQ(count(ev, WF_EVT_SELECT), 1);
}

TEST_F(Gestures, WeakBumpDoesNotSelect) {
  EXPECT_EQ(count(accel({kG, 12.f, 7.5f}), WF_EVT_SELECT), 0);
}

TEST_F(Gestures, ClenchWindowAlsoClosesAfter150ms) {
  // Stays high: the window times out (elapsed > 150 ms) and still fires.
  const auto ev = accel({15.f, 15.f, 15.f, 15.f, 15.f, 15.f, 15.f, 15.f, 15.f, 15.f});
  EXPECT_EQ(count(ev, WF_EVT_SELECT), 1);
}

// Fix #3: one shake = one delete. v0 had no cooldown: 25 m/s^2 adds 9 to the
// energy per sample, so a sustained shake fired on every third sample.
TEST_F(Gestures, OneShakeIsOneDelete) {
  const auto ev = accel({25.f, 25.f, 25.f, 25.f, 25.f, 25.f, 25.f, 25.f, 25.f, 7.5f});
  EXPECT_EQ(count(ev, WF_EVT_DELETE), 1);
}

TEST_F(Gestures, NextShakeNeedsTheQuietPeriodFirst) {
  ASSERT_EQ(count(accel({25.f, 25.f, 25.f}), WF_EVT_DELETE), 1);
  // 200 ms calm (10 samples x 20 ms) < 300 ms: the next shake is the same one.
  accel({kG, kG, kG, kG, kG, kG, kG, kG, kG, kG});
  EXPECT_EQ(count(accel({25.f, 25.f, 25.f}), WF_EVT_DELETE), 0);
  // 320 ms calm: a new shake deletes again.
  accel({kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG, kG});
  EXPECT_EQ(count(accel({25.f, 25.f, 25.f}), WF_EVT_DELETE), 1);
}

TEST_F(Gestures, ShakeQuietPeriodIsConfigurable) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.shake_quiet_ns = 100 * kMs;
  wf_gesture* quick = wf_gesture_create(&c);
  std::swap(g, quick);
  ASSERT_EQ(count(accel({25.f, 25.f, 25.f}), WF_EVT_DELETE), 1);
  accel({kG, kG, kG, kG, kG, kG});  // 120 ms calm
  EXPECT_EQ(count(accel({25.f, 25.f, 25.f}), WF_EVT_DELETE), 1);
  std::swap(g, quick);
  wf_gesture_destroy(quick);
}

// Fix #1: a window whose peak passes the shake threshold is a shake, not a
// clench. (v0 fired a SELECT here, adding a stray letter to every delete.)
TEST_F(Gestures, ShakeIsNotAClench) {
  EXPECT_EQ(count(accel({25.f, 25.f, 25.f, 25.f, 25.f, 25.f, 7.5f}), WF_EVT_SELECT), 0);
}

TEST_F(Gestures, BumpJustPastShakeThresholdIsNotAClench) {
  EXPECT_EQ(count(accel({kG, 17.f, 7.5f}), WF_EVT_SELECT), 0);
}

TEST_F(Gestures, StrongClenchBelowShakeThresholdStillSelects) {
  EXPECT_EQ(count(accel({kG, 15.9f, 7.5f}), WF_EVT_SELECT), 1);
}

TEST_F(Gestures, CustomConfigIsUsed) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.aim_thresh_pitch = 0.3f;  // about 17 degrees
  wf_gesture* strict = wf_gesture_create(&c);
  std::swap(g, strict);
  pose(0, 0);
  wf_gesture_calibrate(g);
  EXPECT_TRUE(pose(-10, 0).empty());  // 10 degrees no longer enough
  EXPECT_EQ(pose(-20, 0).size(), 1u);
  std::swap(g, strict);
  wf_gesture_destroy(strict);
}

// ---- Fix #4: filters depend on time, not on sample count -------------------

float smoothed_pitch(wf_gesture* g) {
  wf_orientation o;
  wf_gesture_orientation(g, &o);
  return o.pitch_smoothed;
}

// At the reference interval (10 ms) the smoothing is exactly v0's 0.25.
TEST_F(Gestures, SmoothingAtReferenceIntervalIsExactlyV0) {
  pose(0, 0, 1);
  pose(-10, 0, 1);
  wf_orientation o;
  wf_gesture_orientation(g, &o);
  EXPECT_EQ(o.pitch_smoothed, 0.25f * (o.pitch - 0.f));
}

// One sample 20 ms after the last moves as far as two 10 ms samples would:
// 1 - 0.75^2 = 0.4375 of the way (v0 moved 0.25 per sample regardless of time).
TEST_F(Gestures, SmoothingScalesWithTheSampleInterval) {
  pose(0, 0, 1);
  pose(-10, 0, 1, 20 * kMs);
  EXPECT_NEAR(smoothed_pitch(g), 0.4375 * (-10 * kDeg), 1e-6);
}

// The same motion sampled at 50 Hz and 100 Hz gives the same smoothed angle.
TEST_F(Gestures, SmoothingIsTheSameAt50HzAnd100Hz) {
  pose(0, 0, 1);
  pose(-10, 0, 10, 10 * kMs);  // 100 ms at 100 Hz
  const float at100 = smoothed_pitch(g);

  wf_gesture* other = wf_gesture_create(nullptr);
  std::swap(g, other);
  t = 0;
  pose(0, 0, 1);
  pose(-10, 0, 5, 20 * kMs);  // 100 ms at 50 Hz
  const float at50 = smoothed_pitch(g);
  std::swap(g, other);
  wf_gesture_destroy(other);
  EXPECT_NEAR(at100, at50, 1e-6);
}

// After a pause, one late sample counts for at most max_sample_gap_ns (25 ms):
// it moves the filter 1 - 0.75^2.5 = 51% of the way, not all the way.
TEST_F(Gestures, LongGapIsClampedSoOneLateSampleCannotJump) {
  pose(0, 0, 1);
  pose(-10, 0, 1, 5000 * kMs);  // app paused for 5 s
  EXPECT_NEAR(smoothed_pitch(g), (1.0 - std::pow(0.75, 2.5)) * (-10 * kDeg), 1e-6);
}

TEST_F(Gestures, DuplicateTimestampContributesNothing) {
  pose(0, 0, 1);
  pose(-10, 0, 1, 0);
  EXPECT_EQ(smoothed_pitch(g), 0.f);
}

// Shake energy accumulates per unit time. At 100 Hz, 30 ms of 25 m/s^2 is
// 1.5 reference intervals of energy (13.5 < 18): no DELETE. v0 counted
// samples, so the same 30 ms at 100 Hz (3 samples, 27) deleted.
TEST_F(Gestures, ShakeEnergyDependsOnTimeNotSampleCount) {
  accel({kG}, 10 * kMs);
  EXPECT_EQ(count(accel({25.f, 25.f, 25.f}, 10 * kMs), WF_EVT_DELETE), 0);
}

TEST_F(Gestures, ShakeFiresAfterTheSameTimeAt50HzAnd100Hz) {
  // 25 m/s^2 adds 9 per 20 ms, so the energy passes 18 after 60 ms at either rate
  // (v0 at 100 Hz fired after 30 ms).
  accel({kG}, 10 * kMs);
  auto ev = accel({25.f, 25.f, 25.f, 25.f, 25.f}, 10 * kMs);  // 50 ms: 22.5 > 18
  EXPECT_EQ(count(ev, WF_EVT_DELETE), 1);
}

TEST_F(Gestures, GapClampAppliesToShakeEnergy) {
  accel({kG});
  // One loud sample after a 5 s pause counts as 25 ms: (30-16) * 1.25 = 17.5 < 18.
  EXPECT_EQ(count(accel({30.f}, 5000 * kMs), WF_EVT_DELETE), 0);
}

// ---- Fix #5: aim directions are relative to the screen as drawn -------------

namespace {
std::vector<wf_direction> aims(const std::vector<wf_event>& ev) {
  std::vector<wf_direction> out;
  for (const auto& e : ev) if (e.type == WF_EVT_AIM) out.push_back(e.dir);
  return out;
}
}  // namespace

// With the UI turned 180 degrees relative to the sensor axes, a physical tilt
// that is "up" for the device is "down" on screen, and left/right swap too.
TEST_F(Gestures, RotatedDisplayReversesAllFourDirections) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.display_rotation = 180;
  wf_gesture* rotated = wf_gesture_create(&c);
  std::swap(g, rotated);
  pose(0, 0);
  wf_gesture_calibrate(g);
  std::vector<wf_event> all;
  for (auto [p, r] : {std::pair{-10, 0}, {0, 10}, {10, 0}, {0, -10}}) {
    auto ev = pose(p, r);
    all.insert(all.end(), ev.begin(), ev.end());
  }
  std::swap(g, rotated);
  wf_gesture_destroy(rotated);
  EXPECT_EQ(aims(all), (std::vector<wf_direction>{WF_DIR_DOWN, WF_DIR_LEFT, WF_DIR_UP, WF_DIR_RIGHT}));
}

// Same samples into a normal and a rotated engine: the rotated engine's
// angles are exactly the negation (raw and smoothed).
TEST_F(Gestures, RotatedDisplayNegatesPitchAndRollExactly) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.display_rotation = 180;
  wf_gesture* rotated = wf_gesture_create(&c);
  pose(-10, 5, 3);
  wf_orientation normal;
  wf_gesture_orientation(g, &normal);
  std::swap(g, rotated);
  t = 0;
  pose(-10, 5, 3);
  wf_orientation flipped;
  wf_gesture_orientation(g, &flipped);
  std::swap(g, rotated);
  wf_gesture_destroy(rotated);
  EXPECT_EQ(flipped.pitch, -normal.pitch);
  EXPECT_EQ(flipped.roll, -normal.roll);
  EXPECT_EQ(flipped.pitch_smoothed, -normal.pitch_smoothed);
  EXPECT_EQ(flipped.roll_smoothed, -normal.roll_smoothed);
}

TEST_F(Gestures, UnknownDisplayRotationCountsAsZero) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.display_rotation = 90;
  wf_gesture* odd = wf_gesture_create(&c);
  std::swap(g, odd);
  pose(0, 0);
  wf_gesture_calibrate(g);
  const auto ev = pose(-10, 0);
  std::swap(g, odd);
  wf_gesture_destroy(odd);
  EXPECT_EQ(aims(ev), (std::vector<wf_direction>{WF_DIR_UP}));
}

// ---- Fix #7: calibration clears the current aim ----------------------------

TEST_F(Gestures, CalibrateClearsTheAimSoTheSameDirectionFiresAgain) {
  pose(0, 0);
  wf_gesture_calibrate(g);
  ASSERT_EQ(pose(0, 10).size(), 1u);  // RIGHT
  pose(0, 0);
  wf_gesture_calibrate(g);
  const auto ev = pose(0, 10);
  ASSERT_EQ(ev.size(), 1u);           // v0 emitted nothing: RIGHT was still "current"
  EXPECT_EQ(ev[0].dir, WF_DIR_RIGHT);
}

// ---- Phase 2.2: clench tilt gate --------------------------------------------
// A clench jolts the watch but barely rotates it; moving the arm rotates it.

namespace {
// Interleave rotation (pitch in degrees about X) and accel magnitude samples
// every 10 ms, like Apple Watch's single 100 Hz stream.
std::vector<wf_event> feed_both(wf_gesture* g, int64_t& t,
                                std::initializer_list<std::pair<double, float>> samples) {
  std::vector<wf_event> all;
  for (auto [pitch_deg, mag] : samples) {
    t += 10 * kMs;
    const double a = -pitch_deg * kDeg;  // rotation about X gives pitch = -angle
    wf_event ev[WF_MAX_EVENTS_PER_SAMPLE];
    int n = wf_gesture_feed_rotation(g, t, static_cast<float>(std::sin(a / 2)), 0.f, 0.f,
                                     static_cast<float>(std::cos(a / 2)), ev, WF_MAX_EVENTS_PER_SAMPLE);
    all.insert(all.end(), ev, ev + std::max(n, 0));
    n = wf_gesture_feed_accel(g, t, 0.f, 0.f, mag, ev, WF_MAX_EVENTS_PER_SAMPLE);
    all.insert(all.end(), ev, ev + std::max(n, 0));
  }
  return all;
}

wf_gesture* gated(float max_tilt_deg) {
  wf_gesture_config c;
  wf_gesture_config_default(&c);
  c.clench_max_tilt = static_cast<float>(max_tilt_deg * kDeg);
  return wf_gesture_create(&c);
}

int selects(const std::vector<wf_event>& ev) {
  int n = 0;
  for (const auto& e : ev) n += e.type == WF_EVT_SELECT;
  return n;
}
}  // namespace

TEST(ClenchTiltGate, SteadyWristClenchStillSelects) {
  wf_gesture* g = gated(3.5);
  int64_t t = 0;
  feed_both(g, t, {{0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}});
  const auto ev = feed_both(g, t, {{0.5, 15.f}, {1.0, 12.f}, {1.0, 7.5f}});
  wf_gesture_destroy(g);
  EXPECT_EQ(selects(ev), 1);
}

TEST(ClenchTiltGate, JoltWhileTheWatchRotatesIsArmMovement) {
  wf_gesture* g = gated(3.5);
  int64_t t = 0;
  feed_both(g, t, {{0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}});
  const auto ev = feed_both(g, t, {{4, 15.f}, {8, 12.f}, {12, 7.5f}});  // rotating 12 degrees
  wf_gesture_destroy(g);
  EXPECT_EQ(selects(ev), 0);
}

TEST(ClenchTiltGate, RotationJustBeforeTheJoltCounts) {
  wf_gesture* g = gated(3.5);
  int64_t t = 0;
  feed_both(g, t, {{0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}});
  feed_both(g, t, {{3, kG}, {6, kG}, {9, kG}, {10, kG}});  // swing ends 40 ms before the jolt
  const auto ev = feed_both(g, t, {{10, 15.f}, {10, 12.f}, {10, 7.5f}});
  wf_gesture_destroy(g);
  EXPECT_EQ(selects(ev), 0);
}

TEST(ClenchTiltGate, RotationLongBeforeTheJoltIsIgnored) {
  wf_gesture* g = gated(3.5);
  int64_t t = 0;
  feed_both(g, t, {{0, kG}, {5, kG}, {10, kG}});
  for (int i = 0; i < 30; ++i) feed_both(g, t, {{10, kG}});  // 300 ms steady: older than the lookback
  const auto ev = feed_both(g, t, {{10, 15.f}, {10, 12.f}, {10, 7.5f}});
  wf_gesture_destroy(g);
  EXPECT_EQ(selects(ev), 1);
}

TEST(ClenchTiltGate, OffByDefaultLikeV0) {
  wf_gesture* g = wf_gesture_create(nullptr);
  int64_t t = 0;
  feed_both(g, t, {{0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}, {0, kG}});
  const auto ev = feed_both(g, t, {{4, 15.f}, {8, 12.f}, {12, 7.5f}});
  wf_gesture_destroy(g);
  EXPECT_EQ(selects(ev), 1);
}
