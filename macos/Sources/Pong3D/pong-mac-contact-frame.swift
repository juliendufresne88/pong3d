import simd

/// Une image : foule, raquettes, les 10 vitres, et le filet. Le PBR n'est pas lu ni écrit.
/// Krackhead Productions.. 120 Hz.

@MainActor
final class KrackheadContactFrame {
    let rally: KrackheadRallyEar
    let glass: KrackheadGlassHit
    let net: KrackheadNetHit

    init(space: KrackheadCrowdSpace) {
        rally = KrackheadRallyEar(space: space)
        glass = KrackheadGlassHit()
        net = KrackheadNetHit()
    }

    func start() { rally.start() }

    func frame(listener: SIMD3<Float>, ball: SIMD3<Float>, padA: SIMD3<Float>, padB: SIMD3<Float>, scorePulse: Float) {
        rally.frame(listener: listener, ball: ball, padA: padA, padB: padB, scorePulse: scorePulse)
        glass.sync(ball: ball)
        net.sync(ball: ball)
    }
}
