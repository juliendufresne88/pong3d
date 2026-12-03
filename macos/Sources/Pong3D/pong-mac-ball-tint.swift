import simd

// Krackhead Productions.
// Teinte de balle par pays. ozzyPS n'est pas changé.
// krackheadStitch n'est pas réécrit. Pas un drawPrimitives.
//
// Couleur des panneaux de balle (kind 3) dans OzzyBlocks.stamp :
//
//   let tint = krackheadBallTint(country)

func krackheadBallTint(_ country: String) -> SIMD3<Float> {
    switch country {
    case "USA": return SIMD3(0.12, 0.25, 0.70)
    case "JPN": return SIMD3(0.82, 0.07, 0.12)
    case "BRA": return SIMD3(0.95, 0.80, 0.10)
    case "FRA": return SIMD3(0.10, 0.24, 0.62)
    case "SEN": return SIMD3(0.08, 0.52, 0.20)
    case "KOR": return SIMD3(0.12, 0.30, 0.68)
    case "MEX": return SIMD3(0.08, 0.48, 0.20)
    case "SWE": return SIMD3(0.18, 0.38, 0.72)
    case "NGA": return SIMD3(0.10, 0.48, 0.18)
    default: return SIMD3(0.86, 0.10, 0.13)
    }
}
