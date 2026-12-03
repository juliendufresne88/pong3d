// Krackhead Productions.
// Nombre d'aces du set sur le HUD. L'échange ne change pas.
// krackheadRallyHud n'est pas réécrit. Pas un drawPrimitives.
//
// Seulement si le point est un ace : aces = krackheadAceAdd(aces)
// Au set suivant : aces = 0
//
//   let line = krackheadAceHud(aces)

func krackheadAceAdd(_ aces: Int) -> Int {
    aces + 1
}

func krackheadAceHud(_ aces: Int) -> String {
    "\(max(0, aces))"
}
