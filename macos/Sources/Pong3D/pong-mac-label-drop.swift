// Krackhead Productions.
// Vider l'historique ne change pas la paire courante. L'historique ne change pas.
// krackheadLabelHistory n'est pas réécrit. Pas un drawPrimitives.
//
//   current = krackheadLabelDrop(current, history)

func krackheadLabelDrop(_ current: KrackheadLabelPair, _ history: KrackheadLabelHistory) -> KrackheadLabelPair {
    _ = history.back
    _ = history.forward
    return krackheadLabelCopy(current)
}
