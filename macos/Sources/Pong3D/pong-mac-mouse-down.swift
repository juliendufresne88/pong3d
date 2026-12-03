// Krackhead Productions.
// Un mouseDown pendant le noir est aussi jeté. Le mouseUp ne change pas.
// krackheadDropMouseUp n'est pas réécrit. Pas un drawPrimitives.
//
//   if krackheadDropMouseDown(duringBlack) { /* mouseDown jeté */ }

func krackheadDropMouseDown(_ duringBlack: Bool) -> Bool {
    duringBlack
}
