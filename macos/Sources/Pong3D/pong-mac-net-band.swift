import Metal
import simd

/// Ruban du filet, au même centre que le choc.
/// Krackhead Productions..
/// Un seul cube. N'altère pas les textures PBR. 120 Hz.

enum KrackheadNetBand {
    static func stamp(into buffer: MTLBuffer, cap: Int, start: Int) -> Int {
        if start >= cap { return 0 }
        let raw = buffer.contents().bindMemory(to: GPUInstance.self, capacity: cap)
        let c = KrackheadNetHit.center
        var m = matrix_identity_float4x4
        m.columns.0 = SIMD4<Float>(KrackheadNetHit.halfX, 0, 0, 0)
        m.columns.1 = SIMD4<Float>(0, (KrackheadNetHit.tapeTop - KrackheadNetHit.tapeBottom) * 0.5, 0, 0)
        m.columns.2 = SIMD4<Float>(0, 0, 0.012, 0)
        m.columns.3 = SIMD4<Float>(c.x, (KrackheadNetHit.tapeBottom + KrackheadNetHit.tapeTop) * 0.5, c.z, 1)
        raw[start] = GPUInstance(
            model: m,
            color: SIMD4<Float>(0.92, 0.93, 0.94, 1),
            extra: SIMD4<Float>(0.35, 3, 0, 0)
        )
        return 1
    }
}
