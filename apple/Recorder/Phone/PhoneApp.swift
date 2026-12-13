import SwiftUI

@main
struct PhoneApp: App {
    @State private var inbox = TraceInbox()

    var body: some Scene {
        WindowGroup {
            TraceListView(inbox: inbox)
        }
    }
}

struct TraceListView: View {
    let inbox: TraceInbox

    var body: some View {
        NavigationStack {
            List {
                Section {
                    Label(inbox.watchStatus, systemImage: "applewatch")
                        .font(.footnote)
                }
                Section("Traces from Apple Watch") {
                    if inbox.traces.isEmpty {
                        Text("Record on the watch; finished traces appear here.")
                            .foregroundStyle(.secondary)
                    }
                    ForEach(inbox.traces) { trace in
                        HStack {
                            VStack(alignment: .leading) {
                                Text(trace.name).font(.footnote.monospaced())
                                Text("\(ByteCountFormatter.string(fromByteCount: Int64(trace.bytes), countStyle: .file)) · \(trace.received.formatted(date: .abbreviated, time: .shortened))")
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                            Spacer()
                            // AirDrop to the Mac, Files, Mail...
                            ShareLink(item: trace.url) { Image(systemName: "square.and.arrow.up") }
                        }
                    }
                    .onDelete { offsets in offsets.map { inbox.traces[$0] }.forEach(inbox.delete) }
                }
            }
            .navigationTitle("WF Recorder")
            .refreshable { inbox.reload() }
        }
    }
}
