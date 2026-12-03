// Krackhead Productions.
// Plus long échange du set. Les aces ne changent pas.
// krackheadAceHud n'est pas réécrit. Pas un drawPrimitives.
//
// À la fin du point : best = krackheadLongestRally(best, hits: count)
// Au set suivant : best = 0
//
//   let line = krackheadLongestHud(best)

func krackheadLongestRally(_ best: Int, hits: Int) -> Int {
    max(best, max(0, hits))
}

func krackheadLongestHud(_ best: Int) -> String {
    "\(max(0, best))"
}
