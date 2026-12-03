// Krackhead Productions.
// Le logo en cire revient après MATCH. Le carton de fin ne change pas.
// krackheadEndCard n'est pas réécrit. Pas un drawPrimitives.
// Les cailloux de KrackheadOpening restent ceux de l'intro.
//
//   if krackheadLogoReturns(matchLine) { /* même tampon cire */ }

func krackheadLogoReturns(_ matchLine: String) -> Bool {
    matchLine.hasPrefix("MATCH")
}
