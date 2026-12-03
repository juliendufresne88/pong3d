import simd

/// Au point marqué, le pays le plus proche de la balle crie.
/// Krackhead Productions..
/// Lit la même grille que CrowdByCountry. Ne change aucun uniforme PBR.

@MainActor
final class KrackheadCrowdScore {
    private let space: KrackheadCrowdSpace
    private var lastPulse: Float = 0

    init(space: KrackheadCrowdSpace) { self.space = space }

    /// `scorePulse` est le même flash que CrowdByCountry.stamp. Front montant seulement.
    func sync(ball: SIMD3<Float>, scorePulse: Float) {
        let rising = scorePulse > 0.2 && lastPulse <= 0.2
        lastPulse = scorePulse
        guard rising else { return }
        space.cheer(country: Self.nearest(ball: ball))
    }

    private static func nearest(ball: SIMD3<Float>) -> String {
        let nations = CrowdByCountry.nations
        var best = nations[0].code
        var bestD = Float.greatestFiniteMagnitude
        let spanX: Float = 8.4
        for bank in 0..<CrowdByCountry.banks {
            let side: Float = bank == 0 ? -1 : 1
            for r in stride(from: 0, to: CrowdByCountry.seatsY, by: 8) {
                for c in stride(from: 0, to: CrowdByCountry.seatsX, by: 8) {
                    let idx = (c &* 5 &+ r &* 3 &+ bank * 11) % nations.count
                    let u = (Float(c) + 0.5) / Float(CrowdByCountry.seatsX) - 0.5
                    let seat = SIMD3<Float>(u * spanX, 0.42 + Float(r) * 0.155, side * (2.05 + Float(r) * 0.115))
                    let d = simd_length(seat - ball)
                    if d < bestD {
                        bestD = d
                        best = nations[idx].code
                    }
                }
            }
        }
        return best
    }
}
