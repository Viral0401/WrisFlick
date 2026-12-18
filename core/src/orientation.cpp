#include "orientation.hpp"

#include <cmath>

namespace wrisflick {

UpVector up_from_quaternion(float qx, float qy, float qz, float qw) {
  // Names follow AOSP: q0 is the scalar (w), q1..q3 the vector part.
  const float q0 = qw;
  const float q1 = qx;
  const float q2 = qy;
  const float q3 = qz;

  // Only the terms the bottom row of R needs (R[6], R[7], R[8]); each is
  // computed exactly as in Java: (2 * a) * b, left to right, in float.
  const float sq_q1 = 2.0f * q1 * q1;
  const float sq_q2 = 2.0f * q2 * q2;
  const float q1_q3 = 2.0f * q1 * q3;
  const float q2_q0 = 2.0f * q2 * q0;
  const float q2_q3 = 2.0f * q2 * q3;
  const float q1_q0 = 2.0f * q1 * q0;

  return UpVector{q1_q3 - q2_q0, q2_q3 + q1_q0, 1.0f - sq_q1 - sq_q2};  // R[6], R[7], R[8]
}

PitchRoll pitch_roll_from_quaternion(float qx, float qy, float qz, float qw) {
  const UpVector up = up_from_quaternion(qx, qy, qz, qw);
  const float r6 = up.x;
  const float r7 = up.y;
  const float r8 = up.z;

  // values[1] = (float) Math.asin(-R[7]);  values[2] = (float) Math.atan2(-R[6], R[8]);
  PitchRoll out;
  out.pitch = static_cast<float>(std::asin(static_cast<double>(-r7)));
  out.roll = static_cast<float>(std::atan2(static_cast<double>(-r6), static_cast<double>(r8)));
  return out;
}

}  // namespace wrisflick
