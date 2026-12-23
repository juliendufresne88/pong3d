import Foundation

@main
struct FoulePlafondTest {
    static func main() {
        var fail = InstanceBudget.runSelfTest() + FouleCulture.runSelfTest() + FouleNod.runSelfTest() + KrackheadCrowdCeiling.runSelfTest() + KrackheadCrowdFaces.runSelfTest()
        if KrackheadCrowdDrawLatest.instanceCap != 163_840 { fail.append("plafond tirage 163840") }
        if KrackheadCrowdDrawLatest.crowdBudget != 163_840 - 256 { fail.append("budget foule 163584") }
        if KrackheadCrowdDrawLatest.drawFallsShort(pieceCount: 134_845, budget: KrackheadCrowdDrawLatest.crowdBudget) {
            fail.append("pire cas 134845 tient")
        }
        if fail.isEmpty {
            let n = FouleStand.seats().count
            let hard = KrackheadCrowdCeiling.seats().count
            let base = FouleStand.baselineCount()
            fputs("test-foule-plafond : OK (plafond \(InstanceBudget.cap), réserve \(InstanceBudget.priorityReserve), foule \(n)/\(base), Hard \(hard))\n", stdout)
            exit(0)
        }
        fputs("test-foule-plafond : ÉCHEC : \(fail.joined(separator: ", "))\n", stderr)
        exit(1)
    }
}
