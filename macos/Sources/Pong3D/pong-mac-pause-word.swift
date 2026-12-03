// Krackhead Productions.
// Le mot Pause au centre, au-dessus du voile. Le voile ne change pas.
// krackheadPauseDim n'est pas réécrit. Pas un drawPrimitives.
//
//   let word = krackheadPauseWord()
//   let (x, y) = krackheadPauseWordCenter(width: width, height: height)

func krackheadPauseWord() -> String {
    "Pause"
}

func krackheadPauseWordCenter(width: Float, height: Float) -> (x: Float, y: Float) {
    (width * 0.5, height * 0.5)
}
