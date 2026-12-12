// Quaternion -> pitch/roll port. The full check against the Kotlin
// reference (every ROT row of every trace) happens in the replay tests.
#include <gtest/gtest.h>

#include <cmath>

#include "orientation.hpp"

using wrisflick::pitch_roll_from_quaternion;

namespace {
constexpr double kPi = 3.14159265358979323846;
}

TEST(Orientation, IdentityIsLevel) {
  const auto pr = pitch_roll_from_quaternion(0.f, 0.f, 0.f, 1.f);
  EXPECT_EQ(pr.pitch, 0.f);
  EXPECT_EQ(pr.roll, 0.f);
}

// A rotation of +theta about the device X axis tips the top edge up; Android's
// getOrientation reports that as pitch = -theta (the prototype's "UP").
TEST(Orientation, RotationAboutXIsNegativePitch) {
  const double theta = 10.0 * kPi / 180.0;
  const auto pr = pitch_roll_from_quaternion(static_cast<float>(std::sin(theta / 2)), 0.f, 0.f,
                                             static_cast<float>(std::cos(theta / 2)));
  EXPECT_NEAR(pr.pitch, -theta, 1e-6);
  EXPECT_NEAR(pr.roll, 0.0, 1e-6);
}

// A rotation of +phi about the device Y axis is roll = +phi ("RIGHT").
TEST(Orientation, RotationAboutYIsPositiveRoll) {
  const double phi = 10.0 * kPi / 180.0;
  const auto pr = pitch_roll_from_quaternion(0.f, static_cast<float>(std::sin(phi / 2)), 0.f,
                                             static_cast<float>(std::cos(phi / 2)));
  EXPECT_NEAR(pr.pitch, 0.0, 1e-6);
  EXPECT_NEAR(pr.roll, phi, 1e-6);
}

// Yaw (rotation about world Z) must not leak into pitch or roll: the world
// heading is arbitrary (no magnetometer), so only tilt may matter.
TEST(Orientation, YawDoesNotChangePitchOrRoll) {
  const double yaw = 70.0 * kPi / 180.0;
  const auto pr = pitch_roll_from_quaternion(0.f, 0.f, static_cast<float>(std::sin(yaw / 2)),
                                             static_cast<float>(std::cos(yaw / 2)));
  EXPECT_NEAR(pr.pitch, 0.0, 1e-7);
  EXPECT_NEAR(pr.roll, 0.0, 1e-7);
}
