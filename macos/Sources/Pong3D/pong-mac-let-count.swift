// Krackhead Productions.
// Lets du set. Les fautes ne changent pas.
// krackheadFaultHud n'est pas réécrit. Pas un drawPrimitives.
//
// Seulement si le service est let : lets = krackheadLetAdd(lets)
// Au set suivant : lets = 0
//
//   let line = krackheadLetHud(lets)

func krackheadLetAdd(_ lets: Int) -> Int {
    lets + 1
}

func krackheadLetHud(_ lets: Int) -> String {
    "\(max(0, lets))"
}
