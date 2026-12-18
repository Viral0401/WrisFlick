import Foundation
import XCTest
@testable import TraceKit

final class ConversionTests: XCTestCase {
    private func sample(t: Double = 1, q: Quaternion = .init(x: 0, y: 0, z: 0, w: 1),
                        gravity: Vector3, user: Vector3 = .init(x: 0, y: 0, z: 0)) -> MotionSample {
        MotionSample(timestamp: t, attitude: q, gravity: gravity, userAcceleration: user)
    }

    // CoreMotion: face-up at rest reads gravity z = -1 g. Trace (Android sign):
    // +9.80665 m/s^2 on z.
    func testFaceUpAtRestIsPlusOneGOnZ() {
        let a = TraceConversion.acceleration(sample(gravity: .init(x: 0, y: 0, z: -1)))
        XCTAssertEqual(a.0, 0)
        XCTAssertEqual(a.1, 0)
        XCTAssertEqual(a.2, Float(9.80665))
    }

    func testUserAccelerationAddsToGravityAndFlipsSign() {
        let a = TraceConversion.acceleration(sample(gravity: .init(x: 0.5, y: 0, z: -0.5),
                                                    user: .init(x: 0.1, y: -0.2, z: 0)))
        XCTAssertEqual(a.0, Float(-0.6 * 9.80665), accuracy: 1e-5)
        XCTAssertEqual(a.1, Float(0.2 * 9.80665), accuracy: 1e-5)
        XCTAssertEqual(a.2, Float(0.5 * 9.80665), accuracy: 1e-5)
    }

    func testTimestampsRoundToNearestNanosecond() {
        XCTAssertEqual(TraceConversion.nanoseconds(1.0), 1_000_000_000)
        XCTAssertEqual(TraceConversion.nanoseconds(0.0000000016), 2)
        // A typical uptime: Double still resolves well under 1 microsecond.
        XCTAssertEqual(TraceConversion.nanoseconds(123_456.010_000), 123_456_010_000_000)
    }

    func testQuaternionIsScalarLastWithNonNegativeW() {
        let q = TraceConversion.quaternion(.init(x: 0.1, y: 0.2, z: 0.3, w: -0.9), .asIs)
        XCTAssertEqual(q.0, -0.1, accuracy: 1e-7)
        XCTAssertEqual(q.1, -0.2, accuracy: 1e-7)
        XCTAssertEqual(q.2, -0.3, accuracy: 1e-7)
        XCTAssertEqual(q.3, 0.9, accuracy: 1e-7)
    }

    func testConjugateNegatesTheVectorPart() {
        let q = TraceConversion.quaternion(.init(x: 0.1, y: 0.2, z: 0.3, w: 0.9), .conjugated)
        XCTAssertEqual(q.0, -0.1, accuracy: 1e-7)
        XCTAssertEqual(q.3, 0.9, accuracy: 1e-7)
    }

    // Nine significant digits round-trip every float32 (the spec's rule).
    func testFormatRoundTripsFloat32Exactly() {
        for v: Float in [9.80665, 0.1, -1e-7, 123.456, .pi, 1.68676763e-06] {
            XCTAssertEqual(Float(TraceConversion.format(v)), v)
        }
        XCTAssertEqual(TraceConversion.format(-0.0), "0")
        XCTAssertEqual(TraceConversion.format(9.80665), "9.80665016")
    }
}

final class WriterTests: XCTestCase {
    private let meta = TraceMetadata(device: "Watch7,1", wrist: "left", crown: "right",
                                     description: "unit, test", appVersion: "abc123",
                                     quaternionConvention: .asIs)

    func testHeaderFollowsTheSpec() throws {
        let out = MemoryTraceOutput()
        let w = try TraceWriter(output: out, metadata: meta)
        try w.finish()
        let lines = out.text.split(separator: "\n").map(String.init)
        XCTAssertEqual(lines.first, "# wrisflick-trace v1")
        XCTAssertTrue(lines.contains("# source=watchos"))
        XCTAssertTrue(lines.contains("# rot_source=CMDeviceMotion/xArbitraryZVertical"))
        XCTAssertTrue(lines.contains("# quaternion_convention=as_is"))
        XCTAssertTrue(lines.contains("# device=Watch7,1"))         // commas are fine in metadata
        XCTAssertTrue(lines.contains("# description=unit, test"))
        XCTAssertEqual(lines.last, "t_ns,kind,v0,v1,v2,v3,v4,v5")
        XCTAssertTrue(out.closed)
    }

    func testEachMotionSampleIsARotRowThenAnAccRow() throws {
        let out = MemoryTraceOutput()
        let w = try TraceWriter(output: out, metadata: meta)
        try w.write(MotionSample(timestamp: 2.5, attitude: .init(x: 0, y: 0, z: 0, w: 1),
                                 gravity: .init(x: 0, y: 0, z: -1), userAcceleration: .init(x: 0, y: 0, z: 0)))
        try w.write(ui: .calibrate, at: 2_600_000_000)
        try w.write(note: "prompt: tilt up, then back", at: 2_700_000_000)
        try w.finish()
        let rows = out.text.split(separator: "\n").map(String.init).filter { $0.first?.isNumber == true }
        XCTAssertEqual(rows, [
            "2500000000,ROT,0,0,0,1,,",
            "2500000000,ACC,0,0,9.80665016,,,",
            "2600000000,UI,CALIBRATE,,,,,",
            "2700000000,NOTE,prompt: tilt up; then back,,,,,",
        ])
        for r in rows { XCTAssertEqual(r.split(separator: ",", omittingEmptySubsequences: false).count, 8) }
        XCTAssertEqual(w.rowCount, 4)
    }

    func testLargeRecordingsAreFlushedInChunks() throws {
        let out = MemoryTraceOutput()
        let w = try TraceWriter(output: out, metadata: meta)
        let s = MotionSample(timestamp: 1, attitude: .init(x: 0, y: 0, z: 0, w: 1),
                             gravity: .init(x: 0, y: 0, z: -1), userAcceleration: .init(x: 0, y: 0, z: 0))
        for _ in 0..<3000 { try w.write(s) }
        XCTAssertGreaterThan(out.text.utf8.count, 64 * 1024)  // flushed before finish
        try w.finish()
        XCTAssertEqual(out.text.split(separator: "\n").count, 10 + 6000)
    }

    func testFileOutputWritesTheSameText() throws {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent("tk-\(UUID()).trace.csv")
        defer { try? FileManager.default.removeItem(at: url) }
        let mem = MemoryTraceOutput()
        for out in [try FileTraceOutput(url: url) as TraceOutput, mem] {
            let w = try TraceWriter(output: out, metadata: meta)
            try w.write(note: "x", at: 1)
            try w.finish()
        }
        XCTAssertEqual(try String(contentsOf: url, encoding: .utf8), mem.text)
    }
}

final class FileNameTests: XCTestCase {
    func testNormalNameIsKept() {
        XCTAssertEqual(TraceFileName.sanitized("watchos-gestures-20261213-101500.trace.csv"),
                       "watchos-gestures-20261213-101500.trace.csv")
    }

    func testPathComponentsAreStripped() {
        XCTAssertEqual(TraceFileName.sanitized("../../Library/evil.trace.csv"), "evil.trace.csv")
        XCTAssertEqual(TraceFileName.sanitized("/etc/passwd"), "passwd.trace.csv")
    }

    func testOddCharactersAndHiddenNamesAreNeutralised() {
        XCTAssertEqual(TraceFileName.sanitized("a b,c;d.trace.csv"), "a_b_c_d.trace.csv")
        XCTAssertEqual(TraceFileName.sanitized("..hidden"), "hidden.trace.csv")
        XCTAssertEqual(TraceFileName.sanitized(""), "trace.trace.csv")
    }
}

final class CueScriptTests: XCTestCase {
    private let cues = CueScript.calibrationSession()

    func testSessionHasTheAdvertisedGestureCounts() {
        func count(_ k: Cue.Kind) -> Int { cues.filter { $0.kind == k }.count }
        XCTAssertEqual(count(.clench), 10)
        XCTAssertEqual(count(.shake), 6)
        XCTAssertEqual(count(.tiltUp) + count(.tiltRight) + count(.tiltDown) + count(.tiltLeft), 4)
        XCTAssertEqual(count(.move), 1)
        XCTAssertEqual(count(.still), 1)
    }

    func testEveryGestureIsFollowedByARest() {
        for (i, cue) in cues.enumerated() where [.clench, .shake].contains(cue.kind) {
            XCTAssertEqual(cues[i + 1].kind, .rest, "cue \(i) \(cue.kind)")
        }
    }

    func testNotesAreUniqueAndMachineReadable() {
        let notes = cues.filter { !$0.isRest }.flatMap { [$0.startNote, $0.endNote] }
        XCTAssertEqual(Set(notes).count, notes.count)
        XCTAssertEqual(cues.first { $0.kind == .clench }?.startNote, "cue_start:clench:1")
        XCTAssertEqual(cues.last { $0.kind == .shake }?.endNote, "cue_end:shake:6")
        for n in notes { XCTAssertFalse(n.contains(",")) }  // NOTE text can't contain commas
    }

    func testSessionTakesAboutTwoAndAHalfMinutes() {
        let total = CueScript.totalSeconds(cues)
        XCTAssertGreaterThan(total, 120)
        XCTAssertLessThan(total, 180)
    }
}

final class CueOrderTests: XCTestCase {
    // The session rules ignore a clench until a group has been aimed at, so
    // the tilts must come before the first clench (guided_ultra2_1 had them
    // after, and every cued clench was dropped at session level).
    func testTiltsComeBeforeTheFirstClench() {
        let cues = CueScript.calibrationSession()
        let firstClench = cues.firstIndex { $0.kind == .clench }!
        let tilts: [Cue.Kind] = [.tiltUp, .tiltRight, .tiltDown, .tiltLeft]
        let lastTilt = cues.lastIndex { tilts.contains($0.kind) }!
        XCTAssertLessThan(lastTilt, firstClench)
    }
}
