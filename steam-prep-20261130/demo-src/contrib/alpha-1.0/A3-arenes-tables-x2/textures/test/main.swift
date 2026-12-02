// Test A3 textures : génération procédurale de repli (sans Metal).
import Foundation
var fails = 0
let t0 = Date()
for m in A3Mat.allCases {
    let px = A3Proc.pixels(m)
    var sum = SIMD3<Double>(0, 0, 0), sq = 0.0
    let n = A3Proc.N * A3Proc.N
    for i in 0..<n {
        let c = SIMD3<Double>(Double(px[i * 4 + 2]), Double(px[i * 4 + 1]), Double(px[i * 4])) / 255
        sum += c; let l = (c.x + c.y + c.z) / 3; sq += l * l
    }
    let mean = sum / Double(n)
    let lm = (mean.x + mean.y + mean.z) / 3
    let sd = sqrt(max(0, sq / Double(n) - lm * lm))
    /* tuilable : écart moyen entre bord gauche/droit et haut/bas comparable à l'écart entre deux colonnes voisines */
    var edge = 0.0, inner = 0.0
    for y in 0..<A3Proc.N {
        func l(_ x: Int, _ y: Int) -> Double { let i = (y * A3Proc.N + x) * 4; return Double(px[i]) + Double(px[i + 1]) + Double(px[i + 2]) }
        edge += abs(l(0, y) - l(A3Proc.N - 1, y))
        for x in 0..<(A3Proc.N - 1) { inner += abs(l(x, y) - l(x + 1, y)) / Double(A3Proc.N - 1) }
    }
    /* idem verticalement */
    for x in 0..<A3Proc.N {
        func l(_ x: Int, _ y: Int) -> Double { let i = (y * A3Proc.N + x) * 4; return Double(px[i]) + Double(px[i + 1]) + Double(px[i + 2]) }
        edge += abs(l(x, 0) - l(x, A3Proc.N - 1))
        for y in 0..<(A3Proc.N - 1) { inner += abs(l(x, y) - l(x, y + 1)) / Double(A3Proc.N - 1) }
    }
    let ok = lm > 0.12 && lm < 0.9 && sd > 0.01 && sd < 0.3 && edge < inner * 3 + 200
    if !ok { fails += 1 }
    print(String(format: "%-14@ moyenne %.2f  écart-type %.3f  raccord bord %.0f / voisins %.0f  %@", m.key as NSString, lm, sd, edge, inner, ok ? "OK" : "ÉCHEC"))
}
print(String(format: "%d matériaux 256² générés en %.2f s (une fois, au setup, puis en cache)", A3Mat.allCases.count, Date().timeIntervalSince(t0)))
for ai in 0..<27 { let r = A3Regions.mats(ai); print("arène \(ai): sol \(r.floor.key), mur \(r.wall.key), gradins \(r.stands.key), plafond \(r.ceiling.key)") }
print(fails == 0 ? "TEST A3-textures : RÉUSSI" : "TEST A3-textures : ÉCHEC (\(fails))")
exit(fails == 0 ? 0 : 1)
