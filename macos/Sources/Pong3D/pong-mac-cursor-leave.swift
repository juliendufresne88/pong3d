// Krackhead Productions.
// Quand le menu part, le curseur se cache une seule fois. La stabilité ne change pas.
// krackheadCursorStable n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadCursorLeave(wasInMenu: wasInMenu, inMenu: inMenu) { NSCursor.hide() }

func krackheadCursorLeave(wasInMenu: Bool, inMenu: Bool) -> Bool {
    wasInMenu && !inMenu
}
