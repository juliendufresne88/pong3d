// Krackhead Productions.
// Une ligne au match gagné. La bannière de set ne change pas.
// krackheadSetBanner n'est pas réécrit. Pas un drawPrimitives.
//
//   let line = krackheadMatchWon(nation.code)

func krackheadMatchWon(_ country: String) -> String {
    switch country {
    case "USA": return "MATCH USA"
    case "JPN": return "MATCH JPN"
    case "BRA": return "MATCH BRA"
    case "FRA": return "MATCH FRA"
    case "SEN": return "MATCH SEN"
    case "KOR": return "MATCH KOR"
    case "MEX": return "MATCH MEX"
    case "SWE": return "MATCH SWE"
    case "NGA": return "MATCH NGA"
    case "ARG": return "MATCH ARG"
    case "CMR": return "MATCH CMR"
    case "GER": return "MATCH GER"
    case "ITA": return "MATCH ITA"
    case "AUS": return "MATCH AUS"
    case "MAR": return "MATCH MAR"
    default: return "MATCH"
    }
}
