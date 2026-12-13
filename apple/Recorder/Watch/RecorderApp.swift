import SwiftUI
import TraceKit

@main
struct RecorderApp: App {
    @State private var uploader = TraceUploader()
    @State private var recorder: MotionRecorder?

    var body: some Scene {
        WindowGroup {
            if let recorder {
                RecorderView(recorder: recorder, uploader: uploader)
            } else {
                ProgressView().onAppear {
                    let uploader = self.uploader
                    recorder = MotionRecorder(onSaved: { url in uploader.send(url) })
                }
            }
        }
    }
}

struct RecorderView: View {
    let recorder: MotionRecorder
    let uploader: TraceUploader

    var body: some View {
        switch recorder.status {
        case .idle:
            ProtocolPicker(recorder: recorder, uploader: uploader)
        case .recording:
            RecordingView(recorder: recorder)
        case .saving:
            ProgressView("Saving…")
        case .failed(let message):
            ScrollView {
                VStack(spacing: 8) {
                    Text(message).font(.footnote)
                    Button("OK") { recorder.dismissError() }
                }
            }
        }
    }
}

struct ProtocolPicker: View {
    let recorder: MotionRecorder
    let uploader: TraceUploader

    var body: some View {
        List {
            Section {
                ForEach(RecordingProtocol.all) { p in
                    Button(p.title) { recorder.start(p) }
                }
            } header: {
                Text("Record")
            } footer: {
                VStack(alignment: .leading) {
                    if uploader.pending > 0 { Text("Sending \(uploader.pending) trace(s) to iPhone…") }
                    if recorder.lastSavedRows > 0 { Text("Last trace: \(recorder.lastSavedRows) rows") }
                    if let e = uploader.lastError { Text(e).foregroundStyle(.red) }
                }
            }
        }
    }
}

struct RecordingView: View {
    let recorder: MotionRecorder

    var body: some View {
        ScrollView {
            VStack(spacing: 6) {
                if let started = recorder.startedAt {
                    Text(started, style: .timer).font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                }
                Text(recorder.currentStep?.text ?? "")
                    .font(.headline)
                    .multilineTextAlignment(.center)
                    .frame(maxWidth: .infinity)
                if !recorder.isLastStep {
                    Button(recorder.currentStep?.calibrates == true ? "Calibrate" : "Next") { recorder.next() }
                        .buttonStyle(.borderedProminent)
                }
                if recorder.protocolInUse?.allowsCommit == true {
                    Button("Commit") { recorder.commit() }
                }
                HStack {
                    Button("Mark") { recorder.mark() }
                    Button("Stop", role: .destructive) { recorder.stop() }
                }
            }
        }
    }
}
