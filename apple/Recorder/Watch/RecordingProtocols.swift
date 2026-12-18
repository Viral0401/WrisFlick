import Foundation

/// One prompt shown while recording. Its text is also written to the trace
/// as a NOTE row, so every recording is labeled with what the user was asked
/// to do (useful for tuning thresholds, and later for training a model).
struct Step: Sendable, Equatable {
    let text: String
    /// Advancing past this step writes a UI CALIBRATE row (the neutral pose).
    var calibrates = false
}

/// A guided recording.
struct RecordingProtocol: Identifiable, Sendable, Equatable {
    let id: String
    let title: String
    let steps: [Step]
    /// Shows a Commit button that writes UI TAP rows (free typing).
    var allowsCommit = false

    static let all: [RecordingProtocol] = [orientationCheck, gestures, freeTyping]

    /// Short, decisive recording for the quaternion-convention question:
    /// still periods while tilted (see tools/tracecheck).
    static let orientationCheck = RecordingProtocol(
        id: "orientation-check",
        title: "Orientation check",
        steps: [
            Step(text: "Hold still, watch level. Tap Next."),
            Step(text: "Calibrate: hold level, tap Next.", calibrates: true),
            Step(text: "UP: raise the 12 o'clock edge toward the ceiling. Hold 3 s."),
            Step(text: "RIGHT: lower the 3 o'clock edge toward the floor. Hold 3 s."),
            Step(text: "DOWN: lower the 12 o'clock edge toward the floor. Hold 3 s."),
            Step(text: "LEFT: lower the 9 o'clock edge toward the floor. Hold 3 s."),
            Step(text: "Back to level, hold 3 s. Then Stop."),
        ])

    static let gestures = RecordingProtocol(
        id: "gestures",
        title: "Gestures",
        steps: [
            Step(text: "Calibrate: hold a comfortable neutral pose, tap Next.", calibrates: true),
            Step(text: "UP (12 o'clock edge rises) and back, 3 times."),
            Step(text: "RIGHT (3 o'clock edge drops) and back, 3 times."),
            Step(text: "DOWN (12 o'clock edge drops) and back, 3 times."),
            Step(text: "LEFT (9 o'clock edge drops) and back, 3 times."),
            Step(text: "Clench 5 times, pausing between."),
            Step(text: "Shake once. Wait. Repeat 3 times."),
            Step(text: "Hold still 10 s. Then Stop."),
        ])

    static let freeTyping = RecordingProtocol(
        id: "free-typing",
        title: "Free typing",
        steps: [
            Step(text: "Calibrate: hold a comfortable neutral pose, tap Next.", calibrates: true),
            Step(text: "Type freely: tilt to aim, clench to select, Commit to commit, shake to delete."),
        ],
        allowsCommit: true)
}
