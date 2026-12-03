// Krackhead Productions.
// Les deux lignes forment une paire, numéro puis mode. L'ordre ne change pas.
// krackheadLabelOrder n'est pas réécrit. Pas un drawPrimitives.
//
//   let pair = krackheadLabelPair(number: number, mode: mode)

struct KrackheadLabelPair {
    var number: String
    var mode: String
}

func krackheadLabelPair(number: String, mode: String) -> KrackheadLabelPair {
    KrackheadLabelPair(number: number, mode: mode)
}
