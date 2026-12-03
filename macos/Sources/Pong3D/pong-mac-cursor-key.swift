// Krackhead Productions.
// La touche qui lève le noir montre le curseur seulement au menu.
// krackheadCursorHold n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorKey(lifted: lifted, inMenu: inMenu) { NSCursor.unhide() }

func krackheadCursorKey(lifted: Bool, inMenu: Bool) -> Bool {
    lifted && inMenu
}
