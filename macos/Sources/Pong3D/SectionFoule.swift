import CPong3D
import Foundation
import Metal
import simd

/// Foule culturelle des gradins (section 03), dix fois plus nombreuse.
/// Vêtements, matières, motifs, peau et cheveux dépendent de la nation et de la région.
/// Le camp local est 1,35× plus agité que l'adversaire (`PG_CROWD_LOCAL_AGITATION`).
/// Remplace la foule « boîte unique » de `appendArenaRoom` (`replaces = ["crowd"]`).
final class SectionFoule: PongSection {
    let id = "03-foule"
    let replaces: Set<String> = ["crowd"]

    /// Hard as Fuck : plafond culturel 163 840 − 256. Les paliers plus légers restent sur leur budget.
    private var budget: Int {
        let ceiling = max(0, GfxProfile.current.instanceCap - InstanceBudget.priorityReserve)
        if GfxProfile.current.crowdFullDetail {
            return min(ceiling, KrackheadCrowdDrawLatest.crowdBudget)
        }
        return min(ceiling, GfxProfile.current.crowdBudget)
    }
    private var people: [FoulePerson] = []
    private var builtArena = Int.min
    private var builtSeed: UInt32 = 0
    private var lastScoreL: Int32 = 0
    private var lastScoreR: Int32 = 0
    private var lastPhase: Int32 = 0
    private var cheer: Float = 0
    private var cheerSide: Int = 0
    private var used = 0
    private var crowd = PgCrowdOut(share_l: 0.5, base_l: 0.5, intensity: 0.3, popularity: 0.4)
    private var lockedBase: Float = -1
    private var fansFor: Float = -2
    private var ambient: Float = 0
    private var campColor: [SIMD3<Float>] = [SIMD3(0.9, 0.2, 0.2), SIMD3(0.2, 0.4, 0.9)]
    private var agSide: [Float] = [1, 1]
    private var drinkLabels: [GPUInstance] = []
    private let drinkGPU = FouleDrinkLabels()
    /// Indices stables, remplis au rebuild. La boucle d'image ne réalloue pas.
    private var passIds = [Int](repeating: -1, count: 6)
    private var passN = 0
    private var signIndex = -1

    func setup(_ k: SectionKit) -> Bool {
        drinkGPU.setup(k)
        FouleFaceBank.prepare(k.device)
        if GfxProfile.current.crowdFullDetail { KrackheadFaceBank.prepare(k.device) }
        return true
    }

    func castShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer) {
        drinkGPU.castShadow(enc, uniforms: uniforms, drinkLabels)
    }

    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        drinkGPU.draw(enc, c, drinkLabels)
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
        drinkLabels.removeAll(keepingCapacity: true)
        let gfx = Int(pg_opt_get(c.game, Int32(PG_OPT_GFX)))
        let hard = gfx == Int(PG_GFX_HARD) || c.phase == PG_PHASE_INTRO
        let crowdCap = (c.phase == PG_PHASE_INTRO) ? budget : (gfx <= Int(PG_GFX_LIGHT) ? 700 : (gfx == Int(PG_GFX_MEDIUM) ? 1400 : budget))
        if GfxProfile.current.crowdFullDetail {
            fouleEmitFixtures(&b, c)
        }
        /* Un pas régulier : les rangs du fond restent visibles quand le palier
           ne peut pas dessiner tout le monde. Hard as Fuck (budget large) garde tout le monde. */
        let stride = max(1, people.count / max(1, crowdCap / 14))
        var pi = 0
        while pi < people.count {
            if used >= crowdCap { break }
            fouleEmit(people[pi], &b, c, hard: hard)
            pi += stride
        }
        if hard { fouleEmitCoolers(&b, c) }
        if cheer > 0.15 && used + 24 < crowdCap {
            fouleSparks(&b, c)
        }
        c.place(&b.opaqueCubes, from: iC)
        c.place(&b.litSpheres, from: iS)
        c.place(&b.glow, from: iG)
        c.place(&b.transCubes, from: iT)
    }
}

private struct FoulePerson {
    var x, yBench, z: Float
    var row: Int
    var kind: UInt8
    var scale: Float
    var skin, hair, shirt, pants, outer: SIMD3<Float>
    var hairTex: Int
    var material: Int
    var pattern: Int
    var pantsMaterial: Int
    var hat: Int
    var phase: Float
    var hasOuter, hasFlag, hasSign, hasScarf: Bool
    var lod: Int
    var fan: Int = 0
    var drinkKind: UInt8 = 0
    var drinkBrand: UInt8 = 0
    var drinkLiquid: UInt8 = 0
    var drinkPlace: UInt8 = 0
    var drinkSip: UInt8 = 0
    var drinkX: Float = 0
    var drinkY: Float = 0
    var drinkZ: Float = 0
    var drinkH: Float = 0
    var faceIndex: Int = 0
    var nod: UInt8 = 0
    var flagId: UInt8 = 0
    /// Nation du plafond Hard as Fuck. −1 : Léger et Moyen, drapeau et écharpe inchangés.
    var nation: Int = -1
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
        if c.phase == PG_PHASE_INTRO { cheer = 1.25 }
        fouleUpdateSupport(c)
        FouleFaceBank.drive = max(cheer, ambient * 0.85)
        if GfxProfile.current.crowdFullDetail { KrackheadFaceBank.drive = FouleFaceBank.drive }
    }

    fileprivate func fouleUpdateSupport(_ c: SectionContext) {
        if c.arena < 0 { return }
        crowd = PongCrowdSupport.compute(game: c.game, bv: c.bv, host: c.arena)
        let inp = PongCrowdSupport.input(game: c.game, bv: c.bv, host: c.arena)
        agSide[0] = pg_crowd_local_agitation(inp.host_arena, inp.arena_l, inp.arena_r, 0)
        agSide[1] = pg_crowd_local_agitation(inp.host_arena, inp.arena_l, inp.arena_r, 1)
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
        if simd_distance(campColor[0], campColor[1]) < 0.15 { campColor[1] = SIMD3(1, 1, 1) - campColor[0] * 0.6 }
    }

    fileprivate func fouleRebuildIfNeeded(_ c: SectionContext) {
        if c.arena == builtArena && c.seed == builtSeed && !people.isEmpty { return }
        builtArena = c.arena
        builtSeed = c.seed
        fansFor = -2
        people.removeAll(keepingCapacity: true)
        FouleFaceBank.resetCount()
        passN = 0
        signIndex = -1
        if GfxProfile.current.crowdFullDetail {
            fouleRebuildCeiling(c)
            KrackheadFaceBank.commit()
            return
        }
        let seatCount = Int(pg_stand_seat_count())
        people.reserveCapacity(seatCount)
        var si = 0
        while si < seatCount {
            var seat = PgStandSeat()
            if pg_stand_seat(Int32(si), &seat) == 0 { si += 1; continue }
            let h0 = fouleHash(c.seed, UInt32(seat.global_row * 4096 &+ seat.slot * 17 &+ seat.section * 257))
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
            let look = FouleCulture.look(arena: c.arena, uSkin: fouleU(h1 &+ 21), uHair: fouleU(h1 &+ 33),
                                         uHairTex: fouleU(h2 &+ 11), uOutfit: u1)
            var face = PgFace()
            let faceIndex = people.count
            pg_face_make(Int32(c.arena), Int32(faceIndex), &face)
            FouleFaceBank.store(seat: faceIndex, face.gpu)
            let faceSkin = SIMD3<Float>(face.gpu.skin_r, face.gpu.skin_g, face.gpu.skin_b)
            let faceHair = SIMD3<Float>(face.gpu.hair_r, face.gpu.hair_g, face.gpu.hair_b)
            let faceHairTex = min(5, max(1, Int(face.gpu.hair_style) + 1))
            let wearHat = look.hat != 0 && fouleU(h0 &+ 6) < 0.7 && kind != FouleKind.sleeper
            /* Index officiel des gradins plats : (rang * files + file) * slots + slot. */
            let seatIndex = Int(seat.index)
            let seatSpan = Int(PG_STAND_FILES) * Int(PG_STAND_SLOTS)
            let seatRow = seatIndex / seatSpan
            let seatFile = (seatIndex / Int(PG_STAND_SLOTS)) % Int(PG_STAND_FILES)
            let seatSlot = seatIndex % Int(PG_STAND_SLOTS)
            var rawDrink = PgCrowdDrink()
            pg_crowd_drink(c.seed, Int32(seatRow), Int32(seatFile), Int32(seatSlot), Int32(kind), &rawDrink)
            var rest = PgDrinkRest()
            var dx: Float = 0, dy: Float = 0, dz: Float = 0, dh: Float = 0
            if rawDrink.kind != Int32(PG_DRINK_NONE),
               pg_crowd_drink_rest(&rawDrink, Int32(seatRow), Int32(seatFile), Int32(seatSlot), &rest) != 0 {
                dx = rest.x
                dy = rest.y
                dz = rest.z
                dh = rest.height
                if rawDrink.place == Int32(PG_DRINK_FLOOR) {
                    dx += (u2 - 0.5) * 0.03
                    dz += (fouleU(h2 &+ 3) - 0.5) * 0.04
                }
            }
            var person = FoulePerson(
                x: seat.foot_x + (u2 - 0.5) * 0.03,
                yBench: seat.foot_y,
                z: seat.foot_z + (fouleU(h2 &+ 3) - 0.5) * 0.04,
                row: Int(seat.global_row),
                kind: kind,
                scale: scale,
                skin: faceSkin,
                hair: faceHair,
                shirt: look.shirt,
                pants: look.pants,
                outer: look.outer,
                hairTex: faceHairTex,
                material: look.material,
                pattern: look.pattern,
                pantsMaterial: look.pantsMaterial,
                hat: wearHat ? look.hat : 0,
                phase: fouleU(h0 &+ 99) * 6.28318,
                hasOuter: fouleU(h2 &+ 8) < look.outerChance && kind != FouleKind.sleeper,
                hasFlag: u2 > 0.78 && seat.lod <= 2 && kind != FouleKind.sleeper && kind != FouleKind.child,
                hasSign: u2 > 0.94 && seat.lod == 0,
                hasScarf: fouleU(h0 &+ 4) < look.scarfChance && kind != FouleKind.sleeper && kind != FouleKind.child,
                lod: Int(seat.lod),
                faceIndex: faceIndex
            )
            person.drinkKind = UInt8(rawDrink.kind)
            person.drinkBrand = UInt8(rawDrink.brand)
            person.drinkLiquid = UInt8(rawDrink.liquid)
            person.drinkPlace = UInt8(rawDrink.place)
            person.drinkSip = UInt8(rawDrink.sip)
            person.drinkX = dx
            person.drinkY = dy
            person.drinkZ = dz
            person.drinkH = dh
            if FouleNod.rowIsAdultOnly(arena: c.arena, row: seatRow),
               person.kind == FouleKind.child || person.scale < 0.9 {
                person.kind = FouleKind.stand
                person.scale = 1
            }
            let role = FouleNod.role(arena: c.arena, row: seatRow, file: seatFile, slot: seatSlot)
            if role.nod != 0 {
                person.nod = role.nod
                person.flagId = role.flag
                person.kind = FouleKind.waver
                person.scale = 1
                person.lod = 0
                if role.nod == FouleNod.Nod.pass.rawValue || role.nod == FouleNod.Nod.sign.rawValue {
                    person.hasFlag = false
                    person.hasSign = false
                }
            }
            let idx = people.count
            people.append(person)
            if person.nod == FouleNod.Nod.pass.rawValue, passN < passIds.count {
                passIds[passN] = idx
                passN += 1
            } else if person.nod == FouleNod.Nod.sign.rawValue {
                signIndex = idx
            }
            si += 1
        }
        FouleFaceBank.commit()
    }

    /// Hard as Fuck : 12 288 places, 16 nations, lod 0 partout.
    fileprivate func fouleRebuildCeiling(_ c: SectionContext) {
        let grid = KrackheadCrowdCeiling.seats()
        people.reserveCapacity(grid.count)
        KrackheadFaceBank.resetCount()
        for (i, seat) in grid.enumerated() {
            let look = KrackheadCrowdCeiling.look(arena: c.arena, seat: i, seed: c.seed)
            var face = KrackheadFaceGPU.zero
            KrackheadCrowdFaces.make(arena: c.arena, seat: i, into: &face)
            /* Peau et cheveux suivent le biais de la nation, pas les poids de salle. */
            face.skin_r = look.skin.x
            face.skin_g = look.skin.y
            face.skin_b = look.skin.z
            var hair = look.hair
            if face.age > 0.62 {
                let t = min(1, max(0, (face.age - 0.62) / 0.38))
                hair += (SIMD3(0.75, 0.73, 0.70) - hair) * t
            }
            face.hair_r = hair.x
            face.hair_g = hair.y
            face.hair_b = hair.z
            let lk: Float = 0.22 + 0.40 * face.seed
            face.lip_r = min(1, max(0, face.skin_r * (1 - lk) + 0.55 * lk))
            face.lip_g = min(1, max(0, face.skin_g * (1 - lk) + 0.16 * lk))
            face.lip_b = min(1, max(0, face.skin_b * (1 - lk) + 0.18 * lk))
            KrackheadFaceBank.store(seat: i, face)
            var rawDrink = PgCrowdDrink()
            /* Grille Hard 48×4×64 : l'index des gradins 24×2×43 collisionne. */
            pg_crowd_drink_linear(c.seed, Int32(i), 0, &rawDrink)
            var person = FoulePerson(
                x: seat.x, yBench: seat.yBench, z: seat.z, row: seat.row,
                kind: FouleKind.stand, scale: 1,
                skin: look.skin,
                hair: hair,
                shirt: look.shirt, pants: look.pants, outer: look.outer,
                hairTex: look.hairTex, material: look.material, pattern: look.pattern,
                pantsMaterial: look.pantsMaterial, hat: look.hat == 0 ? 0 : look.nation + 1,
                phase: Float(i % 97) * 0.17,
                hasOuter: look.hasOuter, hasFlag: i % 5 == 0, hasSign: false, hasScarf: look.hasScarf,
                lod: 0, faceIndex: i, nation: look.nation)
            person.drinkKind = UInt8(rawDrink.kind)
            person.drinkBrand = UInt8(rawDrink.brand)
            person.drinkLiquid = UInt8(rawDrink.liquid)
            person.drinkPlace = UInt8(rawDrink.place)
            person.drinkSip = UInt8(rawDrink.sip)
            if rawDrink.kind != Int32(PG_DRINK_NONE) {
                let h = pg_crowd_drink_height(Int32(rawDrink.kind))
                let side: Float = (seat.slot & 1) != 0 ? 1 : -1
                person.drinkH = h
                if rawDrink.place == Int32(PG_DRINK_HELD) {
                    person.drinkX = seat.x
                    person.drinkY = seat.yBench + 0.95
                    person.drinkZ = seat.z - 0.10
                } else if rawDrink.place == Int32(PG_DRINK_RAIL) {
                    person.drinkX = seat.x
                    person.drinkY = seat.yBench + h * 0.5
                    person.drinkZ = seat.z
                } else {
                    person.drinkX = seat.x
                    person.drinkY = seat.yBench + h * 0.5
                    person.drinkZ = seat.z + side * 0.12
                }
            }
            people.append(person)
        }
    }

    fileprivate struct FoulePose {
        var s, bob, armsUp, oneArm: Float
        var sitting: Bool
        var benchTop, legH, torsoH, torsoW, torsoD: Float
        var hipY, torsoY, headR, headY: Float
        var handHigh: SIMD3<Float>
    }

    /// Même calcul que le dessin des bras. Le passage de main s'y branche, sans second modèle.
    fileprivate func foulePose(_ p: FoulePerson, _ c: SectionContext) -> FoulePose {
        let t = c.time
        let s = p.scale
        let ph = p.phase
        let ag = agSide[p.fan == 0 ? 0 : 1]
        let wave = max(0, sin(t * FouleNod.waveAngular - p.z * 0.38 + ph))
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
        bob += abs(sin(t * 3.1 + ph)) * 0.05 * ambient * s
        if cheer > 0 {
            let share: Float = p.fan == 0 ? crowd.share_l : 1 - crowd.share_l
            if p.fan == cheerSide {
                let k = min(1, cheer) * (0.55 + 0.9 * share) * (0.8 + 0.4 * ambient)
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
        /* Amplitude × agitation : le camp local bouge 1,35× plus, le tempo de la ola reste commun. */
        bob *= ag
        nod *= ag
        armsUp = min(1.2, armsUp * ag)
        oneArm = min(1.2, oneArm * ag)
        /* Le balancement ne descend jamais sous le giron : pas de gravité ici,
           les pieds restent posés (le saut ne fait que monter). */
        if bob < 0 { bob = 0 }
        if p.nod == FouleNod.Nod.pass.rawValue {
            let k = FouleNod.passCheer(time: t, z: p.z)
            bob += 0.055 * k
            nod += 0.11 * k
            oneArm = min(1.2, oneArm + 0.38 * k)
        }

        let sitting = p.kind == FouleKind.sit
        let benchTop = p.yBench
        let legH: Float = sitting ? 0.22 * s : 0.32 * s
        let torsoH: Float = sitting ? 0.30 * s : (p.kind == FouleKind.stocky ? 0.38 * s : 0.36 * s)
        let torsoW: Float = (p.kind == FouleKind.stocky ? 0.28 : 0.20) * s
        let torsoD: Float = 0.16 * s
        let hipY = benchTop + (sitting ? 0.14 * s : legH) + bob
        let torsoY = hipY + torsoH * 0.5
        let headR: Float = 0.11 * s
        let headY = hipY + torsoH + headR * 0.95 - nod * 0.15
        let raise = max(armsUp, oneArm)
        let armL: Float = 0.28 * s
        let ang = 0.15 + raise * 1.25
        let ah = armL * (0.55 + 0.45 * raise)
        let hand = SIMD3<Float>(
            p.x + 0.02 + raise * 0.08 * s,
            torsoY + sin(ang) * armL * 0.5 + ah * 0.15 + ah * 0.5,
            p.z + (torsoD * 0.7 + cos(ang) * 0.02)
        )
        return FoulePose(s: s, bob: bob, armsUp: armsUp, oneArm: oneArm, sitting: sitting,
                         benchTop: benchTop, legH: legH, torsoH: torsoH, torsoW: torsoW, torsoD: torsoD,
                         hipY: hipY, torsoY: torsoY, headR: headR, headY: headY, handHigh: hand)
    }

    fileprivate func fouleEmit(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext, hard: Bool) {
        let t = c.time
        let ph = p.phase
        let pose = foulePose(p, c)
        let s = pose.s
        let bob = pose.bob
        let armsUp = pose.armsUp
        let oneArm = pose.oneArm
        let sitting = pose.sitting
        let benchTop = pose.benchTop
        let legH = pose.legH
        let torsoH = pose.torsoH
        let torsoW = pose.torsoW
        let torsoD = pose.torsoD
        let hipY = pose.hipY
        let torsoY = pose.torsoY
        let headR = pose.headR
        let headY = pose.headY
        let pantsPat = (p.pantsMaterial == FouleCloth.wool.rawValue && p.pattern == FoulePattern.plaid.rawValue) ? p.pattern : 0

        if p.lod <= 2 && !sitting {
            let legW: Float = 0.07 * s
            addCrowd(&b, c, p.x - 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants,
                     kind: FouleShadeKind.cloth.rawValue, pattern: pantsPat, material: p.pantsMaterial)
            addCrowd(&b, c, p.x + 0.045 * s, benchTop + legH * 0.5 + bob, p.z, legW, legH, legW, p.pants,
                     kind: FouleShadeKind.cloth.rawValue, pattern: pantsPat, material: p.pantsMaterial)
        } else if sitting && p.lod <= 2 {
            addCrowd(&b, c, p.x + 0.10 * s, benchTop + 0.08 * s + bob, p.z, 0.20 * s, 0.10 * s, 0.12 * s, p.pants,
                     kind: FouleShadeKind.cloth.rawValue, pattern: pantsPat, material: p.pantsMaterial)
        }

        addCrowd(&b, c, p.x, torsoY, p.z, torsoW, torsoH, torsoD, p.shirt,
                 kind: FouleShadeKind.cloth.rawValue, pattern: p.pattern, material: p.material)
        if p.hasOuter && p.lod <= 2 {
            addCrowd(&b, c, p.x, torsoY + 0.02 * s, p.z + 0.01, torsoW * 1.12, torsoH * 0.92, torsoD * 1.15, p.outer,
                     kind: FouleShadeKind.cloth.rawValue, pattern: p.pattern, material: p.material)
        }
        if p.hasScarf && p.lod <= 2 {
            let scarf = p.nation >= 0 ? hardScarfColor(p.nation) : campColor[p.fan == 0 ? 0 : 1]
            addCrowd(&b, c, p.x, hipY + torsoH * 0.85, p.z + 0.02, torsoW * 1.15, 0.06 * s, torsoD * 1.25, scarf, glow: 0.05,
                     kind: FouleShadeKind.cloth.rawValue, pattern: FoulePattern.stripe.rawValue, material: FouleCloth.wool.rawValue)
        }

        let holding = hard && p.drinkKind != 0 && p.drinkPlace == UInt8(PG_DRINK_HELD) && p.lod < 4
        var sip: Float = 0
        if holding && p.drinkSip != 0 && cheer > 0.18 && p.fan == cheerSide {
            sip = min(1, cheer) * (0.5 + 0.5 * abs(sin(t * 2.4 + ph)))
        }
        let drinkRaise = min(1.15, max(armsUp, oneArm) + sip * 0.95)
        var hand = SIMD3<Float>(p.x, torsoY, p.z)
        if p.lod <= 2 {
            let armL: Float = 0.28 * s
            let armW: Float = 0.055 * s
            func arm(_ side: Float, raise: Float) -> SIMD3<Float> {
                let ang = 0.15 + raise * 1.25
                let ay = torsoY + sin(ang) * armL * 0.5
                let az = p.z + side * (torsoD * 0.7 + cos(ang) * 0.02)
                let ax = p.x + 0.02 + raise * 0.08 * s
                let ah = armL * (0.55 + 0.45 * raise)
                addCrowd(&b, c, ax, ay + ah * 0.15, az, armW, ah, armW, p.skin,
                         kind: FouleShadeKind.skin.rawValue)
                return SIMD3(ax, ay + ah * 0.15 + ah * 0.5, az)
            }
            let leftRaise = holding ? drinkRaise : max(armsUp, oneArm * 0.25)
            hand = arm(-1, raise: leftRaise)
            _ = arm(1, raise: max(armsUp, oneArm))
        }

        let headBefore = b.litSpheres.count
        addCrowd(&b, c, p.x, headY, p.z, headR * 2, headR * 2, headR * 2, p.skin, glow: 0.02,
                 kind: FouleShadeKind.skin.rawValue, sphere: true)
        if b.litSpheres.count > headBefore {
            var lodCode = Float(p.lod)
            if p.kind == FouleKind.child { lodCode += 20 }
            b.litSpheres[b.litSpheres.count - 1].extra.y = lodCode
            b.litSpheres[b.litSpheres.count - 1].extra.w = Float(p.faceIndex + 1)
        }
        emitHair(p, &b, c, headY: headY, headR: headR, s: s)

        if p.hat != 0 && p.lod <= 2 {
            if p.nation >= 0 {
                emitHardNationHat(p, &b, c, headY: headY, headR: headR, s: s)
            } else {
                emitHat(p, &b, c, headY: headY, headR: headR, s: s)
            }
        }
        if p.nation >= 0 && p.hasFlag && p.lod <= 2 {
            emitHardNationFlag(p.nation, p, &b, c, headY: headY, s: s)
        } else if GfxProfile.current.crowdFullDetail && p.flagId != 0 {
            let big = p.nod == FouleNod.Nod.pocket.rawValue || p.nod == FouleNod.Nod.canada.rawValue
            emitNationFlag(p.flagId, p, &b, c, headY: headY, s: s, big: big)
        } else if p.hasFlag && p.lod <= 2 && GfxProfile.current.crowdFullDetail && FouleNod.isCanadaArena(c.arena) {
            emitNationFlag(FouleNod.Flag.canada.rawValue, p, &b, c, headY: headY, s: s, big: false)
        } else if p.hasFlag && p.lod <= 2 {
            let poleH: Float = 0.42 * s
            let fx = p.x + 0.16 * s
            let waveF = sin(t * (6 + 8 * cheer) + p.z + ph)
            addPlain(&b, c, fx, headY + 0.05, p.z + 0.10 * s, 0.02, poleH, 0.02, SIMD3(0.25, 0.2, 0.12))
            let fy = headY + 0.05 + poleH * 0.35
            let fc = campColor[p.fan == 0 ? 0 : 1]
            addGlow(&b, c, fx + 0.08 + waveF * 0.03, fy, p.z + 0.10 * s, 0.18 * s, 0.14 * s, 0.03, fc, 0.35 + 0.4 * (p.fan == cheerSide ? cheer : 0))
        }
        if p.hasSign && p.lod == 0 {
            let sx = p.x + 0.20 * s
            let sy = headY + 0.12 * s + bob
            addPlain(&b, c, sx, sy, p.z, 0.04, 0.22 * s, 0.32 * s, SIMD3(0.95, 0.93, 0.85))
            addPlain(&b, c, sx + 0.01, sy, p.z, 0.03, 0.16 * s, 0.26 * s, p.outer, glow: 0.15)
        }
        if hard && p.drinkKind != 0 && p.lod < 4 {
            let mouth = SIMD3<Float>(p.x + 0.04 * s, headY - 0.02 * s, p.z + 0.10 * s)
            let grip = SIMD3<Float>(hand.x, hand.y - p.drinkH * 0.25, hand.z)
            let held = holding
            let at = held ? grip + (mouth - grip) * sip : SIMD3(p.drinkX, p.drinkY, p.drinkZ)
            let tilt: Float = held ? sip * 1.15 : 0
            foulePushDrink(kind: Int(p.drinkKind), brand: Int(p.drinkBrand), liquid: Int(p.drinkLiquid),
                           at: at, height: p.drinkH, tilt: tilt, lod: p.lod, &b, c)
        }
    }

    fileprivate func fouleEmitCoolers(_ b: inout SectionBatches, _ c: SectionContext) {
        var i = 0
        let n = Int(pg_crowd_cooler_count())
        while i < n {
            var x: Float = 0, y: Float = 0, z: Float = 0
            if pg_crowd_cooler(Int32(i), &x, &y, &z) != 0 {
                FouleDrinks.cooler(floorX: x, floorY: y, floorZ: z) { part in
                    foulePushPart(part, &b, c)
                }
            }
            i += 1
        }
    }

    fileprivate func foulePushDrink(kind: Int, brand: Int, liquid: Int, at: SIMD3<Float>,
                                    height: Float, tilt: Float, lod: Int,
                                    _ b: inout SectionBatches, _ c: SectionContext) {
        FouleDrinks.parts(kind: kind, brand: brand, liquid: liquid,
                          cx: at.x, cy: at.y, cz: at.z, height: height, tilt: tilt, lod: lod) { part in
            foulePushPart(part, &b, c)
        }
    }

    fileprivate func foulePushPart(_ part: FouleDrinkPart, _ b: inout SectionBatches, _ c: SectionContext) {
        if used >= budget { return }
        used += 1
        let m = pongTRS(part.x, part.y, part.z, part.sx, part.sy, part.sz, rx: part.rx)
        let g = c.inst(m, part.rgb, part.alpha, glow: part.glow)
        if part.label {
            drinkLabels.append(g)
        } else if part.trans {
            b.transCubes.append(g)
        } else {
            b.opaqueCubes.append(g)
        }
    }

    fileprivate func emitHair(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext,
                              headY: Float, headR: Float, s: Float) {
        let tex = p.hairTex
        let dx: Float
        let dy: Float
        let dz: Float
        let lift: Float
        switch tex {
        case FouleHairTex.straight.rawValue:
            dx = headR * 2.05; dy = headR * 0.85; dz = headR * 1.9; lift = headR * 0.55
        case FouleHairTex.wavy.rawValue:
            dx = headR * 2.25; dy = headR * 1.25; dz = headR * 2.15; lift = headR * 0.42
        case FouleHairTex.curly.rawValue:
            dx = headR * 2.45; dy = headR * 1.65; dz = headR * 2.4; lift = headR * 0.28
        case FouleHairTex.coily.rawValue:
            dx = headR * 2.65; dy = headR * 1.95; dz = headR * 2.6; lift = headR * 0.18
        default:
            dx = headR * 2.02; dy = headR * 0.42; dz = headR * 2.02; lift = headR * 0.82
        }
        addCrowd(&b, c, p.x, headY + lift, p.z, dx, dy, dz, p.hair,
                 kind: FouleShadeKind.hair.rawValue, material: tex, sphere: true)
        if tex == FouleHairTex.straight.rawValue && p.lod == 0 {
            addCrowd(&b, c, p.x, headY - headR * 0.15, p.z - headR * 0.85, headR * 1.3, headR * 1.6, headR * 0.45, p.hair,
                     kind: FouleShadeKind.hair.rawValue, material: tex)
        }
        _ = s
    }

    /// Un chapeau par code Hard as Fuck. La forme et la couleur ne sont pas partagées.
    fileprivate func emitHardNationHat(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext,
                                       headY: Float, headR: Float, s: Float) {
        let cloth = FouleShadeKind.cloth.rawValue
        let col = hardHatColor(p.nation)
        let trim = hardScarfColor(p.nation)
        switch p.nation {
        case 0: // USA : casquette à visière longue
            addCrowd(&b, c, p.x, headY + headR * 0.92, p.z, headR * 1.7, 0.09 * s, headR * 1.7, col, kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x + headR * 0.7, headY + headR * 0.62, p.z, headR * 0.95, 0.03 * s, headR * 1.6, trim, kind: cloth, material: FouleCloth.cotton.rawValue)
        case 1: // MEX : sombrero
            addCrowd(&b, c, p.x, headY + headR * 1.05, p.z, headR * 1.35, 0.16 * s, headR * 1.35, col, kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.62, p.z, headR * 2.7, 0.03 * s, headR * 2.7, trim, kind: cloth, material: FouleCloth.cotton.rawValue)
        case 2: // RUS : chapka
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.95, 0.18 * s, headR * 1.95, col, kind: cloth, material: FouleCloth.fur.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.12, p.z - headR * 0.75, 0.05 * s, headR * 1.15, 0.08 * s, trim, kind: cloth, material: FouleCloth.fur.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.12, p.z + headR * 0.75, 0.05 * s, headR * 1.15, 0.08 * s, trim, kind: cloth, material: FouleCloth.fur.rawValue)
        case 3: // CAN : tuque à pompon
            addCrowd(&b, c, p.x, headY + headR * 0.98, p.z, headR * 1.75, 0.20 * s, headR * 1.75, col, kind: cloth, pattern: FoulePattern.plaid.rawValue, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 1.42, p.z, 0.08 * s, 0.11 * s, 0.08 * s, trim, kind: cloth, material: FouleCloth.wool.rawValue, sphere: true)
        case 4: // JPN : bandeau
            addCrowd(&b, c, p.x, headY + headR * 0.18, p.z, headR * 2.2, 0.05 * s, headR * 2.2, col, kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.18, p.z + headR * 1.05, 0.04 * s, 0.04 * s, headR * 0.35, trim, kind: cloth, material: FouleCloth.cotton.rawValue)
        case 5: // BRA : chapeau de paille
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.45, 0.11 * s, headR * 1.45, col, kind: cloth, material: FouleCloth.linen.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.58, p.z, headR * 2.5, 0.025 * s, headR * 2.5, trim, kind: cloth, material: FouleCloth.linen.rawValue)
        case 6: // FRA : béret
            addCrowd(&b, c, p.x - headR * 0.12, headY + headR * 0.95, p.z, headR * 2.05, 0.07 * s, headR * 1.85, col, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 1.12, p.z, 0.04 * s, 0.05 * s, 0.04 * s, trim, kind: cloth, material: FouleCloth.wool.rawValue, sphere: true)
        case 7: // SEN : calot
            addCrowd(&b, c, p.x, headY + headR * 0.85, p.z, headR * 1.8, 0.10 * s, headR * 1.55, col, kind: cloth, pattern: FoulePattern.geometric.rawValue, material: FouleCloth.cotton.rawValue)
        case 8: // KOR : casquette basse
            addCrowd(&b, c, p.x, headY + headR * 0.82, p.z, headR * 1.85, 0.06 * s, headR * 1.85, col, kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x + headR * 0.45, headY + headR * 0.58, p.z, headR * 0.55, 0.025 * s, headR * 1.7, trim, kind: cloth, material: FouleCloth.cotton.rawValue)
        case 9: // SWE : bonnet haut
            addCrowd(&b, c, p.x, headY + headR * 1.15, p.z, headR * 1.55, 0.28 * s, headR * 1.55, col, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.72, p.z, headR * 1.7, 0.05 * s, headR * 1.7, trim, kind: cloth, material: FouleCloth.wool.rawValue)
        case 10: // NGA : fila
            addCrowd(&b, c, p.x, headY + headR * 0.78, p.z, headR * 1.9, 0.08 * s, headR * 1.7, col, kind: cloth, pattern: FoulePattern.stripe.rawValue, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.5, 0.04 * s, headR * 1.3, trim, kind: cloth, material: FouleCloth.cotton.rawValue)
        case 11: // ARG : chapeau plat
            addCrowd(&b, c, p.x, headY + headR * 0.88, p.z, headR * 1.6, 0.05 * s, headR * 1.6, col, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.62, p.z, headR * 2.15, 0.02 * s, headR * 2.15, trim, kind: cloth, material: FouleCloth.wool.rawValue)
        case 12: // GER : chasseur
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.6, 0.12 * s, headR * 1.7, col, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x + headR * 0.2, headY + headR * 0.72, p.z, headR * 1.1, 0.03 * s, headR * 1.4, trim, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x - headR * 0.55, headY + headR * 1.15, p.z, 0.03 * s, 0.12 * s, 0.03 * s, trim, kind: cloth, material: FouleCloth.wool.rawValue)
        case 13: // ITA : coppola
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.7, 0.08 * s, headR * 1.85, col, kind: cloth, pattern: FoulePattern.houndstooth.rawValue, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x + headR * 0.35, headY + headR * 0.68, p.z, headR * 0.8, 0.03 * s, headR * 1.45, trim, kind: cloth, material: FouleCloth.wool.rawValue)
        case 14: // AUS : chapeau à bord relevé
            addCrowd(&b, c, p.x, headY + headR * 1.0, p.z, headR * 1.4, 0.14 * s, headR * 1.4, col, kind: cloth, material: FouleCloth.leather.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.58, p.z, headR * 2.35, 0.03 * s, headR * 2.1, trim, kind: cloth, material: FouleCloth.leather.rawValue)
            addCrowd(&b, c, p.x - headR * 1.05, headY + headR * 0.78, p.z, headR * 0.35, 0.08 * s, headR * 0.7, trim, kind: cloth, material: FouleCloth.leather.rawValue)
        default: // MAR : fez
            addCrowd(&b, c, p.x, headY + headR * 1.05, p.z, headR * 1.35, 0.22 * s, headR * 1.35, col, kind: cloth, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 1.28, p.z, 0.025 * s, 0.10 * s, 0.025 * s, trim, kind: cloth, material: FouleCloth.silk.rawValue)
        }
    }

    fileprivate func hardHatColor(_ nation: Int) -> SIMD3<Float> {
        let colors: [SIMD3<Float>] = [
            SIMD3(0.12, 0.20, 0.55), SIMD3(0.08, 0.38, 0.20), SIMD3(0.42, 0.28, 0.18), SIMD3(0.70, 0.08, 0.12),
            SIMD3(0.92, 0.92, 0.90), SIMD3(0.86, 0.74, 0.42), SIMD3(0.10, 0.12, 0.28), SIMD3(0.18, 0.42, 0.28),
            SIMD3(0.16, 0.16, 0.18), SIMD3(0.18, 0.34, 0.62), SIMD3(0.10, 0.36, 0.22), SIMD3(0.55, 0.72, 0.88),
            SIMD3(0.22, 0.24, 0.16), SIMD3(0.28, 0.22, 0.16), SIMD3(0.36, 0.28, 0.16), SIMD3(0.62, 0.10, 0.12)
        ]
        let i = (nation >= 0 && nation < colors.count) ? nation : 0
        return colors[i]
    }

    fileprivate func emitHat(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext,
                             headY: Float, headR: Float, s: Float) {
        let simple = p.lod != 0
        let col = p.outer
        let cloth = FouleShadeKind.cloth.rawValue
        if simple {
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.7, 0.08 * s, headR * 1.7, col,
                     kind: cloth, pattern: p.pattern, material: p.material)
            return
        }
        switch p.hat {
        case FouleHat.tuque.rawValue:
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.75, 0.18 * s, headR * 1.75, col,
                     kind: cloth, pattern: FoulePattern.plaid.rawValue, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 1.35, p.z, 0.07 * s, 0.1 * s, 0.07 * s, col,
                     kind: cloth, material: FouleCloth.wool.rawValue, sphere: true)
        case FouleHat.brim.rawValue:
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.5, 0.12 * s, headR * 1.5, col,
                     kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.55, p.z + headR * 0.15, headR * 2.4, 0.035 * s, headR * 2.2, col,
                     kind: cloth, material: FouleCloth.leather.rawValue)
        case FouleHat.ushanka.rawValue:
            let fur = fouleMix(SIMD3(0.45, 0.32, 0.20), col, 0.25)
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.9, 0.16 * s, headR * 1.9, fur,
                     kind: cloth, material: FouleCloth.fur.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.15, p.z - headR * 0.7, 0.05 * s, headR * 1.1, 0.08 * s, fur,
                     kind: cloth, material: FouleCloth.fur.rawValue)
            addCrowd(&b, c, p.x, headY + headR * 0.15, p.z + headR * 0.7, 0.05 * s, headR * 1.1, 0.08 * s, fur,
                     kind: cloth, material: FouleCloth.fur.rawValue)
        case FouleHat.headband.rawValue:
            addCrowd(&b, c, p.x, headY + headR * 0.15, p.z, headR * 2.15, 0.045 * s, headR * 2.15, col,
                     kind: cloth, pattern: p.pattern, material: FouleCloth.embroidery.rawValue)
        case FouleHat.ivy.rawValue:
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.55, 0.07 * s, headR * 1.7, col,
                     kind: cloth, pattern: FoulePattern.houndstooth.rawValue, material: FouleCloth.wool.rawValue)
            addCrowd(&b, c, p.x + headR * 0.15, headY + headR * 0.7, p.z, headR * 0.9, 0.03 * s, headR * 1.5, col,
                     kind: cloth, material: FouleCloth.wool.rawValue)
        case FouleHat.beanie.rawValue:
            addCrowd(&b, c, p.x, headY + headR * 0.95, p.z, headR * 1.7, 0.14 * s, headR * 1.7, col,
                     kind: cloth, material: FouleCloth.wool.rawValue)
        default:
            addCrowd(&b, c, p.x, headY + headR * 0.9, p.z, headR * 1.65, 0.08 * s, headR * 1.65, col,
                     kind: cloth, material: FouleCloth.cotton.rawValue)
            addCrowd(&b, c, p.x + headR * 0.55, headY + headR * 0.62, p.z, headR * 0.7, 0.03 * s, headR * 1.5, col,
                     kind: cloth, material: FouleCloth.cotton.rawValue)
        }
    }

    fileprivate func fouleSparks(_ b: inout SectionBatches, _ c: SectionContext) {
        let n = 24
        var i = 0
        while i < n && used < budget {
            let h = fouleHash(c.seed, UInt32(i) &+ 0x5A17)
            let z = (fouleU(h) - 0.5) * 22
            let row = Float(i % 8)
            let x = pg_stand_front_nosing() - row * PG_STAND_ROW_DEPTH - 0.45
            let y = PG_STAND_FLOOR_TOP + row * pg_stand_riser() + 1.7 + fouleU(h &+ 4) * 0.4
            let col = (i % 2 == 0) ? c.accent : (cheerSide == 0 ? c.accent : c.accent2)
            let s: Float = 0.08 + 0.06 * fouleU(h &+ 8)
            used += 1
            b.glow.append(c.inst(c.trs(x, y, z, s, s, s), col, 0.4 + 0.6 * cheer, glow: 0.8))
            i += 1
        }
    }

    fileprivate func addCrowd(_ b: inout SectionBatches, _ c: SectionContext,
                              _ x: Float, _ y: Float, _ z: Float,
                              _ sx: Float, _ sy: Float, _ sz: Float,
                              _ rgb: SIMD3<Float>, glow: Float = 0,
                              kind: Int, pattern: Int = 0, material: Int = 0,
                              sphere: Bool = false) {
        if used >= budget { return }
        used += 1
        let shade = FouleCulture.packShade(kind: kind, pattern: pattern, material: material)
        var g = c.inst(c.trs(x, y, z, sx, sy, sz), rgb, 1, glow: glow)
        g.extra.z = shade.x
        g.extra.w = shade.y
        if sphere { b.litSpheres.append(g) } else { b.opaqueCubes.append(g) }
    }

    fileprivate func addPlain(_ b: inout SectionBatches, _ c: SectionContext,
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

    fileprivate func addTrans(_ b: inout SectionBatches, _ c: SectionContext,
                              _ x: Float, _ y: Float, _ z: Float,
                              _ sx: Float, _ sy: Float, _ sz: Float,
                              _ rgb: SIMD3<Float>, _ alpha: Float) {
        if used >= budget { return }
        used += 1
        b.transCubes.append(c.inst(c.trs(x, y, z, sx, sy, sz), rgb, alpha))
    }

    fileprivate func addSphere(_ b: inout SectionBatches, _ c: SectionContext,
                               _ x: Float, _ y: Float, _ z: Float,
                               _ diameter: Float, _ rgb: SIMD3<Float>, glow: Float = 0) {
        if used >= budget { return }
        used += 1
        b.litSpheres.append(c.inst(c.trs(x, y, z, diameter, diameter, diameter), rgb, 1, glow: glow))
    }

    fileprivate func addMatrix(_ b: inout SectionBatches, _ c: SectionContext,
                               _ m: float4x4, _ rgb: SIMD3<Float>) {
        if used >= budget { return }
        used += 1
        b.opaqueCubes.append(c.inst(m, rgb, 1))
    }

    /// Papier : le grain de lin du nuanceur de foule, sans texture supplémentaire.
    fileprivate func addPaper(_ b: inout SectionBatches, _ c: SectionContext,
                              _ m: float4x4, _ rgb: SIMD3<Float>) {
        if used >= budget { return }
        used += 1
        var g = c.inst(m, rgb, 1)
        let shade = FouleCulture.packShade(kind: FouleShadeKind.cloth.rawValue,
                                           pattern: FoulePattern.plain.rawValue,
                                           material: FouleCloth.linen.rawValue)
        g.extra.z = shade.x
        g.extra.w = shade.y
        b.opaqueCubes.append(g)
    }

    /// Bannières, pancarte, passage de main et Mars. Une fois par image, hors de la boucle des spectateurs.
    fileprivate func fouleEmitFixtures(_ b: inout SectionBatches, _ c: SectionContext) {
        let navy = SIMD3<Float>(0.02, 0.20, 0.52)
        let white = SIMD3<Float>(0.96, 0.97, 0.95)
        let red = SIMD3<Float>(0.78, 0.12, 0.16)
        for plate in FouleNod.banners {
            emitPlate(&b, c, plate, field: navy, ink: white, trim: red,
                      top: FouleNod.lineLegalisation, bottom: FouleNod.lineMondiale)
        }
        emitMars(&b, c)
        guard c.arena == FouleNod.quebecArena else { return }
        var sign = FouleNod.signPlate
        if signIndex >= 0 && signIndex < people.count {
            let hold = foulePose(people[signIndex], c)
            sign.x = hold.handHigh.x + 0.10
            sign.y = hold.handHigh.y + 0.12
            sign.z = people[signIndex].z
        }
        let sage = SIMD3<Float>(0.50, 0.70, 0.56)
        let edge = SIMD3<Float>(0.26, 0.46, 0.34)
        emitPlate(&b, c, sign, field: sage, ink: white, trim: edge,
                  top: FouleNod.lineLegal, bottom: FouleNod.lineDepuis)
        emitPassJoint(&b, c)
    }

    fileprivate func emitPlate(_ b: inout SectionBatches, _ c: SectionContext, _ plate: FouleNod.Plate,
                               field: SIMD3<Float>, ink: SIMD3<Float>, trim: SIMD3<Float>,
                               top: [UInt8], bottom: [UInt8]) {
        addPlain(&b, c, plate.x, plate.y, plate.z, 0.035, plate.h, plate.w, field)
        addPlain(&b, c, plate.x + 0.012, plate.y + plate.h * 0.46, plate.z, 0.012, plate.h * 0.06, plate.w * 0.98, trim)
        addPlain(&b, c, plate.x + 0.012, plate.y - plate.h * 0.46, plate.z, 0.012, plate.h * 0.06, plate.w * 0.98, trim)
        emitLine(&b, c, plate, top, plate.y + plate.h * 0.20, ink)
        emitLine(&b, c, plate, bottom, plate.y - plate.h * 0.16, ink)
    }

    fileprivate func emitLine(_ b: inout SectionBatches, _ c: SectionContext, _ plate: FouleNod.Plate,
                              _ line: [UInt8], _ yy: Float, _ ink: SIMD3<Float>) {
        if line.isEmpty { return }
        let cols = line.count * 4
        let pix = min(plate.w * 0.90 / Float(cols), plate.h * 0.34 / 6)
        /* +Z est à gauche de l'écran pour le trois-quarts et la vue de côté. */
        let zLeft = plate.z + Float(cols) * pix * 0.5
        let x = plate.x + 0.03
        for ci in 0..<line.count {
            let g = line[ci]
            let bits = FouleNod.glyphBits(g)
            let accent = g == FouleNod.gEacc
            for r in 0..<6 {
                for col in 0..<3 {
                    let on: Bool
                    if r == 0 {
                        on = accent && (col == 0 || col == 2)
                    } else {
                        on = (bits & UInt16(1 << ((r - 1) * 3 + col))) != 0
                    }
                    if !on { continue }
                    let pz = zLeft - (Float(ci * 4 + col) + 0.5) * pix
                    let py = yy + (2.5 - Float(r)) * pix
                    addPlain(&b, c, x, py, pz, 0.012, pix * 0.88, pix * 0.88, ink)
                }
            }
        }
    }

    /// Cône : braise large, papier qui se resserre, torsade, filtre. Quelques boîtes, une fois par image.
    fileprivate func emitPassJoint(_ b: inout SectionBatches, _ c: SectionContext) {
        guard passN >= 4, passN <= passIds.count else { return }
        let (i0, i1, s, frac) = FouleNod.passPhase(c.time, count: passN)
        let ia = passIds[i0]
        let ib = passIds[i1]
        guard ia >= 0, ib >= 0, ia < people.count, ib < people.count else { return }
        let a = foulePose(people[ia], c)
        let hold = foulePose(people[ib], c)
        let hand = a.handHigh + (hold.handHigh - a.handHigh) * s
        let lift = sin(frac * Float.pi) * 0.08
        let dir: Float = hold.handHigh.z >= a.handHigh.z ? 1 : -1
        let body = SIMD3<Float>(hand.x + 0.08, hand.y + lift, hand.z)
        /* Diagonale XZ : la longueur se lit au trois-quarts (axe X) et de côté (axe Z). */
        let axis = SIMD3<Float>(0.82, 0.08, 0.57 * dir)
        let yaw = atan2(axis.x, axis.z)
        let len = FouleNod.jointLength
        let wide = FouleNod.jointWide
        let narrow = FouleNod.jointNarrow
        let half = len * 0.5
        let filterLocal = -half + FouleNod.jointFilterLength * 0.5
        let filterP = body + axis * filterLocal
        addMatrix(&b, c, trsMatrix(filterP.x, filterP.y, filterP.z, 0, yaw, 0,
                                  FouleNod.jointFilterDiameter, FouleNod.jointFilterDiameter, FouleNod.jointFilterLength),
                  FouleNod.filterColor)
        let ring = filterP + axis * 0.03
        addMatrix(&b, c, trsMatrix(ring.x, ring.y, ring.z, 0, yaw, 0,
                                  FouleNod.jointFilterDiameter * 1.08, FouleNod.jointFilterDiameter * 0.28, 0.02),
                  SIMD3(0.93, 0.90, 0.84))
        let twistLocal = filterLocal + FouleNod.jointFilterLength * 0.5 + 0.045
        let twistP = body + axis * twistLocal
        addPaper(&b, c, trsMatrix(twistP.x, twistP.y, twistP.z, 0.4, yaw, 0.55, 0.032, 0.050, 0.09), FouleNod.paperShade)
        addPaper(&b, c, trsMatrix(twistP.x, twistP.y, twistP.z, -0.35, yaw, -0.70, 0.028, 0.042, 0.08), FouleNod.paperLight)
        let segN = FouleNod.jointSegments
        let seg0 = twistLocal + 0.07
        let emberLocal = half - wide * 0.2
        let segSpan = emberLocal - seg0
        var i = 0
        while i < segN {
            let t = (Float(i) + 0.5) / Float(segN)
            let dia = narrow + (wide - narrow) * t
            let p = body + axis * (seg0 + t * segSpan)
            let paper = (i % 2 == 0) ? FouleNod.paperLight : FouleNod.paperShade
            addPaper(&b, c, trsMatrix(p.x, p.y, p.z, 0, yaw, 0, dia, dia, segSpan / Float(segN) * 0.94), paper)
            i += 1
        }
        let seamP = body + axis * (seg0 + segSpan * 0.45) + SIMD3<Float>(0, wide * 0.22, 0)
        addMatrix(&b, c, trsMatrix(seamP.x, seamP.y, seamP.z, 0, yaw, 0, 0.012, 0.016, segSpan * 0.85),
                  SIMD3(0.70, 0.66, 0.58))
        let ember = body + axis * emberLocal
        addSphere(&b, c, ember.x, ember.y, ember.z, wide * 0.72, FouleNod.emberHDR, glow: 1)
        addGlow(&b, c, ember.x, ember.y, ember.z, 0.55, 0.55, 0.55, SIMD3(2.8, 0.95, 0.22), 1)
        let haze = SIMD3<Float>(0.82, 0.82, 0.80)
        i = 0
        while i < FouleNod.smokeCount {
            var u = (c.time * 0.28 + Float(i) / Float(FouleNod.smokeCount)).truncatingRemainder(dividingBy: 1)
            if u < 0 { u += 1 }
            let rise = 0.06 + u * FouleNod.smokeRise
            let drift = sin(c.time * 0.65 + Float(i) * 1.7) * (0.03 + u * 0.14)
            let dia = 0.16 + u * 0.28
            let alpha = (1 - u) * 0.55
            addTrans(&b, c, ember.x + drift, ember.y + rise, ember.z + drift * 0.35,
                     dia, dia * 1.15, dia, haze, alpha)
            i += 1
        }
    }

    fileprivate func emitMars(_ b: inout SectionBatches, _ c: SectionContext) {
        let m = FouleNod.marsCenter
        let r = FouleNod.marsRadius
        addSphere(&b, c, m.x, m.y, m.z, r * 2, SIMD3(0.74, 0.30, 0.16))
        addSphere(&b, c, m.x + r * 0.35, m.y + r * 0.18, m.z - r * 0.12, r * 0.72, SIMD3(0.46, 0.18, 0.11))
        addSphere(&b, c, m.x + r * 0.15, m.y - r * 0.26, m.z + r * 0.22, r * 0.48, SIMD3(0.62, 0.36, 0.20))
        guard FouleNod.marsShowsLeaf, !FouleNod.marsShowsJoint else { return }
        let leaf = SIMD3<Float>(0.16, 0.48, 0.24)
        let vein = SIMD3<Float>(0.34, 0.66, 0.36)
        let faceX = m.x + r * 0.78
        addPlain(&b, c, faceX, m.y, m.z, 0.018, 0.14, 0.028, vein)
        var i = 0
        while i < FouleNod.leafletCount {
            let ang = (Float(i) - 3) * 0.34
            let reach: Float = i == 3 ? 0.20 : 0.16
            let len: Float = i == 3 ? 0.28 : 0.22
            let model = trsMatrix(faceX, m.y + cos(ang) * reach, m.z + sin(ang) * reach,
                                  ang, 0, 0, 0.015, len, 0.046)
            addMatrix(&b, c, model, i == 3 ? vein : leaf)
            i += 1
        }
    }

    /// Écharpe propre à chaque code. Aucune nation ne reprend la couleur d'une autre.
    fileprivate func hardScarfColor(_ nation: Int) -> SIMD3<Float> {
        let colors: [SIMD3<Float>] = [
            SIMD3(0.72, 0.10, 0.16), // USA
            SIMD3(0.02, 0.46, 0.24), // MEX
            SIMD3(0.94, 0.94, 0.96), // RUS
            SIMD3(0.86, 0.05, 0.10), // CAN
            SIMD3(0.62, 0.02, 0.08), // JPN
            SIMD3(0.96, 0.82, 0.06), // BRA
            SIMD3(0.06, 0.20, 0.58), // FRA
            SIMD3(0.90, 0.70, 0.08), // SEN
            SIMD3(0.42, 0.68, 0.88), // KOR
            SIMD3(0.98, 0.78, 0.08), // SWE
            SIMD3(0.08, 0.52, 0.28), // NGA
            SIMD3(0.40, 0.70, 0.92), // ARG
            SIMD3(0.88, 0.62, 0.08), // GER
            SIMD3(0.12, 0.40, 0.18), // ITA
            SIMD3(0.92, 0.74, 0.12), // AUS
            SIMD3(0.04, 0.36, 0.18)  // MAR
        ]
        let i = (nation >= 0 && nation < colors.count) ? nation : 0
        return colors[i]
    }

    /// Drapeau propre à chaque code du plafond Hard as Fuck.
    fileprivate func emitHardNationFlag(_ nation: Int, _ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext,
                                        headY: Float, s: Float) {
        let wave = sin(c.time * (6 + 8 * cheer) + p.z + p.phase) * 0.035
        let w: Float = 0.24
        let h: Float = 0.18
        let fx = p.x + 0.16 * s + wave
        let fy = headY + 0.04
        let fz = p.z + 0.08 * s
        addPlain(&b, c, fx, fy - h * 0.15, fz - w * 0.55, 0.018, h + 0.22, 0.018, SIMD3(0.28, 0.20, 0.12))
        let bands = hardFlagBands(nation)
        let bh = h / Float(bands.count)
        for (i, col) in bands.enumerated() {
            let yy = fy + h * 0.5 - bh * (Float(i) + 0.5)
            addPlain(&b, c, fx, yy, fz, 0.016, bh * 0.94, w, col)
        }
    }

    fileprivate func hardFlagBands(_ nation: Int) -> [SIMD3<Float>] {
        switch nation {
        case 0: return [SIMD3(0.72, 0.10, 0.16), SIMD3(0.95, 0.95, 0.96), SIMD3(0.10, 0.22, 0.62)] // USA
        case 1: return [SIMD3(0.02, 0.46, 0.24), SIMD3(0.95, 0.95, 0.94), SIMD3(0.78, 0.10, 0.14)] // MEX
        case 2: return [SIMD3(0.95, 0.95, 0.96), SIMD3(0.12, 0.28, 0.68), SIMD3(0.75, 0.10, 0.16)] // RUS
        case 3: return [SIMD3(0.86, 0.05, 0.10), SIMD3(0.96, 0.96, 0.95), SIMD3(0.86, 0.05, 0.10)] // CAN
        case 4: return [SIMD3(0.96, 0.96, 0.95), SIMD3(0.72, 0.05, 0.12), SIMD3(0.96, 0.96, 0.95)] // JPN
        case 5: return [SIMD3(0.02, 0.48, 0.22), SIMD3(0.96, 0.82, 0.08), SIMD3(0.08, 0.22, 0.58)] // BRA
        case 6: return [SIMD3(0.06, 0.20, 0.58), SIMD3(0.96, 0.96, 0.95), SIMD3(0.80, 0.10, 0.16)] // FRA
        case 7: return [SIMD3(0.04, 0.46, 0.24), SIMD3(0.94, 0.78, 0.10), SIMD3(0.78, 0.10, 0.14)] // SEN
        case 8: return [SIMD3(0.96, 0.96, 0.95), SIMD3(0.78, 0.12, 0.18), SIMD3(0.10, 0.28, 0.62)] // KOR
        case 9: return [SIMD3(0.10, 0.32, 0.68), SIMD3(0.96, 0.80, 0.10), SIMD3(0.10, 0.32, 0.68)] // SWE
        case 10: return [SIMD3(0.06, 0.50, 0.26), SIMD3(0.96, 0.96, 0.95), SIMD3(0.06, 0.50, 0.26)] // NGA
        case 11: return [SIMD3(0.42, 0.70, 0.92), SIMD3(0.96, 0.96, 0.95), SIMD3(0.42, 0.70, 0.92)] // ARG
        case 12: return [SIMD3(0.08, 0.08, 0.09), SIMD3(0.78, 0.10, 0.14), SIMD3(0.90, 0.72, 0.12)] // GER
        case 13: return [SIMD3(0.10, 0.42, 0.22), SIMD3(0.96, 0.96, 0.95), SIMD3(0.78, 0.10, 0.14)] // ITA
        case 14: return [SIMD3(0.08, 0.18, 0.48), SIMD3(0.95, 0.95, 0.94), SIMD3(0.08, 0.18, 0.48)] // AUS
        default: return [SIMD3(0.72, 0.08, 0.12), SIMD3(0.08, 0.42, 0.22), SIMD3(0.72, 0.08, 0.12)] // MAR
        }
    }

    fileprivate func emitNationFlag(_ id: UInt8, _ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext,
                                    headY: Float, s: Float, big: Bool) {
        let wave = sin(c.time * (6 + 8 * cheer) + p.z + p.phase) * 0.035
        let w: Float = big ? 0.36 : 0.24
        let h: Float = big ? 0.26 : 0.18
        let fx = p.x + 0.16 * s + wave
        let fy = headY + 0.04
        let fz = p.z + 0.08 * s
        addPlain(&b, c, fx, fy - h * 0.15, fz - w * 0.55, 0.018, h + 0.22, 0.018, SIMD3(0.28, 0.20, 0.12))
        let white = SIMD3<Float>(0.95, 0.95, 0.93)
        let red = SIMD3<Float>(0.80, 0.10, 0.14)
        let blue = SIMD3<Float>(0.10, 0.28, 0.70)
        switch id {
        case FouleNod.Flag.uruguay.rawValue:
            let sky = SIMD3<Float>(0.15, 0.42, 0.78)
            for i in 0..<5 {
                let bh = h / 5
                let yy = fy + h * 0.5 - bh * (Float(i) + 0.5)
                addPlain(&b, c, fx, yy, fz, 0.016, bh * 0.96, w, (i % 2 == 0) ? white : sky)
            }
            addPlain(&b, c, fx + 0.012, fy + h * 0.22, fz + w * 0.22, 0.012, h * 0.28, h * 0.28, SIMD3(0.93, 0.74, 0.18))
        case FouleNod.Flag.georgia.rawValue:
            addPlain(&b, c, fx, fy, fz, 0.016, h, w, white)
            addPlain(&b, c, fx + 0.01, fy, fz, 0.012, h * 0.16, w, red)
            addPlain(&b, c, fx + 0.01, fy, fz, 0.012, h, w * 0.14, red)
        case FouleNod.Flag.southAfrica.rawValue:
            addPlain(&b, c, fx, fy + h * 0.22, fz, 0.016, h * 0.48, w, SIMD3(0.78, 0.12, 0.16))
            addPlain(&b, c, fx, fy - h * 0.22, fz, 0.016, h * 0.48, w, SIMD3(0.08, 0.22, 0.55))
            addPlain(&b, c, fx + 0.008, fy, fz, 0.014, h * 0.30, w, SIMD3(0.10, 0.48, 0.24))
            addPlain(&b, c, fx + 0.012, fy + h * 0.16, fz, 0.012, h * 0.06, w * 0.92, SIMD3(0.93, 0.78, 0.16))
            addPlain(&b, c, fx + 0.014, fy, fz + w * 0.30, 0.012, h * 0.86, w * 0.28, SIMD3(0.06, 0.06, 0.07))
        case FouleNod.Flag.canada.rawValue:
            let bw = w / 3
            for i in 0..<3 {
                let zz = fz - w * 0.5 + bw * (Float(i) + 0.5)
                addPlain(&b, c, fx, fy, zz, 0.016, h, bw * 0.98, i == 1 ? white : red)
            }
            addPlain(&b, c, fx + 0.012, fy, fz, 0.012, h * 0.55, w * 0.10, red)
            addPlain(&b, c, fx + 0.014, fy + h * 0.12, fz, 0.01, h * 0.22, w * 0.22, red)
            addPlain(&b, c, fx + 0.014, fy - h * 0.02, fz - w * 0.08, 0.01, h * 0.16, w * 0.08, red)
            addPlain(&b, c, fx + 0.014, fy - h * 0.02, fz + w * 0.08, 0.01, h * 0.16, w * 0.08, red)
        case FouleNod.Flag.malta.rawValue:
            addPlain(&b, c, fx, fy, fz + w * 0.25, 0.016, h, w * 0.5, white)
            addPlain(&b, c, fx, fy, fz - w * 0.25, 0.016, h, w * 0.5, red)
            addPlain(&b, c, fx + 0.01, fy + h * 0.12, fz + w * 0.25, 0.01, h * 0.08, w * 0.16, red)
            addPlain(&b, c, fx + 0.01, fy + h * 0.12, fz + w * 0.25, 0.01, h * 0.22, w * 0.05, red)
        case FouleNod.Flag.luxembourg.rawValue:
            let bh = h / 3
            addPlain(&b, c, fx, fy + bh, fz, 0.016, bh * 0.98, w, red)
            addPlain(&b, c, fx, fy, fz, 0.016, bh * 0.98, w, white)
            addPlain(&b, c, fx, fy - bh, fz, 0.016, bh * 0.98, w, SIMD3(0.52, 0.76, 0.90))
        case FouleNod.Flag.germany.rawValue:
            let bh = h / 3
            addPlain(&b, c, fx, fy + bh, fz, 0.016, bh * 0.98, w, SIMD3(0.08, 0.08, 0.09))
            addPlain(&b, c, fx, fy, fz, 0.016, bh * 0.98, w, red)
            addPlain(&b, c, fx, fy - bh, fz, 0.016, bh * 0.98, w, SIMD3(0.90, 0.72, 0.14))
        case FouleNod.Flag.czechia.rawValue:
            addPlain(&b, c, fx, fy + h * 0.25, fz, 0.016, h * 0.5, w, white)
            addPlain(&b, c, fx, fy - h * 0.25, fz, 0.016, h * 0.5, w, red)
            for i in 0..<4 {
                let bw = w * 0.10
                let bh = h * (0.96 - Float(i) * 0.20)
                let zz = fz + w * 0.5 - bw * (Float(i) + 0.5)
                addPlain(&b, c, fx + 0.01, fy, zz, 0.012, bh, bw * 0.96, blue)
            }
        default:
            addPlain(&b, c, fx, fy, fz, 0.016, h, w, white)
        }
    }
}
