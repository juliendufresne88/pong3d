import CPong3D
import Foundation
import simd

/// Actes de l'intro (alignés sur PG_INTRO_LINES × PG_INTRO_LINE_MS).
enum IntroEpic {
    static let lineSec: Float = 4
    static let lines = 7
    static let total: Float = 28

    static let captions = [
        "",
        "Une planète. Une table.",
        "Vingt-sept arènes, d'un bout à l'autre du monde.",
        "Les pongistes. Ozzy tient le filet.",
        "La balle. Les raquettes.",
        "La cité, la nuit, le futur.",
        "PONG 3D"
    ]

    /// 5×7, bit 4 = colonne de gauche.
    static let font: [Character: [UInt8]] = [
        "A": [0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001],
        "C": [0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110],
        "D": [0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110],
        "E": [0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111],
        "H": [0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001],
        "I": [0b01110, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b01110],
        "K": [0b10001, 0b10010, 0b10100, 0b11000, 0b10100, 0b10010, 0b10001],
        "N": [0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001],
        "O": [0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110],
        "P": [0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000],
        "R": [0b11110, 0b10001, 0b10001, 0b11110, 0b10100, 0b10010, 0b10001],
        "S": [0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110],
        "T": [0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100],
        "U": [0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110],
        "3": [0b11110, 0b00001, 0b00001, 0b01110, 0b00001, 0b00001, 0b11110],
    ]
}

extension MetalRenderer {
    /// Logo dès t = 0 : cailloux blancs cireux, sans fondu.
    func appendKrackheadLogo(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance], time: Float) {
        let cell: Float = 0.34
        let step: Float = 0.062
        func line(_ text: String, _ y: Float, _ seed: Int) {
            let letters = Array(text)
            let width = Float(letters.count) * cell - 0.08
            var x0 = -width * 0.5
            for (i, ch) in letters.enumerated() {
                guard ch != " ", let rows = IntroEpic.font[ch] else { x0 += cell * 0.45; continue }
                for r in 0..<7 {
                    let bits = rows[r]
                    for c in 0..<5 where (bits & (1 << (4 - c))) != 0 {
                        let jx = (hash01(seed &+ i &* 17 &+ r &* 3 &+ c) - 0.5) * 0.012
                        let jy = (hash01(seed &+ 90 &+ i &+ r &* 5) - 0.5) * 0.012
                        let jz = (hash01(seed &+ 40 &+ c &* 9 &+ r) - 0.5) * 0.02
                        let px = x0 + Float(c) * step + jx
                        let py = y - Float(r) * step + jy
                        let s = 0.050 + hash01(seed &+ i &+ c &+ r &* 11) * 0.018
                        let wax = SIMD3<Float>(0.90, 0.89, 0.84) + SIMD3<Float>(repeating: hash01(i &* 13 &+ r &+ c) * 0.08)
                        cubes.append(inst(trs(px, py, jz, s, s * 0.82, s * 0.7), wax, 1, glow: 0.08))
                        if hash01(seed &+ r &* 19 &+ c) > 0.62 {
                            let q = s * 0.55
                            cubes.append(inst(trs(px + 0.02, py + 0.015, jz + 0.03, q, q, q), wax * 1.04, 1, glow: 0.12))
                        }
                    }
                }
                x0 += cell
            }
        }
        line("KRACKHEAD", 1.35, 11)
        line("PRODUCTIONS", 0.72, 29)
        let n = RenderQuality.current == .light ? 40 : 160
        for k in 0..<n {
            let a = time * (0.4 + hash01(k) * 1.4) + Float(k)
            let rad = 1.6 + hash01(k &+ 3) * 2.4
            let y = 0.4 + hash01(k &+ 8) * 1.6 + sin(time * 1.7 + Float(k)) * 0.08
            let p = SIMD3<Float>(cos(a) * rad, y, sin(a * 0.7) * 0.35 - 0.4)
            let s = 0.012 + hash01(k &+ 5) * 0.02
            glow.append(inst(trs(p.x, p.y, p.z, s, s, s), SIMD3<Float>(0.95, 0.93, 0.88), 0.85, glow: 0.55))
        }
    }

    func krackheadViewProj(aspect: Float, time: Float) -> float4x4 {
        let u = min(1, max(0, time / IntroEpic.lineSec))
        let lock: Float = u > 0.72 ? (u - 0.72) / 0.28 : 0
        let sway = (1 - lock) * 0.22
        let eye: [Float] = [sin(time * 0.33) * sway, 1.02, 5.55 - lock * 0.25]
        let tgt: [Float] = [0, 0.95, 0]
        let up: [Float] = [0, 1, 0]
        var proj = [Float](repeating: 0, count: 16)
        var look = [Float](repeating: 0, count: 16)
        var vp = [Float](repeating: 0, count: 16)
        proj.withUnsafeMutableBufferPointer { pg_mat4_perspective($0.baseAddress, 30, aspect, 0.05, 40) }
        look.withUnsafeMutableBufferPointer { lk in
            eye.withUnsafeBufferPointer { e in
                tgt.withUnsafeBufferPointer { tg in
                    up.withUnsafeBufferPointer { u in
                        pg_mat4_look_at(lk.baseAddress, e.baseAddress, tg.baseAddress, u.baseAddress)
                    }
                }
            }
        }
        vp.withUnsafeMutableBufferPointer { o in
            proj.withUnsafeBufferPointer { a in
                look.withUnsafeBufferPointer { b in
                    pg_mat4_mul(o.baseAddress, a.baseAddress, b.baseAddress)
                }
            }
        }
        return mat4(vp)
    }

    /// Actes 1…6 : objets en plus du monde, le logo du premier acte est à part.
    func appendKrackheadAct(_ cubes: inout [GPUInstance], _ sph: inout [GPUInstance], _ glow: inout [GPUInstance],
                            chapter: Int, time: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        switch chapter {
        case 1:
            sph.append(inst(trs(0, 6.5, -8, 3.2, 3.2, 3.2), SIMD3<Float>(0.15, 0.35, 0.7), 1, glow: 0.15))
            glow.append(inst(trs(1.2, 7.2, -6.5, 0.35, 0.35, 0.35), SIMD3<Float>(1, 0.9, 0.6), 0.9, glow: 1))
        case 2:
            for k in 0..<8 {
                let x = Float(k - 4) * 1.4
                let h = 0.4 + Float(k % 3) * 0.35
                cubes.append(inst(trs(x, h * 0.5, -6, 1.1, h, 0.15), k % 2 == 0 ? accent : accent2, 1, glow: 0.2))
            }
        case 3:
            cubes.append(inst(trs(2.2, 1.4, 1.2, 0.7, 1.1, 0.4), SIMD3<Float>(0.08, 0.07, 0.09), 1))
            for k in 0..<8 {
                let w = sin(time * 6 + Float(k)) * 0.04
                cubes.append(inst(trs(2.2 + w, 2.15 - Float(k) * 0.06, 1.05, 0.08, 0.12, 0.08), SIMD3<Float>(0.05, 0.04, 0.05), 1))
            }
        case 5:
            for k in 0..<12 {
                let x = Float(k - 6) * 1.8
                let h: Float = 3 + Float((k * 5) % 7)
                cubes.append(inst(trs(x, h * 0.5, -14, 0.7, h, 0.7), SIMD3<Float>(0.05, 0.06, 0.09), 1, glow: 0.05))
                glow.append(inst(trs(x, h * 0.7, -13.6, 0.35, 0.08, 0.04), k % 2 == 0 ? accent : accent2, 0.9, glow: 0.8))
            }
        case 6:
            appendKrackheadLogo(&cubes, &glow, time: time)
        default:
            break
        }
    }

    private func hash01(_ n: Int) -> Float {
        var x = UInt32(bitPattern: Int32(truncatingIfNeeded: n &* 747796405 &+ 2891336453))
        x = (x ^ (x >> 16)) &* 0x7FEB352D
        return Float(x & 0xFFFF) / 65535
    }
}
