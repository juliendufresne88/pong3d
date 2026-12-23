import Foundation

/// Plafond d'instancing GPU et quota que la foule ne peut pas prendre.
///
/// 65 536 instances tiennent dans un seul dessin instancié (un tampon de 6,3 Mo,
/// aligné sur 256 octets : 65536 × 96). 256 slots restent réservés à la balle,
/// aux raquettes et à la table. S'ils en utilisent moins, le reliquat n'est pas
/// rendu à la foule. S'ils en utilisent plus (raquettes détaillées), ils sont
/// tous gardés quand même : la foule est bornée par `cap - max(priorité, 256)`.
struct InstanceLane {
    var priorityCount: Int
    var restCount: Int
}

struct InstanceKept {
    var priorityKept: Int
    var restKept: Int
}

enum InstanceBudget {
    static let cap = 65_536
    static let priorityReserve = 256
    /// Trois images en vol : à 120 Hz le GPU (M5 Max, 40 cœurs) lit encore
    /// le tampon pendant que le CPU écrit la suivante. Mémoire unifiée, pas de blit.
    static let framesInFlight = 3

    /// Slots que la foule et le décor peuvent occuper quand la priorité est vide ou petite.
    static var crowdCeiling: Int { cap - priorityReserve }

    /// Admet la priorité de toutes les voies avant le reste, dans l'ordre des voies.
    /// Une foule énorme soumise en premier ne peut pas évincer la balle, les raquettes ni la table.
    static func admit(_ lanes: [InstanceLane], cap limit: Int = cap) -> [InstanceKept] {
        var priorityLeft = limit
        var priorityKept: [Int] = []
        priorityKept.reserveCapacity(lanes.count)
        var priorityTotal = 0
        for lane in lanes {
            let want = max(0, lane.priorityCount)
            let kept = min(want, priorityLeft)
            priorityKept.append(kept)
            priorityLeft -= kept
            priorityTotal += kept
        }
        var restLeft = max(0, limit - max(priorityTotal, priorityReserve))
        var out: [InstanceKept] = []
        out.reserveCapacity(lanes.count)
        for (i, lane) in lanes.enumerated() {
            let want = max(0, lane.restCount)
            let kept = min(want, restLeft)
            restLeft -= kept
            out.append(InstanceKept(priorityKept: priorityKept[i], restKept: kept))
        }
        return out
    }

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) { if !ok { fail.append(name) } }

        check(cap == 65_536, "plafond 65536")
        check(priorityReserve == 256, "réserve 256")
        check(crowdCeiling == cap - priorityReserve, "plafond foule")
        check(framesInFlight == 3, "triple tampon")

        let empty = admit([])
        check(empty.isEmpty, "aucune voie")

        let held = admit([InstanceLane(priorityCount: 0, restCount: 1_000_000)])
        check(held.count == 1 && held[0].priorityKept == 0 && held[0].restKept == crowdCeiling,
              "réserve tenue même sans priorité")

        let small = admit([
            InstanceLane(priorityCount: 40, restCount: 0),
            InstanceLane(priorityCount: 0, restCount: 10 * 20_000)
        ])
        check(small[0].priorityKept == 40, "priorité petite gardée")
        check(small[1].restKept == crowdCeiling, "foule 10× bornée par la réserve")

        let fat = admit([
            InstanceLane(priorityCount: 0, restCount: 500_000),
            InstanceLane(priorityCount: 320, restCount: 0)
        ])
        check(fat[1].priorityKept == 320, "balle et raquettes après la foule")
        check(fat[0].restKept == cap - 320, "foule 10× ne prend pas les slots de jeu")
        check(fat[0].restKept + fat[1].priorityKept <= cap, "pas de dépassement")

        let overflow = admit([
            InstanceLane(priorityCount: cap + 50, restCount: 100),
            InstanceLane(priorityCount: 10, restCount: 100)
        ])
        check(overflow[0].priorityKept == cap, "priorité plafonnée")
        check(overflow[1].priorityKept == 0 && overflow[0].restKept == 0 && overflow[1].restKept == 0,
              "rien d'autre quand la priorité remplit le tampon")

        let order = admit([
            InstanceLane(priorityCount: 10, restCount: 100),
            InstanceLane(priorityCount: 5, restCount: 100_000),
            InstanceLane(priorityCount: 0, restCount: 80)
        ])
        check(order[0].priorityKept == 10 && order[1].priorityKept == 5, "priorité dans l'ordre")
        check(order[0].restKept == 100, "premier reste entier")
        check(order[1].restKept == crowdCeiling - 100, "deuxième reste prend le reliquat")
        check(order[2].restKept == 0, "troisième reste évincé, pas la priorité")

        let neg = admit([InstanceLane(priorityCount: -4, restCount: -8)])
        check(neg[0].priorityKept == 0 && neg[0].restKept == 0, "comptes négatifs ignorés")
        return fail
    }
}
