/*
 * Port of android.hardware.SensorManager.getRotationMatrixFromVector and
 * getOrientation (3x3 case) from the Android Open Source Project.
 *
 * Copyright (C) 2008 The Android Open Source Project
 * Licensed under the Apache License, Version 2.0
 * (http://www.apache.org/licenses/LICENSE-2.0).
 *
 * Kept operation-for-operation identical to the Java original (float math,
 * same evaluation order, double only inside Math.asin/atan2), so a trace
 * replayed on the JVM sees the same pitch/roll the watch computed. The C++ core
 * will carry the same port.
 */
object AospOrientation {

    fun getRotationMatrixFromVector(R: FloatArray, rotationVector: FloatArray) {
        val q0: Float
        val q1 = rotationVector[0]
        val q2 = rotationVector[1]
        val q3 = rotationVector[2]

        if (rotationVector.size >= 4) {
            q0 = rotationVector[3]
        } else {
            val t = 1 - q1 * q1 - q2 * q2 - q3 * q3
            q0 = if (t > 0) Math.sqrt(t.toDouble()).toFloat() else 0f
        }

        val sq_q1 = 2 * q1 * q1
        val sq_q2 = 2 * q2 * q2
        val sq_q3 = 2 * q3 * q3
        val q1_q2 = 2 * q1 * q2
        val q3_q0 = 2 * q3 * q0
        val q1_q3 = 2 * q1 * q3
        val q2_q0 = 2 * q2 * q0
        val q2_q3 = 2 * q2 * q3
        val q1_q0 = 2 * q1 * q0

        R[0] = 1 - sq_q2 - sq_q3
        R[1] = q1_q2 - q3_q0
        R[2] = q1_q3 + q2_q0

        R[3] = q1_q2 + q3_q0
        R[4] = 1 - sq_q1 - sq_q3
        R[5] = q2_q3 - q1_q0

        R[6] = q1_q3 - q2_q0
        R[7] = q2_q3 + q1_q0
        R[8] = 1 - sq_q1 - sq_q2
    }

    /** values = [azimuth, pitch, roll] in radians. */
    fun getOrientation(R: FloatArray, values: FloatArray): FloatArray {
        values[0] = Math.atan2(R[1].toDouble(), R[4].toDouble()).toFloat()
        values[1] = Math.asin(-R[7].toDouble()).toFloat()
        values[2] = Math.atan2(-R[6].toDouble(), R[8].toDouble()).toFloat()
        return values
    }
}
