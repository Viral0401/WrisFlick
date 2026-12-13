import Foundation
import Observation
import WatchConnectivity

/// Sends finished traces to the iPhone with WatchConnectivity.
/// `transferFile` queues the transfer and retries in the background, so a
/// trace survives the app closing or the phone being briefly out of range.
/// The watch's copy is deleted only after the phone has it.
@MainActor @Observable
final class TraceUploader: NSObject, WCSessionDelegate {
    private(set) var pending = 0
    private(set) var lastError: String?

    override init() {
        super.init()
        guard WCSession.isSupported() else { return }
        WCSession.default.delegate = self
        WCSession.default.activate()
    }

    func send(_ url: URL) {
        guard WCSession.isSupported() else { lastError = "WatchConnectivity unavailable"; return }
        WCSession.default.transferFile(url, metadata: ["name": url.lastPathComponent])
        refresh()
    }

    private func refresh() {
        pending = WCSession.isSupported() ? WCSession.default.outstandingFileTransfers.count : 0
    }

    nonisolated func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState,
                             error: Error?) {
        let message = error?.localizedDescription
        Task { @MainActor in
            self.lastError = message
            self.refresh()
        }
    }

    nonisolated func session(_ session: WCSession, didFinish fileTransfer: WCSessionFileTransfer, error: Error?) {
        let url = fileTransfer.file.fileURL
        let message = error?.localizedDescription
        if message == nil { try? FileManager.default.removeItem(at: url) }
        Task { @MainActor in
            self.lastError = message
            self.refresh()
        }
    }
}
