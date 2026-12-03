// Krackhead Productions.
// La paire courante se lit sans être écrite. Le commit ne change pas.
// krackheadLabelCommit n'est pas réécrit. Pas un drawPrimitives.
//
//   let read = krackheadLabelCurrent(current)

func krackheadLabelCurrent(_ current: KrackheadLabelPair) -> KrackheadLabelPair {
    krackheadLabelCopy(current)
}
