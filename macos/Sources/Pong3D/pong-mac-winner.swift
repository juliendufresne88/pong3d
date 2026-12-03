// Krackhead Productions.
// Nom du vainqueur sur une ligne. Les lets ne changent pas.
// krackheadLetHud n'est pas réécrit. Pas un drawPrimitives.
//
//   let line = krackheadWinner(nation.code)

func krackheadWinner(_ country: String) -> String {
    switch country {
    case "USA", "JPN", "BRA", "FRA", "SEN",
         "KOR", "MEX", "SWE", "NGA", "ARG",
         "CMR", "GER", "ITA", "AUS", "MAR":
        return country
    default:
        return ""
    }
}
