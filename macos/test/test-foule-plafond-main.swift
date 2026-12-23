import Foundation

@main
struct FoulePlafondTest {
    static func main() {
        let fail = InstanceBudget.runSelfTest() + FouleCulture.runSelfTest() + FouleNod.runSelfTest() + KrackheadCrowdCeiling.runSelfTest() + KrackheadCrowdFaces.runSelfTest()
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
