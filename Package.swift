// swift-tools-version:6.0
import PackageDescription

let package = Package(
    name: "Pong3D",
    platforms: [.macOS(.v15)],
    products: [
        .executable(name: "Pong3D", targets: ["Pong3D"])
    ],
    targets: [
        .target(
            name: "CPong3D",
            path: "core",
            /* physx_ball.cpp : le Mac n'a pas PhysX. Hors PG_HAS_PHYSX ce fichier
               redéfinit pg_physx_* déjà fournis par physics.c, d'où des symboles en double. */
            exclude: ["tests", "Makefile", "backup", "build", "src/lb_countries.inc", "src/physx_ball.cpp", "CMakeLists.txt", "tools"],
            sources: ["src"],
            publicHeadersPath: "include",
            cSettings: [
                .headerSearchPath("include"),
                /* Release Apple Silicon : cœur C en -O3, ciblé M4+ (M5 Max compatible). */
                .unsafeFlags(["-O3", "-mcpu=apple-m4"], .when(configuration: .release))
            ],
            linkerSettings: [
                .linkedLibrary("z")
            ]
        ),
        .target(
            name: "MacInput",
            path: "macos/Sources/MacInput"
        ),
        .target(
            name: "BundleMigration",
            path: "macos/Sources/BundleMigration"
        ),
        .executableTarget(
            name: "Pong3D",
            dependencies: ["CPong3D", "MacInput", "BundleMigration"],
            path: "macos/Sources/Pong3D",
            swiftSettings: [
                .unsafeFlags(["-O", "-wmo"], .when(configuration: .release))
            ],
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
        .testTarget(
            name: "MacInputTests",
            dependencies: ["MacInput"],
            path: "macos/Tests/MacInputTests"
        ),
        .testTarget(
            name: "BundleMigrationTests",
            dependencies: ["BundleMigration"],
            path: "macos/Tests/BundleMigrationTests"
        ),
    ],
    cLanguageStandard: .c11
)
