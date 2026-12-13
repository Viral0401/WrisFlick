import Foundation

/// A 3-vector in CoreMotion's units and device frame.
public struct Vector3: Sendable, Equatable {
    public var x, y, z: Double
    public init(x: Double, y: Double, z: Double) { self.x = x; self.y = y; self.z = z }
}

/// A unit quaternion, scalar last.
public struct Quaternion: Sendable, Equatable {
    public var x, y, z, w: Double
    public init(x: Double, y: Double, z: Double, w: Double) { self.x = x; self.y = y; self.z = z; self.w = w }
}

/// One `CMDeviceMotion` reading, copied into plain values so the conversion
/// can be tested without CoreMotion.
public struct MotionSample: Sendable, Equatable {
    /// `CMLogItem.timestamp`: seconds since boot.
    public var timestamp: TimeInterval
    /// `attitude.quaternion` (reference frame `.xArbitraryZVertical`).
    public var attitude: Quaternion
    /// `gravity`, in g, device frame, CoreMotion sign (face-up at rest: z = -1).
    public var gravity: Vector3
    /// `userAcceleration`, in g, device frame.
    public var userAcceleration: Vector3

    public init(timestamp: TimeInterval, attitude: Quaternion, gravity: Vector3, userAcceleration: Vector3) {
        self.timestamp = timestamp
        self.attitude = attitude
        self.gravity = gravity
        self.userAcceleration = userAcceleration
    }
}
