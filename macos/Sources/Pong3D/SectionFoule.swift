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

    /// Hard as Fuck : plafond culturel (65 536 − 256). Les paliers plus légers restent sur leur budget.
    private var budget: Int {
        let ceiling = max(0, GfxProfile.current.instanceCap - InstanceBudget.priorityReserve)
        if GfxProfile.current.crowdFullDetail {
            return min(ceiling, max(GfxProfile.current.crowdBudget, InstanceBudget.crowdCeiling))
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

    func setup(_ k: SectionKit) -> Bool {
        drinkGPU.setup(k)
        FouleFaceBank.prepare(k.device)
        return true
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
        let hard = gfx == Int(PG_GFX_HARD)
        let crowdCap = gfx <= Int(PG_GFX_LIGHT) ? 700 : (gfx == Int(PG_GFX_MEDIUM) ? 1400 : budget)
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
        fouleUpdateSupport(c)
        FouleFaceBank.drive = max(cheer, ambient * 0.85)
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
            people.append(person)
            si += 1
        }
        FouleFaceBank.commit()
    }

    fileprivate func fouleEmit(_ p: FoulePerson, _ b: inout SectionBatches, _ c: SectionContext, hard: Bool) {
        let t = c.time
        let s = p.scale
        let ph = p.phase
        let ag = agSide[p.fan == 0 ? 0 : 1]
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
            let scarf = campColor[p.fan == 0 ? 0 : 1]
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
            emitHat(p, &b, c, headY: headY, headR: headR, s: s)
        }
        if p.hasFlag && p.lod <= 2 {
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
}
