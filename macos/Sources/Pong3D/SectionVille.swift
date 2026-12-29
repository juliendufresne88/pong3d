import CPong3D
import Foundation
import Metal
import simd

// Section 05-ville, version 2 (alpha 1.0, mission A2-ville-aretes) —
// Madame Proprette Kosinski. Remplace la v1 (contrib/sections-20261130/05-ville).
//
// Nouveautés v2 :
//  (a) Silhouettes des gratte-ciel : faces et côtés presque noirs
//      (#0b0f18 côtés à l'ombre, #10141c faces éclairées / toits) + liseré
//      de lumière (rim light) discret #2a3a5c le long des arêtes, plus marqué
//      en incidence rasante et en hauteur. Dessinés par une passe propre
//      (drawOpaque, nuanceur compilé à l'exécution, un seul draw instancié).
//  (b) Densité de détail plus que doublée : 96 tours (v1 : 48) en 4 anneaux,
//      5 silhouettes (gradins, flèche, jumelles + passerelle, socle), toits
//      équipés, mâts d'antenne, fenêtres dessinées par le nuanceur (des
//      dizaines de milliers, sans instance), 48 autos volantes (v1 : 24),
//      écrans de façade, bandeaux néon. Niveaux de détail : 3 niveaux CPU
//      (detail 0/1/2) + LOD par pixel dans le nuanceur (fenêtres moyennées
//      sous ~3 px, liseré d'au moins 1 px).
// 100 % procédural, aucun fichier, aucune texture. Déterministe.

// >>> VILLE-GEN (partie sans dépendance au moteur : testée seule par test-ville-v2.sh)

/// Couleurs de nuit des tours (sRGB, cible .bgra8Unorm : valeurs écrites telles quelles).
enum VilleNuit {
    static let side = SIMD3<Float>(11, 15, 24) / 255     // #0b0f18 : côtés à l'ombre
    static let lit = SIMD3<Float>(16, 20, 28) / 255      // #10141c : faces éclairées, toits
    static let rim = SIMD3<Float>(42, 58, 92) / 255      // #2a3a5c : liseré des arêtes
    static let darkWindow = SIMD3<Float>(14, 18, 27) / 255 // #0e121b : fenêtre éteinte
    static let sideHex = "#0b0f18", litHex = "#10141c", rimHex = "#2a3a5c"
}

/// Couche de rendu d'une instance du lot commun.
enum VilleLayer: UInt8 { case opaque = 0, trans = 1, glow = 2 }

/// Instance du lot commun (néons, autos, balises...) : centre, dimensions, rotation y.
struct VilleInst: Equatable {
    var pos: SIMD3<Float>
    var size: SIMD3<Float>
    var rotY: Float
    var rgba: SIMD4<Float>
    var glow: Float
    var layer: VilleLayer
}

/// Boîte de la passe « tours » (silhouettes + arêtes + fenêtres procédurales).
struct VilleBox: Equatable {
    var pos: SIMD3<Float>
    var size: SIMD3<Float>
    var rotY: Float
    var tint: Float = 1        // multiplie #0b0f18 / #10141c (équipements un peu plus clairs/sombres)
    var rim: Float = 1         // intensité du liseré (0 = aucun)
    var seed: Float = 0        // graine des fenêtres (0...1)
    var floorH: Float = 0      // hauteur d'étage ; 0 = pas de fenêtres
    var cellW: Float = 1.2     // largeur d'une fenêtre (cellule)
    var litRatio: Float = 0.5  // part des fenêtres allumées
}

/// Données GPU d'une boîte (même disposition que `VTInst` dans le nuanceur : 112 octets).
struct VilleTowerGPU {
    var model: float4x4
    var size: SIMD4<Float>   // xyz dimensions
    var face: SIMD4<Float>   // x teinte, w liseré
    var win: SIMD4<Float>    // x graine, y hauteur d'étage, z part allumée, w largeur de cellule
}

struct VilleBuilding: Equatable {
    var x: Float, z: Float
    var w: Float, d: Float, h: Float
    var rotY: Float
    var ring: Int
    var style: Int           // 0 tour, 1 gradins, 2 flèche, 3 jumelles + passerelle, 4 socle
    var neon: Int            // bit 1 enseigne verticale, 2 couronne, 4 bandeau, 8 écran de façade
    var neonColor: Int
    var winSeed: UInt32
    var roof: Float          // altitude du toit le plus haut
}

struct VilleCar: Equatable {
    var line: Bool
    var radius: Float
    var height: Float
    var speed: Float
    var phase: Float
    var heading: Float
    var bob: Float
    var color: Int
}

struct VilleParams: Equatable {
    var accent = SIMD3<Float>(1.00, 0.15, 0.75)
    var accent2 = SIMD3<Float>(0.10, 0.95, 1.00)
    var buildings = 96       // plafonné à VilleGen.maxBuildings
    var cars = 48            // plafonné à VilleGen.maxCars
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
    static let maxBuildings = 128
    static let maxCars = 64
    static let rMin: Float = 42
    static let rMax: Float = 122
    static let lineLen: Float = 240
    static let tau = Float.pi * 2
    /// Budget pour 05-ville dans le lot commun (instances par image) : 1 200 / 2 500 / 8 000 selon le palier.
    static var sharedBudget: Int { GfxProfile.current.villeBudget }
    /// Capacité du tampon propre de la passe « tours » (128 tours détaillées en Hard as Fuck).
    static let maxBoxes = 16384
    /// Marges des fenêtres (unités) : bord vertical, bas (rez-de-chaussée), haut.
    static let winMargin: Float = 0.45, winBottom: Float = 1.6, winTop: Float = 0.5

    let seed: UInt32
    let p: VilleParams
    private(set) var buildings: [VilleBuilding] = []
    private(set) var cars: [VilleCar] = []
    /// Passe « tours » : silhouettes, équipements, mâts, rails (statiques).
    private(set) var boxes: [VilleBox] = []
    /// Lot commun, partie fixe (sol, avenues, néons fixes).
    private(set) var statics: [VilleInst] = []
    /// Sommets de mâts (pour les balises clignotantes).
    private(set) var beacons: [SIMD3<Float>] = []

    init(seed: UInt32, params: VilleParams = VilleParams()) {
        self.seed = seed
        var q = params
        q.buildings = max(4, min(q.buildings, VilleGen.maxBuildings))
        q.cars = max(0, min(q.cars, VilleGen.maxCars))
        q.detail = max(0, min(q.detail, 2))
        p = q
        var r = VilleRng(s: villeHash(seed ^ 0xC17F))
        /* Quatre anneaux : bas devant, moyens, hauts, gratte-ciel au fond. */
        let r0: [Float] = [44, 58, 76, 98], r1: [Float] = [52, 70, 92, 118]
        let h0: [Float] = [8, 14, 24, 36], h1: [Float] = [18, 30, 48, 72]
        let share: [Float] = [16, 22, 28, 30]
        let n = q.buildings
        var per = share.map { Int($0 / 96 * Float(n)) }
        per[3] += n - per.reduce(0, +)
        var k = 0
        for ring in 0..<4 where per[ring] > 0 {
            let a0 = r.f() * VilleGen.tau
            let slot = VilleGen.tau / Float(per[ring])
            for j in 0..<per[ring] {
                let a = a0 + slot * Float(j) + r.range(-0.22, 0.22) * slot
                let rad = r.range(r0[ring], r1[ring])
                let x = cos(a) * rad, z = sin(a) * rad
                let arc = slot * rad * 0.60
                let w = min(r.range(4.5, 9.5) + Float(ring) * 1.2, arc)
                let d = min(r.range(4.5, 9) + Float(ring) * 1.0, (r1[ring] - r0[ring]) * 0.9 + 4)
                let h = r.range(h0[ring], h1[ring])
                buildings.append(VilleBuilding(
                    x: x, z: z, w: w, d: d, h: h, rotY: atan2(-x, -z), ring: ring,
                    style: r.int(5), neon: r.int(16), neonColor: r.int(3),
                    winSeed: villeHash(seed &+ UInt32(k) &* 7919), roof: h))
                k += 1
            }
        }
        /* Autos : 3/4 en orbite (4 couloirs), 1/4 en lignes droites. */
        for i in 0..<q.cars {
            let lane = r.int(5)
            var v = VilleCar(line: i % 4 == 3, radius: 0, height: 7 + 4.8 * Float(lane) + r.range(-0.6, 0.6),
                             speed: 0, phase: 0, heading: 0, bob: r.range(0.10, 0.45), color: r.int(4))
            if !v.line {
                v.radius = r.range(46, 100)
                v.speed = (lane % 2 == 0 ? 1 : -1) * r.range(14, 26) / v.radius
                v.phase = r.f() * VilleGen.tau
            } else {
                v.radius = r.range(-30, 30)
                v.heading = r.f() * VilleGen.tau
                v.speed = r.range(22, 34)
                v.phase = r.range(0, VilleGen.lineLen)
            }
            cars.append(v)
        }
        buildGeometry(&r)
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

    private mutating func buildGeometry(_ r: inout VilleRng) {
        let det = p.detail
        func tower(_ b: VilleBuilding, _ lx: Float, _ lz: Float, _ y0: Float, _ w: Float, _ h: Float, _ d: Float,
                   floor: Float, cell: Float, lit: Float, seedK: UInt32) -> VilleBox {
            let (x, z) = local(b, lx, lz)
            return VilleBox(pos: SIMD3(x, y0 + h * 0.5, z), size: SIMD3(w, h, d), rotY: b.rotY, tint: 1, rim: 1,
                            seed: villeUnit(villeHash(b.winSeed ^ seedK)), floorH: floor, cellW: cell, litRatio: lit)
        }
        func plain(_ b: VilleBuilding, _ lx: Float, _ lz: Float, _ y0: Float, _ w: Float, _ h: Float, _ d: Float,
                   tint: Float = 1.15, rim: Float = 0.8) -> VilleBox {
            let (x, z) = local(b, lx, lz)
            return VilleBox(pos: SIMD3(x, y0 + h * 0.5, z), size: SIMD3(w, h, d), rotY: b.rotY, tint: tint, rim: rim)
        }
        /* Sol de la ville (sous le plancher de la salle). */
        let side = 2 * VilleGen.rMax + 24
        boxes.append(VilleBox(pos: SIMD3(0, -1.2, 0), size: SIMD3(side, 0.2, side), rotY: 0, tint: 0.55, rim: 0))
        for i in 0..<buildings.count {
            var b = buildings[i]
            let floorH = r.range(0.85, 1.25)
            let cell = r.range(0.95, 1.4)
            let lit = r.range(0.30, 0.62)
            var top = b.h
            switch b.style {
            case 1: /* gradins */
                boxes.append(tower(b, 0, 0, 0, b.w, b.h, b.d, floor: floorH, cell: cell, lit: lit, seedK: 1))
                let h2 = b.h * 0.24, h3 = b.h * 0.14
                boxes.append(tower(b, 0, 0, b.h, b.w * 0.74, h2, b.d * 0.74, floor: floorH, cell: cell, lit: lit, seedK: 2))
                boxes.append(tower(b, 0, 0, b.h + h2, b.w * 0.50, h3, b.d * 0.50, floor: floorH, cell: cell, lit: lit, seedK: 3))
                top = b.h + h2 + h3
            case 2: /* flèche : couronne + aiguille */
                boxes.append(tower(b, 0, 0, 0, b.w, b.h, b.d, floor: floorH, cell: cell, lit: lit, seedK: 1))
                boxes.append(plain(b, 0, 0, b.h, b.w * 0.6, 1.4, b.d * 0.6))
                let sp = b.h * 0.32
                boxes.append(plain(b, 0, 0, b.h + 1.4, 0.45, sp, 0.45, tint: 1.3, rim: 1.2))
                top = b.h + 1.4 + sp
            case 3: /* jumelles + passerelle vitrée */
                let tw = b.w * 0.40, off = b.w * 0.30
                let h2 = b.h * r.range(0.78, 0.95)
                boxes.append(tower(b, -off, 0, 0, tw, b.h, b.d, floor: floorH, cell: cell, lit: lit, seedK: 1))
                boxes.append(tower(b, off, 0, 0, tw, h2, b.d * 0.9, floor: floorH, cell: cell, lit: lit, seedK: 2))
                let by = min(b.h, h2) * 0.62
                boxes.append(tower(b, 0, 0, by, off * 2 - tw, 2.2, b.d * 0.4, floor: 1.1, cell: 0.8, lit: 0.85, seedK: 3))
                if det >= 1 { boxes.append(tower(b, 0, 0, by * 0.55, off * 2 - tw, 1.6, b.d * 0.35, floor: 0.8, cell: 0.8, lit: 0.7, seedK: 4)) }
            case 4: /* socle large + tour plus fine */
                let ph = max(3, b.h * 0.16)
                boxes.append(tower(b, 0, 0, 0, b.w * 1.25, ph, b.d * 1.15, floor: floorH * 1.4, cell: cell * 1.5, lit: lit + 0.15, seedK: 1))
                boxes.append(tower(b, 0, 0, ph, b.w * 0.72, b.h - ph, b.d * 0.72, floor: floorH, cell: cell, lit: lit, seedK: 2))
            default:
                boxes.append(tower(b, 0, 0, 0, b.w, b.h, b.d, floor: floorH, cell: cell, lit: lit, seedK: 1))
            }
            /* Équipements de toit (climatiseurs, cabanons). */
            let roofW = (b.style == 1 ? 0.5 : (b.style == 3 ? 0.4 : (b.style == 4 ? 0.72 : 1))) * b.w
            let roofD = (b.style == 1 ? 0.5 : (b.style == 4 ? 0.72 : 1)) * b.d
            let roofY = b.style == 1 ? top : (b.style == 2 ? b.h + 1.4 : b.h)
            let lxOff: Float = b.style == 3 ? -b.w * 0.30 : 0
            if b.style != 2 {
                let nEq = det == 0 ? 0 : (det == 1 ? 2 : 3)
                for e in 0..<nEq {
                    let ew = roofW * r.range(0.18, 0.34), ed = roofD * r.range(0.18, 0.34), eh = r.range(0.6, 1.6)
                    let ex = lxOff + r.range(-0.5, 0.5) * (roofW - ew), ez = r.range(-0.5, 0.5) * (roofD - ed)
                    boxes.append(plain(b, ex, ez, roofY, ew, eh, ed, tint: e == 0 ? 1.25 : 1.05, rim: 0.6))
                }
            }
            /* Mâts d'antenne : 1 à 3 selon la hauteur et le détail. */
            if b.style != 2 {
                let tall = roofY > 28
                let nM = det == 0 ? (tall ? 1 : 0) : (det == 1 ? (tall ? 2 : 1) : (tall ? 3 : 2))
                for m in 0..<nM {
                    let mh = (tall ? r.range(4, 10) : r.range(2, 4.5)) * (m == 0 ? 1 : 0.6)
                    let mx = lxOff + r.range(-0.35, 0.35) * roofW, mz = r.range(-0.35, 0.35) * roofD
                    boxes.append(plain(b, mx, mz, roofY, 0.16, mh, 0.16, tint: 1.4, rim: 1.3))
                    if m == 0 && det >= 1 { boxes.append(plain(b, mx, mz, roofY + mh * 0.55, 1.1, 0.08, 0.08, tint: 1.4, rim: 1.0)) }
                    let (wx, wz) = local(b, mx, mz)
                    if m == 0 || tall { beacons.append(SIMD3(wx, roofY + mh + 0.15, wz)) }
                    top = max(top, roofY + mh)
                }
            } else {
                let (wx, wz) = local(b, 0, 0)
                beacons.append(SIMD3(wx, top + 0.2, wz))
            }
            b.roof = top
            buildings[i] = b
        }
        /* Monorail : anneau de rails + pylônes (dans la passe tours, avec liseré). */
        if det > 0 {
            let segs = det == 2 ? 64 : 40
            let mr: Float = 64, my: Float = 13
            for i in 0..<segs {
                let a = (Float(i) + 0.5) * VilleGen.tau / Float(segs)
                boxes.append(VilleBox(pos: SIMD3(cos(a) * mr, my, sin(a) * mr), size: SIMD3(0.7, 0.4, VilleGen.tau * mr / Float(segs) * 1.02),
                                      rotY: atan2(-sin(a), cos(a)), tint: 1.3, rim: 0.9))
                if i % 4 == 0 {
                    boxes.append(VilleBox(pos: SIMD3(cos(a) * mr, my * 0.5 - 0.6, sin(a) * mr), size: SIMD3(0.45, my, 0.45),
                                          rotY: atan2(-sin(a), cos(a)), tint: 1.2, rim: 0.8))
                }
            }
        }
        if boxes.count > VilleGen.maxBoxes { boxes.removeLast(boxes.count - VilleGen.maxBoxes) }

        /* Lot commun, partie fixe : avenues lumineuses + néons fixes. */
        var o: [VilleInst] = []
        for i in 0..<16 {
            let a = Float(i) * VilleGen.tau / 16 + Float.pi / 16
            let rm = (VilleGen.rMin + VilleGen.rMax) * 0.5
            o.append(VilleInst(pos: SIMD3(sin(a) * rm, -1.05, cos(a) * rm), size: SIMD3(i % 2 == 0 ? 0.5 : 0.25, 0.05, VilleGen.rMax - VilleGen.rMin + 10),
                               rotY: a, rgba: SIMD4(i & 1 == 1 ? p.accent2 : p.accent, 1), glow: 1, layer: .opaque))
        }
        statics = o
    }

    /// Nombre de fenêtres (cellules) dessinées par le nuanceur sur les quatre façades.
    static func windowCount(_ b: VilleBox) -> Int {
        guard b.floorH > 0 else { return 0 }
        let rows = max(0, Int((b.size.y - winBottom - winTop) / b.floorH))
        let cx = max(0, Int((b.size.x - 2 * winMargin) / b.cellW))
        let cz = max(0, Int((b.size.z - 2 * winMargin) / b.cellW))
        return rows * 2 * (cx + cz)
    }
    var windowCount: Int { boxes.reduce(0) { $0 + VilleGen.windowCount($1) } }
    var antennaCount: Int { boxes.filter { $0.size.x <= 0.2 && $0.size.z <= 0.2 && $0.size.y >= 1.5 } .count + buildings.filter { $0.style == 2 }.count }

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
        let off = v.radius >= 0 ? v.radius + 24 : v.radius - 24
        return (SIMD3(dx * u + dz * off, y + 6, dz * u - dx * off), SIMD3(dx, 0, dz))
    }

    /// Instances du lot commun qui changent avec le temps.
    func emitDynamic(_ t: Float, beat bIn: Float, into out: inout [VilleInst]) {
        let beat = max(0, min(bIn, 1))
        func e(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, _ ry: Float,
               _ c: SIMD3<Float>, _ a: Float, glow: Float, _ l: VilleLayer) {
            out.append(VilleInst(pos: SIMD3(x, y, z), size: SIMD3(sx, sy, sz), rotY: ry, rgba: SIMD4(c, a), glow: glow, layer: l))
        }
        for b in buildings {
            let nc = pick(b.neonColor)
            let fl = villeHash3(b.winSeed, UInt32(truncatingIfNeeded: Int((t * 9).rounded(.down))), 0x4E0E)
            var bright: Float = ((b.winSeed & 7) == 0 && villeUnit(fl) < 0.18) ? 0.15 : 1
            bright *= 0.85 + 0.3 * beat
            let face = b.d * 0.5 + (b.style == 4 ? b.d * 0.075 : 0) + 0.06
            if b.neon & 1 != 0 { /* enseigne verticale au coin + halo */
                let (wx, wz) = local(b, b.w * 0.5 - 0.25, b.d * 0.5 + 0.3)
                let sh = b.h * 0.42
                e(wx, b.h * 0.52, wz, 0.32, sh, 0.12, b.rotY, nc, 1, glow: 1.4 * bright, .opaque)
                e(wx, b.h * 0.52, wz, 1.3, sh * 1.1, 1.0, b.rotY, nc * bright, 0.32, glow: 0, .glow)
            }
            if b.neon & 2 != 0 && b.style != 3 { /* couronne au sommet du corps */
                let k: Float = b.style == 4 ? 0.72 : 1
                e(b.x, b.h - 0.35, b.z, b.w * k + 0.12, 0.2, b.d * k + 0.12, b.rotY, nc, 1, glow: 1.2 * bright, .opaque)
            }
            if b.neon & 4 != 0 && p.detail >= 1 { /* bandeau horizontal sur la façade */
                let (wx, wz) = local(b, 0, face)
                e(wx, b.h * 0.33, wz, b.w * 0.8, 0.14, 0.06, b.rotY, pick((b.neonColor + 1) % 3), 1, glow: 1.1 * bright, .opaque)
            }
            if b.neon & 8 != 0 && p.detail >= 1 && b.ring >= 1 { /* écran publicitaire de façade */
                let (wx, wz) = local(b, 0, face + 0.04)
                let ph = 0.5 + 0.5 * sin(t * 0.9 + Float(b.winSeed & 255))
                let col = pick(0) * ph + pick(1) * (1 - ph)
                e(wx, b.h * 0.7, wz, b.w * 0.55, b.h * 0.14, 0.05, b.rotY, col, 0.55, glow: 1, .trans)
            }
        }
        /* Balises rouges clignotantes au sommet des mâts. */
        let red = SIMD3<Float>(1, 0.12, 0.08)
        for (k, q) in beacons.enumerated() {
            let ph = villeUnit(villeHash(UInt32(k) &+ seed)) * 1.6
            let on: Float = villeWrap(t + ph, 1.6) < 0.35 ? 1 : 0.1
            e(q.x, q.y, q.z, 0.7, 0.7, 0.7, 0, red * on, 0.9, glow: 0, .glow)
        }
        /* Autos volantes : carrosserie, verrière, bande néon, phares, feux, traînée. */
        let shell = SIMD3<Float>(0.16, 0.17, 0.22), canopy = SIMD3<Float>(0.35, 0.55, 0.8)
        let head = SIMD3<Float>(1, 0.97, 0.85), tail = SIMD3<Float>(1, 0.1, 0.1)
        for i in 0..<cars.count {
            guard let (q, d) = carPose(i, t) else { continue }
            let ry = atan2(d.x, d.z)
            let col = pick(cars[i].color)
            e(q.x, q.y, q.z, 1.0, 0.38, 2.1, ry, shell, 1, glow: 0, .opaque)
            e(q.x + d.x * 0.2, q.y + 0.28, q.z + d.z * 0.2, 0.7, 0.2, 0.9, ry, canopy, 1, glow: 0.6, .opaque)
            e(q.x, q.y - 0.21, q.z, 1.05, 0.06, 2.0, ry, col, 1, glow: 1.3, .opaque)
            e(q.x + d.x * 1.15, q.y, q.z + d.z * 1.15, 0.7, 0.25, 0.25, ry, head, 0.9, glow: 0, .glow)
            e(q.x - d.x * 1.15, q.y, q.z - d.z * 1.15, 0.8, 0.2, 0.2, ry, tail, 0.9, glow: 0, .glow)
            e(q.x - d.x * 3.2, q.y, q.z - d.z * 3.2, 0.18, 0.12, 4.0, ry, col, 0.45, glow: 0, .glow)
        }
        if p.detail == 0 { return }
        /* Rame du monorail (6 voitures). */
        let mr: Float = 64, my: Float = 13
        let ta = villeWrap(t * 0.17, VilleGen.tau)
        for k in 0..<6 {
            let a = ta - Float(k) * 0.06
            e(cos(a) * mr, my + 0.8, sin(a) * mr, 1.6, 1.1, 3.6, atan2(-sin(a), cos(a)), p.accent2, 1, glow: 0.55, .opaque)
        }
        /* Hologrammes géants. */
        let holo = p.detail == 2 ? 8 : 4
        for i in 0..<holo {
            let h = villeHash3(seed, UInt32(i), 0x401F)
            let a = Float(i) * VilleGen.tau / Float(holo) + villeUnit(h) * 0.5
            let r = 72 + 22 * villeUnit(h >> 7)
            let y = 30 + 12 * villeUnit(h >> 11)
            let spin = t * (0.25 + 0.2 * villeUnit(h >> 13)) + Float(i)
            let pulse = 0.55 + 0.25 * sin(t * 2.3 + Float(i)) + 0.2 * beat
            let hc = i & 1 == 1 ? p.accent : p.accent2
            e(cos(a) * r, y, sin(a) * r, 9, 5, 0.12, spin, hc, 0.25 * pulse + 0.1, glow: 1, .trans)
            e(cos(a) * r, y, sin(a) * r, 9.6, 0.15, 0.15, spin, hc, 0.8, glow: 0, .glow)
        }
        /* Projecteurs qui balaient le ciel. */
        let nS = p.detail == 2 ? 6 : 4
        for i in 0..<nS {
            let a = Float(i) * VilleGen.tau / Float(nS) + 0.4 * sin(t * 0.3 + Float(i))
            let k = 0.08 + 0.05 * sin(t * 1.1 + Float(i) * 1.7)
            e(cos(a) * 104, 45, sin(a) * 104, 1.8, 90, 1.8, 0, i & 1 == 1 ? p.accent : p.accent2, k, glow: 0, .glow)
        }
    }

    /// Tout le lot commun au temps t (fixe + dynamique).
    func emit(_ t: Float, beat: Float) -> [VilleInst] {
        var out = statics
        emitDynamic(t, beat: beat, into: &out)
        return out
    }

    /// Matrice T * Ry * S (même convention que pg_mat4_trs).
    @inline(__always) static func model(_ pos: SIMD3<Float>, _ size: SIMD3<Float>, _ ry: Float) -> float4x4 {
        let c = cos(ry), s = sin(ry)
        return float4x4(SIMD4<Float>(c * size.x, 0, -s * size.x, 0),
                        SIMD4<Float>(0, size.y, 0, 0),
                        SIMD4<Float>(s * size.z, 0, c * size.z, 0),
                        SIMD4<Float>(pos.x, pos.y, pos.z, 1))
    }

    static func gpu(_ b: VilleBox) -> VilleTowerGPU {
        VilleTowerGPU(model: model(b.pos, b.size, b.rotY), size: SIMD4(b.size, 0),
                      face: SIMD4(b.tint, 0, 0, b.rim), win: SIMD4(b.seed, b.floorH, b.litRatio, b.cellW))
    }
}

/// Passe « tours » : nuanceur (chaîne compilée à l'exécution) et pipeline.
enum VilleTowerPass {
    static let shaderSrc = """
    #include <metal_stdlib>
    using namespace metal;
    struct Uniforms {
        float4x4 viewProj; float4 camera; float4 light; float4 params; float4 lightColor;
        float4 fog; float4 bgTop; float4 bgBottom; float4 accent; float4 accent2; float4 screen;
        float4x4 invViewProj; float4 cc0; float4 ballPos; float4 ballRgb; float4x4 lightViewProj;
    };
    struct VTInst { float4x4 model; float4 size; float4 face; float4 win; };
    struct VIn { float3 pos [[attribute(0)]]; float3 nrm [[attribute(1)]]; };
    struct VOut {
        float4 pos [[position]];
        float3 world; float3 lpos; float3 lnrm; float3 wnrm;
        float4 size [[flat]]; float4 face [[flat]]; float4 win [[flat]];
    };
    vertex VOut villeTowerVS(VIn in [[stage_in]], constant Uniforms &u [[buffer(1)]],
                             const device VTInst *inst [[buffer(2)]], uint iid [[instance_id]]) {
        VTInst it = inst[iid];
        float4 w = it.model * float4(in.pos, 1.0);
        VOut o;
        o.pos = u.viewProj * w; o.world = w.xyz; o.lpos = in.pos; o.lnrm = in.nrm;
        o.wnrm = normalize((it.model * float4(in.nrm, 0.0)).xyz);
        o.size = it.size; o.face = it.face; o.win = it.win;
        return o;
    }
    vertex float4 villeTowerShadowVS(VIn in [[stage_in]], constant Uniforms &u [[buffer(1)]],
                                     const device VTInst *inst [[buffer(2)]], uint iid [[instance_id]]) {
        VTInst it = inst[iid];
        float4 w = it.model * float4(in.pos, 1.0);
        return u.lightViewProj * w;
    }
    static float vh(float2 p, float s) { return fract(sin(dot(p, float2(127.1, 311.7)) + s * 74.7) * 43758.5453); }

    static float villeShadow(float3 world, constant Uniforms &u,
                             depth2d<float> map, sampler shadowSamp) {
        if (u.cc0.z < 0.5) return 1.0;
        float4 lp = u.lightViewProj * float4(world, 1.0);
        float3 p = lp.xyz / max(lp.w, 1e-5);
        float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z < 0.0 || p.z > 1.0) return 1.0;
        float d = map.sample(shadowSamp, uv);
        return (p.z - 0.0015 > d) ? 0.38 : 1.0;
    }

    constexpr sampler villeEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));
    static float2 villeEquirectUV(float3 d) {
        float2 e;
        e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
        e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
        return e;
    }

    fragment float4 villeTowerPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                                 texture2d<float> envMap [[texture(5)]],
                                 depth2d<float> shadowMap [[texture(6)]],
                                 sampler shadowSamp [[sampler(1)]]) {
        float3 SIDE = float3(11.0, 15.0, 24.0) / 255.0;   // #0b0f18
        float3 LIT  = float3(16.0, 20.0, 28.0) / 255.0;   // #10141c
        float3 RIM  = float3(42.0, 58.0, 92.0) / 255.0;   // #2a3a5c
        float3 DARKW = float3(14.0, 18.0, 27.0) / 255.0;  // #0e121b
        /* Hard as Fuck (cc0.z) : ces octets sont sRGB. La cible rgba16Float
           est lue comme du linéaire par gradePS. Léger et Moyen gardent
           les teintes d'affichage pour bgra8Unorm. */
        if (u.cc0.z > 0.5) {
            SIDE = pow(max(SIDE, float3(0.0)), float3(2.2));
            LIT = pow(max(LIT, float3(0.0)), float3(2.2));
            RIM = pow(max(RIM, float3(0.0)), float3(2.2));
            DARKW = pow(max(DARKW, float3(0.0)), float3(2.2));
        }
        float3 an = abs(i.lnrm);
        float3 sz = i.size.xyz;
        bool vert = an.y < 0.5;
        float2 fc; float2 fs; float faceId;
        if (!vert) { fc = i.lpos.xz * sz.xz; fs = sz.xz; faceId = 4.0; }
        else if (an.x > 0.5) { fc = float2(i.lpos.z * sz.z, (i.lpos.y + 0.5) * sz.y); fs = float2(sz.z, sz.y); faceId = i.lnrm.x > 0.0 ? 0.0 : 1.0; }
        else { fc = float2(i.lpos.x * sz.x, (i.lpos.y + 0.5) * sz.y); fs = float2(sz.x, sz.y); faceId = i.lnrm.z > 0.0 ? 2.0 : 3.0; }

        float3 n = normalize(i.wnrm);
        float3 v = normalize(u.camera.xyz - i.world);
        float3 l = normalize(u.light.xyz);
        float tint = i.face.x;
        /* Faces presque noires : #0b0f18 à l'ombre, #10141c côté lumière et sur les toits. */
        float3 col = (vert ? mix(SIDE, LIT, saturate(dot(n, l) * 0.5 + 0.5)) : LIT) * tint;
        float emis = 0.0;

        /* Fenêtres procédurales (façades verticales seulement). */
        float floorH = i.win.y;
        if (vert && floorH > 0.0) {
            float cw = i.win.w;
            float xr = fc.x + fs.x * 0.5;
            bool inArea = xr > 0.45 && xr < fs.x - 0.45 && fc.y > 1.6 && fc.y < fs.y - 0.5;
            if (inArea) {
                float2 g = float2((xr - 0.45) / cw, (fc.y - 1.6) / floorH);
                float2 id = floor(g);
                float2 f = fract(g);
                float h = vh(id + faceId * 17.0, i.win.x);
                float h2 = vh(id.yx + 3.1 + faceId, i.win.x + 1.7);
                float period = 8.0 + 16.0 * h2;
                float epoch = floor((u.params.y + 37.0 * h) / period);
                float on = step(vh(float2(epoch, id.x + id.y * 7.0 + faceId), i.win.x + 0.3), i.win.z);
                float2 fw = fwidth(g);
                float2 a0 = smoothstep(float2(0.16, 0.20) - fw, float2(0.16, 0.20) + fw, f);
                float2 a1 = 1.0 - smoothstep(float2(0.84, 0.80) - fw, float2(0.84, 0.80) + fw, f);
                float mask = a0.x * a0.y * a1.x * a1.y;
                float3 warm = float3(1.0, 0.80, 0.48), cool = float3(0.55, 0.78, 1.0);
                float3 winAccent = u.accent.rgb;
                /* Hard as Fuck : warm, cool et l'accent de palette sont encore
                   des teintes d'affichage. DARKW est déjà linéaire. */
                if (u.cc0.z > 0.5) {
                    warm = pow(max(warm, float3(0.0)), float3(2.2));
                    cool = pow(max(cool, float3(0.0)), float3(2.2));
                    winAccent = pow(max(winAccent, float3(0.0)), float3(2.2));
                }
                float3 wc = (h2 < 0.62 ? warm : (h2 < 0.94 ? cool : winAccent)) * (0.55 + 0.45 * h);
                float3 wcol = mix(DARKW, wc, on);
                /* LOD : sous ~3 px par fenêtre, on passe à la teinte moyenne (pas de scintillement). */
                float lod = smoothstep(0.30, 0.70, max(fw.x, fw.y));
                float3 nearC = mix(col, wcol, mask);
                float3 avgC = mix(col, mix(DARKW, wc, i.win.z), 0.41);
                col = mix(nearC, avgC, lod);
                emis = mix(on * mask, i.win.z * 0.41, lod);
            }
        }

        /* Liseré de lumière le long des arêtes (pas l'arête du bas des façades). */
        float2 de = fs * 0.5 - abs(vert ? float2(fc.x, fc.y - fs.y * 0.5) : fc);
        if (vert) de.y = fs.y - fc.y;
        float edge = min(de.x, de.y);
        float px = max(fwidth(edge), 1e-4);
        float lw = max(0.05, px);                        // au moins 1 pixel
        float line = 1.0 - smoothstep(lw * 0.5, lw * 1.6, edge);
        float fres = pow(1.0 - saturate(abs(dot(n, v))), 2.0);
        float high = saturate(i.world.y / 60.0);
        /* Liseré : accent2 d'affichage. Hard as Fuck linéarise une fois.
           RIM est déjà linéaire. Léger et Moyen gardent le sRGB. */
        float3 acc2 = u.accent2.rgb;
        if (u.cc0.z > 0.5) acc2 = pow(max(acc2, float3(0.0)), float3(2.2));
        float3 rimC = mix(RIM, acc2 * 0.45, 0.18);
        float rimK = line * i.face.w * (0.40 + 0.40 * fres) * (0.65 + 0.35 * high);
        col = mix(col, rimC, saturate(rimK));
        if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
            float3 r = reflect(-v, n);
            float lod = 0.42 * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
            float3 env = envMap.sample(villeEnv, villeEquirectUV(r), level(lod)).rgb;
            col += env * fres * 0.18;
        }

        /* Brouillard atténué : la silhouette reste lisible, les fenêtres percent. */
        float d = length(u.camera.xyz - i.world);
        float ff = saturate(1.0 - exp(-u.fog.w * 0.35 * max(d - 8.0, 0.0)));
        /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
           La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
        float3 fogC = u.fog.rgb;
        if (u.cc0.z > 0.5) fogC = pow(max(fogC, float3(0.0)), float3(2.2));
        col = mix(col, fogC, ff * 0.55 * (1.0 - 0.6 * saturate(emis + rimK)));
        col *= villeShadow(i.world, u, shadowMap, shadowSamp);
        return float4(col, 1.0);
    }
    """

    static func makePipeline(device: MTLDevice, color: MTLPixelFormat, depth: MTLPixelFormat) throws -> MTLRenderPipelineState {
        let lib = try MetalPack.library(device: device, source: shaderSrc, needs: ["villeTowerVS", "villeTowerPS", "villeTowerShadowVS"], options: KrackheadM5Ceiling.compileOptions())
        guard let vs = lib.makeFunction(name: "villeTowerVS"), let fs = lib.makeFunction(name: "villeTowerPS") else {
            throw NSError(domain: "Ville", code: 1, userInfo: [NSLocalizedDescriptionKey: "fonction Metal manquante"])
        }
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3; vd.attributes[0].offset = 0; vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3; vd.attributes[1].offset = 12; vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24
        let d = MTLRenderPipelineDescriptor()
        d.label = "VilleTours"
        d.vertexFunction = vs
        d.fragmentFunction = fs
        d.vertexDescriptor = vd
        d.colorAttachments[0].pixelFormat = color
        d.depthAttachmentPixelFormat = depth
        d.rasterSampleCount = RenderTarget.sampleCount
        return try device.makeRenderPipelineState(descriptor: d)
    }

    static func makeShadowPipeline(device: MTLDevice) throws -> MTLRenderPipelineState {
        let lib = try MetalPack.library(device: device, source: shaderSrc, needs: ["villeTowerVS", "villeTowerPS", "villeTowerShadowVS"], options: KrackheadM5Ceiling.compileOptions())
        guard let vs = lib.makeFunction(name: "villeTowerShadowVS") else {
            throw NSError(domain: "Ville", code: 2, userInfo: [NSLocalizedDescriptionKey: "fonction Metal manquante"])
        }
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3; vd.attributes[0].offset = 0; vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3; vd.attributes[1].offset = 12; vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24
        let d = MTLRenderPipelineDescriptor()
        d.label = "VilleToursOmbre"
        d.vertexFunction = vs
        d.vertexDescriptor = vd
        d.depthAttachmentPixelFormat = .depth32Float
        return try device.makeRenderPipelineState(descriptor: d)
    }
}

// <<< VILLE-GEN

/// Section 05-ville v2 : remplace la cité fil de fer (appendWireCity).
final class SectionVille: PongSection {
    let id = "05-ville"
    var replaces: Set<String> { ["wirecity"] }

    /// 0 bas, 1 normal, 2 haut : suit le palier Graphismes.
    var detail: Int { GfxProfile.current.villeDetail }
    /// Tours dessinées hors du lot commun (0 si elles y sont déjà).
    var benchExtraInstances: Int { pipeline != nil ? towerCount : 0 }
    private var gen: VilleGen?
    private var genKey: (UInt32, Int, SIMD3<Float>, SIMD3<Float>)?
    private var staticInst: [GPUInstance] = []
    private var staticLayers: [VilleLayer] = []
    private var dyn: [VilleInst] = []

    /* Passe propre « tours ». Trois tampons alloués dans setup ; on n'écrit
     * dans un tampon que lors d'une reconstruction (thème changé), en
     * tournant, pour ne jamais écrire dans celui que le GPU lit encore. */
    private var pipeline: MTLRenderPipelineState?
    private var shadowPipeline: MTLRenderPipelineState?
    private var cube: MTLBuffer?
    private var cubeCount = 0
    private var towerBufs: [MTLBuffer] = []
    private var towerBufIndex = 0
    private var towerCount = 0

    func setup(_ k: SectionKit) -> Bool {
        do {
            pipeline = try VilleTowerPass.makePipeline(device: k.device, color: k.colorFormat, depth: k.depthFormat)
        } catch {
            fputs("Section 05-ville : passe des tours indisponible (\(error)) ; repli sur le lot commun\n", stderr)
            pipeline = nil
        }
        if GfxProfile.current.level == Int(PG_GFX_HARD) {
            shadowPipeline = try? VilleTowerPass.makeShadowPipeline(device: k.device)
        }
        let len = VilleGen.maxBoxes * MemoryLayout<VilleTowerGPU>.stride
        for _ in 0..<3 {
            if let b = k.device.makeBuffer(length: len, options: .storageModeShared) { towerBufs.append(b) }
        }
        if towerBufs.count < 3 { pipeline = nil }
        cube = k.cube
        cubeCount = k.cubeCount
        return true
    }

    private func put(_ i: GPUInstance, _ l: VilleLayer, _ b: inout SectionBatches) {
        switch l {
        case .opaque: b.opaqueCubes.append(i)
        case .trans: b.transCubes.append(i)
        case .glow: b.glow.append(i)
        }
    }

    @inline(__always) private func gpu(_ v: VilleInst) -> GPUInstance {
        GPUInstance(model: VilleGen.model(v.pos, v.size, v.rotY), color: v.rgba, extra: SIMD4<Float>(v.glow, 0, 0, 0))
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        let seed = 0x50_AE_2026 &+ UInt32(truncatingIfNeeded: c.world) &* 0x9E37_79B9
        if gen == nil || genKey!.0 != seed || genKey!.1 != detail || genKey!.2 != c.accent || genKey!.3 != c.accent2 {
            var p = VilleParams()
            p.accent = c.accent
            p.accent2 = c.accent2
            p.detail = detail
            p.buildings = GfxProfile.current.villeBuildings
            p.cars = GfxProfile.current.villeCars
            let g = VilleGen(seed: seed, params: p)
            gen = g
            genKey = (seed, detail, c.accent, c.accent2)
            staticInst = g.statics.map(gpu)
            staticLayers = g.statics.map { $0.layer }
            if pipeline != nil, !towerBufs.isEmpty {
                towerBufIndex = (towerBufIndex + 1) % towerBufs.count
                let n = min(g.boxes.count, VilleGen.maxBoxes)
                let dst = towerBufs[towerBufIndex].contents().bindMemory(to: VilleTowerGPU.self, capacity: n)
                for i in 0..<n { dst[i] = VilleGen.gpu(g.boxes[i]) }
                towerCount = n
            }
        }
        guard let g = gen else { return }
        var used = 0
        func add(_ i: GPUInstance, _ l: VilleLayer) {
            guard used < VilleGen.sharedBudget else { return }  // filet : budget du contrat
            put(i, l, &b); used += 1
        }
        if pipeline == nil {
            /* Repli : silhouettes dans le lot commun (couleur de nuit, sans fenêtres ni liseré). */
            for x in g.boxes {
                add(GPUInstance(model: VilleGen.model(x.pos, x.size, x.rotY), color: SIMD4(VilleNuit.lit * x.tint, 1),
                                extra: SIMD4<Float>(0, 0, 0, 0)), .opaque)
            }
        }
        for (i, l) in zip(staticInst, staticLayers) { add(i, l) }
        dyn.removeAll(keepingCapacity: true)
        g.emitDynamic(c.time, beat: c.beat, into: &dyn)
        for v in dyn { add(gpu(v), v.layer) }
    }

    func castShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer) {
        guard let shadowPipeline, let cube, towerCount > 0, towerBufIndex < towerBufs.count else { return }
        enc.setRenderPipelineState(shadowPipeline)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(towerBufs[towerBufIndex], offset: 0, index: 2)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: towerCount)
    }

    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard let pipeline, let cube, towerCount > 0, towerBufIndex < towerBufs.count else { return }
        enc.setRenderPipelineState(pipeline)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(c.uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(towerBufs[towerBufIndex], offset: 0, index: 2)
        enc.setFragmentBuffer(c.uniforms, offset: 0, index: 1)
        enc.setFragmentTexture(c.envMap ?? TextureLibrary.neutralEnv, index: 5)
        KrackheadTowerHdri.bind(enc, envMap: c.envMap ?? TextureLibrary.neutralEnv)
        KrackheadShadowGapsLatest.bind(enc, map: c.shadowMap, sampler: c.shadowSampler)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: towerCount)
    }
}
