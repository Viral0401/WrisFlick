// swift-tools-version: 6.0
// TraceKit: converts CoreMotion-style samples to WrisFlick trace format v1
// (docs/trace-format.md). No CoreMotion import, so it builds and tests on macOS.
import PackageDescription

let package = Package(
    name: "TraceKit",
    platforms: [.watchOS(.v10), .iOS(.v17), .macOS(.v14)],
    products: [.library(name: "TraceKit", targets: ["TraceKit"])],
    targets: [
        .target(name: "TraceKit"),
        .testTarget(name: "TraceKitTests", dependencies: ["TraceKit"]),
    ]
)
