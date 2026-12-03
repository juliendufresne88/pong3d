// Krackhead Productions.
// Le curseur reste caché pendant MATCH et le carton.
// krackheadCursorResume n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorMatch(match: onMatch, card: onCard) { NSCursor.hide() }

func krackheadCursorMatch(match: Bool, card: Bool) -> Bool {
    match || card
}
