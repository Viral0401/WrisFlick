import Foundation
import Observation
import TraceKit
import WatchConnectivity

/// Receives traces from the watch and keeps them in Documents/Traces, which
/// also shows up in the Files app and in Finder when the phone is connected.
@MainActor @Observable
final class TraceInbox: NSObject, WCSessionDelegate {
    struct Trace: Identifiable, Hashable {
        let url: URL
        let bytes: Int
        let received: Date
        var id: URL { url }
        var name: String { url.lastPathComponent }
    }

    private(set) var traces: [Trace] = []
    private(set) var watchStatus = "Connecting to Apple Watch…"

    override init() {
        super.init()
        reload()
        guard WCSession.isSupported() else { watchStatus = "WatchConnectivity unavailable"; return }
        WCSession.default.delegate = self
        WCSession.default.activate()
    }

    nonisolated static func folder() -> URL {
        let docs = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
        let folder = docs.appendingPathComponent("Traces", isDirectory: true)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder
    }

    func reload() {
        let keys: [URLResourceKey] = [.fileSizeKey, .creationDateKey]
        let urls = (try? FileManager.default.contentsOfDirectory(at: Self.folder(), includingPropertiesForKeys: keys)) ?? []
        traces = urls.filter { $0.lastPathComponent.hasSuffix(".trace.csv") }.map { url in
            let v = try? url.resourceValues(forKeys: Set(keys))
            return Trace(url: url, bytes: v?.fileSize ?? 0, received: v?.creationDate ?? .distantPast)
        }.sorted { $0.received > $1.received }
    }

    func delete(_ trace: Trace) {
        try? FileManager.default.removeItem(at: trace.url)
        reload()
    }

    private func updateStatus(_ session: WCSession) {
        if !session.isPaired {
            watchStatus = "No Apple Watch paired"
        } else if !session.isWatchAppInstalled {
            watchStatus = "Install WF Recorder on the watch (Watch app → My Watch)"
        } else {
            watchStatus = "Apple Watch connected"
        }
    }

    // MARK: WCSessionDelegate (called on a background queue)

    /// The received file is deleted when this returns, so it is moved now.
    nonisolated func session(_ session: WCSession, didReceive file: WCSessionFile) {
        let name = TraceFileName.sanitized(file.metadata?["name"] as? String ?? file.fileURL.lastPathComponent)
        var dest = Self.folder().appendingPathComponent(name)
        var n = 1
        while FileManager.default.fileExists(atPath: dest.path) {  // never overwrite a trace
            n += 1
            dest = Self.folder().appendingPathComponent(
                name.replacingOccurrences(of: ".trace.csv", with: "-\(n).trace.csv"))
        }
        try? FileManager.default.moveItem(at: file.fileURL, to: dest)
        Task { @MainActor in self.reload() }
    }

    nonisolated func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState,
                             error: Error?) {
        let message = error?.localizedDescription
        Task { @MainActor in
            if let message { self.watchStatus = message } else { self.updateStatus(WCSession.default) }
        }
    }

    nonisolated func sessionWatchStateDidChange(_ session: WCSession) {
        Task { @MainActor in self.updateStatus(WCSession.default) }
    }

    nonisolated func sessionDidBecomeInactive(_ session: WCSession) {}

    /// Happens when the user switches watches; reactivate for the new one.
    nonisolated func sessionDidDeactivate(_ session: WCSession) { WCSession.default.activate() }
}
