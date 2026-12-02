// Test isolé de la section 02 : construit les 27 salles sans Metal ni CPong3D et vérifie
import Foundation
// budget, valeurs finies et zones interdites (table, portail, au-dessus de la table).
import simd

struct GPUInstance { var model: float4x4; var color: SIMD4<Float>; var extra: SIMD4<Float> }

/* comptes de la livraison du 30 nov. (sections-20261130), pour vérifier le x2 */
let before = [204, 206, 235, 213, 225, 196, 193, 216, 214, 234, 211, 181, 198, 201, 220, 194, 248, 200, 235, 215, 217, 221, 215, 220, 222, 257, 229]
var fails = 0
var maxTotal = 0
var minTotal = Int.max
var sum = 0
for ai in 0..<ArenesData.count {
    let b = ArenesBuilder.build(ai)
    maxTotal = max(maxTotal, b.total); minTotal = min(minTotal, b.total); sum += b.total
    let all = b.o + b.s + b.t + b.h
    var bad = 0
    for i in all {
        let p = i.model.columns.3
        let hy = (abs(i.model.columns.0.y) + abs(i.model.columns.1.y) + abs(i.model.columns.2.y)) * 0.5
        let top = p.y + hy
        let finite = [p.x, p.y, p.z, i.color.x, i.color.y, i.color.z, i.color.w].allSatisfy { $0.isFinite }
        if !finite { bad += 1; continue }
        /* volume de jeu (table 12 x 20, + marge) : seules les dalles basses sont permises */
        if abs(p.x) < 6.8 && abs(p.z) < 10.8 && top > -0.15 { bad += 1; print("  dans la table:", ai, p) }
        /* portail / côté ouvert */
        if p.x > 13.6 { bad += 1; print("  portail:", ai, p) }
        /* rien au-dessus de la table */
        if abs(p.x) < 7.2 && abs(p.z) < 11 && p.y > 1 { bad += 1; print("  au-dessus:", ai, p) }
        /* allée droite (caméra de côté) : basse seulement entre z -9 et 9 */
        if p.x > 7.5 && abs(p.z) < 9.5 && top > 1.4 { bad += 1; print("  allée droite haute:", ai, p, top) }
    }
    let ok = bad == 0 && b.total <= 2500 && b.total >= 2 * before[ai]
    if !ok { fails += 1 }
    print(String(format: "%2d %-52@ %4d (avant %3d, x%.2f) instances (o %d, s %d, t %d, h %d) %@", ai,
                 ArenesData.themes[ai].place as NSString, b.total, before[ai], Double(b.total) / Double(before[ai]), b.o.count, b.s.count, b.t.count, b.h.count, (ok ? "OK" : "ÉCHEC") as NSString))
}
print("instances / salle : min \(minTotal), max \(maxTotal), moy \(sum / ArenesData.count) (avant : min 181, max 257, moy \(before.reduce(0, +) / before.count)) ; budget 2500")
print(fails == 0 ? "TEST 02-arenes : RÉUSSI" : "TEST 02-arenes : \(fails) ÉCHEC(S)")
exit(fails == 0 ? 0 : 1)
