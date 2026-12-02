import Foundation
import simd

/// Bouchon minimal : le binaire de test n'inclut pas Renderer.swift.
struct GPUInstance {
    var model = float4x4(1)
    var color = SIMD4<Float>(repeating: 0)
    var extra = SIMD4<Float>(repeating: 0)
}

@main
struct CameraCorridorTest {
    static func main() {
        let fail = CameraCorridor.runSelfTest()
        if fail.isEmpty {
            fputs("test-camera-corridor : OK (11 assertions)\n", stdout)
            exit(0)
        }
        fputs("test-camera-corridor : ÉCHEC : \(fail.joined(separator: ", "))\n", stderr)
        exit(1)
    }
}
