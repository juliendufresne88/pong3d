import CPong3D
import Foundation
import simd

/// Décors régionaux procéduraux (boîtes instanciées, aucun actif sous licence).
/// Chaque arène reçoit un arrière-plan propre à sa région, bien visible derrière la table.
/// Les motifs sont stylisés et respectueux (monuments, paysages, flore, drapeaux officiels).
typealias V3 = SIMD3<Float>

private func hh(_ n: Int) -> Float {
    var x = UInt32(truncatingIfNeeded: n) &* 2654435761
    x ^= x >> 13
    x = x &* 1597334677
    x ^= x >> 16
    return Float(x & 0xFFFF) / 65535
}

private func swrap(_ x: Float, _ m: Float) -> Float {
    let r = x.truncatingRemainder(dividingBy: m)
    return r < 0 ? r + m : r
}

private func rgb(_ r: Float, _ g: Float, _ b: Float) -> V3 { V3(r, g, b) }

private let kSnow = V3(0.92, 0.95, 1.0)
private let kBrown = V3(0.36, 0.22, 0.12)
private let kGreen = V3(0.12, 0.42, 0.20)
private let kRed = V3(0.78, 0.12, 0.14)
private let kGold = V3(0.95, 0.75, 0.2)
private let kStone = V3(0.55, 0.52, 0.5)

struct SceneryBuilder {
    var c: [GPUInstance] = []   /* opaque */
    var g: [GPUInstance] = []   /* lumineux */
    var t: [GPUInstance] = []   /* translucide */
    let time: Float

    private func model(_ x: Float, _ y: Float, _ z: Float, _ w: Float, _ h: Float, _ d: Float,
                       rx: Float, ry: Float, rz: Float) -> float4x4 {
        var m = [Float](repeating: 0, count: 16)
        m.withUnsafeMutableBufferPointer { pg_mat4_trs($0.baseAddress, x, y, z, rx, ry, rz, w, h, d) }
        return mat4(m)
    }

    /// y = bas de la boîte. layer 0 opaque, 1 lumineux, 2 translucide.
    mutating func box(_ x: Float, _ y: Float, _ z: Float, _ w: Float, _ h: Float, _ d: Float, _ col: V3,
                      glow: Float = 0, a: Float = 1, ry: Float = 0, rz: Float = 0, rx: Float = 0, layer: Int = 0) {
        let m = model(x, y + h * 0.5, z, w, h, d, rx: rx, ry: ry, rz: rz)
        let i = GPUInstance(model: m, color: SIMD4<Float>(col, a), extra: SIMD4<Float>(glow, 0, 0, 0))
        switch layer {
        case 1: g.append(i)
        case 2: t.append(i)
        default: c.append(i)
        }
    }

    // MARK: flore

    mutating func pine(_ x: Float, _ z: Float, _ h: Float, snow: Bool = false, tone: Float = 1) {
        box(x, 0, z, 0.3, h * 0.25, 0.3, kBrown)
        for k in 0..<4 {
            let w = (h * 0.42) * (1 - Float(k) * 0.22)
            let y = h * 0.18 + Float(k) * h * 0.2
            box(x, y, z, w, h * 0.2, w, kGreen * (0.8 + 0.1 * Float(k)) * tone)
            if snow { box(x, y + h * 0.17, z, w * 0.85, h * 0.05, w * 0.85, kSnow) }
        }
    }

    mutating func birch(_ x: Float, _ z: Float, _ h: Float, canopy: V3 = V3(0.75, 0.72, 0.3)) {
        box(x, 0, z, 0.26, h, 0.26, V3(0.93, 0.93, 0.9))
        for k in 0..<4 {
            box(x, h * (0.15 + 0.2 * Float(k)), z, 0.28, 0.07, 0.28, V3(0.1, 0.1, 0.1))
        }
        let sway = sin(time * 1.3 + x) * 0.08
        box(x + sway, h * 0.78, z, h * 0.5, h * 0.3, h * 0.5, canopy)
        box(x - h * 0.15 + sway, h * 0.7, z + 0.3, h * 0.3, h * 0.22, h * 0.3, canopy * 0.85)
    }

    mutating func maple(_ x: Float, _ z: Float, _ h: Float, leaf: V3 = V3(0.85, 0.1, 0.1)) {
        box(x, 0, z, 0.38, h * 0.55, 0.38, kBrown)
        let sway = sin(time * 1.1 + x * 0.7) * 0.1
        box(x + sway, h * 0.5, z, h * 0.75, h * 0.28, h * 0.75, leaf)
        box(x - h * 0.2 + sway, h * 0.68, z, h * 0.45, h * 0.24, h * 0.45, leaf * 0.9 + V3(0.1, 0.05, 0))
        box(x + h * 0.2 + sway, h * 0.7, z + 0.2, h * 0.4, h * 0.22, h * 0.4, leaf * 1.1)
    }

    mutating func palm(_ x: Float, _ z: Float, _ h: Float, lean: Float = 0.3) {
        let seg = 6
        for k in 0..<seg {
            let f = Float(k) / Float(seg)
            box(x + lean * f * f * 3, f * h, z, 0.3 - f * 0.08, h / Float(seg) + 0.05, 0.3 - f * 0.08, V3(0.45, 0.32, 0.18))
        }
        let tx = x + lean * 3
        for k in 0..<6 {
            let a = Float(k) * 1.047 + sin(time * 1.5 + x) * 0.08
            box(tx + cos(a) * 0.9, h, z + sin(a) * 0.9, 2.0, 0.1, 0.4, kGreen * 1.2, ry: -a)
        }
    }

    mutating func cactus(_ x: Float, _ z: Float, _ h: Float) {
        let col = V3(0.15, 0.5, 0.25)
        box(x, 0, z, 0.5, h, 0.5, col)
        box(x - 0.55, h * 0.45, z, 0.9, 0.4, 0.4, col)
        box(x - 0.85, h * 0.45, z, 0.4, h * 0.35, 0.4, col)
        box(x + 0.55, h * 0.3, z, 0.9, 0.4, 0.4, col)
        box(x + 0.85, h * 0.3, z, 0.4, h * 0.4, 0.4, col)
    }

    mutating func agave(_ x: Float, _ z: Float, _ s: Float) {
        for k in 0..<8 {
            let a = Float(k) * 0.785
            box(x + cos(a) * s * 0.35, 0, z + sin(a) * s * 0.35, 0.18 * s, 1.5 * s, 0.18 * s,
                V3(0.35, 0.55, 0.62), rz: -cos(a) * 0.5, rx: sin(a) * 0.5)
        }
    }

    mutating func wheat(_ x0: Float, _ x1: Float, _ z: Float, rows: Int, h: Float = 0.9) {
        var x = x0
        var i = 0
        while x < x1 {
            for r in 0..<rows {
                let sway = sin(time * 2 + x * 0.6 + Float(r)) * 0.08
                box(x + sway, 0, z + Float(r) * 0.6, 0.12, h * (0.8 + 0.3 * hh(i + r)), 0.12, V3(0.85, 0.7, 0.2))
            }
            x += 0.45
            i += 3
        }
    }

    // MARK: construction

    mutating func building(_ x: Float, _ z: Float, _ w: Float, _ h: Float, _ d: Float, _ col: V3, win: V3, seed: Int = 0) {
        box(x, 0, z, w, h, d, col)
        let rows = max(2, Int(h / 0.9))
        let cols = max(2, Int(w / 0.8))
        for r in 0..<rows {
            for k in 0..<cols {
                if (r * 7 + k * 3 + seed) % 3 == 0 { continue }
                let wx = x - w * 0.5 + (Float(k) + 0.5) * w / Float(cols)
                box(wx, 0.5 + Float(r) * (h - 0.8) / Float(rows), z + d * 0.5 + 0.03, 0.28, 0.34, 0.04, win, glow: 0.7, layer: 1)
            }
        }
    }

    mutating func stack(_ x: Float, _ z: Float, _ parts: [(Float, Float)], col: V3, win: V3 = V3(1, 0.85, 0.5)) {
        var y: Float = 0
        for (i, p) in parts.enumerated() {
            box(x, y, z, p.0, p.1, p.0, col * (0.9 + 0.05 * Float(i % 3)))
            if p.1 > 0.8 {
                box(x, y + p.1 * 0.3, z + p.0 * 0.5 + 0.03, p.0 * 0.5, 0.18, 0.04, win, glow: 0.8, layer: 1)
                box(x, y + p.1 * 0.65, z + p.0 * 0.5 + 0.03, p.0 * 0.5, 0.18, 0.04, win, glow: 0.8, layer: 1)
            }
            y += p.1
        }
        box(x, y, z, 0.08, 1.4, 0.08, V3(0.8, 0.8, 0.85), glow: 0.3)
        box(x, y + 1.3, z, 0.14, 0.14, 0.14, V3(1, 0.2, 0.2), glow: 1.2, layer: 1)
    }

    mutating func dome(_ x: Float, _ z: Float, _ r: Float, _ col: V3, base: V3 = V3(0.85, 0.82, 0.75)) {
        box(x, 0, z, r * 2.2, r * 1.3, r * 2.2, base)
        for k in 0..<4 {
            let f = 1 - Float(k) * 0.22
            box(x, r * 1.3 + Float(k) * r * 0.3, z, r * 2 * f, r * 0.32, r * 2 * f, col)
        }
        box(x, r * 2.5, z, 0.14, r * 0.7, 0.14, kGold, glow: 0.4)
    }

    mutating func onion(_ x: Float, _ z: Float, _ s: Float, _ col: V3, _ band: V3) {
        box(x, 0, z, s * 0.8, s * 1.4, s * 0.8, V3(0.9, 0.9, 0.85))
        box(x, s * 1.4, z, s * 1.2, s * 0.35, s * 1.2, band)
        box(x, s * 1.75, z, s * 1.6, s * 0.7, s * 1.6, col)
        box(x, s * 2.4, z, s * 1.0, s * 0.5, s * 1.0, col * 1.1)
        box(x, s * 2.85, z, s * 0.4, s * 0.45, s * 0.4, col)
        box(x, s * 3.3, z, 0.1, s * 0.7, 0.1, kGold, glow: 0.6)
    }

    mutating func stepPyramid(_ x: Float, _ z: Float, _ base: Float, steps: Int, col: V3) {
        let sh: Float = 0.55
        for k in 0..<steps {
            let w = base * (1 - Float(k) / Float(steps + 1))
            let y = Float(k) * sh
            box(x, y, z, w, sh, w, col * (0.88 + 0.02 * Float(k)))
            box(x, y, z + w * 0.5 + 0.02, base * 0.12, sh, 0.06, col * 1.25)
        }
        let top = Float(steps) * sh
        box(x, top, z, base * 0.28, sh * 1.4, base * 0.28, col * 0.75)
        box(x, top, z + base * 0.14 + 0.02, base * 0.08, sh * 0.9, 0.05, V3(0.05, 0.05, 0.05))
    }

    mutating func mountain(_ x: Float, _ z: Float, _ w: Float, _ h: Float, _ col: V3, snow: Bool = true) {
        let n = 6
        for k in 0..<n {
            let f = Float(k) / Float(n)
            let ww = w * (1 - f * 0.88)
            let isCap = snow && k >= n - 2
            box(x, f * h, z, ww, h / Float(n) + 0.02, ww * 0.55, isCap ? kSnow : col * (1 - 0.05 * Float(k)))
        }
    }

    mutating func lighthouse(_ x: Float, _ z: Float, _ h: Float, band: V3 = kRed) {
        box(x, 0, z, 1.0, h * 0.35, 1.0, V3(0.95, 0.95, 0.95))
        box(x, h * 0.35, z, 0.85, h * 0.2, 0.85, band)
        box(x, h * 0.55, z, 0.75, h * 0.25, 0.75, V3(0.95, 0.95, 0.95))
        box(x, h * 0.8, z, 0.7, 0.55, 0.7, V3(1, 0.9, 0.5), glow: 1.4, layer: 1)
        box(x, h * 0.8 + 0.55, z, 0.9, 0.2, 0.9, band)
        let a = time * 1.6
        box(x + cos(a) * 3, h * 0.8 + 0.1, z + sin(a) * 3, 6, 0.12, 0.12, V3(1, 0.95, 0.6), glow: 1.0, a: 0.5, ry: -a, layer: 2)
    }

    mutating func pumpjack(_ x: Float, _ z: Float, s: Float = 1) {
        box(x, 0, z, 1.6 * s, 0.4 * s, 0.9 * s, V3(0.25, 0.25, 0.28))
        box(x, 0.4 * s, z, 0.25 * s, 1.8 * s, 0.25 * s, V3(0.9, 0.55, 0.1))
        let tilt = sin(time * 1.5 + x) * 0.25
        box(x, 2.1 * s, z, 2.8 * s, 0.22 * s, 0.3 * s, V3(0.9, 0.55, 0.1), rz: tilt)
        box(x + 1.3 * s, 1.0 * s, z, 0.14 * s, 1.1 * s, 0.14 * s, V3(0.3, 0.3, 0.3))
    }

    mutating func windmill(_ x: Float, _ z: Float, _ h: Float) {
        box(x, 0, z, 0.8, h, 0.8, V3(0.8, 0.8, 0.82))
        let a = time * 1.2
        for k in 0..<4 {
            let ang = a + Float(k) * 1.5708
            box(x + cos(ang) * 1.3, h + sin(ang) * 1.3 - 0.1, z + 0.5, 2.6, 0.22, 0.08, V3(0.9, 0.9, 0.9), rz: ang)
        }
    }

    mutating func silo(_ x: Float, _ z: Float, _ h: Float, _ col: V3 = V3(0.82, 0.82, 0.8)) {
        box(x, 0, z, 1.5, h, 1.5, col)
        box(x, h, z, 1.2, 0.35, 1.2, col * 0.8)
        box(x, h + 0.35, z, 0.7, 0.25, 0.7, col * 0.7)
        for k in 0..<3 { box(x, 0.4 + Float(k) * h * 0.3, z + 0.77, 1.55, 0.08, 0.04, col * 0.6) }
    }

    mutating func house(_ x: Float, _ z: Float, _ w: Float, _ h: Float, wall: V3, roof: V3, snow: Bool = false) {
        box(x, 0, z, w, h, w * 0.8, wall)
        for k in 0..<3 {
            let f = 1 - Float(k) * 0.3
            box(x, h + Float(k) * 0.35, z, w * (1.1 * f), 0.36, w * 0.9 * f, roof)
            if snow { box(x, h + Float(k) * 0.35 + 0.3, z, w * f, 0.1, w * 0.85 * f, kSnow) }
        }
        box(x, 0.0, z + w * 0.4 + 0.02, 0.35, h * 0.55, 0.05, V3(0.2, 0.1, 0.05))
        box(x - w * 0.28, h * 0.45, z + w * 0.4 + 0.02, 0.3, 0.3, 0.05, V3(1.0, 0.8, 0.35), glow: 0.9, layer: 1)
    }

    mutating func puffs(_ x: Float, _ y: Float, _ z: Float, n: Int, col: V3 = V3(0.8, 0.8, 0.85)) {
        for k in 0..<n {
            let p = swrap(time * 0.35 + Float(k) / Float(n), 1)
            let s = 0.3 + p * 0.8
            box(x + sin(p * 6 + Float(k)) * 0.3 + p * 0.8, y + p * 3.2, z, s, s, s, col, a: 0.55 * (1 - p), layer: 2)
        }
    }

    mutating func falling(_ count: Int, _ col: V3, speed: Float, seed: Int, size: Float = 0.14, spread: Float = 15) {
        for k in 0..<count {
            let x = (hh(seed + k * 3) * 2 - 1) * spread + sin(time * 0.9 + Float(k)) * 0.5
            let y = swrap(hh(seed + k * 5) * 10 - time * speed, 10)
            let z = -13 - hh(seed + k * 7) * 4
            box(x, y, z, size, size * 0.7, size, col, glow: 0.5, ry: time + Float(k), layer: 1)
        }
    }

    mutating func sun(_ x: Float, _ y: Float, _ z: Float, _ r: Float, _ col: V3) {
        box(x, y, z, r, r, 0.2, col, glow: 1.4, layer: 1)
        box(x, y - r * 0.2, z - 0.1, r * 1.7, r * 1.7, 0.1, col, glow: 0.8, a: 0.2, layer: 2)
    }

    mutating func aurora(_ z: Float) {
        for k in 0..<5 {
            let col = k % 2 == 0 ? V3(0.2, 1, 0.5) : V3(0.6, 0.3, 1)
            let p = 0.15 + 0.1 * sin(time * 0.8 + Float(k))
            box(-12 + Float(k) * 6 + sin(time * 0.3 + Float(k)) * 1.2, 5.5, z, 5.5, 5 + sin(time + Float(k)), 0.1, col, glow: 1.0, a: p, layer: 2)
        }
    }

    mutating func snowdrifts(_ z: Float, seed: Int) {
        for k in 0..<7 {
            let x = -14 + Float(k) * 4.3 + hh(seed + k) * 1.5
            box(x, 0, z + hh(seed + k + 9) * 2, 4 + hh(seed + k + 3) * 2, 0.5 + 0.4 * hh(seed + k + 6), 2.2, kSnow)
        }
    }

    mutating func papelPicado(_ y: Float, _ z: Float, from x0: Float, to x1: Float) {
        box((x0 + x1) * 0.5, y + 1.2, z, x1 - x0, 0.05, 0.05, V3(0.9, 0.9, 0.9))
        let cols: [V3] = [V3(0.95, 0.2, 0.5), V3(0.95, 0.75, 0.1), V3(0.2, 0.7, 0.9), V3(0.5, 0.85, 0.3), V3(0.9, 0.4, 0.1), V3(0.6, 0.3, 0.9)]
        var x = x0 + 0.4
        var k = 0
        while x < x1 {
            let sway = sin(time * 2 + Float(k)) * 0.12
            let col = cols[k % cols.count]
            box(x + sway, y + 0.2, z, 0.85, 1.0, 0.03, col, glow: 0.6, a: 0.92, layer: 1)
            box(x + sway, y + 0.55, z + 0.02, 0.3, 0.3, 0.02, V3(1, 1, 1), glow: 0.4, a: 0.7, layer: 1)
            x += 1.05
            k += 1
        }
    }

    /// Drapeau tissé en bandes ondulantes. kind : 0 QC, 1 MX, 2 RU, 3 CA, 4 Acadie, 5 TX, 6 TN (rose-blanc-vert).
    mutating func flag(_ kind: Int, _ x: Float, _ y: Float, _ z: Float, width: Float, height: Float) {
        let cols = 12, rows = 8
        let cw = width / Float(cols), rh = height / Float(rows)
        box(x - 0.15, 0, z, 0.14, y + height + 0.5, 0.14, V3(0.75, 0.75, 0.78))
        box(x - 0.15, y + height + 0.5, z, 0.3, 0.3, 0.3, kGold, glow: 0.4)
        for i in 0..<cols {
            let u = Float(i) / Float(cols - 1)
            let wave = sin(time * 3 - u * 5) * 0.2 * u
            for j in 0..<rows {
                let cc = flagColor(kind, i, j, cols, rows)
                box(x + Float(i) * cw, y + Float(rows - 1 - j) * rh, z + wave, cw + 0.01, rh + 0.01, 0.06, cc, glow: 0.15)
            }
        }
    }

    private func flagColor(_ kind: Int, _ i: Int, _ j: Int, _ cols: Int, _ rows: Int) -> V3 {
        let blue = V3(0.05, 0.22, 0.65), white = V3(0.97, 0.97, 0.97)
        switch kind {
        case 0: /* Québec : fleurdelisé */
            if i == 5 || i == 6 || j == 3 || j == 4 { return white }
            let fl: [(Int, Int)] = [(2, 1), (1, 1), (3, 1), (2, 0), (2, 2), (9, 1), (8, 1), (10, 1), (9, 0), (9, 2),
                                    (2, 6), (1, 6), (3, 6), (2, 5), (2, 7), (9, 6), (8, 6), (10, 6), (9, 5), (9, 7)]
            for p in fl where p.0 == i && p.1 == j { return white }
            return blue
        case 1: /* Mexique */
            if i < 4 { return V3(0.0, 0.5, 0.25) }
            if i > 7 { return V3(0.8, 0.1, 0.15) }
            if (i == 5 || i == 6) && (j == 3 || j == 4) { return V3(0.45, 0.3, 0.1) }
            return white
        case 2: /* Russie */
            if j < 3 { return white }
            if j < 6 { return V3(0.1, 0.25, 0.7) }
            return V3(0.8, 0.1, 0.15)
        case 3: /* Canada */
            if i < 3 || i > 8 { return V3(0.85, 0.1, 0.15) }
            let leaf: [(Int, Int)] = [(5, 1), (6, 1), (4, 2), (5, 2), (6, 2), (7, 2), (5, 3), (6, 3), (5, 4), (6, 4), (5, 5), (6, 5)]
            for p in leaf where p.0 == i && p.1 == j { return V3(0.85, 0.1, 0.15) }
            return white
        case 4: /* Acadie */
            if i < 4 {
                if (i == 1 || i == 2) && (j == 2 || j == 3) { return V3(1, 0.85, 0.2) }
                return blue
            }
            if i < 8 { return white }
            return V3(0.85, 0.1, 0.15)
        case 5: /* Texas */
            if i < 4 {
                if (i == 1 || i == 2) && (j == 3 || j == 4) { return white }
                return V3(0.05, 0.18, 0.5)
            }
            return j < 4 ? white : V3(0.8, 0.1, 0.15)
        default: /* Terre-Neuve : rose, blanc, vert */
            if i < 4 { return V3(0.0, 0.5, 0.25) }
            if i < 8 { return white }
            return V3(0.9, 0.35, 0.55)
        }
    }

    // MARK: transport

    mutating func train(_ z: Float, speed: Float, cars: Int, loco: V3, body: V3) {
        for k in 0...cars {
            let x = swrap(time * speed - Float(k) * 2.6, 40) - 20
            let isLoco = k == 0
            box(x, 0.35, z, isLoco ? 2.4 : 2.3, 1.2, 1.1, isLoco ? loco : body)
            box(x, 1.55, z, isLoco ? 1.4 : 2.0, 0.2, 1.0, V3(0.2, 0.2, 0.25))
            for w in 0..<3 { box(x - 0.7 + Float(w) * 0.7, 0.9, z + 0.56, 0.4, 0.35, 0.04, V3(1, 0.85, 0.5), glow: 0.8, layer: 1) }
        }
        box(0, 0.2, z, 42, 0.12, 1.4, V3(0.2, 0.2, 0.22))
    }

    mutating func iceberg(_ x: Float, _ z: Float, _ s: Float) {
        let col = V3(0.8, 0.95, 1.0)
        box(x, 0, z, 3 * s, 1.0 * s, 2 * s, col * 0.9)
        box(x + 0.3 * s, 1.0 * s, z, 2 * s, 1.2 * s, 1.5 * s, col)
        box(x - 0.2 * s, 2.2 * s, z, 1.0 * s, 1.0 * s, 1.0 * s, V3(0.9, 1.0, 1.0))
        box(x, 0, z, 3.6 * s, 0.5 * s, 2.6 * s, V3(0.2, 0.6, 0.9), a: 0.35, layer: 2)
    }

    mutating func boat(_ x: Float, _ z: Float, _ s: Float, hull: V3, sail: V3) {
        let bob = sin(time * 1.2 + x) * 0.1
        box(x, bob, z, 2.4 * s, 0.4 * s, 0.7 * s, hull)
        box(x, 0.4 * s + bob, z, 0.08 * s, 2.4 * s, 0.08 * s, V3(0.5, 0.35, 0.2))
        box(x + 0.4 * s, 0.6 * s + bob, z, 1.1 * s, 1.8 * s, 0.04 * s, sail)
    }

    mutating func crystals(_ x: Float, _ z: Float, _ col: V3) {
        for k in 0..<5 {
            let h = 1.2 + hh(k + Int(x * 7)) * 2.2
            box(x + Float(k) * 0.5 - 1, 0, z + hh(k + 4) * 0.8, 0.4, h, 0.4, col, glow: 0.8, a: 0.85, ry: 0.7 + Float(k), rz: (hh(k) - 0.5) * 0.4, layer: 1)
        }
    }
}

extension MetalRenderer {
    /// Fond propre à la région : large, au-dessus de la table, entre z=-12 et z=-18.
    func regionScenery(_ ai: Int, time t: Float) -> SceneryBuilder {
        var s = SceneryBuilder(time: t)
        let zb: Float = -14
        switch ai {
        case 0: /* New York */
            s.building(-12, -17, 3, 9, 2, V3(0.22, 0.24, 0.3), win: V3(1, 0.9, 0.6), seed: 1)
            s.building(-8, -17, 2.6, 12, 2, V3(0.28, 0.3, 0.36), win: V3(0.6, 0.9, 1), seed: 2)
            s.stack(-3, -17, [(3.0, 5), (2.2, 4), (1.6, 3), (1.0, 2)], col: V3(0.45, 0.45, 0.5))
            s.building(2, -17, 3, 10, 2, V3(0.25, 0.27, 0.33), win: V3(1, 0.85, 0.5), seed: 4)
            s.building(6, -16, 2.4, 8, 2, V3(0.3, 0.3, 0.36), win: V3(1, 0.7, 0.4), seed: 5)
            /* pont suspendu stylisé */
            s.box(8.5, 0, zb - 1, 0.6, 5, 0.6, V3(0.5, 0.45, 0.4)); s.box(14, 0, zb - 1, 0.6, 5, 0.6, V3(0.5, 0.45, 0.4))
            s.box(11.2, 2.4, zb - 1, 6.5, 0.2, 0.7, V3(0.35, 0.35, 0.38))
            for k in 0..<6 { s.box(8.8 + Float(k) * 1.0, 2.6, zb - 1, 0.04, 2.2 - abs(Float(k) - 2.5) * 0.5, 0.04, V3(0.8, 0.8, 0.8), glow: 0.3) }
            /* château d'eau sur toit */
            s.box(-12, 9, -17, 1.0, 0.9, 1.0, V3(0.4, 0.28, 0.18)); s.box(-12, 9.9, -17, 1.2, 0.2, 1.2, V3(0.3, 0.2, 0.12))
        case 1: /* Arizona */
            s.mesa(-10, -17, 6, 5, rgb(0.72, 0.32, 0.18))
            s.mesa(1, -17.5, 8, 6.5, rgb(0.78, 0.38, 0.2))
            s.mesa(11, -16.5, 5, 4, rgb(0.68, 0.3, 0.16))
            s.sun(6, 8, -18, 2.6, rgb(1, 0.8, 0.3))
            s.cactus(-6, zb, 3.2); s.cactus(-1, zb - 1, 2.4); s.cactus(8, zb, 3.6)
            s.house(-13, zb, 2.6, 1.6, wall: rgb(0.75, 0.5, 0.3), roof: rgb(0.55, 0.32, 0.2))
        case 2: /* Californie */
            s.sun(-8, 7.5, -18, 2.8, rgb(1, 0.55, 0.3))
            s.box(-4, 0, -17, 3, 2, 3, V3(0.2, 0.3, 0.2)); s.box(5, 0, -17, 5, 3.4, 3, V3(0.22, 0.34, 0.22))
            /* pont rouge style Golden Gate */
            s.box(3, 0, zb - 1.5, 0.7, 7.5, 0.7, V3(0.85, 0.25, 0.15)); s.box(11, 0, zb - 1.5, 0.7, 7.5, 0.7, V3(0.85, 0.25, 0.15))
            s.box(7, 3.0, zb - 1.5, 9, 0.22, 0.8, V3(0.7, 0.2, 0.15))
            for k in 0..<8 { s.box(3.6 + Float(k), 3.2, zb - 1.5, 0.04, 3.9 - abs(Float(k) - 3.5) * 0.9, 0.04, V3(0.9, 0.35, 0.2), glow: 0.3) }
            s.palm(-11, zb, 7, lean: -0.3); s.palm(-8, zb + 0.5, 6, lean: 0.2); s.palm(13, zb, 6.5, lean: -0.2)
        case 3: /* Texas */
            s.windmill(-9, zb - 1, 6); s.pumpjack(-3, zb, s: 1.2); s.pumpjack(2, zb - 1.5, s: 1.0)
            s.flag(5, 6, 3, -17, width: 6, height: 3.6)
            s.cactus(11, zb, 2.8)
            s.sun(-3, 8, -18, 2.4, rgb(1, 0.4, 0.2))
        case 4: /* Floride */
            s.building(-9, -17, 2.4, 6, 2, rgb(0.95, 0.65, 0.75), win: rgb(1, 0.95, 0.7), seed: 3)
            s.building(-5.5, -17, 2.4, 8, 2, rgb(0.55, 0.88, 0.85), win: rgb(1, 0.95, 0.7), seed: 5)
            s.building(-2, -17, 2.4, 5, 2, rgb(0.98, 0.85, 0.5), win: rgb(1, 0.8, 0.5), seed: 7)
            s.sun(7, 7.5, -18, 3, rgb(1, 0.65, 0.35))
            s.palm(-12, zb, 7); s.palm(1, zb, 6, lean: -0.3); s.palm(9, zb + 0.5, 7.5); s.palm(13, zb, 6, lean: 0.2)
            for k in 0..<3 { /* flamants roses stylisés */
                let x = 4 + Float(k) * 1.2
                s.box(x, 0, zb + 1, 0.1, 1.5, 0.1, rgb(1, 0.5, 0.6)); s.box(x, 1.4, zb + 1, 0.5, 0.5, 0.3, rgb(1, 0.55, 0.65))
            }
        case 5: /* Illinois / Chicago */
            s.stack(-6, -17, [(3.2, 5), (2.6, 4), (2.0, 4), (1.4, 4)], col: rgb(0.2, 0.2, 0.24))
            s.stack(-1, -17, [(2.4, 8), (1.8, 3)], col: rgb(0.3, 0.32, 0.38))
            s.building(4, -17, 3, 7, 2, rgb(0.28, 0.26, 0.3), win: rgb(1, 0.85, 0.5), seed: 6)
            /* métro aérien « L » */
            s.box(0, 2.4, zb, 40, 0.2, 1.2, rgb(0.3, 0.3, 0.34))
            for k in 0..<10 { s.box(-18 + Float(k) * 4, 0, zb, 0.3, 2.4, 0.3, rgb(0.3, 0.3, 0.34)) }
            let tx = swrap(t * 3, 40) - 20
            for k in 0..<3 { s.box(tx - Float(k) * 2.1, 2.6, zb, 2.0, 0.9, 1.0, rgb(0.5, 0.5, 0.58)); s.box(tx - Float(k) * 2.1, 2.9, zb + 0.51, 1.4, 0.3, 0.04, rgb(1, 0.9, 0.6), glow: 0.8, layer: 1) }
            /* sculpture en forme de haricot */
            s.box(10, 0, zb + 1, 3.2, 0.5, 1.6, rgb(0.8, 0.82, 0.88), glow: 0.3)
            s.box(10, 0.5, zb + 1, 2.7, 0.9, 1.4, rgb(0.85, 0.87, 0.92), glow: 0.4)
        case 6: /* Massachusetts */
            s.house(-11, zb, 3, 2.2, wall: rgb(0.62, 0.25, 0.2), roof: rgb(0.2, 0.2, 0.24))
            /* clocher blanc */
            s.box(-4, 0, -16, 2.0, 4.5, 2.0, rgb(0.62, 0.25, 0.2)); s.box(-4, 4.5, -16, 1.2, 2, 1.2, rgb(0.95, 0.95, 0.95)); s.box(-4, 6.5, -16, 0.7, 2.4, 0.7, rgb(0.95, 0.95, 0.95)); s.box(-4, 8.9, -16, 0.12, 1.0, 0.12, kGold)
            s.maple(3, zb, 6, leaf: rgb(0.9, 0.35, 0.1)); s.maple(8, zb - 1, 5, leaf: rgb(0.95, 0.65, 0.1)); s.maple(12, zb, 5.5, leaf: rgb(0.8, 0.15, 0.1))
            s.boat(-1, zb + 1, 1.2, hull: rgb(0.85, 0.85, 0.9), sail: rgb(0.98, 0.98, 0.98))
            s.falling(14, rgb(0.95, 0.5, 0.1), speed: 0.8, seed: 61)
        case 7: /* Colorado */
            s.mountain(-9, -18, 14, 9, rgb(0.35, 0.38, 0.45)); s.mountain(4, -18.5, 16, 11, rgb(0.4, 0.42, 0.5)); s.mountain(14, -17, 9, 6, rgb(0.33, 0.36, 0.42))
            s.pine(-6, zb, 5, snow: true); s.pine(-3, zb - 1, 4.5, snow: true); s.pine(9, zb, 5.5, snow: true)
            s.birch(-12, zb, 4, canopy: rgb(0.95, 0.8, 0.2)); s.birch(2, zb + 0.5, 4.5, canopy: rgb(0.95, 0.8, 0.2)); s.birch(13, zb + 0.5, 4, canopy: rgb(0.95, 0.8, 0.2))
        case 8: /* Yucatán */
            s.stepPyramid(0, -17, 9, steps: 9, col: rgb(0.78, 0.72, 0.58))
            s.papelPicado(5.2, zb, from: -13, to: -2); s.papelPicado(4.8, zb, from: 3, to: 13)
            /* cénote : anneau de pierre, eau turquoise, lianes */
            s.box(-9, 0, -12.5, 4.2, 0.12, 4.2, rgb(0.15, 0.75, 0.8), glow: 0.7, layer: 1)
            for k in 0..<8 { let a = Float(k) * 0.785; s.box(-9 + cos(a) * 2.3, 0, -12.5 + sin(a) * 2.3, 0.9, 0.5, 0.9, rgb(0.65, 0.6, 0.5)) }
            s.box(-9, 2.5, -12.5, 0.05, 2.5, 0.05, rgb(0.2, 0.55, 0.25)); s.box(-8.2, 3.5, -12, 0.05, 1.5, 0.05, rgb(0.2, 0.55, 0.25))
            s.palm(12, zb, 6.5); s.palm(-13, zb, 6, lean: -0.2)
        case 9: /* Jalisco */
            s.box(-4, 0, -17, 2, 6, 2, rgb(0.82, 0.62, 0.38)); s.box(-4, 6, -17, 1.3, 2.4, 1.3, rgb(0.82, 0.62, 0.38)); s.box(-4, 8.4, -17, 0.5, 1.4, 0.5, kGold)
            s.box(0, 0, -17, 2, 6, 2, rgb(0.82, 0.62, 0.38)); s.box(0, 6, -17, 1.3, 2.4, 1.3, rgb(0.82, 0.62, 0.38)); s.box(0, 8.4, -17, 0.5, 1.4, 0.5, kGold)
            s.box(-2, 0, -17, 3.4, 3.4, 2, rgb(0.9, 0.72, 0.45))
            for k in 0..<6 { s.agave(-12 + Float(k) * 1.2, zb + 1, 1.0 + hh(k) * 0.4); s.agave(5 + Float(k) * 1.4, zb, 1.1) }
            s.papelPicado(5, zb - 1, from: 3, to: 14)
        case 10: /* Mexico (CDMX) */
            s.box(-7, 0, -17, 1.2, 9, 1.2, rgb(0.9, 0.88, 0.8)); s.box(-7, 9, -17, 0.5, 1.6, 0.5, kGold, glow: 0.8, layer: 1) /* Ange de l'Indépendance */
            s.stack(0, -17, [(3, 7), (2.4, 5), (1.6, 3)], col: rgb(0.45, 0.5, 0.55))
            s.dome(7, -16, 2, rgb(0.85, 0.55, 0.2))
            s.mountain(13, -18, 9, 9, rgb(0.4, 0.38, 0.4)); s.puffs(13, 8.5, -18, n: 5)
            s.box(-12, 0, zb, 3, 0.6, 1, rgb(0.6, 0.55, 0.5)); s.box(-12, 0.6, zb, 2.2, 0.4, 0.8, rgb(0.9, 0.7, 0.2))
        case 11: /* Nuevo León / Monterrey */
            s.box(-7, 0, -18, 7, 6, 3, rgb(0.42, 0.38, 0.36)); s.box(-3.8, 0, -18, 3.5, 9, 3, rgb(0.42, 0.38, 0.36)) /* cerro de la Silla */
            s.box(-9.6, 0, -18, 3, 8, 3, rgb(0.44, 0.4, 0.38))
            for k in 0..<3 { s.box(3 + Float(k) * 2.2, 0, -16.5, 0.9, 7 + Float(k), 0.9, rgb(0.45, 0.25, 0.2)); s.puffs(3 + Float(k) * 2.2, 7 + Float(k), -16.5, n: 3) }
            s.box(12, 0, -15, 0.9, 10, 0.9, rgb(0.8, 0.8, 0.82)); s.box(12, 10, -15, 0.5, 0.8, 0.5, rgb(1, 0.6, 0.2), glow: 1.4, layer: 1)
            s.box(12, 5, -15, 0.3, 0.3, 14, rgb(0.9, 0.5, 0.2), glow: 0.8, a: 0.3, layer: 2)
        case 12: /* Oaxaca */
            s.stepPyramid(-3, -17, 10, steps: 5, col: rgb(0.75, 0.68, 0.5))
            s.house(8, zb, 3, 2.2, wall: rgb(0.95, 0.4, 0.55), roof: rgb(0.9, 0.6, 0.2)); s.house(12, zb - 1, 2.6, 2.0, wall: rgb(0.3, 0.7, 0.85), roof: rgb(0.9, 0.35, 0.2))
            s.papelPicado(5.5, zb, from: -13, to: -1); s.papelPicado(5.0, zb, from: 1, to: 13)
            /* alebrije : animal coloré stylisé */
            let ab: [V3] = [rgb(0.95, 0.3, 0.5), rgb(0.95, 0.75, 0.1), rgb(0.2, 0.7, 0.9), rgb(0.5, 0.85, 0.3)]
            for k in 0..<4 { s.box(-12 + Float(k) * 0.7, 0, zb, 0.7, 0.7 + (k == 3 ? 0.7 : 0), 0.7, ab[k], glow: 0.4) }
            s.agave(-8, zb, 1.2); s.cactus(1, zb, 2.6)
        case 13: /* Sibérie */
            s.snowdrifts(-12.5, seed: 131)
            s.birch(-12, zb, 6, canopy: rgb(0.85, 0.85, 0.7)); s.birch(-10.5, zb - 1, 5, canopy: rgb(0.85, 0.85, 0.7)); s.birch(-3, zb, 6.5, canopy: rgb(0.85, 0.85, 0.7)); s.birch(11, zb, 6, canopy: rgb(0.85, 0.85, 0.7))
            s.house(-6.5, zb - 1, 3.0, 2.0, wall: rgb(0.5, 0.3, 0.15), roof: rgb(0.4, 0.22, 0.12), snow: true)
            s.house(5, zb - 1, 3.2, 2.2, wall: rgb(0.55, 0.33, 0.16), roof: rgb(0.4, 0.22, 0.12), snow: true)
            s.puffs(-6.5, 3.6, zb - 1, n: 4); s.puffs(5, 3.8, zb - 1, n: 4)
            s.train(-17, speed: 4, cars: 5, loco: rgb(0.2, 0.3, 0.55), body: rgb(0.5, 0.15, 0.15))
            s.aurora(-18.5)
            s.falling(30, kSnow, speed: 1.2, seed: 13)
        case 14: /* Moscou */
            s.onion(0, -17, 1.6, rgb(0.85, 0.2, 0.2), rgb(0.95, 0.9, 0.7)); s.onion(-3.4, -17, 1.1, rgb(0.2, 0.55, 0.3), rgb(0.95, 0.9, 0.7))
            s.onion(3.4, -17, 1.1, rgb(0.9, 0.7, 0.2), rgb(0.85, 0.2, 0.2)); s.onion(-5.8, -17, 0.9, rgb(0.25, 0.4, 0.8), rgb(0.95, 0.9, 0.7)); s.onion(5.8, -17, 0.9, rgb(0.85, 0.4, 0.2), rgb(0.95, 0.9, 0.7))
            s.box(-12, 0, -16, 11, 4.4, 1.2, rgb(0.6, 0.15, 0.12)); s.box(12, 0, -16, 7, 4.4, 1.2, rgb(0.6, 0.15, 0.12))
            for k in 0..<2 { let x: Float = -12 + Float(k) * 5; s.box(x, 4.4, -16, 1.2, 3, 1.2, rgb(0.6, 0.15, 0.12)); s.box(x, 7.4, -16, 0.8, 1.2, 0.8, rgb(0.25, 0.4, 0.3)); s.box(x, 8.6, -16, 0.3, 0.6, 0.3, rgb(1, 0.15, 0.15), glow: 1.0, layer: 1) }
            s.snowdrifts(-13, seed: 141); s.falling(24, kSnow, speed: 1.0, seed: 14)
        case 15: /* Saint-Pétersbourg */
            s.box(0, 0, -17, 18, 4, 2, rgb(0.35, 0.6, 0.5))
            for k in 0..<12 { s.box(-8.5 + Float(k) * 1.5, 0, -15.9, 0.3, 4, 0.3, rgb(0.95, 0.95, 0.92)) }
            s.box(0, 4, -17, 18, 0.4, 2.2, rgb(0.95, 0.95, 0.92))
            s.box(-12, 0, -16.5, 1.6, 5, 1.6, rgb(0.9, 0.8, 0.5)); s.box(-12, 5, -16.5, 0.9, 3.4, 0.9, rgb(0.9, 0.8, 0.5)); s.box(-12, 8.4, -16.5, 0.14, 2.4, 0.14, kGold, glow: 0.8, layer: 1)
            s.dome(10, -16, 1.8, rgb(0.2, 0.55, 0.4))
            s.box(0, 0, zb + 1, 36, 0.1, 3, rgb(0.15, 0.4, 0.7), glow: 0.5, a: 0.8, layer: 1)
            s.box(-4, 0.2, zb + 1, 4, 0.4, 1.6, rgb(0.3, 0.3, 0.34)); s.box(4, 0.2, zb + 1, 4, 0.4, 1.6, rgb(0.3, 0.3, 0.34))
        case 16: /* Tatarstan / Kazan */
            for k in 0..<4 { let x: Float = -3.6 + Float(k % 2) * 7.2 + (k < 2 ? 0 : 0); _ = x }
            s.dome(0, -17, 2.4, rgb(0.2, 0.6, 0.85), base: rgb(0.95, 0.95, 0.95))
            for k in 0..<4 { let x: Float = k % 2 == 0 ? -4 : 4; let z: Float = k < 2 ? -16 : -18.5; s.box(x, 0, z, 0.8, 9, 0.8, rgb(0.95, 0.95, 0.95)); s.box(x, 9, z, 0.9, 1.2, 0.9, rgb(0.2, 0.6, 0.85)); s.box(x, 10.2, z, 0.14, 1.2, 0.14, kGold, glow: 0.6, layer: 1) }
            s.box(10, 0, -16, 1.6, 5, 1.6, rgb(0.95, 0.9, 0.8)); s.box(10.3, 5, -16, 1.4, 2, 1.4, rgb(0.95, 0.9, 0.8)); s.box(10.6, 7, -16, 0.9, 1.6, 0.9, rgb(0.2, 0.6, 0.85)) /* tour penchée */
            for k in 0..<9 { let x = -13 + Float(k) * 0.8; s.box(x, 0, zb + 1, 0.3, 0.9, 0.3, rgb(0.15, 0.55, 0.2)); s.box(x, 0.9, zb + 1, 0.55, 0.55, 0.4, k % 2 == 0 ? rgb(0.9, 0.2, 0.3) : rgb(0.95, 0.8, 0.2), glow: 0.3) }
            s.flag(2, 10.5, 1.5, zb - 1, width: 4.8, height: 2.9)
        case 17: /* Oural */
            s.mountain(-8, -18, 14, 5, rgb(0.28, 0.4, 0.3), snow: false); s.mountain(7, -18, 15, 6, rgb(0.3, 0.42, 0.34), snow: false)
            for k in 0..<3 { s.box(-3 + Float(k) * 2.2, 0, -16.5, 0.9, 7 + Float(k), 0.9, rgb(0.5, 0.3, 0.25)); s.puffs(-3 + Float(k) * 2.2, 7 + Float(k), -16.5, n: 4, col: rgb(0.6, 0.6, 0.65)) }
            s.box(10, 0, zb, 0.9, 5, 0.9, rgb(0.85, 0.85, 0.8)); s.box(10, 5, zb, 0.5, 0.5, 0.5, kGold) /* borne Europe–Asie */
            s.crystals(-11, zb, rgb(0.15, 0.85, 0.5)); s.crystals(4, zb + 1, rgb(0.6, 0.35, 0.95))
            s.pine(13, zb, 5, snow: true)
        case 18: /* Québec */
            /* Château Frontenac stylisé : corps de brique, tourelles, toits de cuivre vert */
            s.box(-1, 0, -17.5, 12, 6, 3, rgb(0.62, 0.42, 0.28))
            s.box(-1, 6, -17.5, 12, 1.2, 3.2, rgb(0.25, 0.55, 0.45))
            s.box(-6.5, 0, -17, 2.2, 9, 2.2, rgb(0.62, 0.42, 0.28)); s.box(-6.5, 9, -17, 2.6, 2.4, 2.6, rgb(0.25, 0.55, 0.45)); s.box(-6.5, 11.4, -17, 1.6, 1.2, 1.6, rgb(0.28, 0.6, 0.5)); s.box(-6.5, 12.6, -17, 0.12, 1.2, 0.12, kGold)
            s.box(3.5, 0, -17, 3.2, 10.5, 3, rgb(0.62, 0.42, 0.28)); s.box(3.5, 10.5, -17, 3.6, 2.6, 3.4, rgb(0.25, 0.55, 0.45)); s.box(3.5, 13.1, -17, 2.2, 1.4, 2.0, rgb(0.28, 0.6, 0.5))
            for r in 0..<4 { for k in 0..<8 { if (r + k) % 3 != 0 { s.box(-6.5 + Float(k) * 1.5, 0.7 + Float(r) * 1.3, -15.97, 0.35, 0.5, 0.04, rgb(1, 0.85, 0.5), glow: 0.9, layer: 1) } } }
            /* drapeau fleurdelisé */
            s.flag(0, 7.0, 1.8, -14.2, width: 4.4, height: 2.75)
            /* érables aux feuilles rouges, seaux d'érable */
            s.maple(-12, zb, 6.5); s.maple(-10, zb + 0.5, 5.5, leaf: rgb(0.95, 0.4, 0.1)); s.maple(13, zb, 6)
            s.box(-12.2, 0.8, zb + 0.35, 0.3, 0.35, 0.3, rgb(0.7, 0.7, 0.75)); s.box(13.2, 0.8, zb + 0.35, 0.3, 0.35, 0.3, rgb(0.7, 0.7, 0.75))
            /* cabane à sucre + fumée de l'évaporateur */
            s.house(6, zb, 3.2, 2.2, wall: rgb(0.55, 0.3, 0.15), roof: rgb(0.35, 0.18, 0.1), snow: true)
            s.box(7.2, 3.0, zb, 0.5, 1.4, 0.5, rgb(0.4, 0.3, 0.25)); s.puffs(7.2, 4.2, zb, n: 5, col: rgb(0.95, 0.95, 1))
            /* raquettes à neige : deux ovales sur un piquet */
            for k in 0..<2 {
                let x: Float = -3.5 + Float(k) * 1.4
                s.box(x, 0, zb + 0.8, 0.1, 2.2, 0.1, kBrown)
                s.box(x, 1.2, zb + 0.85, 0.5, 0.06, 0.06, rgb(0.8, 0.6, 0.3)); s.box(x, 0.6, zb + 0.85, 0.5, 0.06, 0.06, rgb(0.8, 0.6, 0.3))
                s.box(x - 0.25, 0.6, zb + 0.85, 0.06, 0.66, 0.06, rgb(0.8, 0.6, 0.3)); s.box(x + 0.25, 0.6, zb + 0.85, 0.06, 0.66, 0.06, rgb(0.8, 0.6, 0.3))
                s.box(x, 0.9, zb + 0.85, 0.5, 0.04, 0.04, rgb(0.9, 0.9, 0.85))
            }
            /* flacon de sirop d'érable (ambre) */
            s.box(0, 0, zb + 1.2, 0.8, 1.3, 0.8, rgb(0.85, 0.5, 0.05), glow: 0.6, a: 0.9, layer: 1)
            s.box(0, 1.3, zb + 1.2, 0.4, 0.3, 0.4, rgb(0.6, 0.2, 0.1))
            s.snowdrifts(-12.3, seed: 181)
            s.falling(26, rgb(0.9, 0.12, 0.1), speed: 0.7, seed: 18, size: 0.2)
        case 19: /* Colombie-Britannique */
            s.mountain(-8, -18, 15, 11, rgb(0.3, 0.38, 0.45)); s.mountain(8, -18, 14, 9, rgb(0.33, 0.4, 0.48))
            s.pine(-12, zb, 8, tone: 1.1); s.pine(-9.5, zb - 1, 7); s.pine(-6, zb, 8.5); s.pine(5, zb, 7.5); s.pine(11, zb - 1, 8)
            s.box(0, 0, zb + 1.5, 36, 0.1, 3, rgb(0.1, 0.4, 0.55), a: 0.7, layer: 2)
            s.box(-2, 1.2, zb - 1.2, 8, 0.2, 0.7, rgb(0.55, 0.55, 0.6)); s.box(-5.5, 0, zb - 1.2, 0.5, 4, 0.5, rgb(0.6, 0.6, 0.65)); s.box(1.5, 0, zb - 1.2, 0.5, 4, 0.5, rgb(0.6, 0.6, 0.65))
            for k in 0..<5 { s.box(-5.2 + Float(k) * 1.45, 1.3, zb - 1.2, 0.04, 2.6 - abs(Float(k) - 2) * 0.7, 0.04, rgb(0.8, 0.8, 0.85), glow: 0.3) }
            s.falling(30, rgb(0.7, 0.85, 1), speed: 4, seed: 19, size: 0.06)
        case 20: /* Ontario */
            s.box(-4, 0, -17, 0.9, 11, 0.9, rgb(0.8, 0.8, 0.82)); s.box(-4, 11, -17, 1.8, 1.2, 1.8, rgb(0.85, 0.85, 0.88)); s.box(-4, 12.2, -17, 0.15, 2.6, 0.15, rgb(0.9, 0.2, 0.2), glow: 1.0, layer: 1) /* tour CN */
            s.building(-9, -17, 2.8, 6, 2, rgb(0.3, 0.36, 0.45), win: rgb(1, 0.9, 0.6), seed: 8); s.building(0, -17, 3, 8, 2, rgb(0.28, 0.32, 0.4), win: rgb(0.6, 0.9, 1), seed: 9)
            /* chutes du Niagara : cascade animée */
            s.box(9, 0, -16, 10, 4, 1.2, rgb(0.35, 0.38, 0.4))
            for k in 0..<10 { let p = swrap(t * 1.4 + Float(k) * 0.37, 1); s.box(5 + Float(k), 4 - p * 4, -15.3, 0.7, 1.2, 0.2, rgb(0.9, 0.97, 1), glow: 0.6, a: 0.85, layer: 1) }
            s.puffs(9, 0.2, -15, n: 5, col: rgb(0.95, 1, 1))
            for k in 0..<5 { let x = 12 + Float(k) * 0.35; s.box(x, 0, zb + 1.2, 0.06, 0.5, 0.06, rgb(0.2, 0.5, 0.2)); s.box(x, 0.45, zb + 1.2, 0.3, 0.1, 0.3, rgb(1, 1, 1), glow: 0.3) } /* trilles */
            s.maple(-12, zb, 5.5, leaf: rgb(0.9, 0.35, 0.1)); s.maple(2, zb + 0.5, 5, leaf: rgb(0.85, 0.15, 0.1))
        case 21: /* Alberta */
            s.mountain(-6, -18.5, 18, 12, rgb(0.38, 0.42, 0.5)); s.mountain(11, -18, 12, 8, rgb(0.35, 0.4, 0.48))
            s.box(0, 0, -15.5, 1.1, 10, 1.1, rgb(0.78, 0.78, 0.8)); s.box(0, 10, -15.5, 2.0, 1.4, 2.0, rgb(0.85, 0.85, 0.88)) /* tour de Calgary */
            s.pumpjack(-9, zb, s: 1.2); s.pumpjack(-5.5, zb + 0.5, s: 1.0); s.pumpjack(8, zb, s: 1.1)
            s.wheat(-14, 14, -12.6, rows: 2, h: 0.8)
            for k in 0..<6 { s.box(-14 + Float(k) * 5, 0, zb + 1.5, 0.12, 0.8, 0.12, rgb(0.95, 0.85, 0.1), glow: 0.3) } /* canola */
        case 22: /* Manitoba */
            s.aurora(-18.5)
            s.silo(-10, -16, 6); s.silo(-8.2, -16, 6.4); s.silo(-6.4, -16, 6); s.box(-8, 0, -14.6, 5.5, 2.4, 1.4, rgb(0.6, 0.15, 0.12))
            s.dome(5, -16.5, 2, rgb(0.75, 0.72, 0.65)); s.box(5, 5.6, -16.5, 0.6, 1.4, 0.6, kGold, glow: 0.8, layer: 1) /* Golden Boy */
            for k in 0..<2 { let x: Float = 11 + Float(k) * 2; s.box(x, 0, zb, 1.8, 1.0, 0.8, rgb(0.35, 0.22, 0.14)); s.box(x + 0.9, 0.6, zb, 0.7, 0.8, 0.6, rgb(0.3, 0.2, 0.12)); s.box(x - 0.6, 0, zb + 0.2, 0.2, 0.5, 0.2, rgb(0.28, 0.18, 0.1)) } /* bisons stylisés */
            s.wheat(-14, 2, -12.7, rows: 2)
        case 23: /* Nouvelle-Écosse */
            s.lighthouse(-3, -16, 9)
            s.box(-3, 0, -15, 8, 1.2, 3, rgb(0.45, 0.45, 0.48)); s.box(-1, 0, -14, 3, 0.8, 2, rgb(0.5, 0.5, 0.53))
            s.boat(7, zb, 2.0, hull: rgb(0.15, 0.25, 0.5), sail: rgb(0.97, 0.97, 0.97)); s.boat(11, zb - 1, 1.6, hull: rgb(0.7, 0.15, 0.15), sail: rgb(0.95, 0.9, 0.8))
            for k in 0..<3 { s.box(-12 + Float(k) * 1.3, 0, zb + 1, 0.9, 0.6, 0.6, rgb(0.55, 0.4, 0.2)); s.box(-12 + Float(k) * 1.3, 0.6, zb + 1, 0.9, 0.08, 0.6, rgb(0.8, 0.2, 0.15)) } /* casiers à homard */
            s.box(0, 0, zb + 2, 36, 0.1, 3, rgb(0.1, 0.35, 0.55), a: 0.7, layer: 2)
        case 24: /* Nouveau-Brunswick */
            /* rochers Hopewell : piliers surmontés de sapins */
            for k in 0..<3 { let x = -10 + Float(k) * 3.2; s.box(x, 0, -16, 1.6, 4 + Float(k), 1.4, rgb(0.55, 0.38, 0.3)); s.box(x, 4 + Float(k), -16, 2.0, 0.6, 1.6, rgb(0.55, 0.38, 0.3)); s.pine(x, -16, 2.4) }
            /* pont couvert rouge */
            s.box(7, 0.2, zb - 1, 7, 2.2, 1.6, rgb(0.62, 0.15, 0.12)); s.box(7, 2.4, zb - 1, 7.4, 0.35, 2.0, rgb(0.35, 0.2, 0.15)); s.box(7, 0.6, zb - 0.18, 1.6, 1.2, 0.06, rgb(0.05, 0.05, 0.05))
            s.flag(4, -13.5, 3.5, -13, width: 4.8, height: 3.0)
            s.lighthouse(13, -16, 6, band: rgb(0.85, 0.2, 0.15))
            s.box(0, 0, zb + 2, 36, 0.1, 3, rgb(0.5, 0.3, 0.2), a: 0.5, layer: 2)
        case 25: /* Saskatchewan */
            s.silo(-11, -16, 7); s.silo(-9.2, -16, 7.5); s.silo(-7.4, -16, 7); s.silo(-5.6, -16, 7.6); s.box(-8.3, 0, -14.6, 6, 2.2, 1.4, rgb(0.55, 0.15, 0.12))
            s.wheat(-14, 14, -12.6, rows: 3, h: 1.0); s.sun(8, 7, -18.5, 3.2, rgb(1, 0.85, 0.3))
            /* orage lointain : ciel de la prairie */
            s.box(2, 9, -18.8, 7, 2.2, 0.4, rgb(0.3, 0.3, 0.4), a: 0.8, layer: 2)
            let flash = max(0, sin(t * 3.1)) > 0.97 ? Float(1) : Float(0)
            s.box(2.5, 5, -18.6, 0.2, 4, 0.1, rgb(1, 1, 0.8), glow: 2.0 * flash, a: flash, layer: 1)
            s.windmill(1, zb, 5)
        default: /* Terre-Neuve-et-Labrador */
            s.iceberg(-9, -17, 1.6); s.iceberg(3, -18, 1.2)
            s.lighthouse(11, -16, 8)
            let cols: [V3] = [rgb(0.9, 0.25, 0.25), rgb(0.95, 0.75, 0.15), rgb(0.2, 0.55, 0.85), rgb(0.3, 0.7, 0.4), rgb(0.85, 0.4, 0.7)]
            for k in 0..<5 { s.house(-13 + Float(k) * 3.0, zb, 2.4, 1.6, wall: cols[k], roof: cols[(k + 2) % 5] * 0.7) } /* maisons colorées */
            /* hutte de tourbe viking, discrète */
            s.box(5, 0, zb, 3.2, 1.2, 1.8, rgb(0.3, 0.42, 0.22)); s.box(5, 1.2, zb, 2.4, 0.5, 1.4, rgb(0.34, 0.46, 0.25))
            /* macareux stylisé : noir, blanc, bec orange */
            s.box(8.5, 0, zb + 1.5, 0.4, 0.7, 0.35, rgb(0.08, 0.08, 0.1)); s.box(8.5, 0.35, zb + 1.7, 0.3, 0.25, 0.1, rgb(0.97, 0.97, 0.97)); s.box(8.5, 0.5, zb + 1.9, 0.2, 0.12, 0.2, rgb(1.0, 0.55, 0.1))
            s.flag(6, -6, 3, zb - 1, width: 4.4, height: 2.8)
            s.falling(12, rgb(0.9, 0.95, 1), speed: 0.8, seed: 27)
        }
        _ = zb
        /* Les grands monuments du fond sont écrasés verticalement pour rester dans le cadre de la caméra. */
        let kTall: [Int: Float] = [0: 0.6, 5: 0.6, 7: 0.7, 10: 0.65, 11: 0.7, 14: 0.8, 15: 0.8, 16: 0.7,
                                   18: 0.5, 19: 0.7, 20: 0.55, 21: 0.6, 25: 0.9]
        if let k = kTall[ai] {
            func squash(_ arr: inout [GPUInstance]) {
                for i in 0..<arr.count where arr[i].model.columns.3.z < -15 {
                    arr[i].model.columns.1 *= k
                    arr[i].model.columns.3.y *= k
                }
            }
            squash(&s.c); squash(&s.g); squash(&s.t)
        }
        return s
    }
}

extension SceneryBuilder {
    mutating func mesa(_ x: Float, _ z: Float, _ w: Float, _ h: Float, _ col: V3) {
        let n = 4
        for k in 0..<n {
            let f = Float(k) / Float(n)
            box(x, f * h, z, w * (1 - 0.1 * Float(k)), h / Float(n) + 0.02, w * 0.5, col * (1.0 - 0.08 * Float(k % 2) + 0.05 * Float(k)))
        }
    }
}
