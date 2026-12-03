import CPong3D
import Foundation
import Metal
import simd

/// Foule détaillée des gradins (section 03). Procédural, aucun asset.
/// Remplace la foule « boîte unique » de `appendArenaRoom` (`replaces = ["crowd"]`).
/// Les bancs et le mur restent ceux de la salle intégrée.
final class SectionFoule: PongSection {
    let id = "03-foule"
    let replaces: Set<String> = ["crowd"]

    private var budget: Int { RenderQuality.current.crowdBudget }
    private var people: [FoulePerson] = []
    private var builtArena = Int.min
    private var builtSeed: UInt32 = 0
    private var lastScoreL: Int32 = 0
    private var lastScoreR: Int32 = 0
    private var lastPhase: Int32 = 0
    private var cheer: Float = 0
    private var cheerSide: Int = 0
    private var used = 0
    /* crowdSupport : part figée pour la partie, allégeance de chaque spectateur (hash), couleurs des camps. */
    private var crowd = PgCrowdOut(share_l: 0.5, base_l: 0.5, intensity: 0.3, popularity: 0.4)
    private var lockedBase: Float = -1
    private var fansFor: Float = -2
    private var ambient: Float = 0
    private var campColor: [SIMD3<Float>] = [SIMD3(0.9, 0.2, 0.2), SIMD3(0.2, 0.4, 0.9)]

    func setup(_ k: SectionKit) -> Bool {
        _ = k
        return true
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        fouleUpdateCheer(c)
        if c.arena < 0 { return }
        fouleRebuildIfNeeded(c)
        let iC = b.opaqueCubes.count
        let iS = b.litSpheres.count
        let iG = b.glow.count
        let iT = b.transCubes.count
        used = 0
        for p in people {
            if used >= budget { break }
            fouleEmit(p, &b, c)
        }
        if cheer > 0.15 && used + 24 < budget {
            fouleSparks(&b, c)
        }
        c.place(&b.opaqueCubes, from: iC)
        c.place(&b.litSpheres, from: iS)
        c.place(&b.glow, from: iG)
        c.place(&b.transCubes, from: iT)
    }
}

// MARK: - Personne (données stables par arène)

private struct FoulePerson {
    var x, yBench, z: Float
    var row: Int
    var kind: UInt8
    var scale: Float
    var skin, shirt, pants, trim: SIMD3<Float>
    var phase: Float
    var hasHat, hasFlag, hasSign, hasScarf: Bool
    var lod: Int
    var fan: Int = 0      /* camp soutenu (PG_SIDE_LEFT / PG_SIDE_RIGHT), fixe pendant la partie */
}

private enum FouleKind {
    static let stand: UInt8 = 0
    static let tall: UInt8 = 1
    static let stocky: UInt8 = 2
    static let sit: UInt8 = 3
    static let child: UInt8 = 4
    static let sleeper: UInt8 = 5
    static let jumper: UInt8 = 6
    static let waver: UInt8 = 7
}

// MARK: - Hash déterministe, palettes, géométrie des gradins

private func fouleHash(_ a: UInt32, _ b: UInt32) -> UInt32 {
    var x = a &+ b &* 0x9E3779B9
    x ^= x >> 16
    x &*= 0x7FEB352D
    x ^= x >> 15
    x &*= 0x846CA68B
    x ^= x >> 16
    return x
}

private func fouleU(_ h: UInt32) -> Float {
    Float(h & 0x00FF_FFFF) / Float(0x0100_0000)
}

private struct FouleLook {
    var shirt: SIMD3<Float>
    var skin: SIMD3<Float>
    var hair: SIMD3<Float>
    var trim: SIMD3<Float>
    var stripes: Bool
    var longHair: Bool
}

private func fouleNation(_ c: SectionContext, _ p: FoulePerson) -> FouleLook {
    let u = fouleU(fouleHash(c.seed, UInt32(bitPattern: Int32(p.z * 10)) &+ UInt32(p.row * 19)))
    let quebec = c.region.contains("Québec") || c.region.contains("Quebec")
    switch c.flag {
    case "US":
        let shirt = u < 0.5 ? SIMD3<Float>(0.12, 0.22, 0.55) : SIMD3<Float>(0.72, 0.10, 0.14)
        return FouleLook(shirt: shirt, skin: p.skin, hair: u < 0.35 ? SIMD3(0.55, 0.38, 0.22) : SIMD3(0.12, 0.08, 0.06),
                         trim: SIMD3(0.95, 0.95, 0.97), stripes: true, longHair: u > 0.72)
    case "MX":
        let shirt = u < 0.34 ? SIMD3<Float>(0.05, 0.45, 0.2) : (u < 0.67 ? SIMD3<Float>(0.93, 0.93, 0.9) : SIMD3<Float>(0.7, 0.12, 0.14))
        return FouleLook(shirt: shirt, skin: p.skin * SIMD3(1.02, 0.9, 0.78), hair: SIMD3(0.06, 0.04, 0.03),
                         trim: SIMD3(0.85, 0.7, 0.2), stripes: false, longHair: u > 0.55)
    case "RU":
        let shirt = u < 0.5 ? SIMD3<Float>(0.75, 0.1, 0.14) : SIMD3<Float>(0.16, 0.24, 0.55)
        return FouleLook(shirt: shirt, skin: p.skin * SIMD3(0.98, 0.96, 1.02), hair: SIMD3(0.18, 0.14, 0.1),
                         trim: SIMD3(0.9, 0.9, 0.92), stripes: true, longHair: u > 0.8)
    case "CA":
        if quebec {
            let shirt = u < 0.6 ? SIMD3<Float>(0.05, 0.18, 0.55) : SIMD3<Float>(0.95, 0.95, 0.97)
            return FouleLook(shirt: shirt, skin: p.skin, hair: SIMD3(0.15, 0.1, 0.07),
                             trim: SIMD3(0.95, 0.95, 0.98), stripes: false, longHair: u > 0.6)
        }
        let shirt = u < 0.5 ? SIMD3<Float>(0.78, 0.08, 0.12) : SIMD3<Float>(0.94, 0.94, 0.96)
        return FouleLook(shirt: shirt, skin: p.skin, hair: u < 0.4 ? SIMD3(0.72, 0.55, 0.32) : SIMD3(0.1, 0.07, 0.05),
                         trim: SIMD3(0.78, 0.08, 0.12), stripes: false, longHair: u > 0.7)
    default:
        return FouleLook(shirt: p.shirt, skin: p.skin, hair: SIMD3(0.1, 0.07, 0.05), trim: p.trim, stripes: false, longHair: false)
    }
}

private func fouleMix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> {
    a + (b - a) * t
}

private func fouleSkin(_ u: Float) -> SIMD3<Float> {
    let tones: [SIMD3<Float>] = [
        SIMD3(0.95, 0.82, 0.72),
        SIMD3(0.90, 0.74, 0.60),
        SIMD3(0.83, 0.64, 0.48),
        SIMD3(0.72, 0.52, 0.36),
        SIMD3(0.58, 0.38, 0.26),
        SIMD3(0.45, 0.28, 0.18),
        SIMD3(0.32, 0.20, 0.14),
        SIMD3(0.22, 0.14, 0.10)
    ]
    let x = u * Float(tones.count - 1)
    let i = Int(x)
    let t = x - Float(i)
    return fouleMix(tones[i], tones[min(i + 1, tones.count - 1)], t)
}

private func fouleCloth(_ u: Float, accent: SIMD3<Float>, banner: SIMD3<Float>) -> SIMD3<Float> {
    let base: [SIMD3<Float>] = [
        SIMD3(0.82, 0.14, 0.16),
        SIMD3(0.12, 0.28, 0.72),
        SIMD3(0.12, 0.55, 0.28),
        SIMD3(0.90, 0.72, 0.12),
        SIMD3(0.95, 0.95, 0.92),
        SIMD3(0.12, 0.12, 0.14),
        SIMD3(0.85, 0.40, 0.10),
        SIMD3(0.45, 0.18, 0.55),
        SIMD3(0.10, 0.62, 0.62),
        SIMD3(0.55, 0.22, 0.18),
        SIMD3(0.20, 0.22, 0.38),
        SIMD3(0.75, 0.75, 0.70)
    ]
    if u < 0.22 { return fouleMix(banner, accent, 0.25 + u) }
    if u < 0.34 { return accent }
    let i = Int(u * 17) % base.count
    return base[i]
}

private func foulePants(_ u: Float, shirt: SIMD3<Float>) -> SIMD3<Float> {
    if u < 0.18 { return shirt * 0.55 }
    let dark: [SIMD3<Float>] = [
        SIMD3(0.12, 0.13, 0.16),
        SIMD3(0.18, 0.20, 0.28),
        SIMD3(0.22, 0.16, 0.12),
        SIMD3(0.10, 0.18, 0.16),
        SIMD3(0.30, 0.30, 0.32)
    ]
    return dark[Int(u * 11) % dark.count]
}

private func fouleBanner(_ c: SectionContext) -> SIMD3<Float> {
    let r = c.region.lowercased()
    if r.contains("québec") || r.contains("quebec") { return SIMD3(0.10, 0.28, 0.62) }
    if r.contains("texas") { return SIMD3(0.10, 0.22, 0.55) }
    if r.contains("yucat") || r.contains("jalisco") || r.contains("oaxaca") || r.contains("mexico") || r.contains("león") || r.contains("leon") {
        return SIMD3(0.10, 0.45, 0.22)
    }
    switch c.flag {
    case "US": return SIMD3(0.10, 0.22, 0.55)
    case "MX": return SIMD3(0.10, 0.45, 0.22)
    case "RU": return SIMD3(0.15, 0.25, 0.70)
    case "CA": return SIMD3(0.75, 0.12, 0.16)
    case "QC": return SIMD3(0.10, 0.28, 0.62)
    default:
        let h = fouleHash(c.seed, 0xF1A6)
        return SIMD3(0.25 + 0.6 * fouleU(h), 0.2 + 0.5 * fouleU(h &+ 9), 0.2 + 0.6 * fouleU(h &+ 17))
    }
}

/// Même hall que `appendArenaRoom` (L=32, D=36, 5 rangées).
private enum FouleHall {
    static let L: Float = 32
    static let D: Float = 36
    static let rows = 5
    static func benchX(_ r: Int) -> Float { -L * 0.5 + 1.2 + Float(r) * 0.35 }
    static func benchY(_ r: Int) -> Float { Float(r) * 0.7 + 0.4 }
    static func step(_ r: Int) -> Float {
        if r < 2 { return 0.42 }
        if r == 2 { return 0.52 }
        if r == 3 { return 0.64 }
        return 0.82
    }
}

// MARK: - Construction et réactions

extension SectionFoule {
    fileprivate func fouleUpdateCheer(_ c: SectionContext) {
        let sl = c.bv.score_l
        let sr = c.bv.score_r
        if sl > lastScoreL {
            cheer = 1
            cheerSide = 0
        } else if sr > lastScoreR {
            cheer = 1
            cheerSide = 1
        }
        if c.phase == PG_PHASE_OVER && lastPhase != PG_PHASE_OVER {
            cheer = 1.15
            if c.bv.winner == Int32(PG_SIDE_LEFT) || c.bv.winner == Int32(PG_SIDE_RIGHT) { cheerSide = Int(c.bv.winner) }
        }
        lastScoreL = sl
        lastScoreR = sr
        lastPhase = c.phase
        let decay: Float = (c.dt > 0 && c.dt < 0.1) ? c.dt : 1.0 / 60.0
        cheer = max(0, cheer - decay * 0.7)
        fouleUpdateSupport(c)
    }

    /// Soutien : calcul déterministe (C), part figée à l'entrée en jeu, allégeances par hash.
    fileprivate func fouleUpdateSupport(_ c: SectionContext) {
        if c.arena < 0 { return }
        crowd = PongCrowdSupport.compute(game: c.game, bv: c.bv, host: c.arena)
        let inMatch = c.phase == PG_PHASE_PLAY || c.phase == PG_PHASE_PAUSE || c.phase == PG_PHASE_OVER
        if !inMatch || lockedBase < 0 { lockedBase = crowd.base_l }
        if abs(fansFor - lockedBase) > 0.0001 { fouleAssignFans(c) }
        let target: Float = (c.phase == PG_PHASE_PLAY) ? crowd.intensity : crowd.intensity * 0.5
        let k = min(1, ((c.dt > 0 && c.dt < 0.1) ? c.dt : 1.0 / 60.0) * 1.5)
        ambient += (target - ambient) * k
    }

    fileprivate func fouleAssignFans(_ c: SectionContext) {
        fansFor = lockedBase
        let inp = PongCrowdSupport.input(game: c.game, bv: c.bv, host: c.arena)
        let seed = c.seed ^ UInt32(bitPattern: (inp.arena_l &* 97) &+ (inp.arena_r &* 31))
        for i in people.indices { people[i].fan = Int(pg_crowd_fan_side(seed, Int32(i), lockedBase)) }
        let fallbackL = c.accent, fallbackR = c.accent2
        let pl = inp.arena_l >= 0 ? PongFlagPalette.colors(Int(inp.arena_l)) : []
        let pr = inp.arena_r >= 0 ? PongFlagPalette.colors(Int(inp.arena_r)) : []
        func vivid(_ p: [SIMD3<Float>], _ fb: SIMD3<Float>) -> SIMD3<Float> {
            /* couleur la plus saturée du drapeau (évite le blanc) */
            var best = fb, bs: Float = -1
            for col in p { let s = max(col.x, max(col.y, col.z)) - min(col.x, min(col.y, col.z)); if s > bs { bs = s; best = col } }
            return best
        }
        campColor = [vivid(pl, fallbackL), vivid(pr, fallbackR)]
        if simd_distance(campColor[0], campColor[1]) < 0.15 { campColor[1] = SIMD3(1, 1, 1) - campColor[0] * 0.6 }
    }

    fileprivate func fouleRebuildIfNeeded(_ c: SectionContext) {
        if c.arena == builtArena && c.seed == builtSeed && !people.isEmpty { return }
        builtArena = c.arena
        builtSeed = c.seed
        fansFor = -2
        people.removeAll(keepingCapacity: true)
        let banner = fouleBanner(c)
        let z0 = -FouleHall.D * 0.3
        let z1 = FouleHall.D * 0.3
        for r in 0..<FouleHall.rows {
            let step = FouleHall.step(r)
            let xRow = FouleHall.benchX(r)
            let yRow = FouleHall.benchY(r)
            var z = z0 + step * 0.5
            var slot = 0
            while z < z1 {
                let h0 = fouleHash(c.seed, UInt32(r * 4096 &+ slot * 17))
                let h1 = fouleHash(h0, 0xC0FF)
                let h2 = fouleHash(h0, 0xEE11)
                let u0 = fouleU(h0)
                let u1 = fouleU(h1)
                let u2 = fouleU(h2)
                var kind: UInt8
                if u0 < 0.10 { kind = FouleKind.child }
                else if u0 < 0.22 { kind = FouleKind.sit }
                else if u0 < 0.32 { kind = FouleKind.tall }
                else if u0 < 0.42 { kind = FouleKind.stocky }
                else if u0 < 0.50 { kind = FouleKind.sleeper }
                else if u0 < 0.62 { kind = FouleKind.jumper }
                else if u0 < 0.74 { kind = FouleKind.waver }
                else { kind = FouleKind.stand }
                var scale: Float = 1
                if kind == FouleKind.child { scale = 0.62 }
                else if kind == FouleKind.tall { scale = 1.12 }
                else if kind == FouleKind.stocky { scale = 1.0 }
                let shirt = fouleCloth(u1, accent: c.accent, banner: banner)
                let person = FoulePerson(
                    x: xRow + (u2 - 0.5) * 0.14,
                    yBench: yRow,
                    z: z + (fouleU(h2 &+ 3) - 0.5) * step * 0.32,
                    row: r,
                    kind: kind,
                    scale: scale,
                    skin: fouleSkin(fouleU(h1 &+ 21)),
                    shirt: shirt,
                    pants: foulePants(fouleU(h1 &+ 7), shirt: shirt),
                    trim: fouleMix(banner, c.accent2, 0.4),
                    phase: fouleU(h0 &+ 99) * 6.28318,
                    hasHat: u2 < 0.38 && kind != FouleKind.sleeper,
                    hasFlag: u2 > 0.72 && r < 3 && kind != FouleKind.sleeper && kind != FouleKind.child,
                    hasSign: u2 > 0.90 && r == 0,
                    hasScarf: u2 > 0.55 && u2 < 0.70,
                    lod: r
                )
                people.append(person)
                z += step
                slot += 1
            }
        }
    }

    fileprivate func fouleEmit(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext) {
        let t = c.time
        let s = p.scale
        let ph = p.phase
        let wave = max(0, sin(t * 2.15 - p.z * 0.38 + ph))
        let waveK = wave * wave
        var bob: Float = 0
        var armsUp: Float = 0
        var oneArm: Float = 0
        var nod: Float = 0
        if p.kind == FouleKind.sleeper {
            bob = sin(t * 0.55 + ph) * 0.02 * s
            nod = 0.10 + 0.06 * sin(t * 0.7 + ph)
            if cheer > 0.4 {
                nod *= (1 - cheer)
                armsUp = 0.4 * cheer
                bob += cheer * 0.12
            }
        } else if p.kind == FouleKind.sit {
            bob = sin(t * 1.1 + ph) * 0.03 * s
            oneArm = 0.3 * waveK
        } else if p.kind == FouleKind.jumper {
            bob = abs(sin(t * 5.5 + ph)) * 0.10 * s + c.beat * 0.08
            armsUp = 0.35 + 0.4 * c.beat
        } else if p.kind == FouleKind.waver {
            bob = sin(t * 1.6 + ph) * 0.04 * s
            oneArm = 0.55 + 0.45 * sin(t * 4.2 + ph)
        } else {
            bob = sin(t * 1.4 + ph) * 0.035 * s
            oneArm = 0.2 * waveK
        }
        /* Ferveur de fond (intensité du soutien : discipline, ronde, enjeu). */
        bob += abs(sin(t * 3.1 + ph)) * 0.05 * ambient * s
        /* Réaction aux points selon l'allégeance : les fans du camp qui marque exultent, d'autant plus
           que leur camp est nombreux ; les autres se taisent (tête basse). */
        if cheer > 0 {
            let share: Float = p.fan == 0 ? crowd.share_l : 1 - crowd.share_l
            if p.fan == cheerSide {
                let local = (RenderQuality.current == .hardAsFuck && p.row <= 1) ? Float(1.65) : 1
                let k = min(1, cheer) * (0.55 + 0.9 * share) * (0.8 + 0.4 * ambient) * local
                bob += abs(sin(t * 14 + ph)) * 0.28 * k * s
                armsUp = max(armsUp, 0.55 + 0.45 * min(1, k))
                oneArm = max(oneArm, 0.2)
                nod *= max(0, 1 - k)
            } else {
                let k = min(1, cheer)
                armsUp *= (1 - k)
                oneArm *= (1 - k)
                nod = max(nod, 0.25 * k)
            }
        }
        let sitting = p.kind == FouleKind.sit
        let benchTop = p.yBench + 0.12
        let legH: Float = sitting ? 0.22 * s : 0.32 * s
        let torsoH: Float = sitting ? 0.30 * s : (p.kind == FouleKind.stocky ? 0.38 * s : 0.36 * s)
        let torsoW: Float = (p.kind == FouleKind.stocky ? 0.28 : 0.20) * s
        let torsoD: Float = 0.16 * s
        let hipY = benchTop + (sitting ? 0.14 * s : legH) + bob
        let torsoY = hipY + torsoH * 0.5
        let headR: Float = 0.11 * s
        let headY = hipY + torsoH + headR * 0.95 - nod * 0.15

        if p.lod <= 2 && !sitting {
            let legW: Float = 0.07 * s
            addCube(&b, c, p.x - 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants)
            addCube(&b, c, p.x + 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants)
        } else if sitting && p.lod <= 2 {
            addCube(&b, c, p.x + 0.10 * s, benchTop + 0.08 * s + bob, p.z, 0.20 * s, 0.10 * s, 0.12 * s, p.pants)
        }

        let look = fouleNation(c, p)
        addCube(&b, c, p.x, torsoY, p.z, torsoW, torsoH, torsoD, look.shirt)
        if look.stripes && p.lod <= 2 {
            addCube(&b, c, p.x, torsoY + torsoH * 0.18, p.z + torsoD * 0.45, torsoW * 1.05, 0.035 * s, 0.015, look.trim, glow: 0.02)
        }
        if RenderQuality.current == .hardAsFuck && p.lod <= 1 {
            let sash = campColor[p.fan == 0 ? 0 : 1]
            addCube(&b, c, p.x, torsoY, p.z + torsoD * 0.55, torsoW * 0.22, torsoH * 0.72, 0.02, sash, glow: 0.04)
        }
        if p.hasScarf && p.lod <= 2 {
            addCube(&b, c, p.x, hipY + torsoH * 0.85, p.z + 0.01, torsoW * 1.15, 0.06 * s, torsoD * 1.2, campColor[p.fan == 0 ? 0 : 1], glow: 0.05)
        }

        /* Bras : le long de la rangée (axe Z), levés selon l'animation. */
        if p.lod <= 2 {
            let armL: Float = 0.28 * s
            let armW: Float = 0.055 * s
            func arm(_ side: Float, raise: Float) {
                let ang = 0.15 + raise * 1.25
                let ay = torsoY + sin(ang) * armL * 0.5
                let az = p.z + side * (torsoD * 0.7 + cos(ang) * 0.02)
                let ax = p.x + 0.02 + raise * 0.08 * s
                let ah = armL * (0.55 + 0.45 * raise)
                addCube(&b, c, ax, ay + ah * 0.15, az, armW, ah, armW, look.skin)
            }
            arm(-1, raise: max(armsUp, oneArm * 0.25))
            arm( 1, raise: max(armsUp, oneArm))
        }

        if used < budget {
            used += 1
            b.litSpheres.append(c.inst(c.trs(p.x, headY, p.z, headR * 2, headR * 2, headR * 2), look.skin, 1, glow: 0.02))
            if RenderQuality.current == .hardAsFuck && p.lod <= 1 && p.kind != FouleKind.sleeper {
                let strands = look.longHair ? 4 : 2
                for k in 0..<strands {
                    let w = sin(t * 4 + p.phase + Float(k)) * 0.02 * s
                    addCube(&b, c, p.x + w, headY + headR * 0.2 - Float(k) * 0.04 * s, p.z - headR * 0.7,
                            0.03 * s, 0.07 * s, 0.03 * s, look.hair)
                }
            }
        }
        if p.hasHat && p.lod <= 3 {
            let hat = (p.kind == FouleKind.jumper) ? p.trim : p.shirt * 0.7 + p.trim * 0.3
            addCube(&b, c, p.x, headY + headR * 0.85, p.z, headR * 1.8, 0.07 * s, headR * 1.8, hat)
            if fouleU(fouleHash(c.seed, UInt32(p.row * 1000) &+ UInt32((p.z + 20) * 10))) < 0.45 {
                addCube(&b, c, p.x + headR * 0.7, headY + headR * 0.55, p.z, 0.10 * s, 0.03 * s, headR * 1.6, hat)
            }
        }
        if p.hasFlag && p.lod <= 2 {
            let poleH: Float = 0.42 * s
            let fx = p.x + 0.16 * s
            let wave = sin(t * (6 + 8 * cheer) + p.z + ph)
            addCube(&b, c, fx, headY + 0.05, p.z + 0.10 * s, 0.02, poleH, 0.02, SIMD3(0.25, 0.2, 0.12))
            let fy = headY + 0.05 + poleH * 0.35
            let fc = campColor[p.fan == 0 ? 0 : 1]
            addGlow(&b, c, fx + 0.08 + wave * 0.03, fy, p.z + 0.10 * s, 0.18 * s, 0.14 * s, 0.03, fc, 0.35 + 0.4 * (p.fan == cheerSide ? cheer : 0))
        }
        if p.hasSign && p.lod == 0 {
            let sx = p.x + 0.20 * s
            let sy = headY + 0.12 * s + bob
            addCube(&b, c, sx, sy, p.z, 0.04, 0.22 * s, 0.32 * s, SIMD3(0.95, 0.93, 0.85))
            addCube(&b, c, sx + 0.01, sy, p.z, 0.03, 0.16 * s, 0.26 * s, p.trim, glow: 0.15)
        }
    }

    fileprivate func fouleSparks(_ b: inout SectionBatches, _ c: SectionContext) {
        let n = 24
        var i = 0
        while i < n && used < budget {
            let h = fouleHash(c.seed, UInt32(i) &+ 0x5A17)
            let z = (fouleU(h) - 0.5) * FouleHall.D * 0.55
            let x = FouleHall.benchX(i % 3) + 0.4
            let y = 3.2 + fouleU(h &+ 4) * 2.2 + (1 - cheer) * 0.4
            let col = (i % 2 == 0) ? c.accent : (cheerSide == 0 ? c.accent : c.accent2)
            let s: Float = 0.08 + 0.06 * fouleU(h &+ 8)
            used += 1
            b.glow.append(c.inst(c.trs(x, y, z, s, s, s), col, 0.4 + 0.6 * cheer, glow: 0.8))
            i += 1
        }
    }

    fileprivate func addCube(_ b: inout SectionBatches, _ c: SectionContext,
                             _ x: Float, _ y: Float, _ z: Float,
                             _ sx: Float, _ sy: Float, _ sz: Float,
                             _ rgb: SIMD3<Float>, glow: Float = 0) {
        if used >= budget { return }
        used += 1
        b.opaqueCubes.append(c.inst(c.trs(x, y, z, sx, sy, sz), rgb, 1, glow: glow))
    }

    fileprivate func addGlow(_ b: inout SectionBatches, _ c: SectionContext,
                             _ x: Float, _ y: Float, _ z: Float,
                             _ sx: Float, _ sy: Float, _ sz: Float,
                             _ rgb: SIMD3<Float>, _ glow: Float) {
        if used >= budget { return }
        used += 1
        b.glow.append(c.inst(c.trs(x, y, z, sx, sy, sz), rgb, 0.85, glow: glow))
    }
}
