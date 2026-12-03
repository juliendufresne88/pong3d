// Krackhead Productions.
// Nombre de frappes de l'échange sur le HUD. La vitesse ne change pas.
// krackheadServeHud n'est pas réécrit. Pas un drawPrimitives.
//
// À chaque frappe : count = krackheadRallyHit(count)
// Au point ou à la faute : count = 0
//
//   let line = krackheadRallyHud(count)

func krackheadRallyHit(_ count: Int) -> Int {
    count + 1
}

func krackheadRallyHud(_ count: Int) -> String {
    "\(max(0, count))"
}
