import Foundation

/// How CoreMotion's attitude quaternion maps to trace format v1's
/// convention (device -> world). Which one is right is checked with
/// `tools/tracecheck` on a real recording; the choice is written to the trace
/// metadata so every file says how it was converted.
public enum QuaternionConvention: String, Sendable, CaseIterable {
    case asIs = "as_is"
    case conjugated
}

/// The unit and sign conversions from CoreMotion to trace format v1.
public enum TraceConversion {
    /// Standard gravity, m/s^2.
    public static let standardGravity = 9.80665

    /// Seconds since boot -> integer nanoseconds (rounded to nearest).
    public static func nanoseconds(_ seconds: TimeInterval) -> Int64 {
        Int64((seconds * 1e9).rounded())
    }

    /// CoreMotion reports acceleration in g with the opposite sign to
    /// Android (face-up at rest reads z = -1 g). The trace wants m/s^2 with
    /// gravity included, Android sign: a = -(gravity + userAcceleration) * g0.
    public static func acceleration(_ s: MotionSample) -> (Float, Float, Float) {
        let g = standardGravity
        return (Float(-(s.gravity.x + s.userAcceleration.x) * g),
                Float(-(s.gravity.y + s.userAcceleration.y) * g),
                Float(-(s.gravity.z + s.userAcceleration.z) * g))
    }

    /// Quaternion in the trace's convention, scalar last, with w >= 0
    /// (q and -q are the same rotation; the spec asks writers for w >= 0).
    public static func quaternion(_ q: Quaternion, _ convention: QuaternionConvention) -> (Float, Float, Float, Float) {
        var (x, y, z, w) = (q.x, q.y, q.z, q.w)
        if convention == .conjugated { (x, y, z) = (-x, -y, -z) }
        if w < 0 { (x, y, z, w) = (-x, -y, -z, -w) }
        return (Float(x), Float(y), Float(z), Float(w))
    }

    /// Float32 with 9 significant digits: the shortest width that round-trips
    /// every float32 exactly (same as the C++ and Python writers).
    public static func format(_ v: Float) -> String {
        let s = String(format: "%.9g", Double(v))
        return s == "-0" ? "0" : s
    }
}
