// Test de la section 05-ville (partie VILLE-GEN de SectionVille.swift).
// Lancer : bash test-ville.sh (extrait VILLE-GEN, compile avec swiftc, exécute).
import Foundation
import simd

var fails = 0, checks = 0
func check(_ c: Bool, _ msg: String, line: Int = #line) {
    checks += 1
    if !c { fails += 1; print("ECHEC ligne \(line) : \(msg)") }
}

let a = VilleGen(seed: 1234), b = VilleGen(seed: 1234), c = VilleGen(seed: 999)

/* Déterminisme. */
check(a.buildings == b.buildings && a.cars == b.cars && a.statics == b.statics, "même graine => même ville")
check(a.buildings != c.buildings, "autre graine => autre ville")
check(a.buildings.count == 48 && a.cars.count == 24, "comptes par défaut 48 / 24")
check(a.emit(12.5, beat: 0.3) == b.emit(12.5, beat: 0.3), "même image au même instant")

/* Bornes des paramètres. */
var big = VilleParams(); big.buildings = 1000; big.cars = 1000; big.detail = 9
let g9 = VilleGen(seed: 7, params: big)
check(g9.buildings.count == VilleGen.maxBuildings && g9.cars.count == VilleGen.maxCars && g9.p.detail == 2, "plafonds")

/* Budget (contrat : 2 500 instances max par image pour 05-ville). */
var counts: [Int] = []
for d in 0...2 {
    var p = VilleParams(); p.detail = d
    let g = VilleGen(seed: 7, params: p)
    var worst = 0
    var t: Float = 0
    while t < 120 { worst = max(worst, g.emit(t, beat: 1).count); t += 0.37 }
    counts.append(worst)
}
print("instances max par image : detail0=\(counts[0]) detail1=\(counts[1]) detail2=\(counts[2])")
check(counts[0] < counts[1] && counts[1] < counts[2], "le détail augmente le nombre d'instances")
check(counts[2] <= 2500, "budget 2 500 respecté au détail 2")

/* Valeurs finies et positives, à plusieurs instants (dont un très grand t). */
for t: Float in [0, 0.016, 7.3, 600, 86_400] {
    let all = a.emit(t, beat: 1)
    let bad = all.filter { v in
        !(v.pos.x.isFinite && v.pos.y.isFinite && v.pos.z.isFinite && v.rotY.isFinite && v.glow.isFinite)
            || !(v.size.x > 0 && v.size.y > 0 && v.size.z > 0)
            || !(v.rgba.x >= 0 && v.rgba.y >= 0 && v.rgba.z >= 0 && v.rgba.w >= 0 && v.rgba.w <= 1)
    }
    check(bad.isEmpty, "instances valides à t=\(t) (\(bad.count) mauvaises)")
}

/* Tours : hors de la salle (32 x 36), dans l'anneau, sans chevauchement. */
var inside = 0, overlap = 0
for (i, q) in a.buildings.enumerated() {
    let r = (q.x * q.x + q.z * q.z).squareRoot()
    let half = 0.5 * (q.w * q.w + q.d * q.d).squareRoot()
    if r - half < 30 || r > VilleGen.rMax + 1 { inside += 1 }
    check(q.h > 5 && q.floors >= 3, "tour \(i) assez haute")
    for s in a.buildings[(i + 1)...] {
        let dist = ((q.x - s.x) * (q.x - s.x) + (q.z - s.z) * (q.z - s.z)).squareRoot()
        if dist < 0.5 * (min(q.w, q.d) + min(s.w, s.d)) { overlap += 1 }
    }
}
check(inside == 0, "aucune tour dans la salle")
check(overlap == 0, "aucune tour ne se chevauche")

/* Autos : elles bougent, volent, restent loin du terrain, et regardent où elles vont. */
var moved = 0
for i in 0..<a.cars.count {
    guard let (p0, d) = a.carPose(i, 1.0), let (p1, _) = a.carPose(i, 1.5), let (p2, _) = a.carPose(i, 1.02) else {
        check(false, "pose \(i)"); continue
    }
    if simd_distance(p0, p1) > 3 { moved += 1 }
    check(p0.y >= 6, "auto \(i) en l'air")
    check((p0.x * p0.x + p0.z * p0.z).squareRoot() >= 22, "auto \(i) loin du terrain")
    check(abs(simd_length(d) - 1) < 1e-3, "direction unitaire")
    let e = p2 - p0
    let el = simd_length(SIMD2(e.x, e.z))
    if el > 1e-4 && el < 5 { check((e.x * d.x + e.z * d.z) / el > 0.95, "auto \(i) orientée dans le sens de marche") }
}
check(moved == a.cars.count, "toutes les autos bougent (\(moved)/\(a.cars.count))")
check(a.carPose(-1, 0) == nil && a.carPose(a.cars.count, 0) == nil, "indices hors bornes")

/* Animation : l'image change avec le temps ; les trois couches servent. */
let f0 = a.emit(10, beat: 0), f1 = a.emit(10.5, beat: 0)
check(f0 != f1, "la ville s'anime")
var layers = [0, 0, 0]
for v in f0 { layers[Int(v.layer.rawValue)] += 1 }
print("couches : opaque=\(layers[0]) trans=\(layers[1]) glow=\(layers[2])")
check(layers.allSatisfy { $0 > 0 }, "opaque, translucide et lueur utilisés")

/* Coût CPU : 600 images au détail 2. */
var pd = VilleParams(); pd.detail = 2
let gd = VilleGen(seed: 3, params: pd)
var buf: [VilleInst] = []
var total = 0
let t0 = Date()
for f in 0..<600 { buf.removeAll(keepingCapacity: true); gd.emitDynamic(Float(f) / 60, beat: 0.5, into: &buf); total += buf.count }
let ms = Date().timeIntervalSince(t0) * 1000 / 600
print(String(format: "coût CPU (partie dynamique, détail 2) : %.3f ms/image (%d instances dynamiques en moyenne)", ms, total / 600))

if fails > 0 { print("VILLE : \(fails) ECHEC(S) sur \(checks) vérifications"); exit(1) }
print("VILLE : OK (\(checks) vérifications)")
