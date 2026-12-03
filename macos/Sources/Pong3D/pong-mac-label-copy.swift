// Krackhead Productions.
// Copier la paire ne change pas l'originale. Le refus d'échange ne change pas.
// krackheadLabelSwap n'est pas réécrit. Pas un drawPrimitives.
//
//   let copy = krackheadLabelCopy(pair)

func krackheadLabelCopy(_ pair: KrackheadLabelPair) -> KrackheadLabelPair {
    KrackheadLabelPair(number: pair.number, mode: pair.mode)
}
