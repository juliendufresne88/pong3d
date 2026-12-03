// Krackhead Productions.
// Rim sur les mèches seulement. Pas sur le cuir.
// krackheadRimLeather n'est pas réécrit. Pas un drawPrimitives.
//
// Dans ozzyPS, branche `if (kind > 1.5)`, avant son return :
//
//   float3 hair = base * strand * (0.35 + ndl) + sheen * 0.35;
//   hair += krackheadHairRim(n, v);
//   return float4(hair, 1.0);

enum KrackheadHairRim {
    static let tempo = "Hard as Fuck"
    static let fragment = "ozzyPS"
    static let branch = "kind > 1.5"

    static let shader = """
    inline float3 krackheadHairRim(float3 n, float3 v) {
        float rim = pow(1.0 - saturate(dot(safeN(n), safeN(v))), 2.0);
        return float3(0.85, 0.86, 0.90) * rim * 0.4;
    }
    """
}
