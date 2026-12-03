// Krackhead Productions.
// Toute autre touche reste en pause. Les touches de reprise ne changent pas.
// krackheadPauseKey n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadPauseIgnore(code) { /* pause gardée */ }

func krackheadPauseIgnore(_ code: UInt16) -> Bool {
    code != 35 && code != 53
}
