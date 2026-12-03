import simd

// Krackhead Productions.
// Couleur d'écharpe par pays. La traînée et ozzyPS ne changent pas.
// krackheadTrailTint n'est pas réécrit. Pas un drawPrimitives.
//
// Dans CrowdByCountry.stamp, seulement le bloc écharpe :
//
//   let scarf = krackheadScarfColor(nation.code)

func krackheadScarfColor(_ country: String) -> SIMD3<Float> {
    switch country {
    case "USA": return SIMD3(0.85, 0.12, 0.16)
    case "JPN": return SIMD3(0.96, 0.96, 0.96)
    case "BRA": return SIMD3(0.95, 0.82, 0.10)
    case "FRA": return SIMD3(0.85, 0.10, 0.18)
    case "SEN": return SIMD3(0.95, 0.78, 0.10)
    case "KOR": return SIMD3(0.90, 0.15, 0.18)
    case "MEX": return SIMD3(0.85, 0.12, 0.14)
    case "SWE": return SIMD3(0.95, 0.82, 0.15)
    case "NGA": return SIMD3(0.96, 0.96, 0.96)
    case "ARG": return SIMD3(0.96, 0.96, 0.96)
    case "CMR": return SIMD3(0.85, 0.12, 0.12)
    case "GER": return SIMD3(0.90, 0.75, 0.10)
    case "ITA": return SIMD3(0.95, 0.95, 0.95)
    case "AUS": return SIMD3(0.95, 0.78, 0.12)
    case "MAR": return SIMD3(0.10, 0.45, 0.22)
    default: return SIMD3(0.96, 0.96, 0.96)
    }
}
