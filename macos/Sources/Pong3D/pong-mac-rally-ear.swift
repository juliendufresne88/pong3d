import simd

/// Oreille du rallye : foule + raquettes, une fois par image, sans toucher au PBR.
/// Krackhead Productions.. 120 Hz.

@MainActor
final class KrackheadRallyEar {
    let space: KrackheadCrowdSpace
    let score: KrackheadCrowdScore
    let paddle: KrackheadPaddleHit

    init(space: KrackheadCrowdSpace) {
        self.space = space
        score = KrackheadCrowdScore(space: space)
        paddle = KrackheadPaddleHit(space: space)
    }

    func start() { space.start() }

    func frame(listener: SIMD3<Float>, ball: SIMD3<Float>, padA: SIMD3<Float>, padB: SIMD3<Float>, scorePulse: Float) {
        space.setListener(listener)
        score.sync(ball: ball, scorePulse: scorePulse)
        paddle.sync(ball: ball, padA: padA, padB: padB)
    }
}
