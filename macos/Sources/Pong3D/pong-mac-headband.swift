import simd

// Krackhead Productions.
// Bandeau par pays. Le banc ne change pas.
// krackheadBenchColor n'est pas réécrit. Pas un drawPrimitives.
//
// Bloc à part, pas la ligne de tête :
//
//   let band = krackheadHeadband(nation.code)

func krackheadHeadband(_ country: String) -> SIMD3<Float> {
    switch country {
    case "USA": return SIMD3(0.90, 0.16, 0.18)
    case "JPN": return SIMD3(0.95, 0.95, 0.96)
    case "BRA": return SIMD3(0.95, 0.84, 0.12)
    case "FRA": return SIMD3(0.20, 0.32, 0.72)
    case "SEN": return SIMD3(0.95, 0.80, 0.12)
    case "KOR": return SIMD3(0.16, 0.36, 0.78)
    case "MEX": return SIMD3(0.12, 0.55, 0.24)
    case "SWE": return SIMD3(0.95, 0.84, 0.18)
    case "NGA": return SIMD3(0.16, 0.55, 0.22)
    case "ARG": return SIMD3(0.55, 0.78, 0.95)
    case "CMR": return SIMD3(0.16, 0.52, 0.20)
    case "GER": return SIMD3(0.92, 0.78, 0.14)
    case "ITA": return SIMD3(0.16, 0.52, 0.22)
    case "AUS": return SIMD3(0.20, 0.40, 0.75)
    case "MAR": return SIMD3(0.16, 0.55, 0.26)
    default: return SIMD3(0.12, 0.12, 0.13)
    }
}
