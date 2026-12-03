import simd

// Krackhead Productions.
// La même teinte sur la traînée. ozzyPS n'est pas changé.
// krackheadBallTint n'est pas réécrit. Pas un drawPrimitives.
//
// Dans trailPS, à la place de la couleur fixe :
//
//   col = krackheadTrailTint(i.age, tint);
//
// `tint` est le float3 renvoyé par krackheadBallTint, passé en constant.

enum KrackheadTrailTint {
    static let tempo = "Hard as Fuck"
    static let fragment = "trailPS"

    static func gpu(_ country: String) -> SIMD3<Float> {
        krackheadBallTint(country)
    }

    static let shader = """
    inline float3 krackheadTrailTint(float age, float3 tint) {
        float3 head = mix(tint, float3(1.0, 0.96, 0.90), 0.35);
        float3 tail = tint * 0.35;
        return mix(head, tail, saturate(age));
    }
    """
}
