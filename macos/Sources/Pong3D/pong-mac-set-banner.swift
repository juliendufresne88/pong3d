// Krackhead Productions.
// Bannière courte au gain du set. Le pulse de match ne change pas.
// krackheadMatchPulse n'est pas réécrit. Pas un drawPrimitives.
//
// Au set gagné, une ligne, pas le pulse :
//
//   let banner = krackheadSetBanner(nation.code)

func krackheadSetBanner(_ country: String) -> String {
    switch country {
    case "USA": return "SET USA"
    case "JPN": return "SET JPN"
    case "BRA": return "SET BRA"
    case "FRA": return "SET FRA"
    case "SEN": return "SET SEN"
    case "KOR": return "SET KOR"
    case "MEX": return "SET MEX"
    case "SWE": return "SET SWE"
    case "NGA": return "SET NGA"
    case "ARG": return "SET ARG"
    case "CMR": return "SET CMR"
    case "GER": return "SET GER"
    case "ITA": return "SET ITA"
    case "AUS": return "SET AUS"
    case "MAR": return "SET MAR"
    default: return "SET"
    }
}
