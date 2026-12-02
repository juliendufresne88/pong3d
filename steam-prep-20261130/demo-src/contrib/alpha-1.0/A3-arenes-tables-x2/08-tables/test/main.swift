// Test isolé de la section 08 : 27 drapeaux, budget 128 bandes, tout reste sur le plateau et sous y = 0.
import Foundation
import simd

struct GPUInstance { var model: float4x4; var color: SIMD4<Float>; var extra: SIMD4<Float> }

var fails = 0
let W: Float = 12, L: Float = 20
for ai in 0..<TablesData.count {
    let f = TablesData.flags[ai]
    let inst = TablesBuild.instances(f, W: W, L: L)
    var bad = 0
    for i in inst {
        let p = i.model.columns.3
        let hy = abs(i.model.columns.1.y) * 0.5
        if !(p.x.isFinite && p.z.isFinite) { bad += 1 }
        if abs(p.x) > W * 0.5 || abs(p.z) > L * 0.5 { bad += 1; print("  centre hors plateau:", ai, p) }
        if p.y + hy > -0.004 { bad += 1; print("  trop haut:", ai, p.y + hy) }
    }
    let ok = bad == 0 && inst.count <= 128
    if !ok { fails += 1 }
    print(String(format: "%2d %-40@ %2d bandes  %@", ai, f.name as NSString, inst.count, (ok ? "OK" : "ÉCHEC") as NSString))
}
print(fails == 0 ? "TEST 08-tables : RÉUSSI" : "TEST 08-tables : \(fails) ÉCHEC(S)")
exit(fails == 0 ? 0 : 1)
