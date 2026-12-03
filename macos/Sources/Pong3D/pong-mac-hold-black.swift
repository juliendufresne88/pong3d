// Krackhead Productions.
// Le noir reste après le fondu jusqu'à une touche. Le fondu ne change pas.
// krackheadFadeBlack n'est pas réécrit. Pas un drawPrimitives.
//
// black est 1 quand le fondu est fini.
//
//   let stay = krackheadHoldBlack(black, key: keyDown)

func krackheadHoldBlack(_ black: Float, key: Bool) -> Bool {
    black >= 1 && !key
}
