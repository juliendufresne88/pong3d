// Krackhead Productions.
// Libellé du mode actif sur le HUD. krackheadGfxApply n'est pas réécrit.
// Pas un drawPrimitives.
//
//   let line = krackheadGfxLabel(row)

func krackheadGfxLabel(_ row: Int) -> String {
    switch row {
    case 0: return "Léger"
    case 1: return "Moyen"
    default: return "Hard as Fuck"
    }
}
