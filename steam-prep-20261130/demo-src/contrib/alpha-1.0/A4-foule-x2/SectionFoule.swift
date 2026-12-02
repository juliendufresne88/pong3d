import CPong3D
import Foundation
import Metal
import simd

/// Foule alpha 1.0 « x2 » : au moins le double de détail par rapport à la livraison 03-foule.
/// Même classe / id (`03-foule`, `replaces = ["crowd"]`) pour remplacer le fichier intégré.
/// Procédural, aucun asset. Instancing partagé (cube 12 tri, sphère 16×24 = 768 tri).
/// Couleurs des camps via crowdSupport + PongFlagPalette (pays hôte / salles des deux camps, discipline).
final class SectionFoule: PongSection {
    let id = "03-foule"
    let replaces: Set<String> = ["crowd"]

    /// Plafond d'instances de cette section (le tampon commun va à 16 384).
    private let budget = 7000
    private var people: [FoulePerson] = []
    private var builtArena = Int.min
    private var builtSeed: UInt32 = 0
    private var lastScoreL: Int32 = 0
    private var lastScoreR: Int32 = 0
    private var lastPhase: Int32 = 0
    private var cheer: Float = 0
    private var cheerSide: Int = 0
    private var cheerAge: Float = 0
    private var used = 0
    private var crowd = PgCrowdOut(share_l: 0.5, base_l: 0.5, intensity: 0.3, popularity: 0.4)
    private var lockedBase: Float = -1
    private var fansFor: Float = -2
    private var ambient: Float = 0
    private var campColor: [SIMD3<Float>] = [SIMD3(0.9, 0.2, 0.2), SIMD3(0.2, 0.4, 0.9)]
    private var hostColor = SIMD3<Float>(0.85, 0.85, 0.85)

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
        if cheer > 0.12 && used + 48 < budget {
            fouleSparks(&b, c)
        }
        c.place(&b.opaqueCubes, from: iC)
        c.place(&b.litSpheres, from: iS)
        c.place(&b.glow, from: iG)
        c.place(&b.transCubes, from: iT)
    }
}

// MARK: - Données stables par arène

private struct FoulePerson {
    var x, yBench, z: Float
    var row: Int
    var kind: UInt8
    var hair: UInt8
    var hat: UInt8          /* 0 aucun, 1 casquette, 2 visière, 3 tuque, 4 casque audio */
    var scale: Float
    var skin, shirt, pants, trim, hairCol: SIMD3<Float>
    var phase: Float
    var hasScarf, hasFlag, hasSign, hasGlasses, hasFoam, hasPom: Bool
    var jersey: Bool
    var reactDelay: Float
    var reactType: UInt8    /* 0 saut, 1 applaudir, 2 drapeau, 3 pointer, 4 bras */
    var fan: Int = 0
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
    static let lean: UInt8 = 8
    static let clapper: UInt8 = 9
    static let hooded: UInt8 = 10
    static let elder: UInt8 = 11
    static let pom: UInt8 = 12
    static let crossed: UInt8 = 13
    static let point: UInt8 = 14
    static let visor: UInt8 = 15
}

private enum FouleHair {
    static let bald: UInt8 = 0
    static let short: UInt8 = 1
    static let puff: UInt8 = 2
    static let tail: UInt8 = 3
    static let bun: UInt8 = 4
    static let longH: UInt8 = 5
    static let mohawk: UInt8 = 6
    static let fringe: UInt8 = 7
    static let buns: UInt8 = 8
}

// MARK: - Hash, palettes, hall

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

private func fouleMix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> {
    a + (b - a) * t
}

private func fouleSkin(_ u: Float) -> SIMD3<Float> {
    let tones: [SIMD3<Float>] = [
        SIMD3(0.95, 0.82, 0.72), SIMD3(0.90, 0.74, 0.60),
        SIMD3(0.83, 0.64, 0.48), SIMD3(0.72, 0.52, 0.36),
        SIMD3(0.58, 0.38, 0.26), SIMD3(0.45, 0.28, 0.18),
        SIMD3(0.32, 0.20, 0.14), SIMD3(0.22, 0.14, 0.10)
    ]
    let x = u * Float(tones.count - 1)
    let i = Int(x)
    let t = x - Float(i)
    return fouleMix(tones[i], tones[min(i + 1, tones.count - 1)], t)
}

private func fouleHairCol(_ u: Float, skin: SIMD3<Float>) -> SIMD3<Float> {
    if u < 0.08 { return SIMD3(0.75, 0.75, 0.72) } /* gris */
    if u < 0.18 { return SIMD3(0.72, 0.42, 0.16) } /* roux */
    if u < 0.34 { return SIMD3(0.72, 0.58, 0.28) } /* blond */
    if u < 0.55 { return SIMD3(0.28, 0.16, 0.10) }
    if u < 0.78 { return SIMD3(0.10, 0.07, 0.05) }
    return fouleMix(skin, SIMD3(0.08, 0.05, 0.04), 0.7)
}

private func fouleCasual(_ u: Float, accent: SIMD3<Float>, banner: SIMD3<Float>) -> SIMD3<Float> {
    let base: [SIMD3<Float>] = [
        SIMD3(0.82, 0.14, 0.16), SIMD3(0.12, 0.28, 0.72),
        SIMD3(0.12, 0.55, 0.28), SIMD3(0.90, 0.72, 0.12),
        SIMD3(0.95, 0.95, 0.92), SIMD3(0.12, 0.12, 0.14),
        SIMD3(0.85, 0.40, 0.10), SIMD3(0.45, 0.18, 0.55),
        SIMD3(0.10, 0.62, 0.62), SIMD3(0.55, 0.22, 0.18),
        SIMD3(0.20, 0.22, 0.38), SIMD3(0.75, 0.75, 0.70),
        SIMD3(0.15, 0.35, 0.22), SIMD3(0.35, 0.12, 0.28)
    ]
    if u < 0.16 { return fouleMix(banner, accent, 0.25 + u) }
    if u < 0.26 { return accent }
    return base[Int(u * 23) % base.count]
}

private func foulePants(_ u: Float, shirt: SIMD3<Float>) -> SIMD3<Float> {
    if u < 0.16 { return shirt * 0.55 }
    let dark: [SIMD3<Float>] = [
        SIMD3(0.12, 0.13, 0.16), SIMD3(0.18, 0.20, 0.28),
        SIMD3(0.22, 0.16, 0.12), SIMD3(0.10, 0.18, 0.16),
        SIMD3(0.30, 0.30, 0.32), SIMD3(0.45, 0.42, 0.38)
    ]
    return dark[Int(u * 13) % dark.count]
}

private func fouleBanner(_ c: SectionContext) -> SIMD3<Float> {
    let pal = PongFlagPalette.colors(c.arena)
    var best = c.accent, bs: Float = -1
    for col in pal {
        let s = max(col.x, max(col.y, col.z)) - min(col.x, min(col.y, col.z))
        if s > bs { bs = s; best = col }
    }
    return best
}

/// Même hall que `appendArenaRoom` (L=32, D=36, 5 rangées), un peu plus serré.
private enum FouleHall {
    static let L: Float = 32
    static let D: Float = 36
    static let rows = 5
    static func benchX(_ r: Int) -> Float { -L * 0.5 + 1.2 + Float(r) * 0.35 }
    static func benchY(_ r: Int) -> Float { Float(r) * 0.7 + 0.4 }
    static func step(_ r: Int) -> Float {
        if r < 2 { return 0.36 }
        if r == 2 { return 0.44 }
        if r == 3 { return 0.55 }
        return 0.70
    }
}

// MARK: - Soutien, réactions, construction

extension SectionFoule {
    fileprivate func fouleUpdateCheer(_ c: SectionContext) {
        let sl = c.bv.score_l
        let sr = c.bv.score_r
        let dt: Float = (c.dt > 0 && c.dt < 0.1) ? c.dt : 1.0 / 60.0
        if sl > lastScoreL {
            cheer = 1
            cheerSide = 0
            cheerAge = 0
        } else if sr > lastScoreR {
            cheer = 1
            cheerSide = 1
            cheerAge = 0
        }
        if c.phase == PG_PHASE_OVER && lastPhase != PG_PHASE_OVER {
            cheer = 1.15
            cheerAge = 0
            if c.bv.winner == Int32(PG_SIDE_LEFT) || c.bv.winner == Int32(PG_SIDE_RIGHT) {
                cheerSide = Int(c.bv.winner)
            }
        }
        lastScoreL = sl
        lastScoreR = sr
        lastPhase = c.phase
        if cheer > 0 { cheerAge += dt }
        cheer = max(0, cheer - dt * 0.65)
        fouleUpdateSupport(c)
    }

    /// Interface crowdSupport actuelle (C `pg_crowd_compute` + Swift `PongCrowdSupport`).
    /// Couleurs de camp = palette de la salle de chaque camp ; trim hôte = palette de `c.arena`.
    /// Si une salle de camp est inconnue (−1), repli sur accent / accent2 du thème.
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
            var best = fb, bs: Float = -1
            for col in p {
                let s = max(col.x, max(col.y, col.z)) - min(col.x, min(col.y, col.z))
                if s > bs { bs = s; best = col }
            }
            return best
        }
        campColor = [vivid(pl, fallbackL), vivid(pr, fallbackR)]
        if simd_distance(campColor[0], campColor[1]) < 0.15 {
            campColor[1] = SIMD3(1, 1, 1) - campColor[0] * 0.6
        }
        hostColor = vivid(PongFlagPalette.colors(c.arena), fouleBanner(c))
        _ = inp.discipline /* popularité déjà dans crowd.popularity / intensity */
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
                let h3 = fouleHash(h0, 0xA11A)
                let u0 = fouleU(h0), u1 = fouleU(h1), u2 = fouleU(h2), u3 = fouleU(h3)
                let kind = UInt8(Int(u0 * 16.0) % 16)
                var scale: Float = 1
                if kind == FouleKind.child { scale = 0.62 }
                else if kind == FouleKind.tall { scale = 1.14 }
                else if kind == FouleKind.elder { scale = 0.92 }
                else if kind == FouleKind.stocky { scale = 1.04 }
                var hair: UInt8 = UInt8(Int(u3 * 9.0) % 9)
                var hat: UInt8 = 0
                if kind == FouleKind.hooded { hat = 3; hair = FouleHair.short }
                else if kind == FouleKind.visor { hat = 2 }
                else if u2 < 0.18 { hat = 1 }
                else if u2 < 0.26 { hat = 3 }
                else if u2 < 0.31 { hat = 4 }
                else if u2 < 0.36 { hat = 2 }
                if kind == FouleKind.sleeper && hat == 4 { hat = 0 }
                if hat == 1 || hat == 3 { if hair == FouleHair.mohawk || hair == FouleHair.puff { hair = FouleHair.short } }
                let skin = fouleSkin(fouleU(h1 &+ 21))
                let casual = fouleCasual(u1, accent: c.accent, banner: banner)
                let pop = crowd.popularity > 0 ? crowd.popularity : 0.4
                let jersey = u1 < (0.38 + 0.40 * pop)
                let person = FoulePerson(
                    x: xRow + (u2 - 0.5) * 0.12,
                    yBench: yRow,
                    z: z + (fouleU(h2 &+ 3) - 0.5) * step * 0.28,
                    row: r,
                    kind: kind,
                    hair: hair,
                    hat: hat,
                    scale: scale,
                    skin: skin,
                    shirt: casual,
                    pants: foulePants(fouleU(h1 &+ 7), shirt: casual),
                    trim: fouleMix(banner, c.accent2, 0.4),
                    hairCol: fouleHairCol(fouleU(h3 &+ 11), skin: skin),
                    phase: fouleU(h0 &+ 99) * 6.28318,
                    hasScarf: u2 > 0.50 && u2 < 0.68,
                    hasFlag: (u2 > 0.74 && r < 3 && kind != FouleKind.sleeper && kind != FouleKind.child) || kind == FouleKind.waver,
                    hasSign: u2 > 0.91 && r == 0,
                    hasGlasses: u3 > 0.82 && kind != FouleKind.child,
                    hasFoam: u2 > 0.85 && u2 < 0.91 && r < 2,
                    hasPom: kind == FouleKind.pom || (u3 > 0.93 && r < 2),
                    jersey: jersey,
                    reactDelay: 0.04 + 0.42 * fouleU(h3 &+ 5) + Float(r) * 0.04,
                    reactType: UInt8(Int(fouleU(h2 &+ 19) * 5.0) % 5)
                )
                people.append(person)
                z += step
                slot += 1
            }
        }
    }

    fileprivate func fouleDistLod(_ p: FoulePerson, _ c: SectionContext) -> Int {
        let x = p.x + c.arenaOffsetX
        let dx = x - c.eye.x
        let dy = (p.yBench + 1.0) - c.eye.y
        let dz = p.z - c.eye.z
        let d = (dx * dx + dy * dy + dz * dz).squareRoot()
        if d < 13 { return 0 }
        if d < 22 { return 1 }
        return 2
    }

    fileprivate func fouleLocalCheer(_ p: FoulePerson) -> (Float, Bool) {
        /* Retourne (intensité locale 0…1, est-ce le camp qui marque). */
        if cheer <= 0 { return (0, false) }
        let ally = p.fan == cheerSide
        let share: Float = p.fan == 0 ? crowd.share_l : 1 - crowd.share_l
        let zBias = (cheerSide == 0 ? max(0, p.z) : max(0, -p.z)) / 26.0
        let delay = p.reactDelay + zBias
        if cheerAge < delay { return (0, ally) }
        let t0 = cheerAge - delay
        let attack: Float = t0 < 0.18 ? t0 / 0.18 : 1
        let fall = max(0, 1 - max(0, t0 - 0.18) * 0.75)
        let env = min(1, cheer) * attack * fall * (0.55 + 0.9 * share) * (0.75 + 0.5 * ambient)
        return (max(0, env), ally)
    }

    fileprivate func fouleEmit(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext) {
        let t = c.time
        let s = p.scale
        let ph = p.phase
        let lod = fouleDistLod(p, c)
        let (local, ally) = fouleLocalCheer(p)
        let wave = max(0, sin(t * 2.15 - p.z * 0.38 + ph))
        let waveK = wave * wave

        var bob: Float = 0
        var armsUp: Float = 0
        var leftArm: Float = 0
        var rightArm: Float = 0
        var nod: Float = 0
        var lean: Float = 0
        var clap: Float = 0

        /* Attitudes au repos, plus riches qu'en 03-foule. */
        switch p.kind {
        case FouleKind.sleeper:
            bob = sin(t * 0.55 + ph) * 0.02 * s
            nod = 0.12 + 0.07 * sin(t * 0.7 + ph)
        case FouleKind.sit:
            bob = sin(t * 1.1 + ph) * 0.025 * s
            rightArm = 0.25 * waveK
        case FouleKind.jumper:
            bob = abs(sin(t * 5.5 + ph)) * 0.10 * s + c.beat * 0.08
            armsUp = 0.30 + 0.45 * c.beat
        case FouleKind.waver:
            bob = sin(t * 1.6 + ph) * 0.04 * s
            rightArm = 0.55 + 0.45 * sin(t * 4.2 + ph)
        case FouleKind.lean:
            lean = 0.08 * s
            bob = sin(t * 1.2 + ph) * 0.03 * s
        case FouleKind.clapper:
            clap = 0.5 + 0.5 * sin(t * 8 + ph)
            bob = sin(t * 1.5 + ph) * 0.03 * s
        case FouleKind.elder:
            nod = 0.04
            bob = sin(t * 0.9 + ph) * 0.02 * s
        case FouleKind.crossed:
            leftArm = -0.15
            rightArm = -0.15
            bob = sin(t * 1.1 + ph) * 0.02 * s
        case FouleKind.point:
            rightArm = 0.7
            bob = sin(t * 1.3 + ph) * 0.03 * s
        case FouleKind.pom:
            armsUp = 0.4 + 0.4 * abs(sin(t * 5 + ph))
            bob = abs(sin(t * 4 + ph)) * 0.06 * s
        case FouleKind.hooded:
            nod = 0.05
            bob = sin(t * 1.0 + ph) * 0.025 * s
        default:
            bob = sin(t * 1.4 + ph) * 0.035 * s
            rightArm = 0.18 * waveK
        }
        bob += abs(sin(t * 3.1 + ph)) * 0.05 * ambient * s

        /* Réaction décalée + enchaînement (saut puis applaudissements / bras / drapeau). */
        if local > 0 {
            if ally {
                let typ = p.reactType
                if typ == 0 || typ == 4 {
                    if local > 0.45 {
                        bob += abs(sin((t + ph) * 14)) * 0.32 * local * s
                        armsUp = max(armsUp, 0.55 + 0.45 * local)
                    } else {
                        clap = max(clap, local * 0.9)
                    }
                } else if typ == 1 {
                    clap = max(clap, 0.4 + 0.6 * local)
                    bob += abs(sin(t * 9 + ph)) * 0.08 * local * s
                } else if typ == 2 {
                    armsUp = max(armsUp, 0.7 * local)
                    rightArm = max(rightArm, 0.9)
                    bob += 0.10 * local * s
                } else {
                    rightArm = max(rightArm, 0.85)
                    leftArm = max(leftArm, 0.4 * local)
                    bob += 0.12 * local * s
                }
                nod *= max(0, 1 - local)
            } else {
                /* Camp adverse : tête basse, puis éventuellement un clap lent. */
                armsUp *= (1 - local)
                leftArm *= (1 - local)
                rightArm *= (1 - local)
                nod = max(nod, 0.28 * local)
                if local < 0.35 { clap = max(clap, 0.25 * (1 - local)) }
            }
        }

        if clap > 0.05 {
            let osc = 0.5 + 0.5 * sin(t * (10 + 8 * clap) + ph)
            leftArm = 0.55 * clap * osc
            rightArm = 0.55 * clap * (1 - osc)
        }

        let camp = campColor[(p.fan == 0) ? 0 : 1]
        let shirt = p.jersey ? fouleMix(camp, p.shirt, 0.12) : p.shirt
        let trim = p.jersey ? camp : hostColor
        let sitting = p.kind == FouleKind.sit
        let benchTop = p.yBench + 0.12
        let legH: Float = sitting ? 0.22 * s : (p.kind == FouleKind.elder ? 0.28 * s : 0.32 * s)
        let torsoH: Float = sitting ? 0.30 * s : (p.kind == FouleKind.stocky ? 0.38 * s : 0.36 * s)
        let torsoW: Float = (p.kind == FouleKind.stocky ? 0.28 : 0.20) * s
        let torsoD: Float = 0.16 * s
        let hipY = benchTop + (sitting ? 0.14 * s : legH) + bob
        let torsoY = hipY + torsoH * 0.5 + (p.kind == FouleKind.lean ? 0.02 : 0)
        let hx = p.x + lean
        let headR: Float = 0.11 * s
        let headY = hipY + torsoH + headR * 0.95 - nod * 0.15

        /* --- Jambes / pieds --- */
        if !sitting && lod <= 1 {
            let legW: Float = 0.07 * s
            if lod == 0 {
                let thigh: Float = legH * 0.52
                let shin: Float = legH * 0.42
                addCube(&b, c, hx - 0.045 * s, benchTop + shin + thigh * 0.5 + bob, p.z, legW, thigh, legW, p.pants)
                addCube(&b, c, hx + 0.045 * s, benchTop + shin + thigh * 0.5 + bob, p.z, legW, thigh, legW, p.pants)
                addCube(&b, c, hx - 0.045 * s, benchTop + shin * 0.5 + bob, p.z, legW * 0.9, shin, legW * 0.9, p.pants)
                addCube(&b, c, hx + 0.045 * s, benchTop + shin * 0.5 + bob, p.z, legW * 0.9, shin, legW * 0.9, p.pants)
                addCube(&b, c, hx - 0.045 * s, benchTop + 0.035 * s + bob, p.z + 0.02 * s, 0.08 * s, 0.05 * s, 0.11 * s, p.pants * 0.7)
                addCube(&b, c, hx + 0.045 * s, benchTop + 0.035 * s + bob, p.z + 0.02 * s, 0.08 * s, 0.05 * s, 0.11 * s, p.pants * 0.7)
            } else {
                addCube(&b, c, hx - 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants)
                addCube(&b, c, hx + 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants)
            }
        } else if sitting && lod <= 1 {
            addCube(&b, c, hx + 0.10 * s, benchTop + 0.08 * s + bob, p.z, 0.20 * s, 0.10 * s, 0.12 * s, p.pants)
            if lod == 0 {
                addCube(&b, c, hx + 0.20 * s, benchTop + 0.05 * s + bob, p.z, 0.10 * s, 0.05 * s, 0.10 * s, p.pants * 0.7)
            }
        }

        /* --- Torse, bande de maillot, capuche, écharpe --- */
        addCube(&b, c, hx, torsoY, p.z, torsoW, torsoH, torsoD, shirt)
        if p.jersey && lod <= 1 {
            addCube(&b, c, hx, torsoY + torsoH * 0.15, p.z + torsoD * 0.2, torsoW * 0.7, 0.06 * s, torsoD * 0.4, SIMD3(0.95, 0.95, 0.95), glow: 0.04)
        }
        if p.kind == FouleKind.hooded && lod <= 1 {
            addCube(&b, c, hx, headY + 0.02, p.z - 0.02 * s, headR * 2.2, headR * 1.4, headR * 2.2, shirt * 0.85)
        }
        if p.hasScarf && lod <= 1 {
            addCube(&b, c, hx, hipY + torsoH * 0.85, p.z + 0.01, torsoW * 1.15, 0.06 * s, torsoD * 1.2, trim, glow: 0.05)
            if lod == 0 {
                addCube(&b, c, hx + 0.04 * s, hipY + torsoH * 0.4, p.z + torsoD * 0.5, 0.05 * s, 0.22 * s, 0.04 * s, trim)
            }
        }

        /* --- Bras (haut + avant-bras + main en LOD0) --- */
        if lod <= 1 {
            let armL: Float = 0.28 * s
            let armW: Float = 0.055 * s
            func arm(_ side: Float, raise: Float) {
                let ang = 0.15 + max(-0.2, raise) * 1.25
                let ay = torsoY + sin(ang) * armL * 0.5
                let az = p.z + side * (torsoD * 0.7 + 0.02)
                let ax = hx + 0.02 + max(0, raise) * 0.08 * s
                if lod == 0 {
                    let half = armL * 0.48
                    addCube(&b, c, ax, ay, az, armW, half, armW, shirt)
                    let hy = ay + sin(ang) * half
                    addCube(&b, c, ax + 0.01 * s, hy, az, armW * 0.9, half, armW * 0.9, p.skin)
                    addCube(&b, c, ax + 0.02 * s, hy + half * 0.45, az, armW * 1.1, 0.06 * s, armW * 1.1, p.skin)
                } else {
                    let ah = armL * (0.55 + 0.45 * max(0, raise))
                    addCube(&b, c, ax, ay + ah * 0.15, az, armW, ah, armW, p.skin)
                }
            }
            arm(-1, raise: max(armsUp, leftArm))
            arm( 1, raise: max(armsUp, rightArm))
        }

        /* --- Tête : sphère seulement en LOD0 (loin = cube, bien moins de triangles). --- */
        if lod == 0 {
            addSphere(&b, c, hx, headY, p.z, headR * 2, p.skin, glow: 0.02)
            if lod == 0 {
                addCube(&b, c, hx, headY - headR * 0.85, p.z, headR * 0.7, 0.06 * s, headR * 0.7, p.skin) /* cou */
            }
        } else {
            addCube(&b, c, hx, headY, p.z, headR * 1.7, headR * 1.8, headR * 1.7, p.skin)
        }

        if lod <= 1 && p.kind != FouleKind.hooded {
            fouleHair(&b, c, p, hx, headY, headR, s, lod)
        }
        if p.hat != 0 && lod <= 2 && p.kind != FouleKind.hooded {
            fouleHat(&b, c, p, hx, headY, headR, s, shirt, trim, lod)
        }
        if p.hasGlasses && lod == 0 {
            addCube(&b, c, hx + headR * 0.7, headY + 0.01, p.z - 0.05 * s, 0.03 * s, 0.03 * s, 0.05 * s, SIMD3(0.08, 0.08, 0.1))
            addCube(&b, c, hx + headR * 0.7, headY + 0.01, p.z + 0.05 * s, 0.03 * s, 0.03 * s, 0.05 * s, SIMD3(0.08, 0.08, 0.1))
            addCube(&b, c, hx + headR * 0.7, headY + 0.01, p.z, 0.02 * s, 0.015 * s, 0.04 * s, SIMD3(0.15, 0.15, 0.15))
        }

        if p.hasFlag && lod <= 1 {
            let poleH: Float = 0.48 * s
            let fx = hx + 0.18 * s
            let wz = sin(t * (6 + 10 * local) + p.z + ph)
            addCube(&b, c, fx, headY + 0.05, p.z + 0.10 * s, 0.02, poleH, 0.02, SIMD3(0.25, 0.2, 0.12))
            let fy = headY + 0.05 + poleH * 0.38
            addGlow(&b, c, fx + 0.09 + wz * 0.04, fy, p.z + 0.10 * s, 0.20 * s, 0.15 * s, 0.03, camp, 0.35 + 0.45 * (ally ? local : 0))
            if lod == 0 {
                let c2 = fouleMix(camp, SIMD3(1, 1, 1), 0.35)
                addGlow(&b, c, fx + 0.09 + wz * 0.04, fy - 0.06 * s, p.z + 0.10 * s, 0.20 * s, 0.05 * s, 0.03, c2, 0.2)
            }
        }
        if p.hasSign && lod == 0 {
            let sx = hx + 0.22 * s
            let sy = headY + 0.14 * s + bob
            addCube(&b, c, sx, sy, p.z, 0.04, 0.24 * s, 0.34 * s, SIMD3(0.95, 0.93, 0.85))
            addCube(&b, c, sx + 0.01, sy + 0.02 * s, p.z, 0.03, 0.14 * s, 0.26 * s, camp, glow: 0.15)
            addCube(&b, c, sx, sy - 0.16 * s, p.z, 0.02, 0.12 * s, 0.02, SIMD3(0.25, 0.2, 0.12))
        }
        if p.hasFoam && lod == 0 {
            let fy = torsoY + 0.28 * s + max(armsUp, rightArm) * 0.15 * s
            addCube(&b, c, hx + 0.16 * s, fy, p.z + 0.12 * s, 0.08 * s, 0.22 * s, 0.08 * s, camp, glow: 0.2)
        }
        if p.hasPom && lod <= 1 {
            let py = torsoY + 0.32 * s + armsUp * 0.2 * s
            addCube(&b, c, hx + 0.12 * s, py, p.z + 0.14 * s, 0.12 * s, 0.12 * s, 0.12 * s, camp, glow: 0.25)
            if lod == 0 {
                addCube(&b, c, hx + 0.12 * s, py + 0.08 * s, p.z + 0.14 * s, 0.16 * s, 0.06 * s, 0.16 * s, fouleMix(camp, hostColor, 0.3), glow: 0.2)
            }
        }
    }

    fileprivate func fouleHair(_ b: inout SectionBatches, _ c: SectionContext, _ p: FoulePerson,
                               _ hx: Float, _ headY: Float, _ headR: Float, _ s: Float, _ lod: Int) {
        if p.hat == 1 || p.hat == 3 { /* casquette / tuque : juste une frange éventuelle */
            if p.hair == FouleHair.fringe && lod == 0 {
                addCube(&b, c, hx + headR * 0.55, headY + headR * 0.2, p.z, 0.04 * s, 0.06 * s, headR * 1.4, p.hairCol)
            }
            return
        }
        switch p.hair {
        case FouleHair.bald:
            break
        case FouleHair.puff:
            if lod == 0 {
                addSphere(&b, c, hx, headY + headR * 0.55, p.z, headR * 1.7, p.hairCol, glow: 0)
            } else {
                addCube(&b, c, hx, headY + headR * 0.6, p.z, headR * 1.8, headR * 0.9, headR * 1.8, p.hairCol)
            }
        case FouleHair.tail:
            addCube(&b, c, hx, headY + headR * 0.7, p.z, headR * 1.6, 0.06 * s, headR * 1.6, p.hairCol)
            addCube(&b, c, hx - 0.08 * s, headY - 0.02, p.z, 0.06 * s, 0.22 * s, 0.06 * s, p.hairCol)
        case FouleHair.bun:
            addCube(&b, c, hx, headY + headR * 0.7, p.z, headR * 1.5, 0.05 * s, headR * 1.5, p.hairCol)
            addCube(&b, c, hx - 0.04 * s, headY + headR * 1.05, p.z, 0.10 * s, 0.10 * s, 0.10 * s, p.hairCol)
        case FouleHair.longH:
            addCube(&b, c, hx, headY + headR * 0.55, p.z, headR * 1.7, 0.08 * s, headR * 1.7, p.hairCol)
            addCube(&b, c, hx - 0.04 * s, headY - 0.08, p.z, headR * 1.3, 0.28 * s, headR * 1.3, p.hairCol)
        case FouleHair.mohawk:
            addCube(&b, c, hx, headY + headR * 0.95, p.z, 0.06 * s, 0.14 * s, headR * 1.5, p.hairCol)
        case FouleHair.fringe:
            addCube(&b, c, hx, headY + headR * 0.7, p.z, headR * 1.6, 0.06 * s, headR * 1.6, p.hairCol)
            addCube(&b, c, hx + headR * 0.55, headY + headR * 0.15, p.z, 0.04 * s, 0.08 * s, headR * 1.4, p.hairCol)
        case FouleHair.buns:
            addCube(&b, c, hx, headY + headR * 0.6, p.z, headR * 1.5, 0.05 * s, headR * 1.5, p.hairCol)
            addCube(&b, c, hx, headY + headR * 0.95, p.z - 0.08 * s, 0.09 * s, 0.09 * s, 0.09 * s, p.hairCol)
            addCube(&b, c, hx, headY + headR * 0.95, p.z + 0.08 * s, 0.09 * s, 0.09 * s, 0.09 * s, p.hairCol)
        default: /* short */
            addCube(&b, c, hx, headY + headR * 0.7, p.z, headR * 1.55, 0.06 * s, headR * 1.55, p.hairCol)
        }
    }

    fileprivate func fouleHat(_ b: inout SectionBatches, _ c: SectionContext, _ p: FoulePerson,
                              _ hx: Float, _ headY: Float, _ headR: Float, _ s: Float,
                              _ shirt: SIMD3<Float>, _ trim: SIMD3<Float>, _ lod: Int) {
        let hatCol = (p.jersey || p.hat == 1) ? trim : fouleMix(shirt, trim, 0.35)
        switch p.hat {
        case 1: /* casquette */
            addCube(&b, c, hx, headY + headR * 0.9, p.z, headR * 1.85, 0.08 * s, headR * 1.85, hatCol)
            addCube(&b, c, hx + headR * 0.75, headY + headR * 0.55, p.z, 0.12 * s, 0.03 * s, headR * 1.7, hatCol)
        case 2: /* visière */
            addCube(&b, c, hx, headY + headR * 0.7, p.z, headR * 1.6, 0.035 * s, headR * 1.6, hatCol)
            addCube(&b, c, hx + headR * 0.8, headY + headR * 0.55, p.z, 0.14 * s, 0.03 * s, headR * 1.8, hatCol)
        case 3: /* tuque */
            addCube(&b, c, hx, headY + headR * 0.85, p.z, headR * 1.9, 0.14 * s, headR * 1.9, hatCol)
            if lod == 0 {
                addCube(&b, c, hx, headY + headR * 1.35, p.z, 0.07 * s, 0.07 * s, 0.07 * s, fouleMix(hatCol, SIMD3(1, 1, 1), 0.3))
            }
        case 4: /* casque audio */
            addCube(&b, c, hx, headY + headR * 0.85, p.z, headR * 0.4, 0.04 * s, headR * 1.9, SIMD3(0.12, 0.12, 0.14))
            addCube(&b, c, hx, headY + 0.01, p.z - headR * 0.95, 0.08 * s, 0.12 * s, 0.06 * s, SIMD3(0.10, 0.10, 0.12))
            addCube(&b, c, hx, headY + 0.01, p.z + headR * 0.95, 0.08 * s, 0.12 * s, 0.06 * s, SIMD3(0.10, 0.10, 0.12))
        default:
            break
        }
    }

    fileprivate func fouleSparks(_ b: inout SectionBatches, _ c: SectionContext) {
        let n = 40
        var i = 0
        while i < n && used < budget {
            let h = fouleHash(c.seed, UInt32(i) &+ 0x5A17)
            let z = (fouleU(h) - 0.5) * FouleHall.D * 0.55
            let x = FouleHall.benchX(i % 4) + 0.45
            let y = 3.1 + fouleU(h &+ 4) * 2.4 + cheerAge * 0.8
            let col = (i % 2 == 0) ? campColor[cheerSide == 0 ? 0 : 1] : hostColor
            let s: Float = 0.07 + 0.07 * fouleU(h &+ 8)
            used += 1
            b.glow.append(c.inst(c.trs(x, y, z, s, s, s), col, 0.35 + 0.65 * cheer, glow: 0.85))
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

    fileprivate func addSphere(_ b: inout SectionBatches, _ c: SectionContext,
                               _ x: Float, _ y: Float, _ z: Float,
                               _ diam: Float, _ rgb: SIMD3<Float>, glow: Float) {
        if used >= budget { return }
        used += 1
        b.litSpheres.append(c.inst(c.trs(x, y, z, diam, diam, diam), rgb, 1, glow: glow))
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
