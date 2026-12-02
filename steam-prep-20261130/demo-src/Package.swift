// swift-tools-version:6.0
import PackageDescription

let package = Package(
    name: "Pong3D",
    platforms: [.macOS(.v13)],
    products: [
        .executable(name: "Pong3D", targets: ["Pong3D"])
    ],
    targets: [
        .target(
            name: "CPong3D",
            path: "core",
            exclude: ["tests", "Makefile", "backup", "build"],
            sources: ["src"],
            publicHeadersPath: "include",
            cSettings: [
                .headerSearchPath("include"),
                .define("PONG3D_DEMO", to: "1"),
            ]
        ),
        .executableTarget(
            name: "Pong3D",
            dependencies: ["CPong3D"],
            path: "macos/Sources/Pong3D",
            linkerSettings: [
                .linkedFramework("Metal"),
                .linkedFramework("MetalKit"),
                .linkedFramework("Cocoa"),
                .linkedFramework("AVFoundation"),
                .linkedFramework("AudioToolbox"),
                .linkedFramework("QuartzCore"),
                .linkedFramework("GameController"),
                .linkedFramework("Network"),
            ]
        ),
    ],
    cLanguageStandard: .c11
)
