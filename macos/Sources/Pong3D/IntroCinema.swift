import Foundation
import simd
import CPong3D

/// Décors ajoutés par-dessus le kit d'arène du plan courant.
/// Le choix de salle, de personnages et de ville est dans `pg_intro_*` (intro.c).
/// Ici : seulement quelques instances, bornées par `pg_intro_decor_cap`.
extension MetalRenderer {
    func appendIntroCinema(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                           _ spheres: inout [GPUInstance], game: UnsafeMutablePointer<PgGame>,
                           accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let line = Int(pg_intro_line(game))
        let unit = pg_intro_shot_unit(game)
        let elapsed = Float(pg_intro_elapsed_ms(game)) / 1000
        let mode = Int(pg_intro_mode(Int32(line)))
        let cap = max(0, Int(pg_intro_decor_cap(Int32(line))))
        var used = 0
        func take(_ into: inout [GPUInstance], _ item: GPUInstance) {
            guard used < cap else { return }
            into.append(item)
            used += 1
        }
        switch mode {
        case Int(PG_INTRO_MODE_LOGO):
            appendWaxLogo(&cubes, &glow, &spheres, unit: unit, elapsed: elapsed, budget: cap)
        case Int(PG_INTRO_MODE_GYM), Int(PG_INTRO_MODE_QUEBEC), Int(PG_INTRO_MODE_QC4):
            appendQuebecGym(&cubes, &glow, take: take)
        case Int(PG_INTRO_MODE_CRANE):
            let n = Int(pg_intro_satellite_count(Int32(line)))
            let open = smooth01((unit - 0.12) / 0.7)
            for i in 0..<n {
                let ai = Int(pg_intro_satellite(Int32(line), Int32(i)))
                guard ai >= 0 else { continue }
                let kit = Int(pg_arena_kit(Int32(ai)))
                let (floor, _, acc) = arenaPalette(kit)
                let a = Float(i) / Float(max(n, 1)) * 6.28318
                let ring: Float = 14 + Float(i % 2) * 3
                let x = cos(a) * ring
                let z = sin(a) * ring * 0.72
                let h = 0.4 + open * (1.6 + Float(i % 3) * 0.45)
                take(&cubes, inst(trs(x, h * 0.5, z, 3.2, h, 2.2), floor, 1))
                take(&glow, inst(trs(x, h + 0.08, z, 2.4, 0.08, 1.6), acc, 0.35 + 0.4 * open))
                take(&spheres, inst(trs(x, 1.05, z, 0.22, 0.22, 0.22), accent, open))
            }
        case Int(PG_INTRO_MODE_TITLE):
            appendTitleShards(&cubes, &glow, unit: unit, elapsed: elapsed, budget: cap)
        case Int(PG_INTRO_MODE_MENU):
            if unit < 0.62 {
                let fade = 1 - smooth01(unit / 0.62)
                take(&glow, inst(trs(0, 2.4, 0.4, 1.6, 0.35, 0.2), SIMD3<Float>(0.92, 0.93, 0.9), 0.55 * fade))
            }
        case Int(PG_INTRO_MODE_COASTS):
            let sweep = sin(unit * 6.28318)
            take(&glow, inst(trs(sweep * 6, 4.5, -8, 0.45, 7, 0.45), SIMD3<Float>(1, 0.95, 0.75), 0.4))
        case Int(PG_INTRO_MODE_OZZY):
            take(&glow, inst(trs(2.2, 5.5, 0.2, 1.4, 8, 1.4), SIMD3<Float>(1, 0.9, 0.7), 0.28))
            take(&glow, inst(trs(-2.2, 0.2, 0, 6, 0.06, 2), SIMD3<Float>(1, 0.85, 0.55), 0.22))
        case Int(PG_INTRO_MODE_ROSTER):
            take(&glow, inst(trs(0, 6.5, 1.2, 3.2, 8, 3.2), SIMD3<Float>(1, 0.94, 0.82), 0.34))
        default:
            _ = accent2
            break
        }
    }

    /// Parquet d'érable, lignes de gymnase, bancs rouges, bannières du Québec.
    private func appendQuebecGym(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                 take: (inout [GPUInstance], GPUInstance) -> Void) {
        let maple = SIMD3<Float>(0.86, 0.58, 0.28)
        let cream = SIMD3<Float>(0.97, 0.95, 0.90)
        let red = SIMD3<Float>(0.78, 0.10, 0.12)
        let blue = SIMD3<Float>(0.08, 0.22, 0.62)
        let warm = SIMD3<Float>(1, 0.93, 0.78)
        take(&cubes, inst(trs(0, -0.20, 0, 28, 0.06, 32), maple, 1, role: 1, env: 0.08))
        take(&cubes, inst(trs(0, -0.155, 0, 0.12, 0.02, 18), cream, 1))
        take(&cubes, inst(trs(-6, -0.155, 0, 0.08, 0.02, 18), cream, 1))
        take(&cubes, inst(trs(6, -0.155, 0, 0.08, 0.02, 18), cream, 1))
        take(&cubes, inst(trs(0, -0.155, -8, 12, 0.02, 0.08), cream, 1))
        take(&cubes, inst(trs(0, -0.155, 8, 12, 0.02, 0.08), cream, 1))
        for (i, y) in [0.35, 0.85, 1.35, 1.85].enumerated() {
            let z: Float = -1.2
            take(&cubes, inst(trs(-11.2, y, z, 1.4, 0.22, 16), red * (0.85 + Float(i) * 0.04), 1))
        }
        take(&cubes, inst(trs(-9.4, 4.2, -6, 0.08, 1.6, 2.4), blue, 1))
        take(&glow, inst(trs(-9.35, 4.2, -6, 0.06, 0.18, 2.2), cream, 0.95))
        take(&cubes, inst(trs(-9.4, 4.2, 6, 0.08, 1.6, 2.4), blue, 1))
        take(&glow, inst(trs(-9.35, 4.2, 6, 0.06, 1.3, 0.16), cream, 0.95))
        for x in [-6, 0, 6] as [Float] {
            take(&glow, inst(trs(x, 7.2, 0, 2.8, 0.18, 1.1), warm, 0.55))
        }
        _ = cubes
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

    /// Repli si le passage KrackheadLogo n'est pas prêt : mêmes roches, budget dur.
    private func appendWaxLogo(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                               _ spheres: inout [GPUInstance], unit: Float, elapsed: Float, budget: Int) {
        let cell: Float = 0.125
        let lines = ["KRACKHEAD", "PRODUCTIONS"]
        var n = 0
        var used = 0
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
                        if used >= budget { return }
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
                        used += 1
                        n += 1
                    }
                }
            }
        }
        if unit > 0.16 && used < budget {
            let beam = min(1, (unit - 0.16) / 0.2)
            glow.append(inst(trs(0, 4.2, 0.2, 3.2, 6.5, 0.35), SIMD3<Float>(0.75, 0.84, 0.95), 0.16 * beam))
            used += 1
        }
        if hit && used + 1 < budget {
            let b = (unit - 0.80) / 0.20
            let x = -3.4 + b * 8.2
            let y = 1.85 + sin(b * Float.pi) * 0.7
            let z = 0.55 + b * 0.8
            let rad: Float = 0.28
            spheres.append(inst(trs(x, y, z, rad * 2, rad * 2, rad * 2), SIMD3<Float>(0.95, 0.95, 0.93), 1))
            glow.append(inst(trs(x, y, z, 0.7, 0.7, 0.7), SIMD3<Float>(1, 1, 0.95), 0.35))
        }
    }

    private func appendTitleShards(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance],
                                   unit: Float, elapsed: Float, budget: Int) {
        let fall = unit
        let n = min(48, budget)
        for i in 0..<n {
            let h = waxHash(i &+ 40)
            let x = (h - 0.5) * 14
            let z = (waxHash(i &+ 9) - 0.5) * 8
            let y = 6.5 * (1 - fall) + waxHash(i &+ 2) * 1.2 + sin(elapsed * 3 + Float(i)) * 0.15
            let s = 0.08 + h * 0.06
            cubes.append(inst(trs(x, y, z, s, s * 0.7, s), SIMD3<Float>(0.93, 0.94, 0.91), 1 - fall * 0.15))
        }
        if budget > n {
            glow.append(inst(trs(0, 0.85, 0, 8, 0.08, 4.2), SIMD3<Float>(1, 0.72, 0.35), 0.28 + 0.2 * unit))
        }
    }

    /// Personnages du plan. Un à la fois dans le carrousel et les coupes, pour rester dans le budget.
    func appendIntroCast(_ glow: inout [GPUInstance], _ cubes: inout [GPUInstance],
                         game: UnsafeMutablePointer<PgGame>, bv: PgView, time t: Float,
                         eye: SIMD3<Float>, detailed: Bool, cast: inout [GPUInstance]) {
        let line = Int32(pg_intro_line(game))
        let unit = pg_intro_shot_unit(game)
        let mode = Int(pg_intro_mode(line))
        var ids = [Int32](repeating: -1, count: 8)
        let n = Int(ids.withUnsafeMutableBufferPointer { buf in
            pg_intro_cast(line, unit, buf.baseAddress, Int32(buf.count))
        })
        guard n > 0 else { return }
        if mode == Int(PG_INTRO_MODE_RALLY) && n >= 2 {
            let zL = bv.court_len * 0.5 + 1.6
            let zR = -bv.court_len * 0.5 - 1.6
            appendCharFigure(&glow, &cubes, id: Int(ids[0]), at: SIMD3<Float>(0, 0.15, zL),
                             scale: 1, yaw: 0, time: t, hit: 0.35 * abs(sin(t * 6)),
                             detailed: detailed, cast: &cast)
            appendCharFigure(&glow, &cubes, id: Int(ids[1]), at: SIMD3<Float>(0, 0.15, zR),
                             scale: 1, yaw: 3.14, time: t, hit: 0.35 * abs(sin(t * 6 + 1)),
                             detailed: detailed, cast: &cast)
            return
        }
        if mode == Int(PG_INTRO_MODE_ROSTER) {
            let yaw = atan2(eye.x, eye.z)
            appendCharFigure(&glow, &cubes, id: Int(ids[0]), at: SIMD3<Float>(0, 0.05, 0),
                             scale: 2.75, yaw: yaw, time: t, hit: 0,
                             detailed: detailed, cast: &cast)
            return
        }
        let hero = mode == Int(PG_INTRO_MODE_WYATT)
        let scale: Float = hero ? 1.55 : (n > 1 ? 1.12 : 1.35)
        let z: Float = hero ? 2.2 : 3.2
        for i in 0..<n {
            let spread = n <= 1 ? Float(0) : (Float(i) - Float(n - 1) * 0.5) * 1.75
            appendCharFigure(&glow, &cubes, id: Int(ids[i]), at: SIMD3<Float>(spread, 0.15, z),
                             scale: scale, yaw: t * (hero ? 0.15 : 0.35), time: t, hit: 0,
                             detailed: detailed, cast: &cast)
        }
    }
}
