import simd

// Krackhead Productions.
// Couleur de banc par pays. L'écharpe ne change pas.
// krackheadScarfColor n'est pas réécrit. Pas un drawPrimitives.
//
// Dans CrowdByCountry.stamp, le bloc du banc, pas l'appel écharpe :
//
//   let bench = krackheadBenchColor(nation.code)

func krackheadBenchColor(_ country: String) -> SIMD3<Float> {
    switch country {
    case "USA": return SIMD3(0.18, 0.22, 0.38)
    case "JPN": return SIMD3(0.42, 0.12, 0.14)
    case "BRA": return SIMD3(0.12, 0.28, 0.14)
    case "FRA": return SIMD3(0.12, 0.16, 0.32)
    case "SEN": return SIMD3(0.12, 0.28, 0.16)
    case "KOR": return SIMD3(0.14, 0.18, 0.36)
    case "MEX": return SIMD3(0.12, 0.26, 0.14)
    case "SWE": return SIMD3(0.16, 0.22, 0.40)
    case "NGA": return SIMD3(0.14, 0.28, 0.14)
    case "ARG": return SIMD3(0.28, 0.40, 0.52)
    case "CMR": return SIMD3(0.14, 0.26, 0.12)
    case "GER": return SIMD3(0.16, 0.16, 0.16)
    case "ITA": return SIMD3(0.14, 0.26, 0.16)
    case "AUS": return SIMD3(0.16, 0.22, 0.36)
    case "MAR": return SIMD3(0.40, 0.14, 0.16)
    default: return SIMD3(0.42, 0.16, 0.14)
    }
}
