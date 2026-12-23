import CPong3D
import simd

struct NibblesParticle {
    var pos: SIMD3<Float>
    var vel: SIMD3<Float>
    var life: Float
    var maxLife: Float
    var color: SIMD3<Float>
    var size: Float
}

/// Effets de retour : éclat de chauve-souris, débris de mort, fête de palier, traînée.
@MainActor
final class NibblesFx {
    private(set) var particles: [NibblesParticle] = []
    private(set) var trail: [SIMD3<Float>] = []
    private(set) var hitFlash: Float = 0
    private(set) var eatFlash: Float = 0
    private(set) var clearFlash: Float = 0
    private var lastScore: Int32 = 0
    private var lastPhase: Int32 = Int32(PG_NIB_OFF.rawValue)
    private var lastLevel: Int32 = 1

    func reset() {
        particles.removeAll(keepingCapacity: true)
        trail.removeAll(keepingCapacity: true)
        hitFlash = 0
        eatFlash = 0
        clearFlash = 0
        lastScore = 0
        lastPhase = Int32(PG_NIB_OFF.rawValue)
        lastLevel = 1
    }

    func step(dt: Float, state: PgNibbles, courtWid: Float, courtLen: Float, courtHt: Float, paused: Bool) {
        if hitFlash > 0 { hitFlash = max(0, hitFlash - dt * 2.4) }
        if eatFlash > 0 { eatFlash = max(0, eatFlash - dt * 3.2) }
        if clearFlash > 0 { clearFlash = max(0, clearFlash - dt * 1.4) }

        if !paused {
            var keep: [NibblesParticle] = []
            keep.reserveCapacity(particles.count)
            for var p in particles {
                p.life -= dt
                if p.life <= 0 { continue }
                p.vel.y -= 4.8 * dt
                p.pos += p.vel * dt
                keep.append(p)
            }
            particles = keep
        }

        let phase = state.phase
        if state.score > lastScore {
            eatFlash = 1
            spawnEat(state: state, courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        }
        let dying = phase == Int32(PG_NIB_DEAD.rawValue) || phase == Int32(PG_NIB_GAME_OVER.rawValue)
        let wasDying = lastPhase == Int32(PG_NIB_DEAD.rawValue) || lastPhase == Int32(PG_NIB_GAME_OVER.rawValue)
        if dying && !wasDying {
            hitFlash = 1
            spawnDeath(state: state, courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        }
        if phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) && lastPhase != Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            clearFlash = 1
            spawnClear(courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        }
        if phase == Int32(PG_NIB_PLAY.rawValue) {
            pushTrail(state: state, courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        } else if phase != Int32(PG_NIB_PLAY.rawValue) {
            if trail.count > 0 && (dying || phase == Int32(PG_NIB_OFF.rawValue)) {
                trail.removeAll(keepingCapacity: true)
            }
        }

        lastScore = state.score
        lastPhase = phase
        lastLevel = state.level
        if phase == Int32(PG_NIB_OFF.rawValue) {
            lastScore = 0
        }
    }

    private func cellWorld(_ gx: Int, _ gy: Int, courtWid: Float, courtLen: Float, courtHt: Float, yOff: Float) -> SIMD3<Float> {
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        let topY = max(courtHt, 2.8) + 0.05
        let cellW = cw / Float(PG_NIBBLES_W)
        let cellL = cl / Float(PG_NIBBLES_H)
        let wx = (Float(gx) + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
        let wz = (Float(gy) + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
        return SIMD3<Float>(wx, topY + yOff, wz)
    }

    private func spawnEat(state: PgNibbles, courtWid: Float, courtLen: Float, courtHt: Float) {
        let origin = cellWorld(Int(state.sx.0), Int(state.sy.0),
                               courtWid: courtWid, courtLen: courtLen, courtHt: courtHt, yOff: 0.35)
        for i in 0..<18 {
            let a = Float(i) / 18 * Float.pi * 2
            let sp: Float = 1.4 + Float(i % 5) * 0.25
            particles.append(NibblesParticle(
                pos: origin,
                vel: SIMD3<Float>(cos(a) * sp, 1.6 + Float(i % 3) * 0.4, sin(a) * sp),
                life: 0.45, maxLife: 0.45,
                color: SIMD3<Float>(1.4, 0.35 + Float(i % 3) * 0.2, 0.85),
                size: 0.10
            ))
        }
        cap()
    }

    private func spawnDeath(state: PgNibbles, courtWid: Float, courtLen: Float, courtHt: Float) {
        let nLen = max(0, min(Int(state.len), 24))
        let sx = withUnsafeBytes(of: state.sx) { Array($0.bindMemory(to: Int16.self)) }
        let sy = withUnsafeBytes(of: state.sy) { Array($0.bindMemory(to: Int16.self)) }
        for i in 0..<nLen {
            let origin = cellWorld(Int(sx[i]), Int(sy[i]),
                                   courtWid: courtWid, courtLen: courtLen, courtHt: courtHt, yOff: 0.28)
            let a = Float(i) * 0.7
            particles.append(NibblesParticle(
                pos: origin,
                vel: SIMD3<Float>(cos(a) * 1.8, 2.2, sin(a) * 1.8),
                life: 0.85, maxLife: 0.85,
                color: SIMD3<Float>(0.18, 0.55, 0.22),
                size: 0.14
            ))
            particles.append(NibblesParticle(
                pos: origin,
                vel: SIMD3<Float>(-sin(a) * 1.2, 1.4, cos(a) * 1.2),
                life: 0.70, maxLife: 0.70,
                color: SIMD3<Float>(0.85, 0.18, 0.12),
                size: 0.09
            ))
        }
        cap()
    }

    private func spawnClear(courtWid: Float, courtLen: Float, courtHt: Float) {
        let topY = max(courtHt, 2.8) + 0.05
        for i in 0..<28 {
            let a = Float(i) / 28 * Float.pi * 2
            particles.append(NibblesParticle(
                pos: SIMD3<Float>(0, topY + 0.4, 0),
                vel: SIMD3<Float>(cos(a) * 2.6, 2.8 + Float(i % 4) * 0.3, sin(a) * 2.6),
                life: 1.05, maxLife: 1.05,
                color: i % 2 == 0 ? SIMD3<Float>(1.35, 1.10, 0.28) : SIMD3<Float>(0.45, 1.15, 0.55),
                size: 0.12
            ))
        }
        cap()
    }

    private func pushTrail(state: PgNibbles, courtWid: Float, courtLen: Float, courtHt: Float) {
        let p = cellWorld(Int(state.sx.0), Int(state.sy.0),
                          courtWid: courtWid, courtLen: courtLen, courtHt: courtHt, yOff: 0.22)
        if let last = trail.last, simd_length(last - p) < 0.04 { return }
        trail.append(p)
        if trail.count > 14 { trail.removeFirst(trail.count - 14) }
    }

    private func cap() {
        if particles.count > 120 { particles.removeFirst(particles.count - 120) }
    }
}

extension MetalRenderer {
    func appendNibblesFx(glow: inout [GPUInstance], fx: NibblesFx) {
        for (i, p) in fx.trail.enumerated() {
            let f = Float(i + 1) / Float(max(1, fx.trail.count))
            glow.append(inst(trs(p.x, p.y, p.z, 0.16 * f, 0.05, 0.16 * f),
                             SIMD3<Float>(0.25, 1.05, 0.42), 0.18 + 0.45 * f))
        }
        for p in fx.particles {
            let a = max(0, p.life / max(p.maxLife, 0.001))
            glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, p.size, p.size, p.size), p.color, a))
        }
    }
}
