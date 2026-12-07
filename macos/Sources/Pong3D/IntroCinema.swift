import Foundation
import simd
import CPong3D

/// Décors de la cinématique. Le timing vient du cœur (plans p01–p20).
/// p01 : roches blanches de cire concassée qui forment le logo, puis la balle.
extension MetalRenderer {
    func appendIntroCinema(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                           _ spheres: inout [GPUInstance], game: UnsafeMutablePointer<PgGame>,
                           accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let shot = Int(pg_intro_line(game))
        let unit = pg_intro_shot_unit(game)
        let elapsed = Float(pg_intro_elapsed_ms(game)) / 1000
        if shot == 0 {
            appendWaxLogo(&cubes, &glow, &spheres, unit: unit, elapsed: elapsed)
        } else if shot <= 3 {
            appendSparkRooms(&cubes, &glow, shot: shot, unit: unit, accent: accent, accent2: accent2)
        } else if shot <= 10 {
            appendArenaBeacons(&cubes, &glow, shot: shot, unit: unit, accent: accent, accent2: accent2)
        } else if shot <= 14 {
            appendHeroLight(&glow, &spheres, shot: shot, unit: unit, elapsed: elapsed, accent: accent)
        } else if shot <= 17 {
            appendRallyStreaks(&glow, &spheres, shot: shot, unit: unit, elapsed: elapsed, accent: accent, accent2: accent2)
        } else {
            appendTitleShards(&cubes, &glow, unit: unit, elapsed: elapsed, finalShot: shot == 19)
        }
    }

    private static let waxRows: [Character: [UInt8]] = [
        "A": [0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001],
        "C": [0b01110, 0b10001, 0b10000, 0b10000, 0b10000, 0b10001, 0b01110],
        "D": [0b11100, 0b10010, 0b10001, 0b10001, 0b10001, 0b10010, 0b11100],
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
    ]

    private func waxHash(_ n: Int) -> Float {
        let x = sin(Float(n) * 12.9898) * 43758.5453
        return x - floor(x)
    }

    private func smooth01(_ t: Float) -> Float {
        let u = min(1, max(0, t))
        return u * u * (3 - 2 * u)
    }

    /// Logo en bas-relief : petites roches blanches, puis la balle qui les fait vibrer.
    private func appendWaxLogo(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                               _ spheres: inout [GPUInstance], unit: Float, elapsed: Float) {
        let cell: Float = 0.125
        let lines = ["KRACKHEAD", "PRODUCTIONS"]
        var n = 0
        let assemble = smooth01((unit - 0.18) / 0.58)
        let hit = unit > 0.80
        for (li, word) in lines.enumerated() {
            let chars = Array(word)
            let width = Float(chars.count) * 6 * cell
            let x0 = -width * 0.5
            let y0 = 2.15 - Float(li) * 1.05
            for (ci, ch) in chars.enumerated() {
                guard let rows = Self.waxRows[ch] else { continue }
                for (ry, bits) in rows.enumerated() {
                    for cx in 0..<5 {
                        if (Int(bits) >> (4 - cx)) & 1 == 0 { continue }
                        let tx = x0 + Float(ci) * 6 * cell + Float(cx) * cell
                        let ty = y0 - Float(ry) * cell
                        let tz: Float = 0.15
                        let h = waxHash(n &+ 3)
                        let hx = (h - 0.5) * 7.5
                        let hy = 2.2 + waxHash(n &+ 11) * 3.4
                        let hz = (waxHash(n &+ 19) - 0.5) * 2.4
                        var x = hx + (tx - hx) * assemble
                        var y = (ty + hy) + (ty - (ty + hy)) * assemble
                        var z = hz + (tz - hz) * assemble
                        if hit {
                            let j = sin(elapsed * 46 + Float(n)) * 0.02
                            x += j
                            y += abs(j) * 0.6
                        }
                        let s = 0.09 + waxHash(n &+ 7) * 0.035
                        let wax = SIMD3<Float>(0.90, 0.91, 0.88) * (0.86 + waxHash(n) * 0.14)
                        cubes.append(inst(trs(x, y, z, s, s * 0.72, s * 0.85, ry: waxHash(n) * 1.2), wax, 1))
                        n += 1
                    }
                }
            }
        }
        if unit > 0.16 {
            let beam = min(1, (unit - 0.16) / 0.2)
            glow.append(inst(trs(0, 4.2, 0.2, 3.2, 6.5, 0.35), SIMD3<Float>(0.75, 0.84, 0.95), 0.16 * beam))
        }
        if hit {
            let b = (unit - 0.80) / 0.20
            let x = -3.4 + b * 8.2
            let y = 1.85 + sin(b * Float.pi) * 0.7
            let z = 0.55 + b * 0.8
            let rad: Float = 0.28
            spheres.append(inst(trs(x, y, z, rad * 2, rad * 2, rad * 2), SIMD3<Float>(0.95, 0.95, 0.93), 1))
            glow.append(inst(trs(x, y, z, 0.7, 0.7, 0.7), SIMD3<Float>(1, 1, 0.95), 0.35))
        }
    }

    private func appendSparkRooms(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                  shot: Int, unit: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let rooms = min(4 + shot * 2, 12)
        for i in 0..<rooms {
            let a = Float(i) / Float(rooms) * 6.28318 + unit * 0.4
            let ring: Float = 6.5 + Float(i % 3) * 1.4
            let x = cos(a) * ring
            let z = sin(a) * ring * 0.65
            let h = 0.35 + smooth01(unit) * (0.8 + Float(i % 4) * 0.25)
            let col = i % 2 == 0 ? accent : accent2
            cubes.append(inst(trs(x, h * 0.5, z, 1.4, h, 0.9), col * 0.35, 1, glow: 0.15))
            glow.append(inst(trs(x, h + 0.15, z, 1.6, 0.08, 1.1), col, 0.45 + 0.3 * unit))
        }
    }

    private func appendArenaBeacons(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                    shot: Int, unit: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let sweep = sin(unit * 6.28318)
        glow.append(inst(trs(sweep * 4.5, 3.2, -2, 0.35, 6.4, 0.35), accent, 0.55))
        let slabs = 5 + (shot % 3)
        for i in 0..<slabs {
            let x = -6 + Float(i) * 2.4
            let y: Float = 0.4 + Float(i % 2) * 0.3
            cubes.append(inst(trs(x, y, 6.5, 0.7, 0.9, 0.45), accent2 * 0.4, 1))
        }
        glow.append(inst(trs(0, 0.2, 0, 8, 0.06, 4), SIMD3<Float>(0.9, 0.92, 0.95), 0.2 + 0.15 * unit))
    }

    private func appendHeroLight(_ glow: inout [GPUInstance], _ spheres: inout [GPUInstance],
                                 shot: Int, unit: Float, elapsed: Float, accent: SIMD3<Float>) {
        let y = 1.2 + sin(elapsed * 1.4) * 0.15
        glow.append(inst(trs(0, 5.5, 2, 2.2, 8, 2.2), SIMD3<Float>(0.85, 0.9, 1), 0.22))
        spheres.append(inst(trs(0, y + 1.2, 1.2, 0.55, 0.55, 0.55), accent, 1, glow: 0.4))
        if shot == 14 {
            glow.append(inst(trs(0, 0.15, 0, 10, 0.05, 3), SIMD3<Float>(1, 0.95, 0.85), 0.35 + 0.2 * unit))
        }
    }

    private func appendRallyStreaks(_ glow: inout [GPUInstance], _ spheres: inout [GPUInstance],
                                    shot: Int, unit: Float, elapsed: Float,
                                    accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let speed = 6 + Float(shot - 15) * 4
        for i in 0..<8 {
            let t = elapsed * speed + Float(i) * 0.7
            let x = sin(t) * 4.2
            let z = cos(t * 1.3) * 7
            let y = 1.1 + sin(t * 2) * 0.8
            let col = i % 2 == 0 ? accent : accent2
            spheres.append(inst(trs(x, y, z, 0.22, 0.22, 0.22), col, 1, glow: 0.8))
            glow.append(inst(trs(x, y, z, 0.7, 0.15, 1.4), col, 0.35))
        }
        let pulse = 0.5 + 0.5 * sin(elapsed * (4 + unit * 8))
        glow.append(inst(trs(0, 1.4, 0, 3 + pulse, 0.08, 3 + pulse), SIMD3<Float>(1, 0.85, 0.7), 0.18 * pulse))
    }

    private func appendTitleShards(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                   unit: Float, elapsed: Float, finalShot: Bool) {
        let fall = finalShot ? (1 - unit) : unit
        for i in 0..<48 {
            let h = waxHash(i &+ 40)
            let x = (h - 0.5) * 14
            let z = (waxHash(i &+ 9) - 0.5) * 8
            let y = 6.5 * (1 - fall) + waxHash(i &+ 2) * 1.2 + sin(elapsed * 3 + Float(i)) * 0.15
            let s = 0.08 + h * 0.06
            let wax = SIMD3<Float>(0.93, 0.94, 0.91)
            cubes.append(inst(trs(x, y, z, s, s * 0.7, s), wax, 1))
        }
        if finalShot && unit > 0.55 {
            let b = (unit - 0.55) / 0.45
            let x = -1.5 + b * 3
            let y = 0.55 + sin(b * Float.pi) * 0.35
            glow.append(inst(trs(x, y, 1.2, 0.5, 0.5, 0.5), SIMD3<Float>(1, 1, 0.95), 0.7))
        }
    }
}
