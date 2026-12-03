// Krackhead Productions.
// Une fois caché en jeu, le curseur ne réapparaît pas avant le menu ou la pause.
// krackheadCursorLeave n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorPlayHold(hidden: hidden, inMenu: inMenu, paused: paused) { /* reste caché */ }

func krackheadCursorPlayHold(hidden: Bool, inMenu: Bool, paused: Bool) -> Bool {
    hidden && !inMenu && !paused
}
