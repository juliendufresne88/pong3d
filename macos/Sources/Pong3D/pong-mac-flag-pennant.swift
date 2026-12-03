import simd

// Krackhead Productions.
// Fanion par pays, posé sur le banc. Le bandeau ne change pas.
// krackheadHeadband n'est pas réécrit. Pas un drawPrimitives.
//
// Dans CrowdByCountry.stamp, le petit drapeau, pas l'appel bandeau :
//
//   let pennant = krackheadFlagPennant(nation.code)

func krackheadFlagPennant(_ country: String) -> SIMD3<Float> {
    switch country {
    case "USA": return SIMD3(0.75, 0.10, 0.14)
    case "JPN": return SIMD3(0.80, 0.08, 0.12)
    case "BRA": return SIMD3(0.10, 0.48, 0.18)
    case "FRA": return SIMD3(0.12, 0.22, 0.62)
    case "SEN": return SIMD3(0.10, 0.48, 0.20)
    case "KOR": return SIMD3(0.12, 0.28, 0.62)
    case "MEX": return SIMD3(0.10, 0.48, 0.18)
    case "SWE": return SIMD3(0.15, 0.35, 0.72)
    case "NGA": return SIMD3(0.12, 0.48, 0.16)
    case "ARG": return SIMD3(0.40, 0.68, 0.90)
    case "CMR": return SIMD3(0.12, 0.45, 0.16)
    case "GER": return SIMD3(0.20, 0.20, 0.20)
    case "ITA": return SIMD3(0.12, 0.45, 0.20)
    case "AUS": return SIMD3(0.15, 0.32, 0.65)
    case "MAR": return SIMD3(0.72, 0.10, 0.14)
    default: return SIMD3(0.78, 0.10, 0.12)
    }
}
