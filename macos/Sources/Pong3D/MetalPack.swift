import Foundation
import Metal

/// Charge `Contents/Resources/default.metallib` quand `macos/build.sh` a pu le
/// compiler (`xcrun metal`). Si le fichier manque, ou s'il ne contient pas les
/// fonctions demandées, on recompile la source : même chemin qu'avant le paquet.
enum MetalPack {
    nonisolated(unsafe) private static var cached: MTLLibrary?
    nonisolated(unsafe) private static var tried = false

    static func library(device: MTLDevice, source: String, needs: [String], options: MTLCompileOptions?) throws -> MTLLibrary {
        if let lib = precompiled(device), needs.allSatisfy({ lib.makeFunction(name: $0) != nil }) {
            return lib
        }
        return try device.makeLibrary(source: source, options: options ?? KrackheadM5Ceiling.compileOptions())
    }

    private static func precompiled(_ device: MTLDevice) -> MTLLibrary? {
        if tried { return cached }
        tried = true
        guard let url = Bundle.main.url(forResource: "default", withExtension: "metallib") else { return nil }
        cached = try? device.makeLibrary(URL: url)
        return cached
    }
}
