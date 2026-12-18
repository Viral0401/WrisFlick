import Foundation

/// Where trace text goes. A file on the watch; memory in tests.
public protocol TraceOutput: AnyObject {
    func append(_ text: String) throws
    func close() throws
}

/// Header fields of a trace (docs/trace-format.md, "Metadata").
public struct TraceMetadata: Sendable, Equatable {
    public var device: String
    public var wrist: String          // "left", "right", "unknown"
    public var crown: String          // "left", "right", "unknown"
    public var description: String
    public var appVersion: String
    public var quaternionConvention: QuaternionConvention

    public init(device: String, wrist: String, crown: String, description: String,
                appVersion: String, quaternionConvention: QuaternionConvention) {
        self.device = device
        self.wrist = wrist
        self.crown = crown
        self.description = description
        self.appVersion = appVersion
        self.quaternionConvention = quaternionConvention
    }
}

/// Writes one trace: header, then rows in delivery order. Not thread-safe:
/// use it from one queue (the motion queue in the app).
public final class TraceWriter {
    public enum UIAction: String, Sendable { case calibrate = "CALIBRATE", tap = "TAP", crown = "CROWN", longPress = "LONG_PRESS" }

    private let output: TraceOutput
    private let convention: QuaternionConvention
    private var buffer = ""
    private let flushThreshold = 64 * 1024
    public private(set) var rowCount = 0

    public init(output: TraceOutput, metadata: TraceMetadata) throws {
        self.output = output
        self.convention = metadata.quaternionConvention
        let header = [
            "# wrisflick-trace v1",
            "# source=watchos",
            "# device=\(Self.cleanMetadata(metadata.device))",
            "# rot_source=CMDeviceMotion/xArbitraryZVertical",
            "# wrist=\(Self.cleanMetadata(metadata.wrist))",
            "# crown=\(Self.cleanMetadata(metadata.crown))",
            "# quaternion_convention=\(metadata.quaternionConvention.rawValue)",
            "# app_version=\(Self.cleanMetadata(metadata.appVersion))",
            "# description=\(Self.cleanMetadata(metadata.description))",
            "t_ns,kind,v0,v1,v2,v3,v4,v5",
        ]
        try output.append(header.joined(separator: "\n") + "\n")
    }

    /// One CMDeviceMotion: a ROT row then an ACC row with the same timestamp
    /// (CoreMotion delivers both together).
    public func write(_ sample: MotionSample) throws {
        let t = TraceConversion.nanoseconds(sample.timestamp)
        let q = TraceConversion.quaternion(sample.attitude, convention)
        let a = TraceConversion.acceleration(sample)
        let f = TraceConversion.format
        try row("\(t),ROT,\(f(q.0)),\(f(q.1)),\(f(q.2)),\(f(q.3)),,")
        try row("\(t),ACC,\(f(a.0)),\(f(a.1)),\(f(a.2)),,,")
    }

    public func write(ui action: UIAction, arg: String = "", at t: Int64) throws {
        try row("\(t),UI,\(action.rawValue),\(Self.clean(arg)),,,,")
    }

    /// Free-text annotation (prompts, marks). Commas and newlines are replaced.
    public func write(note text: String, at t: Int64) throws {
        try row("\(t),NOTE,\(Self.clean(text)),,,,,")
    }

    public func finish() throws {
        try flush()
        try output.close()
    }

    private func row(_ line: String) throws {
        buffer += line
        buffer += "\n"
        rowCount += 1
        if buffer.utf8.count >= flushThreshold { try flush() }
    }

    private func flush() throws {
        guard !buffer.isEmpty else { return }
        try output.append(buffer)
        buffer.removeAll(keepingCapacity: true)
    }

    /// Metadata lines ("# key=value") may contain commas (e.g. "Watch7,5")
    /// but not line breaks.
    static func cleanMetadata(_ s: String) -> String {
        s.replacingOccurrences(of: "\n", with: " ").replacingOccurrences(of: "\r", with: " ")
    }

    /// CSV fields (notes, UI args) must not contain commas or line breaks.
    static func clean(_ s: String) -> String {
        s.replacingOccurrences(of: ",", with: ";")
            .replacingOccurrences(of: "\n", with: " ")
            .replacingOccurrences(of: "\r", with: " ")
    }
}

/// Appends to a file, creating it.
public final class FileTraceOutput: TraceOutput {
    private let handle: FileHandle
    public let url: URL

    public init(url: URL) throws {
        FileManager.default.createFile(atPath: url.path, contents: nil)
        self.handle = try FileHandle(forWritingTo: url)
        self.url = url
    }

    public func append(_ text: String) throws { try handle.write(contentsOf: Data(text.utf8)) }
    public func close() throws { try handle.close() }
}

/// Collects text in memory (tests, previews).
public final class MemoryTraceOutput: TraceOutput {
    public private(set) var text = ""
    public private(set) var closed = false
    public init() {}
    public func append(_ s: String) throws { text += s }
    public func close() throws { closed = true }
}
