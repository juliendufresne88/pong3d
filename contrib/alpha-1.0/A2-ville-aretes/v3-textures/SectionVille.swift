import CPong3D
import Foundation
import Metal
import simd

// Section 05-ville, version 3 (alpha 1.0, A2-ville-aretes/v3-textures) —
// Madame Proprette Kosinski. Remplace la v2 (A2) : mêmes silhouettes, arêtes et
// densité, plus de VRAIES TEXTURES sur les gratte-ciel (verre, béton, métal,
// façades, asphalte) prises dans TextureLibrary (assets/textures-cc0, CC0
// Poly Haven / ambientCG), regroupées en deux texture2d_array mipmappées
// (albédo 1K, normales 512) : 1 seul draw, 2 échantillonnages par pixel.
// Si la bibliothèque ou un matériau manque : couche procédurale de repli.
// Les textures MODULENT le quasi-noir (#0b0f18 / #10141c) sans l'éclaircir
// au-delà de #1d2330 : le liseré #2a3a5c reste lisible.
//
// Historique v2 :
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

/// Matériaux des tours : couche du tableau de textures, nom dans TextureLibrary,
/// taille d'une tuile (unités du monde) et force de la modulation.
enum VilleMat {
    static let verre = 0, beton = 1, metal = 2, facade = 3, facade2 = 4, asphalte = 5, grille = 6
    static let count = 7
    /// Noms demandés à TextureLibrary.material(_:) (dossiers de assets/textures-cc0).
    static let names = ["facade-verre", "beton-brosse", "metal-plaque", "facade-carreaux", "facade-carreaux-2", "asphalte", "metal-grille"]
    static let labels = ["verre", "béton", "métal", "façade", "façade 2", "asphalte", "grille"]
    static let tile: [Float] = [6, 4, 3, 8, 8, 10, 2.5]
    /// Résolutions du tableau (albédo, normales).
    static let albedoSize = 1024, normalSize = 512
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
    var mat: Int = VilleMat.metal // couche du tableau de textures (VilleMat)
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
    var face: SIMD4<Float>   // x teinte, y couche de matériau, z taille de tuile (unités), w liseré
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
    /// Budget du contrat pour 05-ville dans le lot commun (instances par image).
    static let sharedBudget = 2500
    /// Capacité du tampon propre de la passe « tours ».
    static let maxBoxes = 4096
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
        var bodyMat = VilleMat.verre
        func tower(_ b: VilleBuilding, _ lx: Float, _ lz: Float, _ y0: Float, _ w: Float, _ h: Float, _ d: Float,
                   floor: Float, cell: Float, lit: Float, seedK: UInt32, mat: Int = -1) -> VilleBox {
            let (x, z) = local(b, lx, lz)
            return VilleBox(pos: SIMD3(x, y0 + h * 0.5, z), size: SIMD3(w, h, d), rotY: b.rotY, tint: 1,
                            mat: mat >= 0 ? mat : bodyMat, rim: 1,
                            seed: villeUnit(villeHash(b.winSeed ^ seedK)), floorH: floor, cellW: cell, litRatio: lit)
        }
        func plain(_ b: VilleBuilding, _ lx: Float, _ lz: Float, _ y0: Float, _ w: Float, _ h: Float, _ d: Float,
                   tint: Float = 1.15, rim: Float = 0.8, mat: Int = VilleMat.metal) -> VilleBox {
            let (x, z) = local(b, lx, lz)
            return VilleBox(pos: SIMD3(x, y0 + h * 0.5, z), size: SIMD3(w, h, d), rotY: b.rotY, tint: tint, mat: mat, rim: rim)
        }
        /* Sol de la ville (sous le plancher de la salle). */
        let side = 2 * VilleGen.rMax + 24
        boxes.append(VilleBox(pos: SIMD3(0, -1.2, 0), size: SIMD3(side, 0.2, side), rotY: 0, tint: 0.55, mat: VilleMat.asphalte, rim: 0))
        for i in 0..<buildings.count {
            var b = buildings[i]
            /* Matériau du corps : verre 40 %, façade 25 %, façade 2 15 %, béton 20 %. */
            let mh = villeUnit(villeHash(b.winSeed ^ 0x3A7E))
            bodyMat = mh < 0.40 ? VilleMat.verre : (mh < 0.65 ? VilleMat.facade : (mh < 0.80 ? VilleMat.facade2 : VilleMat.beton))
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
                boxes.append(tower(b, 0, 0, by, off * 2 - tw, 2.2, b.d * 0.4, floor: 1.1, cell: 0.8, lit: 0.85, seedK: 3, mat: VilleMat.verre))
                if det >= 1 { boxes.append(tower(b, 0, 0, by * 0.55, off * 2 - tw, 1.6, b.d * 0.35, floor: 0.8, cell: 0.8, lit: 0.7, seedK: 4, mat: VilleMat.verre)) }
            case 4: /* socle large + tour plus fine */
                let ph = max(3, b.h * 0.16)
                boxes.append(tower(b, 0, 0, 0, b.w * 1.25, ph, b.d * 1.15, floor: floorH * 1.4, cell: cell * 1.5, lit: lit + 0.15, seedK: 1, mat: VilleMat.beton))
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
                    boxes.append(plain(b, ex, ez, roofY, ew, eh, ed, tint: e == 0 ? 1.25 : 1.05, rim: 0.6, mat: e == 1 ? VilleMat.grille : VilleMat.metal))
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
                                      rotY: atan2(-sin(a), cos(a)), tint: 1.3, mat: VilleMat.grille, rim: 0.9))
                if i % 4 == 0 {
                    boxes.append(VilleBox(pos: SIMD3(cos(a) * mr, my * 0.5 - 0.6, sin(a) * mr), size: SIMD3(0.45, my, 0.45),
                                          rotY: atan2(-sin(a), cos(a)), tint: 1.2, mat: VilleMat.beton, rim: 0.8))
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
                      face: SIMD4(b.tint, Float(b.mat), VilleMat.tile[max(0, min(b.mat, VilleMat.count - 1))], b.rim), win: SIMD4(b.seed, b.floorH, b.litRatio, b.cellW))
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
    static float vh(float2 p, float s) { return fract(sin(dot(p, float2(127.1, 311.7)) + s * 74.7) * 43758.5453); }
    /* Force de la modulation par matériau : verre, béton, métal, façade, façade 2, asphalte, grille. */
    constant float MSTR[7] = {0.55, 0.80, 0.70, 0.85, 0.85, 0.60, 0.75};

    fragment float4 villeTowerPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                                 texture2d_array<float> albA [[texture(0)]],
                                 texture2d_array<float> nrmA [[texture(1)]]) {
        constexpr sampler ts(coord::normalized, address::repeat, filter::linear, mip_filter::linear, max_anisotropy(8));
        const float3 MAXF = float3(29.0, 35.0, 48.0) / 255.0;  // plafond des faces : #1d2330
        const float3 SIDE = float3(11.0, 15.0, 24.0) / 255.0;   // #0b0f18
        const float3 LIT  = float3(16.0, 20.0, 28.0) / 255.0;   // #10141c
        const float3 RIM  = float3(42.0, 58.0, 92.0) / 255.0;   // #2a3a5c
        const float3 DARKW = float3(14.0, 18.0, 27.0) / 255.0;  // #0e121b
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
        /* Faces presque noires : #0b0f18 à l'ombre, #10141c côté lumière et sur les toits... */
        float3 col = (vert ? mix(SIDE, LIT, saturate(dot(n, l) * 0.5 + 0.5)) : LIT) * tint;
        /* ... modulées par la texture du matériau (tableau mipmappé, tuile en unités du monde). */
        uint layer = min(uint(i.face.y + 0.5), 6u);
        float2 uv = fc / max(i.face.z, 0.5);
        uv.y = -uv.y;
        float3 tex = albA.sample(ts, uv, layer).rgb;
        float3 tn = nrmA.sample(ts, uv, layer).xyz * 2.0 - 1.0;
        float L = dot(tex, float3(0.299, 0.587, 0.114));
        float bump = 1.0 + 0.6 * (tn.x * 0.4 + tn.y * 0.6);
        float3 chroma = tex / max(L, 0.04);
        col *= mix(float3(1.0), (0.30 + 1.5 * L) * mix(float3(1.0), chroma, 0.30) * bump, MSTR[layer]);
        if (layer == 0u) {
            /* Verre : reflet discret du ciel, plus fort en incidence rasante. */
            float fr = pow(1.0 - saturate(abs(dot(n, v))), 3.0);
            col += u.bgTop.rgb * (0.10 + 0.5 * fr) * 0.35 + u.accent2.rgb * 0.015 * L;
        }
        col = min(col, MAXF);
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
                float3 wc = (h2 < 0.62 ? warm : (h2 < 0.94 ? cool : u.accent.rgb)) * (0.55 + 0.45 * h);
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
        float3 rimC = mix(RIM, u.accent2.rgb * 0.45, 0.18);
        float rimK = line * i.face.w * (0.40 + 0.40 * fres) * (0.65 + 0.35 * high);
        col = mix(col, rimC, saturate(rimK));

        /* Brouillard atténué : la silhouette reste lisible, les fenêtres percent. */
        float d = length(u.camera.xyz - i.world);
        float ff = saturate(1.0 - exp(-u.fog.w * 0.35 * max(d - 8.0, 0.0)));
        col = mix(col, u.fog.rgb, ff * 0.55 * (1.0 - 0.6 * saturate(emis + rimK)));
        return float4(col, 1.0);
    }
    """

    static func makePipeline(device: MTLDevice, color: MTLPixelFormat, depth: MTLPixelFormat) throws -> MTLRenderPipelineState {
        let lib = try device.makeLibrary(source: shaderSrc, options: MTLCompileOptions())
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
        return try device.makeRenderPipelineState(descriptor: d)
    }
}

/// Construit les deux tableaux de textures des tours (albédo 1K, normales 512, mipmaps)
/// à partir des textures de TextureLibrary (n'importe quelle taille / format) ; une
/// couche sans source reçoit un matériau procédural de repli (motif adapté).
enum VilleTextureArray {
    static let copySrc = """
    #include <metal_stdlib>
    using namespace metal;
    struct CO { float4 pos [[position]]; float2 uv; };
    vertex CO villeCopyVS(uint vid [[vertex_id]]) {
        float2 p = float2(float((vid << 1) & 2), float(vid & 2));
        CO o; o.pos = float4(p * 2.0 - 1.0, 0.0, 1.0); o.uv = float2(p.x, 1.0 - p.y); return o;
    }
    struct CP { int mode; int layer; int normal; int pad; };
    static float h21(float2 p) { return fract(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    static float vn(float2 p) {
        float2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
        return mix(mix(h21(i), h21(i + float2(1, 0)), f.x), mix(h21(i + float2(0, 1)), h21(i + float2(1, 1)), f.x), f.y);
    }
    /* Seams : 1 dans les joints, 0 ailleurs (motif périodique sur la tuile). */
    static float seam(float2 uv, float2 cells, float w) {
        float2 g = fract(uv * cells);
        float2 d = min(g, 1.0 - g) / cells;
        return 1.0 - smoothstep(w * 0.5, w, min(d.x, d.y));
    }
    static float hgt(float2 uv, int L) {
        float n = vn(uv * 64.0) * 0.5 + vn(uv * 16.0) * 0.3 + vn(uv * 4.0) * 0.2;
        switch (L) {
            case 0: return 1.0 - seam(uv, float2(4, 6), 0.012) + 0.02 * n;                 // verre : meneaux
            case 1: return 0.6 + 0.25 * n - 0.5 * seam(uv, float2(2, 4), 0.006);           // béton : joints de coffrage
            case 2: return 0.8 + 0.1 * vn(float2(uv.x * 4.0, uv.y * 256.0)) - 0.6 * seam(uv, float2(2, 2), 0.008); // métal brossé
            case 3: return 0.7 + 0.15 * n - 0.6 * seam(uv, float2(8, 12), 0.004);          // façade : carreaux
            case 4: return 0.7 + 0.15 * n - 0.6 * seam(uv, float2(6, 6), 0.006);           // façade 2
            case 5: return 0.5 + 0.4 * vn(uv * 180.0) * n;                                  // asphalte
            default: return 1.0 - seam(uv, float2(16, 16), 0.02);                          // grille
        }
    }
    static float3 alb(float2 uv, int L) {
        float n = vn(uv * 64.0) * 0.5 + vn(uv * 16.0) * 0.3 + vn(uv * 4.0) * 0.2;
        float h = hgt(uv, L);
        switch (L) {
            case 0: { float2 c = floor(uv * float2(4, 6)); float k = 0.8 + 0.4 * h21(c);
                      return mix(float3(0.18, 0.2, 0.22), float3(0.32, 0.4, 0.5) * k, smoothstep(0.5, 0.9, h)); }
            case 1: return float3(0.52, 0.51, 0.49) * (0.75 + 0.35 * n) * (0.6 + 0.4 * h);
            case 2: return float3(0.56, 0.58, 0.6) * (0.8 + 0.25 * h);
            case 3: { float2 c = floor(uv * float2(8, 12)); return float3(0.62, 0.58, 0.52) * (0.8 + 0.25 * h21(c)) * (0.5 + 0.5 * h); }
            case 4: { float2 c = floor(uv * float2(6, 6)); return float3(0.42, 0.44, 0.47) * (0.8 + 0.3 * h21(c)) * (0.5 + 0.5 * h); }
            case 5: return float3(0.22, 0.22, 0.23) * (0.7 + 0.6 * n);
            default: return float3(0.5, 0.5, 0.52) * (0.25 + 0.75 * h);
        }
    }
    fragment float4 villeCopyPS(CO in [[stage_in]], texture2d<float> src [[texture(0)]], constant CP &c [[buffer(0)]]) {
        constexpr sampler s(filter::linear, mip_filter::linear, address::repeat);
        if (c.mode == 1) return float4(src.sample(s, in.uv).rgb, 1.0);      // texture de la bibliothèque
        if (c.mode == 2) return float4(0.5, 0.5, 1.0, 1.0);                 // normale plate
        if (c.normal == 0) return float4(alb(in.uv, c.layer), 1.0);          // repli procédural
        float e = 1.0 / 512.0;
        float hx = hgt(in.uv + float2(e, 0), c.layer) - hgt(in.uv - float2(e, 0), c.layer);
        float hy = hgt(in.uv + float2(0, e), c.layer) - hgt(in.uv - float2(0, e), c.layer);
        float3 nn = normalize(float3(-hx * 6.0, hy * 6.0, 1.0));
        return float4(nn * 0.5 + 0.5, 1.0);
    }
    """

    /// Mode par couche : 1 texture fournie, 0 procédural ; normales : 1 fournie, 2 plate, 0 procédurale.
    static func build(device: MTLDevice, queue: MTLCommandQueue, albedo: [MTLTexture?], normal: [MTLTexture?],
                      normalMissingIsFlat: [Bool]) throws -> (MTLTexture, MTLTexture) {
        let lib = try device.makeLibrary(source: copySrc, options: MTLCompileOptions())
        guard let vs = lib.makeFunction(name: "villeCopyVS"), let fs = lib.makeFunction(name: "villeCopyPS") else {
            throw NSError(domain: "Ville", code: 3, userInfo: [NSLocalizedDescriptionKey: "copie : fonction manquante"])
        }
        let pd = MTLRenderPipelineDescriptor()
        pd.label = "VilleCopieTextures"
        pd.vertexFunction = vs; pd.fragmentFunction = fs
        pd.colorAttachments[0].pixelFormat = .rgba8Unorm
        let pso = try device.makeRenderPipelineState(descriptor: pd)
        func arr(_ size: Int) -> MTLTexture? {
            let d = MTLTextureDescriptor()
            d.textureType = .type2DArray; d.pixelFormat = .rgba8Unorm
            d.width = size; d.height = size; d.arrayLength = VilleMat.count
            d.mipmapLevelCount = Int(log2(Double(size))) + 1
            d.usage = [.renderTarget, .shaderRead]; d.storageMode = .private
            return device.makeTexture(descriptor: d)
        }
        let dd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: 1, height: 1, mipmapped: false)
        guard let A = arr(VilleMat.albedoSize), let N = arr(VilleMat.normalSize), let dummy = device.makeTexture(descriptor: dd),
              let cb = queue.makeCommandBuffer() else {
            throw NSError(domain: "Ville", code: 4, userInfo: [NSLocalizedDescriptionKey: "allocation des tableaux"])
        }
        A.label = "VilleAlbedoArray"; N.label = "VilleNormalArray"
        for (isN, tex) in [(0, A), (1, N)] {
            for L in 0..<VilleMat.count {
                let rp = MTLRenderPassDescriptor()
                rp.colorAttachments[0].texture = tex
                rp.colorAttachments[0].slice = L
                rp.colorAttachments[0].loadAction = .dontCare
                rp.colorAttachments[0].storeAction = .store
                guard let enc = cb.makeRenderCommandEncoder(descriptor: rp) else { continue }
                let src = isN == 1 ? (L < normal.count ? normal[L] : nil) : (L < albedo.count ? albedo[L] : nil)
                var mode: Int32 = src != nil ? 1 : 0
                if isN == 1 && src == nil && L < normalMissingIsFlat.count && normalMissingIsFlat[L] { mode = 2 }
                var cp: (Int32, Int32, Int32, Int32) = (mode, Int32(L), Int32(isN), 0)
                enc.setRenderPipelineState(pso)
                enc.setFragmentTexture(src ?? dummy, index: 0)
                enc.setFragmentBytes(&cp, length: 16, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                enc.endEncoding()
            }
        }
        if let blit = cb.makeBlitCommandEncoder() {
            blit.generateMipmaps(for: A)
            blit.generateMipmaps(for: N)
            blit.endEncoding()
        }
        cb.commit()
        cb.waitUntilCompleted()
        if let e = cb.error { throw e }
        return (A, N)
    }

    /// Mémoire GPU des deux tableaux (octets, mipmaps comprises).
    static var bytes: Int {
        let a = VilleMat.albedoSize * VilleMat.albedoSize * 4, n = VilleMat.normalSize * VilleMat.normalSize * 4
        return (a + n) * VilleMat.count * 4 / 3
    }
}

// <<< VILLE-GEN

/// Section 05-ville v3 (textures) : remplace la cité fil de fer (appendWireCity).
final class SectionVille: PongSection {
    let id = "05-ville"
    var replaces: Set<String> { ["wirecity"] }

    /// 0 bas, 1 normal, 2 haut (par défaut).
    var detail = 2
    private var gen: VilleGen?
    private var genKey: (UInt32, Int, SIMD3<Float>, SIMD3<Float>)?
    private var staticInst: [GPUInstance] = []
    private var staticLayers: [VilleLayer] = []
    private var dyn: [VilleInst] = []

    /* Passe propre « tours ». Trois tampons alloués dans setup ; on n'écrit
     * dans un tampon que lors d'une reconstruction (thème changé), en
     * tournant, pour ne jamais écrire dans celui que le GPU lit encore. */
    private var pipeline: MTLRenderPipelineState?
    private var cube: MTLBuffer?
    private var cubeCount = 0
    private var towerBufs: [MTLBuffer] = []
    private var towerBufIndex = 0
    private var towerCount = 0
    /* Tableaux de textures (albédo 1K, normales 512, mipmaps), construits une fois. */
    private var albArr: MTLTexture?
    private var nrmArr: MTLTexture?
    /// Matériau réellement servi pour chaque couche (« procédural » si absent de la bibliothèque).
    private(set) var materialReport: [String] = []

    /// Demande chaque matériau à TextureLibrary ; nil => couche procédurale.
    private func loadMaterials(_ k: SectionKit) -> ([MTLTexture?], [MTLTexture?], [Bool]) {
        TextureLibrary.configure(device: k.device)   // sans effet si le Renderer l'a déjà fait
        var alb: [MTLTexture?] = [], nrm: [MTLTexture?] = [], flat: [Bool] = []
        materialReport = []
        for (i, name) in VilleMat.names.enumerated() {
            let m = TextureLibrary.material(name)
            if m.source == "procédural" || m.name == "repli" {
                alb.append(nil); nrm.append(nil); flat.append(false)
                materialReport.append("\(VilleMat.labels[i]) : \(name) absent -> procédural")
            } else {
                /* Normale absente : la bibliothèque rend une texture 4x4 ; on la remplace par une normale plate. */
                let realN = m.normal.width > 4
                alb.append(m.albedo); nrm.append(realN ? m.normal : nil); flat.append(!realN)
                materialReport.append("\(VilleMat.labels[i]) : \(m.name)\(m.isFallback ? " (repli de \(name))" : "")")
            }
        }
        return (alb, nrm, flat)
    }

    func setup(_ k: SectionKit) -> Bool {
        do {
            pipeline = try VilleTowerPass.makePipeline(device: k.device, color: k.colorFormat, depth: k.depthFormat)
        } catch {
            fputs("Section 05-ville : passe des tours indisponible (\(error)) ; repli sur le lot commun\n", stderr)
            pipeline = nil
        }
        let len = VilleGen.maxBoxes * MemoryLayout<VilleTowerGPU>.stride
        for _ in 0..<3 {
            if let b = k.device.makeBuffer(length: len, options: .storageModeShared) { towerBufs.append(b) }
        }
        if towerBufs.count < 3 { pipeline = nil }
        cube = k.cube
        cubeCount = k.cubeCount
        if pipeline != nil {
            let (alb, nrm, flat) = loadMaterials(k)
            do {
                (albArr, nrmArr) = try VilleTextureArray.build(device: k.device, queue: k.queue, albedo: alb, normal: nrm,
                                                               normalMissingIsFlat: flat)
            } catch {
                fputs("Section 05-ville : tableaux de textures indisponibles (\(error)) ; repli sur le lot commun\n", stderr)
                pipeline = nil
            }
            fputs("Section 05-ville : " + materialReport.joined(separator: " ; ") + "\n", stderr)
        }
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

    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard let pipeline, let cube, let albArr, let nrmArr, towerCount > 0, towerBufIndex < towerBufs.count else { return }
        enc.setRenderPipelineState(pipeline)
        enc.setFragmentTexture(albArr, index: 0)
        enc.setFragmentTexture(nrmArr, index: 1)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(c.uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(towerBufs[towerBufIndex], offset: 0, index: 2)
        enc.setFragmentBuffer(c.uniforms, offset: 0, index: 1)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: towerCount)
    }
}
