// Krackhead Productions.
// origin/main de juliendufresne88/pong3d, lu pour ce fichier. Hard as Fuck, M5 Max.
//
// Ce que main fait déjà :
// FouleStand pose 24 rangs × 2 files × 43 places = 2 064 sièges. Le self-test
// de FouleCulture fige « plafond visages 2064 ». Le râteau est à 25°, le pas
// de rang 0,800, le premier rang le plus près du terrain.
// FouleCulture.nation ne connaît que 4 nations : États-Unis (salles 0…7),
// Mexique (8…12), Russie (13…17), Canada (18…26), sur 27 salles.
// SectionFoule reconstruit un spectateur par siège, avec tenue, peau, cheveux,
// chapeau, écharpe, drapeau et boisson. Le LOD du siège vaut 0, 2 ou 4 selon
// le rang : jambes, bras, chapeau et écharpe disparaissent dès lod > 2.
// GfxProfile.hard pose crowdBudget 12 000, crowdSpacing 0,8, crowdFullDetail true,
// instanceCap 163 840, rgba16Float, MSAA 4, EDR, 120 Hz. SectionFoule prend
// alors max(crowdBudget, InstanceBudget.crowdCeiling) = 65 280 instances.
// Renderer.splitCrowd sépare les cubes et les sphères de foule, puis deux
// drawPrimitives instanciés (rCrowdC sur le cube, rCrowdS sur la sphère).
// FouleFaceBank alloue pg_face_seats_per_arena() visages, un par siège actuel.
// L'agitation locale reste 1,35, l'adversaire 1.
//
// Ce que ce fichier ajoute :
// 12 288 places (48 rangs × 4 files × 64 créneaux), plus dense que 2 064.
// 16 nations, plus que les 4 actuelles. Les 4 de main restent en tête.
// Détail complet sur chaque place : lod forcé à 0, jambes, bras, torse,
// veste, écharpe, tête, cheveux, chapeau, visage. Aucun rang du fond n'est
// simplifié.
// Un seul draw instancié : cubes et sphères partagent le même tampon
// d'instances, et un drawPrimitives parcourt max(cubeCount, sphereCount)
// sommets. meshPad.x choisit le maillage. extra.y reste le lod, forcé à 0,
// pour que crowdPS garde le détail visage complet. Le fragment reste
// crowdPS de main, visages compris.
// Le plafond d'instances de ce lot est 163 840, celui de GfxProfile.hard.
// Drapeaux et chapeaux de nation portent le pire compte au-delà de 131 072.
//
// Coller à côté de SectionFoule. Hard as Fuck seulement.
// KrackheadPointFrame.frame n'est pas réécrit.

import Foundation
import Metal
import simd

enum KrackheadCrowdCeiling {
    static let tempo = "Hard as Fuck"
    static let rows = 48
    static let files = 4
    static let slots = 64
    /// 48 × 4 × 64. Main s'arrête à 2 064.
    static let seatCount = rows * files * slots
    static let nationCount = 16
    /// Même plafond que GfxProfile.hard.instanceCap.
    static let instanceCap = 163_840
    static let localAgitation: Float = 1.35
    static let awayAgitation: Float = 1
    static let shadeStride = 32

    static let depth: Float = 0.800
    static let pitch: Float = 0.360
    static let fileInset: Float = 0.220
    static let fileGap: Float = 0.200
    static let stagger: Float = 0.180
    static let floorTop: Float = 0.400
    static let front: Float = -38
    static var riser: Float { depth * tan(25 * .pi / 180) }

    struct Nation {
        var code: String
        var cloth: SIMD3<Float>
        var trim: SIMD3<Float>
        var skinBias: Float
        var hairBias: Float
    }

    /// Les 4 nations de main, puis 12 de plus. L'ordre est stable.
    static let nations: [Nation] = [
        Nation(code: "USA", cloth: SIMD3(0.10, 0.22, 0.62), trim: SIMD3(0.85, 0.12, 0.16), skinBias: 0.42, hairBias: 0.40),
        Nation(code: "MEX", cloth: SIMD3(0.05, 0.45, 0.22), trim: SIMD3(0.85, 0.12, 0.14), skinBias: 0.62, hairBias: 0.18),
        Nation(code: "RUS", cloth: SIMD3(0.72, 0.12, 0.16), trim: SIMD3(0.92, 0.92, 0.94), skinBias: 0.22, hairBias: 0.48),
        Nation(code: "CAN", cloth: SIMD3(0.75, 0.08, 0.10), trim: SIMD3(0.96, 0.96, 0.96), skinBias: 0.34, hairBias: 0.44),
        Nation(code: "JPN", cloth: SIMD3(0.72, 0.05, 0.12), trim: SIMD3(0.96, 0.96, 0.96), skinBias: 0.38, hairBias: 0.12),
        Nation(code: "BRA", cloth: SIMD3(0.05, 0.45, 0.18), trim: SIMD3(0.95, 0.82, 0.10), skinBias: 0.58, hairBias: 0.22),
        Nation(code: "FRA", cloth: SIMD3(0.05, 0.20, 0.55), trim: SIMD3(0.85, 0.10, 0.18), skinBias: 0.36, hairBias: 0.38),
        Nation(code: "SEN", cloth: SIMD3(0.05, 0.45, 0.22), trim: SIMD3(0.95, 0.78, 0.10), skinBias: 0.78, hairBias: 0.10),
        Nation(code: "KOR", cloth: SIMD3(0.10, 0.28, 0.62), trim: SIMD3(0.90, 0.15, 0.18), skinBias: 0.37, hairBias: 0.14),
        Nation(code: "SWE", cloth: SIMD3(0.15, 0.35, 0.70), trim: SIMD3(0.95, 0.82, 0.15), skinBias: 0.18, hairBias: 0.62),
        Nation(code: "NGA", cloth: SIMD3(0.10, 0.45, 0.18), trim: SIMD3(0.96, 0.96, 0.96), skinBias: 0.80, hairBias: 0.08),
        Nation(code: "ARG", cloth: SIMD3(0.45, 0.70, 0.90), trim: SIMD3(0.96, 0.96, 0.96), skinBias: 0.40, hairBias: 0.28),
        Nation(code: "GER", cloth: SIMD3(0.15, 0.15, 0.16), trim: SIMD3(0.90, 0.75, 0.10), skinBias: 0.24, hairBias: 0.50),
        Nation(code: "ITA", cloth: SIMD3(0.10, 0.42, 0.22), trim: SIMD3(0.95, 0.95, 0.95), skinBias: 0.41, hairBias: 0.30),
        Nation(code: "AUS", cloth: SIMD3(0.15, 0.32, 0.62), trim: SIMD3(0.95, 0.78, 0.12), skinBias: 0.39, hairBias: 0.46),
        Nation(code: "MAR", cloth: SIMD3(0.70, 0.08, 0.12), trim: SIMD3(0.10, 0.45, 0.22), skinBias: 0.55, hairBias: 0.16)
    ]

    struct Seat {
        var row: Int
        var file: Int
        var slot: Int
        var x: Float
        var yBench: Float
        var z: Float
        /// Toujours 0 : détail complet, y compris au fond.
        var lod: Int
    }

    struct Look {
        var nation: Int
        var skin: SIMD3<Float>
        var hair: SIMD3<Float>
        var hairTex: Int
        var shirt: SIMD3<Float>
        var pants: SIMD3<Float>
        var outer: SIMD3<Float>
        var material: Int
        var pattern: Int
        var pantsMaterial: Int
        var hat: Int
        var hasOuter: Bool
        var hasScarf: Bool
    }

    /// Pièce GPU. extra.y = lod 0. extra.z / extra.w = ombrage foule de main.
    /// meshPad.x = 0 cube, 1 sphère. Le pas mémoire suit l'alignement 16.
    struct Piece {
        var model: float4x4
        var color: SIMD4<Float>
        var extra: SIMD4<Float>
        var meshPad: SIMD4<Float>
    }

    static func rowTop(_ r: Int) -> Float { floorTop + Float(r) * riser }
    static func rowEdge(_ r: Int) -> Float { front - Float(r) * depth }

    static func seats() -> [Seat] {
        var out: [Seat] = []
        out.reserveCapacity(seatCount)
        let span = Float(slots) * pitch
        for r in 0..<rows {
            let nose = rowEdge(r)
            let y = rowTop(r)
            for f in 0..<files {
                let x = nose - fileInset - Float(f) * fileGap
                for slot in 0..<slots {
                    var z = -span * 0.5 + (Float(slot) + 0.5) * pitch
                    if f & 1 != 0 { z += stagger }
                    out.append(Seat(row: r, file: f, slot: slot, x: x, yBench: y, z: z, lod: 0))
                }
            }
        }
        return out
    }

    /// Mélange de nations dans la salle. L'hôte occupe un peu plus de la moitié.
    static func nationIndex(arena: Int, seat: Int, seed: UInt32) -> Int {
        let host = ((arena % nationCount) + nationCount) % nationCount
        let h = hash(seed, UInt32(seat) &* 747_796_405 &+ 2_891_336_453)
        if unit(h) < 0.56 { return host }
        let other = Int(h % UInt32(nationCount - 1))
        return other >= host ? other + 1 : other
    }

    static func look(arena: Int, seat: Int, seed: UInt32) -> Look {
        let ni = nationIndex(arena: arena, seat: seat, seed: seed)
        let n = nations[ni]
        let h0 = hash(seed, UInt32(seat) &* 1_103_515_245 &+ 12_345)
        let h1 = hash(h0, 0xC0FF)
        let h2 = hash(h0, 0xEE11)
        let skinU = clamp01(n.skinBias + (unit(h0) - 0.5) * 0.55)
        let hairU = clamp01(n.hairBias + (unit(h1) - 0.5) * 0.50)
        let tex = 1 + Int(unit(hash(h1, 11)) * 4.999)
        let outfit = Int(unit(h2) * 3.999)
        let shirt = mix(n.cloth, n.trim, Float(outfit) * 0.22)
        let pants = outfit & 1 == 0 ? SIMD3<Float>(0.16, 0.20, 0.30) : SIMD3<Float>(0.22, 0.18, 0.16)
        return Look(
            nation: ni,
            skin: skinTone(skinU),
            hair: hairTone(hairU),
            hairTex: min(5, max(1, tex)),
            shirt: shirt,
            pants: pants,
            outer: mix(n.cloth, SIMD3(0.12, 0.12, 0.14), 0.35),
            material: 1 + (outfit % 10),
            pattern: outfit % 10,
            pantsMaterial: 3,
            hat: hatFor(nation: ni, u: unit(hash(h0, 6))),
            hasOuter: unit(hash(h2, 8)) < outerChance(ni),
            hasScarf: unit(hash(h0, 4)) < scarfChance(ni)
        )
    }

    /// Remplit `dst` et renvoie le nombre de pièces. Détail complet, lod 0 partout.
    static func stamp(into dst: UnsafeMutablePointer<Piece>, cap: Int,
                      arena: Int, seed: UInt32, time t: Float, cheer: Float, local: Bool) -> Int {
        let agit = local ? localAgitation : awayAgitation
        let grid = seats()
        var n = 0
        for (i, seat) in grid.enumerated() {
            let look = look(arena: arena, seat: i, seed: seed)
            let hop = hopY(seat: seat, time: t, cheer: cheer, agit: agit, seed: seed, index: i)
            n = emit(seat, look, hop: hop, cheer: cheer, face: Float(i + 1), into: dst, n: n, cap: cap)
            if n >= cap { return n }
        }
        return n
    }

    /// Un seul draw instancié. Cube en buffer 0, sphère en buffer 5.
    /// `vertexCount` = max(cubeCount, sphereCount). meshPad.x choisit le maillage.
    static func draw(_ enc: MTLRenderCommandEncoder,
                     cube: MTLBuffer, cubeCount: Int,
                     sphere: MTLBuffer, sphereCount: Int,
                     instances: MTLBuffer, count: Int,
                     counts: MTLBuffer) {
        let vertexCount = max(cubeCount, sphereCount)
        guard count > 0, vertexCount > 0 else { return }
        var pair = SIMD2<UInt32>(UInt32(cubeCount), UInt32(sphereCount))
        counts.contents().copyMemory(from: &pair, byteCount: MemoryLayout<SIMD2<UInt32>>.stride)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(sphere, offset: 0, index: 5)
        enc.setVertexBuffer(instances, offset: 0, index: 2)
        enc.setVertexBuffer(counts, offset: 0, index: 6)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertexCount, instanceCount: count)
    }

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) { if !ok { fail.append(name) } }
        check(seatCount == 12_288, "places 12288")
        check(seatCount > 2_064, "plus dense que 2064")
        check(nations.count == nationCount && nationCount > 4, "16 nations")
        check(Set(nations.map(\.code)).count == nationCount, "codes uniques")
        check(nations[0].code == "USA" && nations[1].code == "MEX" && nations[2].code == "RUS" && nations[3].code == "CAN",
              "les 4 nations de main restent en tête")
        let grid = seats()
        check(grid.count == seatCount, "grille complète")
        check(grid.allSatisfy { $0.lod == 0 }, "détail complet")
        check((grid.first?.yBench ?? 1) < (grid.last?.yBench ?? 0), "le fond est plus haut")
        var seen = Set<Int>()
        for i in 0..<seatCount { seen.insert(nationIndex(arena: 0, seat: i, seed: 7)) }
        check(seen.count == nationCount, "les 16 nations apparaissent")
        check(localAgitation == 1.35 && awayAgitation == 1, "agitation 1,35 / 1")
        check(instanceCap == 163_840, "plafond 163840")
        check(Set(nations.map(\.skinBias)).count == nationCount, "biais peau uniques")
        check(Set(nations.map(\.hairBias)).count == nationCount, "biais cheveux uniques")
        return fail
    }

    // MARK: - Pièces

    private static func emit(_ seat: Seat, _ look: Look, hop: Float, cheer: Float, face: Float,
                             into dst: UnsafeMutablePointer<Piece>, n: Int, cap: Int) -> Int {
        var n = n
        let s: Float = 1
        let sitting = false
        let legH: Float = sitting ? 0.22 * s : 0.32 * s
        let torsoH: Float = 0.36 * s
        let torsoW: Float = 0.20 * s
        let torsoD: Float = 0.16 * s
        let hipY = seat.yBench + legH + hop
        let torsoY = hipY + torsoH * 0.5
        let headR: Float = 0.11 * s
        let raise = min(1, 0.15 + cheer * 0.85)
        let headY = hipY + torsoH + headR * 0.95
        let yaw: Float = 0

        func push(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float,
                  _ rgb: SIMD3<Float>, sphere: Bool, kind: Int, pattern: Int, material: Int, face: Float = 0) {
            guard n < cap else { return }
            dst[n] = piece(x, y, z, SIMD3(sx, sy, sz), yaw, rgb, sphere: sphere,
                           kind: kind, pattern: pattern, material: material, face: face)
            n += 1
        }

        let cloth = 1, skin = 2, hair = 3
        push(seat.x - 0.045 * s, seat.yBench + legH * 0.5 + hop, seat.z, 0.07 * s, legH, 0.07 * s,
             look.pants, sphere: false, kind: cloth, pattern: 0, material: look.pantsMaterial)
        push(seat.x + 0.045 * s, seat.yBench + legH * 0.5 + hop, seat.z, 0.07 * s, legH, 0.07 * s,
             look.pants, sphere: false, kind: cloth, pattern: 0, material: look.pantsMaterial)
        push(seat.x, torsoY, seat.z, torsoW, torsoH, torsoD,
             look.shirt, sphere: false, kind: cloth, pattern: look.pattern, material: look.material)
        if look.hasOuter {
            push(seat.x, torsoY + 0.02 * s, seat.z + 0.01, torsoW * 1.12, torsoH * 0.92, torsoD * 1.15,
                 look.outer, sphere: false, kind: cloth, pattern: look.pattern, material: look.material)
        }
        if look.hasScarf {
            push(seat.x, hipY + torsoH * 0.85, seat.z + 0.02, torsoW * 1.15, 0.06 * s, torsoD * 1.25,
                 nations[look.nation].trim, sphere: false, kind: cloth, pattern: 1, material: 2)
        }
        let armL: Float = 0.28 * s
        let armW: Float = 0.055 * s
        let ang = 0.15 + raise * 1.25
        let ah = armL * (0.55 + 0.45 * raise)
        for side: Float in [-1, 1] {
            let ay = torsoY + sin(ang) * armL * 0.5
            let az = seat.z + side * (torsoD * 0.7 + cos(ang) * 0.02)
            let ax = seat.x + 0.02 + raise * 0.08 * s
            push(ax, ay + ah * 0.15, az, armW, ah, armW, look.skin, sphere: false, kind: skin, pattern: 0, material: 0)
        }
        push(seat.x, headY, seat.z, headR * 2, headR * 2, headR * 2,
             look.skin, sphere: true, kind: skin, pattern: 0, material: 0, face: face)
        let hairLift = hairLift(look.hairTex, headR: headR)
        push(seat.x, headY + hairLift.lift, seat.z, hairLift.dx, hairLift.dy, hairLift.dz,
             look.hair, sphere: true, kind: hair, pattern: 0, material: look.hairTex)
        if look.hat != 0 {
            push(seat.x, headY + headR * 0.95, seat.z, headR * 1.7, 0.10 * s, headR * 1.7,
                 look.outer, sphere: false, kind: cloth, pattern: look.pattern, material: look.material)
        }
        return n
    }

    private static func piece(_ x: Float, _ y: Float, _ z: Float, _ s: SIMD3<Float>, _ yaw: Float,
                              _ rgb: SIMD3<Float>, sphere: Bool, kind: Int, pattern: Int, material: Int,
                              face: Float) -> Piece {
        let c = cos(yaw), sn = sin(yaw)
        var m = matrix_identity_float4x4
        m.columns.0 = SIMD4(c * s.x, 0, -sn * s.x, 0)
        m.columns.1 = SIMD4(0, s.y, 0, 0)
        m.columns.2 = SIMD4(sn * s.z, 0, c * s.z, 0)
        m.columns.3 = SIMD4(x, y, z, 1)
        let shade = Float(kind * shadeStride + pattern)
        let mat = face >= 1 ? face : Float(material)
        return Piece(model: m, color: SIMD4(rgb, 1), extra: SIMD4(0, 0, shade, mat),
                     meshPad: SIMD4(sphere ? 1 : 0, 0, 0, 0))
    }

    private static func hopY(seat: Seat, time t: Float, cheer: Float, agit: Float, seed: UInt32, index: Int) -> Float {
        let ph = unit(hash(seed, UInt32(index) &+ 99)) * 6.28318
        let wave = 0.5 + 0.5 * sin(t * (2.2 + Float(seat.row & 7) * 0.15) + ph)
        return cheer * agit * 0.045 * wave
    }

    private static func hairLift(_ tex: Int, headR: Float) -> (dx: Float, dy: Float, dz: Float, lift: Float) {
        switch tex {
        case 1: return (headR * 2.05, headR * 0.85, headR * 1.9, headR * 0.55)
        case 2: return (headR * 2.25, headR * 1.25, headR * 2.15, headR * 0.42)
        case 3: return (headR * 2.45, headR * 1.65, headR * 2.4, headR * 0.28)
        case 4: return (headR * 2.65, headR * 1.95, headR * 2.6, headR * 0.18)
        default: return (headR * 2.02, headR * 0.42, headR * 2.02, headR * 0.82)
        }
    }

    private static func hatFor(nation: Int, u: Float) -> Int {
        if u > 0.70 { return 0 }
        switch nations[nation].code {
        case "CAN": return 2
        case "RUS", "SWE": return 4
        case "MEX", "USA", "AUS": return 3
        case "JPN", "KOR": return 1
        default: return 7
        }
    }

    private static func outerChance(_ nation: Int) -> Float {
        switch nations[nation].code {
        case "CAN", "RUS", "SWE", "GER": return 0.78
        case "MEX", "BRA", "SEN", "NGA", "MAR": return 0.22
        default: return 0.48
        }
    }

    private static func scarfChance(_ nation: Int) -> Float {
        switch nations[nation].code {
        case "CAN", "RUS", "SWE": return 0.62
        case "MEX", "BRA", "SEN": return 0.06
        default: return 0.28
        }
    }

    private static func skinTone(_ u: Float) -> SIMD3<Float> {
        let tones: [SIMD3<Float>] = [
            SIMD3(0.96, 0.84, 0.74), SIMD3(0.90, 0.74, 0.60), SIMD3(0.83, 0.64, 0.48), SIMD3(0.72, 0.52, 0.38),
            SIMD3(0.58, 0.40, 0.28), SIMD3(0.45, 0.30, 0.20), SIMD3(0.33, 0.21, 0.14), SIMD3(0.22, 0.14, 0.10)
        ]
        let x = clamp01(u) * Float(tones.count - 1)
        let i = min(tones.count - 2, Int(x))
        let f = x - Float(i)
        return tones[i] + (tones[i + 1] - tones[i]) * f
    }

    private static func hairTone(_ u: Float) -> SIMD3<Float> {
        let tones: [SIMD3<Float>] = [
            SIMD3(0.07, 0.05, 0.04), SIMD3(0.16, 0.09, 0.05), SIMD3(0.33, 0.18, 0.09), SIMD3(0.52, 0.34, 0.16),
            SIMD3(0.74, 0.58, 0.30), SIMD3(0.52, 0.20, 0.10), SIMD3(0.48, 0.12, 0.07), SIMD3(0.78, 0.76, 0.72)
        ]
        let x = clamp01(u) * Float(tones.count - 1)
        let i = min(tones.count - 2, Int(x))
        let f = x - Float(i)
        return tones[i] + (tones[i + 1] - tones[i]) * f
    }

    private static func hash(_ a: UInt32, _ b: UInt32) -> UInt32 {
        var x = a &+ b &* 0x9E37_79B9
        x ^= x >> 16
        x &*= 0x7FEB_352D
        x ^= x >> 15
        x &*= 0x846C_A68B
        x ^= x >> 16
        return x
    }

    private static func unit(_ h: UInt32) -> Float { Float(h & 0x00FF_FFFF) / Float(0x0100_0000) }
    private static func clamp01(_ x: Float) -> Float { min(1, max(0, x)) }
    private static func mix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> { a + (b - a) * t }
}

/// Nuanceur de sommet du draw unique. meshPad.x < 0,5 lit le cube (buffer 0),
/// sinon la sphère (buffer 5). extra.y reste le lod, lu par crowdPS.
enum KrackheadCrowdCeilingShader {
    static let metal = """
struct CrowdCeilVert {
    float3 pos;
    float3 nrm;
};
struct CrowdCeilInst {
    float4x4 model;
    float4 color;
    float4 extra;
    float4 meshPad;
};
struct CrowdCeilOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float4 color;
    float4 extra;
};
vertex CrowdCeilOut krackheadCrowdCeilVS(uint vid [[vertex_id]],
                                         uint iid [[instance_id]],
                                         const device CrowdCeilVert *cube [[buffer(0)]],
                                         const device CrowdCeilVert *sphere [[buffer(5)]],
                                         constant float4x4 &viewProj [[buffer(1)]],
                                         const device CrowdCeilInst *inst [[buffer(2)]],
                                         constant uint2 &counts [[buffer(6)]]) {
    CrowdCeilInst it = inst[iid];
    bool sph = it.meshPad.x >= 0.5;
    uint limit = sph ? counts.y : counts.x;
    CrowdCeilOut o;
    if (vid >= limit) {
        o.pos = float4(0.0, 0.0, 0.0, 0.0);
        o.world = float3(0.0);
        o.nrm = float3(0.0, 1.0, 0.0);
        o.color = float4(0.0);
        o.extra = float4(0.0);
        return o;
    }
    CrowdCeilVert v = sph ? sphere[vid] : cube[vid];
    float4 world = it.model * float4(v.pos, 1.0);
    float3x3 nmat = float3x3(it.model[0].xyz, it.model[1].xyz, it.model[2].xyz);
    o.world = world.xyz;
    o.nrm = normalize(nmat * v.nrm);
    o.color = it.color;
    o.extra = it.extra;
    o.pos = viewProj * world;
    return o;
}
"""
}
