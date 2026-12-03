// Krackhead Productions.
// Une ligne sous Pause : la touche qui reprend. Le mot Pause ne change pas.
// krackheadPauseWord n'est pas réécrit. Pas un drawPrimitives.
//
//   let hint = krackheadPauseHint()
//   let (x, y) = krackheadPauseHintCenter(width: width, height: height)

func krackheadPauseHint() -> String {
    "P ou Échap"
}

func krackheadPauseHintCenter(width: Float, height: Float) -> (x: Float, y: Float) {
    (width * 0.5, height * 0.5 - 48)
}
