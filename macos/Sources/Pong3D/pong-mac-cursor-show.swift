// Krackhead Productions.
// Le curseur revient quand le noir se lève. Le curseur caché ne change pas.
// krackheadCursorHidden n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorShown(lifted) { NSCursor.unhide() }

func krackheadCursorShown(_ lifted: Bool) -> Bool {
    lifted
}
