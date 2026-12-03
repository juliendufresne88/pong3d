// Krackhead Productions.
// Si le menu n'est pas là, la touche ne montre pas le curseur.
// krackheadCursorKey n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorMiss(lifted: lifted, inMenu: inMenu) { /* curseur caché */ }

func krackheadCursorMiss(lifted: Bool, inMenu: Bool) -> Bool {
    lifted && !inMenu
}
