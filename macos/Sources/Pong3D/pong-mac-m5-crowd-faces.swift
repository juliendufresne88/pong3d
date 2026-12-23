// Krackhead Productions.
// origin/main de juliendufresne88/pong3d. Hard as Fuck seulement.
// Ne réécrit pas pong-mac-m5-crowd-ceiling.swift.
//
// Plafond trouvé :
// pg_face_slots_per_file() compte 86 créneaux (pas 0,35 sur z ∈ [-15,12, 15,12]).
// PG_FACE_ROWS = 12, PG_FACE_FILES = 2.
// pg_face_seats_per_arena() = 86 × 12 × 2 = 2 064.
// pg_face_max_simultaneous() renvoie le même 2 064.
// FouleFaceBank.prepare alloue n = pg_face_seats_per_arena() visages.
// pg_face_make met le visage à zéro dès que seat >= 2 064.
// fouleFaceShade ignore un indice hors de frame[1].x, donc hors de ce tampon.
// Les gradins de main ont aussi 2 064 places (24 × 2 × 43), mais le plafond
// des visages ne lit pas pg_stand_seat_count() : il reste la grille 12 × 2 × 86.
//
// Ce fichier porte le tampon à 12 288 visages, un par place du plafond M5,
// lod forcé à 0, détail visage complet. Léger et Moyen ne passent pas ici.

import Foundation
import Metal
import simd

/// Même disposition que PgFaceGPU : 40 flottants, 160 octets.
struct KrackheadFaceGPU {
    var skin_r, skin_g, skin_b, age: Float
    var hair_r, hair_g, hair_b, hair_style: Float
    var face_w, jaw, cheek, ear: Float
    var nose_w, nose_h, nose_bridge, nostril: Float
    var eye_size, eye_gap, eye_tilt, pupil: Float
    var brow_shape, brow_thick, brow_dense, brow_shift: Float
    var mouth_w, lip_full, lip_gloss, expression: Float
    var lip_r, lip_g, lip_b, beard: Float
    var iris_r, iris_g, iris_b, glasses: Float
    var hair_len, accessory, phase, seed: Float
}

enum KrackheadCrowdFaces {
    static let tempo = "Hard as Fuck"
    /// Plafond lu sur main.
    static let mainCap = 2_064
    /// Un visage par place du plafond M5.
    static let faceCount = 12_288
    static let stride = 160
    static let framesInFlight = 3
    /// lod 0 : fouleFaceShade prend detail = 2, pores, rides, cils, reflet.
    static let lod: Float = 0

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) { if !ok { fail.append(name) } }
        check(MemoryLayout<KrackheadFaceGPU>.stride == stride, "PgFaceGPU 160")
        check(faceCount == 12_288 && faceCount > mainCap, "12288 visages")
        check(lod == 0, "détail complet")
        var a = KrackheadFaceGPU.zero
        var b = KrackheadFaceGPU.zero
        make(arena: 0, seat: 0, into: &a)
        make(arena: 0, seat: 0, into: &b)
        check(a.seed == b.seed && a.skin_r == b.skin_r, "déterminisme")
        make(arena: 0, seat: mainCap, into: &a)
        check(a.skin_r > 0 || a.face_w > 0, "siège 2064 encore un visage")
        make(arena: 0, seat: faceCount - 1, into: &a)
        check(a.phase >= 0 && a.phase < 6.3, "dernier siège")
        make(arena: 0, seat: faceCount, into: &a)
        check(a.seed == 0 && a.skin_r == 0, "hors plafond")
        return fail
    }

    /// Visage déterministe. seat dans 0 ..< 12 288. Au-delà, visage nul.
    static func make(arena: Int, seat: Int, into out: inout KrackheadFaceGPU) {
        out = .zero
        guard seat >= 0 && seat < faceCount else { return }
        let a = arena < 0 ? 0 : arena
        let id = UInt32(truncatingIfNeeded: a) &* UInt32(faceCount) &+ UInt32(seat)
        fill(id: id, arena: a, seat: seat, into: &out)
    }

    // MARK: - Génération

    private static let skin: [SIMD3<Float>] = [
        SIMD3(0.96, 0.84, 0.74), SIMD3(0.90, 0.74, 0.60), SIMD3(0.83, 0.64, 0.48), SIMD3(0.72, 0.52, 0.38),
        SIMD3(0.58, 0.40, 0.28), SIMD3(0.45, 0.30, 0.20), SIMD3(0.33, 0.21, 0.14), SIMD3(0.22, 0.14, 0.10)
    ]
    private static let hair: [SIMD3<Float>] = [
        SIMD3(0.07, 0.05, 0.04), SIMD3(0.16, 0.09, 0.05), SIMD3(0.33, 0.18, 0.09), SIMD3(0.52, 0.34, 0.16),
        SIMD3(0.74, 0.58, 0.30), SIMD3(0.52, 0.20, 0.10), SIMD3(0.48, 0.12, 0.07), SIMD3(0.78, 0.76, 0.72)
    ]
    private static let iris: [SIMD3<Float>] = [
        SIMD3(0.28, 0.16, 0.08), SIMD3(0.45, 0.26, 0.10), SIMD3(0.22, 0.42, 0.24),
        SIMD3(0.25, 0.42, 0.62), SIMD3(0.45, 0.48, 0.50), SIMD3(0.36, 0.28, 0.12)
    ]
    /// Brun, ambre, vert, bleu, gris, noisette. Les 4 nations de main, puis le reste.
    private static let irisW: [[UInt8]] = [
        [40, 12, 14, 18, 8, 8],
        [72, 14, 4, 2, 2, 6],
        [22, 8, 16, 28, 16, 10],
        [38, 12, 14, 18, 8, 10]
    ]

    private static func fill(id: UInt32, arena: Int, seat: Int, into g: inout KrackheadFaceGPU) {
        let h0 = hash(id, 0xF00D)
        let h1 = hash(h0, 0xA11 &+ UInt32(seat))
        let h2 = hash(h0, 0xBEEF)
        let h3 = hash(h1, 0xC0FF ^ UInt32(arena) &* 17)
        let d0 = Int(h0 % 12), d1 = Int((h0 >> 4) % 12), d2 = Int(h1 % 10)
        let d3 = Int((h1 >> 5) % 8), d4 = Int(h2 % 6)
        let browBit = (d0 + d1 + d2 + d3 + d4) & 1

        g.face_w = sat(Float(d0) / 11 + jitter(1 / 11, u01(h0)))
        g.jaw = sat(Float(d1) / 11 + jitter(1 / 11, u01(h0 >> 3)))
        g.cheek = sat(Float(d2) / 9 + jitter(1 / 9, u01(h1)))
        g.ear = sat(0.15 + u01(h1 >> 4) * 0.8)
        g.nose_w = sat(Float(d3) / 7 + jitter(1 / 7, u01(h1 >> 8)))
        g.nose_h = sat(Float(7 - d3) / 7 + jitter(1 / 7, u01(h2)))
        g.nose_bridge = sat(u01(h2 >> 5) * 0.85 + g.nose_h * 0.15)
        g.nostril = sat(0.25 + g.nose_w * 0.6 + (u01(h2 >> 9) - 0.5) * 0.1)
        g.eye_size = sat(Float(d4) / 5 + jitter(1 / 5, u01(h2 >> 11)))
        g.eye_gap = sat(u01(h3) * 0.75 + Float(d4 & 1) * 0.2)
        g.eye_tilt = sat((u01(h3 >> 4) - 0.35) * 0.9 + 0.35)
        g.pupil = sat(0.25 + u01(h3 >> 8) * 0.6)
        g.brow_shape = sat(Float(browBit) * 0.58 + u01(hash(h0, 3)) * 0.34)
        g.brow_thick = sat(0.15 + u01(hash(h0, 4)) * 0.85)
        g.brow_dense = sat(0.25 + u01(hash(h0, 5)) * 0.75)
        g.brow_shift = sat(u01(hash(h0, 6)))
        g.mouth_w = sat(0.15 + u01(hash(h1, 7)) * 0.8)
        g.lip_full = sat(0.12 + u01(hash(h1, 8)) * 0.82)
        g.lip_gloss = sat(0.15 + u01(hash(h1, 9)) * 0.8)
        g.expression = Float(hash(h1, 11) % 8)
        g.phase = u01(hash(h2, 12)) * 6.2831853

        let skinI = pick(hash(id, 21), skinWeights(arena))
        let su = u01(hash(id, 22))
        let skinC = mix(skin[skinI], skin[min(skinI + 1, 7)], su * 0.65)
        g.skin_r = sat(skinC.x); g.skin_g = sat(skinC.y); g.skin_b = sat(skinC.z)
        g.age = sat(pow(u01(hash(id, 23)), 1.35))

        let hairI = pick(hash(id, 24), hairWeights(arena))
        let hu = u01(hash(id, 25))
        var hairC = mix(hair[hairI], hair[min(hairI + 1, 7)], hu * 0.45)
        if g.age > 0.62 {
            let t = sat((g.age - 0.62) / 0.38)
            hairC += (SIMD3(0.75, 0.73, 0.70) - hairC) * t
        }
        g.hair_r = sat(hairC.x); g.hair_g = sat(hairC.y); g.hair_b = sat(hairC.z)
        let texI = pick(hash(id, 26), texWeights(arena))
        g.hair_style = Float(texI)
        g.hair_len = sat(texI >= 4 ? 0.08 + u01(h3) * 0.12 : 0.25 + u01(hash(id, 27)) * 0.75)

        let b = hash(id, 28) % 100
        if b < 48 { g.beard = 0 }
        else if b < 62 { g.beard = 1 }
        else if b < 76 { g.beard = 2 }
        else if b < 86 { g.beard = 3 }
        else if b < 94 { g.beard = 4 }
        else { g.beard = 5 }

        let lk = 0.22 + 0.40 * u01(hash(id, 29))
        g.lip_r = sat(g.skin_r * (1 - lk) + 0.55 * lk)
        g.lip_g = sat(g.skin_g * (1 - lk) + 0.16 * lk)
        g.lip_b = sat(g.skin_b * (1 - lk) + 0.18 * lk)

        let irisI = pick(hash(id, 30), irisW[nationOf(arena)])
        let iu = u01(hash(id, 31))
        g.iris_r = sat(iris[irisI].x * (0.85 + 0.3 * iu))
        g.iris_g = sat(iris[irisI].y * (0.85 + 0.3 * (1 - iu)))
        g.iris_b = sat(iris[irisI].z)

        let gz = hash(id, 32) % 100
        if gz < 78 { g.glasses = 0 }
        else if gz < 88 { g.glasses = 1 }
        else if gz < 96 { g.glasses = 2 }
        else { g.glasses = 3 }

        let ac = hash(id, 33) % 100
        g.accessory = ac < 88 ? 0 : (ac < 96 ? 1 : 2)
        g.seed = u01(hash(id, 34))
    }

    private static func nationOf(_ arena: Int) -> Int {
        if arena < 8 { return 0 }
        if arena < 13 { return 1 }
        if arena < 18 { return 2 }
        return 3
    }

    /// Poids de main, salle bornée. Au-delà de 26, la salle 0.
    private static func skinWeights(_ arena: Int) -> [UInt8] {
        let table: [[UInt8]] = [
            [10, 14, 16, 16, 14, 12, 10, 8], [6, 12, 16, 16, 16, 14, 12, 8],
            [8, 14, 16, 16, 14, 12, 12, 8], [6, 12, 16, 16, 16, 14, 12, 8],
            [8, 14, 16, 16, 14, 12, 12, 8], [10, 14, 16, 16, 14, 12, 10, 8],
            [12, 16, 16, 16, 14, 12, 8, 6], [8, 14, 16, 16, 16, 12, 10, 8],
            [2, 6, 12, 18, 22, 20, 14, 6], [3, 8, 14, 18, 20, 18, 12, 7],
            [3, 8, 14, 18, 20, 18, 12, 7], [4, 10, 16, 20, 20, 16, 10, 4],
            [2, 6, 12, 16, 22, 20, 14, 8], [18, 26, 22, 14, 8, 6, 4, 2],
            [14, 22, 22, 16, 10, 8, 5, 3], [16, 24, 22, 16, 10, 6, 4, 2],
            [8, 16, 20, 18, 14, 12, 8, 4], [14, 22, 22, 16, 12, 8, 4, 2],
            [12, 18, 18, 16, 14, 10, 8, 4], [8, 14, 16, 16, 14, 12, 12, 8],
            [8, 14, 16, 16, 14, 12, 12, 8], [10, 16, 16, 16, 14, 12, 10, 6],
            [10, 16, 18, 16, 14, 12, 8, 6], [12, 18, 18, 16, 14, 10, 8, 4],
            [12, 18, 18, 16, 14, 10, 8, 4], [10, 16, 18, 16, 14, 12, 8, 6],
            [14, 20, 18, 16, 12, 10, 6, 4]
        ]
        let i = (arena >= 0 && arena < table.count) ? arena : 0
        return table[i]
    }

    private static func hairWeights(_ arena: Int) -> [UInt8] {
        let table: [[UInt8]] = [
            [18, 18, 16, 12, 12, 8, 6, 10], [22, 20, 16, 12, 12, 6, 4, 8],
            [16, 16, 14, 12, 18, 8, 6, 10], [20, 18, 16, 12, 14, 8, 4, 8],
            [16, 16, 14, 12, 16, 8, 6, 12], [18, 18, 16, 14, 10, 8, 6, 10],
            [12, 16, 16, 14, 14, 12, 8, 8], [16, 18, 16, 14, 16, 8, 4, 8],
            [42, 28, 14, 6, 2, 2, 1, 5], [38, 28, 16, 8, 2, 2, 1, 5],
            [36, 26, 16, 8, 3, 3, 2, 6], [34, 26, 18, 10, 4, 2, 1, 5],
            [44, 28, 12, 6, 2, 2, 1, 5], [8, 14, 18, 16, 22, 8, 6, 8],
            [14, 18, 18, 14, 14, 8, 6, 8], [10, 16, 18, 16, 18, 8, 6, 8],
            [28, 24, 18, 10, 6, 4, 4, 6], [16, 20, 18, 14, 12, 6, 4, 10],
            [14, 18, 18, 14, 10, 12, 8, 6], [16, 16, 14, 12, 16, 8, 6, 12],
            [16, 18, 16, 12, 12, 8, 6, 12], [12, 16, 16, 14, 20, 8, 6, 8],
            [14, 18, 16, 14, 16, 8, 6, 8], [12, 16, 16, 14, 14, 12, 8, 8],
            [12, 16, 16, 14, 14, 12, 8, 8], [14, 16, 16, 14, 18, 8, 6, 8],
            [16, 18, 16, 14, 12, 10, 6, 8]
        ]
        let i = (arena >= 0 && arena < table.count) ? arena : 0
        return table[i]
    }

    private static func texWeights(_ arena: Int) -> [UInt8] {
        let table: [[UInt8]] = [
            [28, 24, 22, 16, 10], [30, 24, 20, 16, 10], [26, 24, 22, 16, 12], [30, 26, 20, 14, 10],
            [26, 24, 22, 16, 12], [28, 24, 22, 16, 10], [30, 26, 20, 14, 10], [28, 26, 20, 14, 12],
            [48, 32, 12, 4, 4], [46, 32, 14, 4, 4], [42, 30, 16, 6, 6], [44, 32, 14, 5, 5],
            [50, 30, 12, 4, 4],
            [52, 30, 10, 2, 6], [46, 32, 12, 4, 6], [48, 32, 12, 3, 5], [40, 32, 16, 6, 6],
            [48, 30, 12, 4, 6],
            [34, 28, 18, 12, 8], [28, 24, 22, 16, 10], [28, 24, 22, 16, 10], [32, 26, 20, 12, 10],
            [32, 26, 20, 12, 10], [34, 28, 18, 12, 8], [34, 28, 18, 12, 8], [32, 28, 18, 12, 10],
            [36, 28, 16, 10, 10]
        ]
        let i = (arena >= 0 && arena < table.count) ? arena : 0
        return table[i]
    }

    private static func pick(_ h: UInt32, _ w: [UInt8]) -> Int {
        var r = Int(h % 100)
        var acc = 0
        for (i, v) in w.enumerated() {
            acc += Int(v)
            if r < acc { return i }
        }
        return max(0, w.count - 1)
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

    private static func u01(_ h: UInt32) -> Float { Float(h & 0x00FF_FFFF) / Float(0x0100_0000) }
    private static func sat(_ v: Float) -> Float { min(1, max(0, v)) }
    private static func jitter(_ step: Float, _ u: Float) -> Float { (u - 0.5) * step * 0.55 }
    private static func mix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> { a + (b - a) * t }
}

extension KrackheadFaceGPU {
    static var zero: KrackheadFaceGPU {
        KrackheadFaceGPU(
            skin_r: 0, skin_g: 0, skin_b: 0, age: 0,
            hair_r: 0, hair_g: 0, hair_b: 0, hair_style: 0,
            face_w: 0, jaw: 0, cheek: 0, ear: 0,
            nose_w: 0, nose_h: 0, nose_bridge: 0, nostril: 0,
            eye_size: 0, eye_gap: 0, eye_tilt: 0, pupil: 0,
            brow_shape: 0, brow_thick: 0, brow_dense: 0, brow_shift: 0,
            mouth_w: 0, lip_full: 0, lip_gloss: 0, expression: 0,
            lip_r: 0, lip_g: 0, lip_b: 0, beard: 0,
            iris_r: 0, iris_g: 0, iris_b: 0, glasses: 0,
            hair_len: 0, accessory: 0, phase: 0, seed: 0
        )
    }
}

/// Tampon de 12 288 visages. Même anneau à 3 tranches que FouleFaceBank.
/// Hard as Fuck : chaque tête garde extra.y = 0.
enum KrackheadFaceBank {
    nonisolated(unsafe) private static var master: MTLBuffer?
    nonisolated(unsafe) private static var gpuBuffers: [MTLBuffer] = []
    nonisolated(unsafe) private static var frameBuffers: [MTLBuffer] = []
    nonisolated(unsafe) private static var slotGen: [UInt32] = []
    nonisolated(unsafe) private static var generation: UInt32 = 1
    nonisolated(unsafe) static var count: Int = 0
    nonisolated(unsafe) static var drive: Float = 0

    static var ready: Bool { master != nil && gpuBuffers.count == KrackheadCrowdFaces.framesInFlight }

    static func prepare(_ device: MTLDevice) {
        if ready { return }
        let n = KrackheadCrowdFaces.faceCount
        let bytes = n * KrackheadCrowdFaces.stride
        var faces: [MTLBuffer] = []
        var frames: [MTLBuffer] = []
        faces.reserveCapacity(KrackheadCrowdFaces.framesInFlight)
        frames.reserveCapacity(KrackheadCrowdFaces.framesInFlight)
        for i in 0..<KrackheadCrowdFaces.framesInFlight {
            guard let fb = device.makeBuffer(length: bytes, options: .storageModeShared),
                  let fr = device.makeBuffer(length: 32, options: .storageModeShared) else { return }
            fb.label = "KrackheadFaces#\(i)"
            fr.label = "KrackheadFaceFrame#\(i)"
            memset(fb.contents(), 0, bytes)
            faces.append(fb)
            frames.append(fr)
        }
        guard let master = device.makeBuffer(length: bytes, options: .storageModeShared) else { return }
        master.label = "KrackheadFacesMaster"
        memset(master.contents(), 0, bytes)
        self.master = master
        gpuBuffers = faces
        frameBuffers = frames
        slotGen = Array(repeating: 0, count: KrackheadCrowdFaces.framesInFlight)
    }

    static func resetCount() { count = 0 }

    /// Refuse un siège hors de 12 288. Le tampon de main s'arrête à 2 064.
    static func store(seat: Int, _ gpu: KrackheadFaceGPU) {
        guard let master, seat >= 0, seat < KrackheadCrowdFaces.faceCount else { return }
        var g = gpu
        master.contents().advanced(by: seat * KrackheadCrowdFaces.stride)
            .copyMemory(from: &g, byteCount: KrackheadCrowdFaces.stride)
        if seat + 1 > count { count = seat + 1 }
    }

    /// Remplit les 12 288 visages de la salle. À appeler une fois au changement de salle.
    static func fill(arena: Int) {
        resetCount()
        var face = KrackheadFaceGPU.zero
        for seat in 0..<KrackheadCrowdFaces.faceCount {
            KrackheadCrowdFaces.make(arena: arena, seat: seat, into: &face)
            store(seat: seat, face)
        }
        commit()
    }

    static func commit() {
        generation &+= 1
        if generation == 0 { generation = 1 }
    }

    /// slot : tranche de l'anneau, 0 ..< 3.
    static func bind(_ enc: MTLRenderCommandEncoder, ball: SIMD3<Float>, slot: Int) {
        guard ready, let master else { return }
        let s = slot % KrackheadCrowdFaces.framesInFlight
        if slotGen[s] != generation {
            gpuBuffers[s].contents().copyMemory(from: master.contents(), byteCount: master.length)
            slotGen[s] = generation
        }
        var ball4 = SIMD4<Float>(ball.x, ball.y, ball.z, drive)
        var info = SIMD4<Float>(Float(count), 0, 0, 0)
        let p = frameBuffers[s].contents()
        p.copyMemory(from: &ball4, byteCount: 16)
        p.advanced(by: 16).copyMemory(from: &info, byteCount: 16)
        enc.setFragmentBuffer(gpuBuffers[s], offset: 0, index: 3)
        enc.setFragmentBuffer(frameBuffers[s], offset: 0, index: 4)
    }
}
