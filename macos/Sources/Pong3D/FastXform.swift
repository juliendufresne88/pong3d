import simd

/// T * Ry * Rx * Rz * S, identique à `pg_mat4_trs`, sans tableau sur le tas.
@inline(__always)
func pongTRS(_ x: Float, _ y: Float, _ z: Float,
             _ sx: Float, _ sy: Float, _ sz: Float,
             rx: Float = 0, ry: Float = 0, rz: Float = 0) -> float4x4 {
    if rx == 0 && ry == 0 && rz == 0 {
        return float4x4(SIMD4<Float>(sx, 0, 0, 0),
                        SIMD4<Float>(0, sy, 0, 0),
                        SIMD4<Float>(0, 0, sz, 0),
                        SIMD4<Float>(x, y, z, 1))
    }
    if rx == 0 && rz == 0 {
        let c = cos(ry), s = sin(ry)
        return float4x4(SIMD4<Float>(c * sx, 0, -s * sx, 0),
                        SIMD4<Float>(0, sy, 0, 0),
                        SIMD4<Float>(s * sz, 0, c * sz, 0),
                        SIMD4<Float>(x, y, z, 1))
    }
    let cz = cos(rz), szs = sin(rz)
    let cx = cos(rx), sxs = sin(rx)
    let cy = cos(ry), sys = sin(ry)
    func rxv(_ v: SIMD3<Float>) -> SIMD3<Float> {
        SIMD3<Float>(v.x, cx * v.y - sxs * v.z, sxs * v.y + cx * v.z)
    }
    func ryv(_ v: SIMD3<Float>) -> SIMD3<Float> {
        SIMD3<Float>(cy * v.x + sys * v.z, v.y, -sys * v.x + cy * v.z)
    }
    let c0 = ryv(rxv(SIMD3<Float>(cz, szs, 0))) * sx
    let c1 = ryv(rxv(SIMD3<Float>(-szs, cz, 0))) * sy
    let c2 = ryv(rxv(SIMD3<Float>(0, 0, 1))) * sz
    return float4x4(SIMD4<Float>(c0, 0), SIMD4<Float>(c1, 0), SIMD4<Float>(c2, 0), SIMD4<Float>(x, y, z, 1))
}
