import Metal
import simd

// Krackhead Productions. Pong 3D Mac, M5 Max, Metal 4.
// 40 coeurs GPU, 3456×2234, 120 Hz, 128 Go. Un seul draw instancié.
// Plafond Hard as Fuck : 160 × 64 × 2 gradins, LOD par rangée, pic local sur la balle.
//
// let n = CrowdByCountry.stamp(into: instances, cap: cap,
//     ball: SIMD3(bv.ball.0, bv.ball.1, bv.ball.2),
//     time: bv.time_sec, scorePulse: fx.flash)
// draw cube, instanceCount = n, pipeline lit.

enum CrowdByCountry {
    static let tempo = "Hard as Fuck"
    static let seatsX = 160
    static let seatsY = 64
    static let banks = 2
    /// Instances visées (~90k). Le tampon `cap` de MetalRenderer doit suivre (voir requiredCap).
    static var requiredCap: Int {
        seatsX * seatsY * banks * 4 + 4096
    }

    struct Nation {
        var code: String
        var cloth: SIMD3<Float>
        var trim: SIMD3<Float>
    }

    static let nations: [Nation] = [
        Nation(code: "CAN", cloth: SIMD3(0.75, 0.08, 0.10), trim: SIMD3(0.96, 0.96, 0.96)),
        Nation(code: "USA", cloth: SIMD3(0.10, 0.22, 0.62), trim: SIMD3(0.85, 0.12, 0.16)),
        Nation(code: "JPN", cloth: SIMD3(0.72, 0.05, 0.12), trim: SIMD3(0.96, 0.96, 0.96)),
        Nation(code: "BRA", cloth: SIMD3(0.05, 0.45, 0.18), trim: SIMD3(0.95, 0.82, 0.10)),
        Nation(code: "FRA", cloth: SIMD3(0.05, 0.20, 0.55), trim: SIMD3(0.85, 0.10, 0.18)),
        Nation(code: "SEN", cloth: SIMD3(0.05, 0.45, 0.22), trim: SIMD3(0.95, 0.78, 0.10)),
        Nation(code: "KOR", cloth: SIMD3(0.10, 0.28, 0.62), trim: SIMD3(0.90, 0.15, 0.18)),
        Nation(code: "MEX", cloth: SIMD3(0.05, 0.45, 0.22), trim: SIMD3(0.85, 0.12, 0.14)),
        Nation(code: "SWE", cloth: SIMD3(0.15, 0.35, 0.70), trim: SIMD3(0.95, 0.82, 0.15)),
        Nation(code: "NGA", cloth: SIMD3(0.10, 0.45, 0.18), trim: SIMD3(0.96, 0.96, 0.96)),
        Nation(code: "ARG", cloth: SIMD3(0.45, 0.70, 0.90), trim: SIMD3(0.96, 0.96, 0.96)),
        Nation(code: "CMR", cloth: SIMD3(0.10, 0.42, 0.16), trim: SIMD3(0.85, 0.12, 0.12)),
        Nation(code: "GER", cloth: SIMD3(0.15, 0.15, 0.16), trim: SIMD3(0.90, 0.75, 0.10)),
        Nation(code: "ITA", cloth: SIMD3(0.10, 0.42, 0.22), trim: SIMD3(0.95, 0.95, 0.95)),
        Nation(code: "AUS", cloth: SIMD3(0.15, 0.32, 0.62), trim: SIMD3(0.95, 0.78, 0.12)),
        Nation(code: "MAR", cloth: SIMD3(0.70, 0.08, 0.12), trim: SIMD3(0.10, 0.45, 0.22))
    ]

    static func stamp(into buffer: MTLBuffer, cap: Int, ball: SIMD3<Float>, time t: Float, scorePulse: Float) -> Int {
        let raw = buffer.contents().bindMemory(to: GPUInstance.self, capacity: cap)
        var n = 0
        let spanX: Float = 8.4
        for bank in 0..<banks {
            let side: Float = bank == 0 ? -1 : 1
            for r in 0..<seatsY {
                let near = r < 18
                let mid = r < 40
                let parts = near ? 6 : (mid ? 4 : 2)
                for c in 0..<seatsX {
                    if n + parts >= cap { return n }
                    let u = (Float(c) + 0.5) / Float(seatsX) - 0.5
                    let x = u * spanX
                    let z = side * (2.05 + Float(r) * 0.115)
                    let y = 0.42 + Float(r) * 0.155
                    let nation = nations[(c &* 5 &+ r &* 3 &+ bank * 11) % nations.count]
                    let seat = SIMD3<Float>(x, y, z)
                    let local = localSpike(seat: seat, ball: ball, pulse: scorePulse)
                    let hop = local * (0.06 + 0.20 * Float(near ? 1 : 0)) * abs(sin(t * (8.0 + Float(r & 7) * 0.35) + Float(c) * 0.17))
                    let yaw = side * 0.12
                    let bench = krackheadBenchColor(nation.code)
                    raw[n] = block(x, y + 0.16 + hop, z, SIMD3(0.085, 0.12, 0.055), yaw, bench, local * 0.4)
                    n += 1
                    raw[n] = block(x, y + 0.32 + hop * 1.2, z, SIMD3(0.042, 0.048, 0.040), yaw, skinTone(c, r), 0)
                    n += 1
                    if n < cap {
                        let band = krackheadHeadband(nation.code)
                        raw[n] = block(x, y + 0.345 + hop * 1.2, z + side * 0.028, SIMD3(0.046, 0.010, 0.006), yaw, band, 0.05)
                        n += 1
                    }
                    if parts >= 4 {
                        raw[n] = block(x + 0.055, y + 0.18 + hop + local * 0.12, z, SIMD3(0.02, 0.09, 0.02), yaw + local, nation.trim, 0.2 + local)
                        n += 1
                        raw[n] = block(x - 0.055, y + 0.16 + hop, z, SIMD3(0.02, 0.08, 0.02), yaw, nation.cloth * 0.8, 0)
                        n += 1
                    }
                    if parts >= 6 {
                        let scarf = krackheadScarfColor(nation.code)
                        raw[n] = block(x, y + 0.22 + hop, z + side * 0.03, SIMD3(0.09, 0.018, 0.012), yaw, scarf, 0.15 + local * 0.7)
                        n += 1
                        let flag = (c & 3) == 0
                        if flag && n < cap {
                            let fy = y + 0.48 + hop + local * 0.25
                            raw[n] = block(x + 0.04, fy, z, SIMD3(0.006, 0.10, 0.006), 0, SIMD3(0.75, 0.75, 0.78), 0)
                            n += 1
                            if n < cap {
                                let pennant = krackheadFlagPennant(nation.code)
                                raw[n] = block(x + 0.07, fy + 0.02, z, SIMD3(0.045, 0.028, 0.004), sin(t * 6 + Float(c)) * local, pennant, local)
                                n += 1
                            }
                        }
                    }
                }
            }
        }
        return n
    }

    static func localSpike(seat: SIMD3<Float>, ball: SIMD3<Float>, pulse: Float) -> Float {
        let d = simd_length(SIMD2(seat.x - ball.x, seat.z - ball.z))
        let near = max(0, 1 - d / 1.15)
        return min(1, near * near * (0.35 + pulse * 1.4))
    }
}

private func skinTone(_ c: Int, _ r: Int) -> SIMD3<Float> {
    let u = Float((c * 17 + r * 9) % 16) / 15
    return SIMD3(0.36 + 0.48 * u, 0.24 + 0.38 * u, 0.16 + 0.24 * u)
}

private func block(_ x: Float, _ y: Float, _ z: Float, _ s: SIMD3<Float>, _ yaw: Float, _ rgb: SIMD3<Float>, _ glow: Float) -> GPUInstance {
    let c = cos(yaw), sn = sin(yaw)
    var m = matrix_identity_float4x4
    m.columns.0 = SIMD4(c * s.x, 0, -sn * s.x, 0)
    m.columns.1 = SIMD4(0, s.y, 0, 0)
    m.columns.2 = SIMD4(sn * s.z, 0, c * s.z, 0)
    m.columns.3 = SIMD4(x, y, z, 1)
    return GPUInstance(model: m, color: SIMD4(rgb, 1), extra: SIMD4(glow, 0, 0, 0))
}
