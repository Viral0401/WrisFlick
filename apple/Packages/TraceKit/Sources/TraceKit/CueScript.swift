import Foundation

/// One timed instruction in a guided (cued) recording. The watch taps the
/// wrist at the start of every non-rest cue, and the recorder writes NOTE
/// rows `cue_start:<kind>:<n>` and `cue_end:<kind>:<n>` around it. Those
/// windows are the ground truth for tuning: exactly one clench is expected
/// inside each clench window, nothing inside a "move" window, and so on.
public struct Cue: Sendable, Equatable {
    public enum Kind: String, Sendable, CaseIterable {
        case clench, shake
        case tiltUp = "tilt_up", tiltRight = "tilt_right", tiltDown = "tilt_down", tiltLeft = "tilt_left"
        case move, still, rest
    }

    public let kind: Kind
    /// 1-based count within its kind.
    public let index: Int
    /// What the watch shows.
    public let text: String
    public let seconds: Double

    public var isRest: Bool { kind == .rest }
    public var startNote: String { "cue_start:\(kind.rawValue):\(index)" }
    public var endNote: String { "cue_end:\(kind.rawValue):\(index)" }
}

public enum CueScript {
    /// About 2.5 minutes: 4 held tilts, 10 single clenches, 6 single shakes,
    /// 30 s of natural arm movement (to measure false triggers) and 5 s still.
    public static func calibrationSession() -> [Cue] {
        var cues: [Cue] = []
        var counts: [Cue.Kind: Int] = [:]
        func add(_ kind: Cue.Kind, _ text: String, _ seconds: Double) {
            counts[kind, default: 0] += 1
            cues.append(Cue(kind: kind, index: counts[kind]!, text: text, seconds: seconds))
        }

        add(.rest, "Get ready…", 3)
        // Tilts first: the session ignores a clench until a group is aimed
        // at, and the last tilt leaves one highlighted (aim is sticky).
        let tilts: [(Cue.Kind, String)] = [
            (.tiltUp, "UP: raise the 12 o'clock edge. Hold."),
            (.tiltRight, "RIGHT: lower the 3 o'clock edge. Hold."),
            (.tiltDown, "DOWN: lower the 12 o'clock edge. Hold."),
            (.tiltLeft, "LEFT: lower the 9 o'clock edge. Hold."),
        ]
        for (kind, text) in tilts {
            add(kind, text, 3.0)
            add(.rest, "Back to level", 2.5)
        }
        add(.rest, "Next: clenches", 3)
        for _ in 1...10 {
            add(.clench, "Clench once", 2.0)
            add(.rest, "Rest", 2.0)
        }
        add(.rest, "Next: shakes", 3)
        for _ in 1...6 {
            add(.shake, "Shake once", 2.5)
            add(.rest, "Rest, hold still", 3.0)
        }
        add(.move, "Move your arm naturally. No clench, no shake.", 30)
        add(.still, "Hold still", 5)
        return cues
    }

    public static func totalSeconds(_ cues: [Cue]) -> Double { cues.reduce(0) { $0 + $1.seconds } }
}
