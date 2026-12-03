// Krackhead Productions.
// Vitesse du service en km/h sur le HUD. La ligne MATCH ne change pas.
// krackheadMatchWon n'est pas réécrit. Pas un drawPrimitives.
//
// speed est en mètres par seconde (unités du monde).
//
//   let line = krackheadServeHud(speed)

func krackheadServeKmh(_ metersPerSecond: Float) -> Int {
    Int((max(0, metersPerSecond) * 3.6).rounded())
}

func krackheadServeHud(_ metersPerSecond: Float) -> String {
    "\(krackheadServeKmh(metersPerSecond)) km/h"
}
