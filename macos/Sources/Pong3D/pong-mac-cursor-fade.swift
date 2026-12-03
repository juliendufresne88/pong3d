// Krackhead Productions.
// Le curseur reste caché pendant le fondu au noir.
// krackheadCursorCredits n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorFade(black) { NSCursor.hide() }

func krackheadCursorFade(_ black: Float) -> Bool {
    black > 0 && black < 1
}
