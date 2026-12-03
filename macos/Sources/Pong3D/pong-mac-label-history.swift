// Krackhead Productions.
// Le retour et le refaire gardent une copie chacun. Le refaire ne change pas.
// krackheadLabelRedo n'est pas réécrit. Pas un drawPrimitives.
//
//   let history = krackheadLabelHistory(back: previous, forward: after)

struct KrackheadLabelHistory {
    var back: KrackheadLabelPair
    var forward: KrackheadLabelPair
}

func krackheadLabelHistory(back: KrackheadLabelPair, forward: KrackheadLabelPair) -> KrackheadLabelHistory {
    KrackheadLabelHistory(
        back: krackheadLabelCopy(back),
        forward: krackheadLabelCopy(forward))
}
