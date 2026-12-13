import Foundation

public enum TraceFileName {
    /// A safe file name for a received trace: only letters, digits, '-', '_'
    /// and '.', no path components, always ending in ".trace.csv". The name
    /// arrives in transfer metadata, so it is never trusted as a path.
    public static func sanitized(_ raw: String) -> String {
        var base = (raw as NSString).lastPathComponent
        if base.hasSuffix(".trace.csv") { base.removeLast(".trace.csv".count) }
        let allowed = Set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")
        var cleaned = String(base.map { allowed.contains($0) ? $0 : "_" })
        while cleaned.hasPrefix(".") { cleaned.removeFirst() }
        if cleaned.isEmpty { cleaned = "trace" }
        return String(cleaned.prefix(120)) + ".trace.csv"
    }
}
