// Quaternion -> pitch/roll, ported from Android's SensorManager
// (getRotationMatrixFromVector + getOrientation, 3x3 case).
//
// Copyright (C) 2008 The Android Open Source Project
// Licensed under the Apache License, Version 2.0.
//
// Float fidelity: every intermediate is 32-bit float, in the same order as
// the Java original; only asin/atan2 run in double (Java's Math.asin/atan2
// take doubles) and the result is narrowed to float, as Java's (float) cast
// does. The core is built with -ffp-contract=off so no a*b+c is fused.
#pragma once

namespace wrisflick {

struct PitchRoll {
  float pitch;  // getOrientation values[1]
  float roll;   // getOrientation values[2]
};

/// World "up" in device coordinates: the bottom row of Android's rotation
/// matrix (R[6], R[7], R[8]), a unit vector.
struct UpVector {
  float x, y, z;
};

/// q = (x, y, z, w), rotating device -> world (Android rotation-vector convention).
UpVector up_from_quaternion(float qx, float qy, float qz, float qw);

/// q = (x, y, z, w), rotating device -> world (Android rotation-vector convention).
PitchRoll pitch_roll_from_quaternion(float qx, float qy, float qz, float qw);

}  // namespace wrisflick
