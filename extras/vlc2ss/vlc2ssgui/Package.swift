// swift-tools-version: 5.9

import PackageDescription

let package = Package(
    name: "VLC2SSGUI",
    platforms: [
        .macOS(.v13)
    ],
    products: [
        .library(name: "VLC2SSGUICore", targets: ["VLC2SSGUICore"]),
        .executable(name: "VLC2SSGUI", targets: ["VLC2SSGUIApp"])
    ],
    targets: [
        .target(
            name: "VLC2SSTelemetryBridge",
            path: "Sources/VLC2SSTelemetryBridge",
            publicHeadersPath: "include"
        ),
        .target(
            name: "VLC2SSGUICore",
            dependencies: ["VLC2SSTelemetryBridge"],
            path: "Sources/VLC2SSGUICore"
        ),
        .executableTarget(
            name: "VLC2SSGUIApp",
            dependencies: ["VLC2SSGUICore"],
            path: "Sources/VLC2SSGUIApp"
        ),
        .testTarget(
            name: "VLC2SSGUICoreTests",
            dependencies: ["VLC2SSGUICore", "VLC2SSTelemetryBridge"],
            path: "Tests/VLC2SSGUICoreTests"
        )
    ]
)
