import CPong3D
import Foundation
import Metal
import simd

// Section 05-ville (Madame Proprette Kosinski) : la ville futuriste autour de
// l'arène. Tours détaillées (fenêtres éclairées qui s'allument et s'éteignent,
// enseignes néon qui grésillent, couronnes lumineuses, balises d'aviation),
// autos volantes sur des couloirs aériens, monorail avec rame qui roule,
// hologrammes publicitaires géants, avenues lumineuses et projecteurs.
// 100 % procédural (aucun fichier, aucune texture, aucun média) et
// déterministe : même graine => même ville.
// Voir contrib/sections-20261130/05-ville/README.md.

// >>> VILLE-GEN (partie pure, sans Metal : testée seule par test-ville.sh)

/// Couche de rendu d'une instance de la ville.
enum VilleLayer: UInt8 { case opaque = 0, trans = 1, glow = 2 }

/// Une boîte : centre, dimensions, rotation autour de y (axe local z -> (sin, 0, cos), comme pg_mat4_trs).
struct VilleInst: Equatable {
    var pos: SIMD3<Float>
    var size: SIMD3<Float>
    var rotY: Float
    var rgba: SIMD4<Float>
    var glow: Float
    var layer: VilleLayer
}

struct VilleBuilding: Equatable {
    var x: Float, z: Float
    var w: Float, d: Float, h: Float
    var rotY: Float          // axe local z tourné vers le terrain
    var floors: Int
    var style: Int           // 0 tour, 1 gradins, 2 flèche, 3 toit-terrasse (pad)
    var neon: Int            // bit 1 enseigne verticale, bit 2 couronne
    var neonColor: Int       // 0 accent, 1 accent2, 2 blanc
    var winSeed: UInt32
}

struct VilleCar: Equatable {
    var line: Bool           // false : orbite ; true : ligne droite en boucle
    var radius: Float        // orbite : rayon ; ligne : décalage latéral
    var height: Float
    var speed: Float         // orbite : rad/s (signe = sens) ; ligne : unités/s
    var phase: Float
    var heading: Float
    var bob: Float
    var color: Int           // 0 accent, 1 accent2, 2 blanc, 3 ambre
}

struct VilleParams: Equatable {
    var accent = SIMD3<Float>(1.00, 0.15, 0.75)
    var accent2 = SIMD3<Float>(0.10, 0.95, 1.00)
    var body = SIMD3<Float>(0.07, 0.07, 0.11)
    var window = SIMD3<Float>(1.00, 0.82, 0.50)
    var buildings = 48       // plafonné à VilleGen.maxBuildings
    var cars = 24            // plafonné à VilleGen.maxCars
    var detail = 2           // 0 bas, 1 normal, 2 haut
}

@inline(__always) private func villeHash(_ v: UInt32) -> UInt32 {
    var x = v
    x ^= x >> 16; x = x &* 0x7feb_352d
    x ^= x >> 15; x = x &* 0x846c_a68b
    x ^= x >> 16
    return x
}
@inline(__always) private func villeHash3(_ a: UInt32, _ b: UInt32, _ c: UInt32) -> UInt32 {
    villeHash(a ^ villeHash(b ^ villeHash(c &+ 0x9e37_79b9)))
}
@inline(__always) private func villeUnit(_ h: UInt32) -> Float { Float(h >> 8) * (1.0 / 16_777_216.0) }
@inline(__always) private func villeWrap(_ x: Float, _ m: Float) -> Float {
    let r = x.truncatingRemainder(dividingBy: m)
    return r < 0 ? r + m : r
}
private struct VilleRng {
    var s: UInt32
    mutating func f() -> Float { s = villeHash(s &+ 0x6d2b_79f5); return villeUnit(s) }
    mutating func range(_ a: Float, _ b: Float) -> Float { a + (b - a) * f() }
    mutating func int(_ n: Int) -> Int { min(Int(f() * Float(n)), n - 1) }
}

struct VilleGen {
    static let maxBuildings = 64
    static let maxCars = 40
    static let rMin: Float = 42
    static let rMax: Float = 120
    static let lineLen: Float = 240
    static let tau = Float.pi * 2

    let seed: UInt32
    let p: VilleParams
    private(set) var buildings: [VilleBuilding] = []
    private(set) var cars: [VilleCar] = []
    /// Instances qui ne bougent jamais (sol, avenues, corps des tours, rails) : calculées une fois.
    private(set) var statics: [VilleInst] = []

    init(seed: UInt32, params: VilleParams = VilleParams()) {
        self.seed = seed
        var q = params
        q.buildings = max(1, min(q.buildings, VilleGen.maxBuildings))
        q.cars = max(0, min(q.cars, VilleGen.maxCars))
        q.detail = max(0, min(q.detail, 2))
        p = q
        var r = VilleRng(s: villeHash(seed ^ 0xC17F))
        /* Trois anneaux : bâtiments bas devant, moyens, gratte-ciel au fond. */
        let r0: [Float] = [44, 64, 88], r1: [Float] = [54, 78, 112]
        let h0: [Float] = [9, 16, 30], h1: [Float] = [20, 34, 64]
        let n = q.buildings
        let per = [n / 4, n / 3, n - n / 4 - n / 3]
        var k = 0
        for ring in 0..<3 where per[ring] > 0 {
            let a0 = r.f() * VilleGen.tau
            let slot = VilleGen.tau / Float(per[ring])
            for j in 0..<per[ring] {
                let a = a0 + slot * Float(j) + r.range(-0.25, 0.25) * slot
                let rad = r.range(r0[ring], r1[ring])
                let x = cos(a) * rad, z = sin(a) * rad
                let arc = slot * rad * 0.62  // largeur bornée par l'arc : pas de chevauchement
                let w = min(r.range(5, 11) + Float(ring) * 2, arc)
                let d = r.range(5, 10) + Float(ring) * 1.5
                let h = r.range(h0[ring], h1[ring])
                buildings.append(VilleBuilding(
                    x: x, z: z, w: w, d: d, h: h, rotY: atan2(-x, -z),
                    floors: max(3, Int(h / 2.2)), style: r.int(4), neon: r.int(4), neonColor: r.int(3),
                    winSeed: villeHash(seed &+ UInt32(k) &* 7919)))
                k += 1
            }
        }
        /* Autos : 3/4 en orbite (couloirs aériens), 1/4 en lignes droites. */
        for i in 0..<q.cars {
            let lane = r.int(4)
            var v = VilleCar(line: i % 4 == 3, radius: 0, height: 8 + 5.5 * Float(lane) + r.range(-0.6, 0.6),
                             speed: 0, phase: 0, heading: 0, bob: r.range(0.10, 0.45), color: r.int(4))
            if !v.line {
                v.radius = r.range(46, 95)
                let lin = r.range(14, 26)
                v.speed = (lane % 2 == 0 ? 1 : -1) * lin / v.radius
                v.phase = r.f() * VilleGen.tau
            } else {
                v.radius = r.range(-30, 30)
                v.heading = r.f() * VilleGen.tau
                v.speed = r.range(22, 34)
                v.phase = r.range(0, VilleGen.lineLen)
            }
            cars.append(v)
        }
        statics = buildStatics()
    }

    func pick(_ which: Int) -> SIMD3<Float> {
        switch which {
        case 0: return p.accent
        case 1: return p.accent2
        case 2: return SIMD3<Float>(0.95, 0.95, 1.0)
        default: return SIMD3<Float>(1.0, 0.62, 0.12)
        }
    }

    /// Point local (lx, lz) d'un bâtiment -> monde (x, z).
    @inline(__always) func local(_ b: VilleBuilding, _ lx: Float, _ lz: Float) -> (Float, Float) {
        let c = cos(b.rotY), s = sin(b.rotY)
        return (b.x + lx * c + lz * s, b.z - lx * s + lz * c)
    }

    func roofHeight(_ b: VilleBuilding) -> Float {
        b.style == 1 ? b.h * 1.32 : b.style == 2 ? b.h * 1.35 : b.h
    }

    func bodyColor(_ b: VilleBuilding) -> SIMD3<Float> {
        p.body * (0.8 + 0.4 * villeUnit(villeHash(b.winSeed ^ 0xB0D7)))
    }

    private func buildStatics() -> [VilleInst] {
        var o: [VilleInst] = []
        func e(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, _ ry: Float,
               _ c: SIMD3<Float>, _ a: Float = 1, glow: Float = 0) {
            o.append(VilleInst(pos: SIMD3(x, y, z), size: SIMD3(sx, sy, sz), rotY: ry, rgba: SIMD4(c, a), glow: glow, layer: .opaque))
        }
        /* Sol de la ville + avenues lumineuses radiales. */
        let side = 2 * VilleGen.rMax + 20
        e(0, -1.2, 0, side, 0.2, side, 0, SIMD3(0.03, 0.03, 0.05))
        for i in 0..<8 {
            let a = Float(i) * VilleGen.tau / 8 + Float.pi / 8
            let rm = (VilleGen.rMin + VilleGen.rMax) * 0.5
            e(sin(a) * rm, -1.05, cos(a) * rm, 0.5, 0.05, VilleGen.rMax - VilleGen.rMin + 10, a, i & 1 == 1 ? p.accent2 : p.accent, glow: 1)
        }
        /* Tours. */
        for b in buildings {
            let body = bodyColor(b)
            e(b.x, b.h * 0.5, b.z, b.w, b.h, b.d, b.rotY, body)
            switch b.style {
            case 1: let h2 = b.h * 0.32; e(b.x, b.h + h2 * 0.5, b.z, b.w * 0.68, h2, b.d * 0.68, b.rotY, body)
            case 2: let h2 = b.h * 0.35; e(b.x, b.h + h2 * 0.5, b.z, 0.35, h2, 0.35, b.rotY, body, glow: 0.15)
            case 3: e(b.x, b.h + 0.15, b.z, b.w * 0.6, 0.12, b.d * 0.6, b.rotY, p.accent2, glow: 0.9)
            default: break
            }
            if roofHeight(b) > 34 { e(b.x, roofHeight(b) + 0.6, b.z, 0.12, 1.2, 0.12, 0, body) } // antenne
            if p.detail == 2 { /* façade latérale : colonne de fenêtres */
                let rows = min(b.floors, 10)
                var rr = 0
                while rr < rows {
                    let y = b.h * (0.12 + 0.80 * (Float(rr) + 0.5) / Float(rows))
                    let (wx, wz) = local(b, b.w * 0.5 + 0.03, 0)
                    e(wx, y, wz, 0.06, 0.5, b.d * 0.7, b.rotY, p.window * 0.7, glow: 0.9)
                    rr += 2
                }
            }
        }
        /* Monorail : anneau de rails + pylônes. */
        if p.detail > 0 {
            let segs = p.detail == 2 ? 48 : 32
            let mr: Float = 60, my: Float = 13
            let rail = SIMD3<Float>(0.20, 0.21, 0.26)
            for i in 0..<segs {
                let a = (Float(i) + 0.5) * VilleGen.tau / Float(segs)
                e(cos(a) * mr, my, sin(a) * mr, 0.6, 0.35, VilleGen.tau * mr / Float(segs) * 1.02, atan2(-sin(a), cos(a)), rail)
                if i % 4 == 0 { e(cos(a) * mr, my * 0.5 - 0.6, sin(a) * mr, 0.4, my, 0.4, 0, rail) }
            }
        }
        return o
    }

    /// Pose de l'auto i au temps t : position et direction unitaire horizontale.
    func carPose(_ i: Int, _ t: Float) -> (SIMD3<Float>, SIMD3<Float>)? {
        guard i >= 0 && i < cars.count else { return nil }
        let v = cars[i]
        let y = v.height + v.bob * sin(t * 1.7 + Float(i))
        if !v.line {
            let a = villeWrap(v.phase + v.speed * t, VilleGen.tau)
            let s: Float = v.speed >= 0 ? 1 : -1
            return (SIMD3(cos(a) * v.radius, y, sin(a) * v.radius), SIMD3(-sin(a) * s, 0, cos(a) * s))
        }
        let u = villeWrap(v.phase + v.speed * t, VilleGen.lineLen) - VilleGen.lineLen * 0.5
        let dx = sin(v.heading), dz = cos(v.heading)
        let off = v.radius >= 0 ? v.radius + 24 : v.radius - 24  // toujours loin du terrain
        return (SIMD3(dx * u + dz * off, y + 6, dz * u - dx * off), SIMD3(dx, 0, dz))
    }

    /// Ajoute à `out` les instances qui changent avec le temps (fenêtres, néons,
    /// balises, autos, rame, hologrammes, projecteurs). beat 0...1 : pulsation musique.
    func emitDynamic(_ t: Float, beat bIn: Float, into out: inout [VilleInst]) {
        let beat = max(0, min(bIn, 1))
        func e(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, _ ry: Float,
               _ c: SIMD3<Float>, _ a: Float, glow: Float, _ l: VilleLayer) {
            out.append(VilleInst(pos: SIMD3(x, y, z), size: SIMD3(sx, sy, sz), rotY: ry, rgba: SIMD4(c, a), glow: glow, layer: l))
        }
        let rowsCap = p.detail == 0 ? 3 : (p.detail == 1 ? 6 : 10)
        let segs = p.detail == 2 ? 3 : 2
        let red = SIMD3<Float>(1, 0.12, 0.08)
        for b in buildings {
            /* Fenêtres de la façade tournée vers le terrain : chaque segment de
             * rangée s'allume / s'éteint lentement, à son rythme. */
            let rows = min(b.floors, rowsCap)
            let face = b.d * 0.5 + 0.03
            let segW = b.w * 0.86 / Float(segs)
            for r in 0..<rows {
                let y = b.h * (0.12 + 0.80 * (Float(r) + 0.5) / Float(rows))
                for s in 0..<segs {
                    let h = villeHash3(b.winSeed, UInt32(r), UInt32(s))
                    let period = 6 + 10 * villeUnit(h)
                    let epoch = UInt32(truncatingIfNeeded: Int(((t + 37 * villeUnit(h >> 3)) / period).rounded(.down)))
                    if villeUnit(villeHash3(h, epoch, 0xF00D)) >= 0.72 { continue }
                    let (wx, wz) = local(b, -b.w * 0.43 + segW * (Float(s) + 0.5), face)
                    e(wx, y, wz, segW * 0.9, 0.55, 0.06, b.rotY, p.window * (0.75 + 0.25 * villeUnit(h >> 5)), 1, glow: 0.95, .opaque)
                }
            }
            /* Néons : enseigne verticale au coin + couronne ; certains grésillent. */
            let nc = pick(b.neonColor)
            let fl = villeHash3(b.winSeed, UInt32(truncatingIfNeeded: Int((t * 9).rounded(.down))), 0x4E0E)
            var bright: Float = ((b.winSeed & 7) == 0 && villeUnit(fl) < 0.18) ? 0.15 : 1
            bright *= 0.85 + 0.3 * beat
            if b.neon & 1 != 0 {
                let (wx, wz) = local(b, b.w * 0.5 - 0.2, b.d * 0.5 + 0.25)
                let sh = b.h * 0.45
                e(wx, b.h * 0.5, wz, 0.35, sh, 0.12, b.rotY, nc, 1, glow: 1.4 * bright, .opaque)
                e(wx, b.h * 0.5, wz, 1.4, sh * 1.1, 1.0, b.rotY, nc * bright, 0.35, glow: 0, .glow)
            }
            if b.neon & 2 != 0 {
                e(b.x, b.h - 0.35, b.z, b.w + 0.12, 0.22, b.d + 0.12, b.rotY, nc, 1, glow: 1.2 * bright, .opaque)
            }
            /* Balise rouge clignotante des grandes tours. */
            let rh = roofHeight(b)
            if rh > 34 {
                let on: Float = villeWrap(t + villeUnit(b.winSeed >> 4) * 1.6, 1.6) < 0.35 ? 1 : 0.12
                e(b.x, rh + 1.3, b.z, 0.9, 0.9, 0.9, 0, red * on, 0.9, glow: 0, .glow)
            }
        }
        /* Autos volantes : carrosserie, bande néon, phares, feux arrière, traînée. */
        let shell = SIMD3<Float>(0.16, 0.17, 0.22)
        let head = SIMD3<Float>(1, 0.97, 0.85), tail = SIMD3<Float>(1, 0.1, 0.1)
        for i in 0..<cars.count {
            guard let (q, d) = carPose(i, t) else { continue }
            let ry = atan2(d.x, d.z)
            let col = pick(cars[i].color)
            e(q.x, q.y, q.z, 1.0, 0.38, 2.1, ry, shell, 1, glow: 0, .opaque)
            e(q.x, q.y - 0.21, q.z, 1.05, 0.06, 2.0, ry, col, 1, glow: 1.3, .opaque)
            e(q.x + d.x * 1.15, q.y, q.z + d.z * 1.15, 0.7, 0.25, 0.25, ry, head, 0.9, glow: 0, .glow)
            e(q.x - d.x * 1.15, q.y, q.z - d.z * 1.15, 0.8, 0.2, 0.2, ry, tail, 0.9, glow: 0, .glow)
            e(q.x - d.x * 3.2, q.y, q.z - d.z * 3.2, 0.18, 0.12, 4.0, ry, col, 0.45, glow: 0, .glow)
        }
        if p.detail == 0 { return }
        /* Rame du monorail (4 voitures). */
        let mr: Float = 60, my: Float = 13
        let ta = villeWrap(t * 0.18, VilleGen.tau)
        for k in 0..<4 {
            let a = ta - Float(k) * 0.065
            e(cos(a) * mr, my + 0.75, sin(a) * mr, 1.6, 1.1, 3.6, atan2(-sin(a), cos(a)), p.accent2, 1, glow: 0.55, .opaque)
        }
        /* Hologrammes publicitaires géants qui tournent lentement. */
        let holo = p.detail == 2 ? 6 : 4
        for i in 0..<holo {
            let h = villeHash3(seed, UInt32(i), 0x401F)
            let a = Float(i) * VilleGen.tau / Float(holo) + villeUnit(h) * 0.6
            let r = 70 + 20 * villeUnit(h >> 7)
            let y = 26 + 10 * villeUnit(h >> 11)
            let spin = t * (0.25 + 0.2 * villeUnit(h >> 13)) + Float(i)
            let pulse = 0.55 + 0.25 * sin(t * 2.3 + Float(i)) + 0.2 * beat
            let hc = i & 1 == 1 ? p.accent : p.accent2
            e(cos(a) * r, y, sin(a) * r, 9, 5, 0.12, spin, hc, 0.25 * pulse + 0.1, glow: 1, .trans)
            e(cos(a) * r, y, sin(a) * r, 9.6, 0.15, 0.15, spin, hc, 0.8, glow: 0, .glow)
        }
        /* Colonnes de lumière (projecteurs) qui balaient le ciel. */
        for i in 0..<4 {
            let a = Float(i) * VilleGen.tau / 4 + 0.4 * sin(t * 0.3 + Float(i))
            let k = 0.10 + 0.06 * sin(t * 1.1 + Float(i) * 1.7)
            e(cos(a) * 100, 45, sin(a) * 100, 1.8, 90, 1.8, 0, i & 1 == 1 ? p.accent : p.accent2, k, glow: 0, .glow)
        }
    }

    /// Toute la ville au temps t (statiques + dynamiques).
    func emit(_ t: Float, beat: Float) -> [VilleInst] {
        var out = statics
        emitDynamic(t, beat: beat, into: &out)
        return out
    }
}

// <<< VILLE-GEN

/// Section 05-ville : remplace la cité fil de fer (appendWireCity), qui
/// passait à travers les tours.
final class SectionVille: PongSection {
    let id = "05-ville"
    var replaces: Set<String> { ["wirecity"] }

    /// 0 bas (≈ 540), 1 normal (≈ 790), 2 haut (≈ 1 550 instances ; budget 2 500).
    var detail = 2
    private var gen: VilleGen?
    private var genKey: (UInt32, Int, SIMD3<Float>, SIMD3<Float>)?
    private var staticInst: [GPUInstance] = []
    private var staticLayers: [VilleLayer] = []
    private var dyn: [VilleInst] = []

    func setup(_ k: SectionKit) -> Bool { true }

    /// Matrice T * Ry * S écrite directement (pas d'allocation par instance).
    @inline(__always) private func gpu(_ v: VilleInst) -> GPUInstance {
        let c = cos(v.rotY), s = sin(v.rotY)
        let m = float4x4(SIMD4<Float>(c * v.size.x, 0, -s * v.size.x, 0),
                         SIMD4<Float>(0, v.size.y, 0, 0),
                         SIMD4<Float>(s * v.size.z, 0, c * v.size.z, 0),
                         SIMD4<Float>(v.pos.x, v.pos.y, v.pos.z, 1))
        return GPUInstance(model: m, color: v.rgba, extra: SIMD4<Float>(v.glow, 0, 0, 0))
    }

    private func put(_ i: GPUInstance, _ l: VilleLayer, _ b: inout SectionBatches) {
        switch l {
        case .opaque: b.opaqueCubes.append(i)
        case .trans: b.transCubes.append(i)
        case .glow: b.glow.append(i)
        }
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        /* Une ville par thème de couleurs, stable quand on change d'arène
         * (elle entoure toutes les salles, au loin). */
        let seed = 0x50_AE_2026 &+ UInt32(truncatingIfNeeded: c.world) &* 0x9E37_79B9
        if gen == nil || genKey!.0 != seed || genKey!.1 != detail || genKey!.2 != c.accent || genKey!.3 != c.accent2 {
            var p = VilleParams()
            p.accent = c.accent
            p.accent2 = c.accent2
            p.detail = detail
            let g = VilleGen(seed: seed, params: p)
            gen = g
            genKey = (seed, detail, c.accent, c.accent2)
            staticInst = g.statics.map(gpu)
            staticLayers = g.statics.map { $0.layer }
        }
        guard let g = gen else { return }
        for (i, l) in zip(staticInst, staticLayers) { put(i, l, &b) }
        dyn.removeAll(keepingCapacity: true)
        g.emitDynamic(c.time, beat: c.beat, into: &dyn)
        for v in dyn { put(gpu(v), v.layer, &b) }
    }
}
