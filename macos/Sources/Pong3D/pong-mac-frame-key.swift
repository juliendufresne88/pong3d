// Krackhead Productions.
// La touche qui lève le noir ne remet pas le numéro à 0.
// krackheadFrameHold n'est pas réécrit. Pas un drawPrimitives.
//
//   frame = krackheadFrameKey(lifted: lifted, frame: frame)

func krackheadFrameKey(lifted: Bool, frame: Int) -> Int {
    lifted ? frame : frame
}
