// Krackhead Productions.
// Fondu au noir après PONG 3D, 2 secondes. Le générique ne change pas.
// krackheadCredits n'est pas réécrit. Pas un drawPrimitives.
//
// 0 est clair. 1 est noir à 2 secondes.
//
//   let black = krackheadFadeBlack(elapsed)

func krackheadFadeBlack(_ elapsed: Float) -> Float {
    min(1, max(0, elapsed) / 2)
}
