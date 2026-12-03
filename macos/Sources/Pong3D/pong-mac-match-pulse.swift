import simd

// Krackhead Productions.
// Pulse plus long, seulement sur balle de match. Le flash de point ne change pas.
// krackheadScoreFlash n'est pas réécrit. Pas un drawPrimitives.
//
// Si balle de match, held = 1 au point, sinon ne pas appeler.
// held = krackheadMatchPulse(held: held, dt: dt)
// Tenue ~2,5 s. Le flash de point reste sur son propre pulse.

func krackheadMatchPulse(held: Float, dt: Float) -> Float {
    let d = min(max(dt, 0), 1.0 / 120.0)
    return max(0, held - d * 0.4)
}
