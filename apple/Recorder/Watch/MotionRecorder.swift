import CoreMotion
import Foundation
import Observation
import TraceKit
import WatchKit

/// Owns one trace file. Every write happens on `queue`: CoreMotion delivers
/// samples on it, and UI actions hop onto it, so rows land in true delivery
/// order without locks.
final class RecordingSink: @unchecked Sendable {
    let queue = DispatchQueue(label: "io.github.viral0401.wrisflick.recorder.writer")
    let url: URL
    private let writer: TraceWriter  // only touched on `queue`
    private var failed = false       // only touched on `queue`

    init(url: URL, metadata: TraceMetadata) throws {
        self.url = url
        self.writer = try TraceWriter(output: try FileTraceOutput(url: url), metadata: metadata)
    }

    /// The CoreMotion handler. It is built here, in a class that isn't tied to
    /// the main actor, on purpose: a closure created inside a @MainActor
    /// method inherits main-actor isolation in Swift 6, and when CoreMotion
    /// calls it on this background queue the runtime's isolation check traps
    /// (EXC_BREAKPOINT). This closure has no isolation and runs on `queue`.
    func motionHandler() -> CMDeviceMotionHandler {
        return { [self] data, _ in
            guard let d = data else { return }
            dispatchPrecondition(condition: .onQueue(queue))
            run {
                try $0.write(MotionSample(
                    timestamp: d.timestamp,
                    attitude: Quaternion(x: d.attitude.quaternion.x, y: d.attitude.quaternion.y,
                                         z: d.attitude.quaternion.z, w: d.attitude.quaternion.w),
                    gravity: Vector3(x: d.gravity.x, y: d.gravity.y, z: d.gravity.z),
                    userAcceleration: Vector3(x: d.userAcceleration.x, y: d.userAcceleration.y,
                                              z: d.userAcceleration.z)))
            }
        }
    }

    func note(_ text: String, at t: Int64) { queue.async { self.run { try $0.write(note: text, at: t) } } }

    func ui(_ action: TraceWriter.UIAction, at t: Int64) { queue.async { self.run { try $0.write(ui: action, at: t) } } }

    /// Flushes and closes; reports whether every write succeeded.
    func finish(_ done: @escaping @Sendable (Bool, Int) -> Void) {
        queue.async {
            self.run { try $0.finish() }
            done(!self.failed, self.writer.rowCount)
        }
    }

    private func run(_ body: (TraceWriter) throws -> Void) {
        guard !failed else { return }
        do { try body(writer) } catch { failed = true }
    }
}

/// Seconds since boot as nanoseconds: the same clock as CMLogItem.timestamp,
/// so UI rows and sensor rows share a timeline.
func uptimeNanoseconds() -> Int64 { TraceConversion.nanoseconds(ProcessInfo.processInfo.systemUptime) }

@MainActor @Observable
final class MotionRecorder {
    enum Status: Equatable {
        case idle
        case recording
        case saving
        case failed(String)
    }

    private(set) var status: Status = .idle
    private(set) var protocolInUse: RecordingProtocol?
    private(set) var stepIndex = 0
    private(set) var startedAt: Date?
    private(set) var lastSavedRows = 0

    /// Which CoreMotion quaternion convention to write. Confirmed on an Apple
    /// Watch Ultra 2 with the orientation-check recording and tools/tracecheck:
    /// as written, "up" matches gravity within 0.34 deg (conjugate: 15.5 deg).
    static let quaternionConvention: QuaternionConvention = .asIs

    private let motion = CMMotionManager()
    private let runtime = RuntimeSession()
    private var sink: RecordingSink?
    private let onSaved: @MainActor (URL) -> Void

    init(onSaved: @escaping @MainActor (URL) -> Void) { self.onSaved = onSaved }

    var currentStep: Step? {
        guard let p = protocolInUse, stepIndex < p.steps.count else { return nil }
        return p.steps[stepIndex]
    }

    var isLastStep: Bool { protocolInUse.map { stepIndex >= $0.steps.count - 1 } ?? true }

    func start(_ p: RecordingProtocol) {
        guard status != .recording else { return }
        guard motion.isDeviceMotionAvailable else {
            status = .failed("Device motion isn't available (the simulator has no motion sensors).")
            return
        }
        do {
            let url = try Self.newTraceURL(protocolID: p.id)
            let device = WKInterfaceDevice.current()
            let meta = TraceMetadata(
                device: Self.machineIdentifier(),
                wrist: device.wristLocation == .left ? "left" : "right",
                crown: device.crownOrientation == .left ? "left" : "right",
                description: p.title,
                appVersion: Bundle.main.object(forInfoDictionaryKey: "CFBundleVersion") as? String ?? "dev",
                quaternionConvention: Self.quaternionConvention)
            let sink = try RecordingSink(url: url, metadata: meta)
            self.sink = sink

            let queue = OperationQueue()
            queue.maxConcurrentOperationCount = 1
            queue.underlyingQueue = sink.queue
            motion.deviceMotionUpdateInterval = 1.0 / 100.0
            // The handler must not be a closure written here (see motionHandler()).
            motion.startDeviceMotionUpdates(using: .xArbitraryZVertical, to: queue,
                                            withHandler: sink.motionHandler())
            runtime.start()
            protocolInUse = p
            stepIndex = 0
            startedAt = Date()
            status = .recording
            sink.note("step: \(p.steps[0].text)", at: uptimeNanoseconds())
        } catch {
            status = .failed("Couldn't create the trace file: \(error.localizedDescription)")
        }
    }

    /// Advance to the next prompt (writing CALIBRATE first if this step calibrates).
    func next() {
        guard status == .recording, let p = protocolInUse, let sink else { return }
        let now = uptimeNanoseconds()
        if p.steps[stepIndex].calibrates { sink.ui(.calibrate, at: now) }
        guard stepIndex + 1 < p.steps.count else { return }
        stepIndex += 1
        sink.note("step: \(p.steps[stepIndex].text)", at: now)
    }

    func mark() { sink?.note("mark", at: uptimeNanoseconds()) }

    func commit() { sink?.ui(.tap, at: uptimeNanoseconds()) }

    func stop() {
        guard status == .recording, let sink else { return }
        motion.stopDeviceMotionUpdates()
        runtime.stop()
        status = .saving
        sink.finish { ok, rows in
            Task { @MainActor in
                self.sink = nil
                self.protocolInUse = nil
                self.lastSavedRows = rows
                if ok {
                    self.status = .idle
                    self.onSaved(sink.url)
                } else {
                    self.status = .failed("Writing the trace failed (storage full?).")
                }
            }
        }
    }

    func dismissError() { if case .failed = status { status = .idle } }

    // MARK: - Helpers

    static func tracesFolder() throws -> URL {
        let docs = try FileManager.default.url(for: .documentDirectory, in: .userDomainMask,
                                               appropriateFor: nil, create: true)
        let folder = docs.appendingPathComponent("Traces", isDirectory: true)
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }

    /// e.g. watchos-gestures-20261213-101500.trace.csv (local time; the date
    /// is only in the file name, never in the trace metadata).
    static func newTraceURL(protocolID: String) throws -> URL {
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "yyyyMMdd-HHmmss"
        return try tracesFolder().appendingPathComponent("watchos-\(protocolID)-\(f.string(from: Date())).trace.csv")
    }

    /// Hardware model, e.g. "Watch7,1".
    static func machineIdentifier() -> String {
        var info = utsname()
        uname(&info)
        return withUnsafeBytes(of: &info.machine) { raw in
            String(decoding: raw.prefix { $0 != 0 }, as: UTF8.self)
        }
    }
}

/// Keeps the app (and motion updates) running while the wrist is lowered.
final class RuntimeSession: NSObject, WKExtendedRuntimeSessionDelegate {
    private var session: WKExtendedRuntimeSession?

    @MainActor func start() {
        let s = WKExtendedRuntimeSession()
        s.delegate = self
        s.start()
        session = s
    }

    @MainActor func stop() {
        session?.invalidate()
        session = nil
    }

    func extendedRuntimeSessionDidStart(_ session: WKExtendedRuntimeSession) {}
    func extendedRuntimeSessionWillExpire(_ session: WKExtendedRuntimeSession) {}
    func extendedRuntimeSession(_ session: WKExtendedRuntimeSession,
                                didInvalidateWith reason: WKExtendedRuntimeSessionInvalidationReason,
                                error: Error?) {}
}
