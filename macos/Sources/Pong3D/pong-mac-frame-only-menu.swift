// Krackhead Productions.
// Le seul chemin vers 0 reste le retour au menu. La touche d'image ne change pas.
// krackheadFrameKey n'est pas réécrit. Pas un drawPrimitives.
// Pause, reprise, MATCH, générique, fondu, noir tenu et la touche laissent le numéro.
//
//   frame = krackheadFrameOnlyMenu(backToMenu: backToMenu, frame: frame)

func krackheadFrameOnlyMenu(backToMenu: Bool, frame: Int) -> Int {
    backToMenu ? 0 : frame
}
