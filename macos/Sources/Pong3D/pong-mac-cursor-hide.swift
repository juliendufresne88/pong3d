// Krackhead Productions.
// Le curseur système est caché pendant le noir. Le survol ne change pas.
// krackheadHoverIgnored n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorHidden(duringBlack) { NSCursor.hide() }

func krackheadCursorHidden(_ duringBlack: Bool) -> Bool {
    duringBlack
}
