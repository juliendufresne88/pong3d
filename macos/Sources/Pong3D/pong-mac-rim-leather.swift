// Krackhead Productions.
// Rim sur le cuir Ozzy seulement. kind > 2.5 du glint n'est pas changé.
// krackheadLightDust n'est pas réécrit. Pas un drawPrimitives.
//
// Dans pong-mac-ozzy-blocks.swift, ozzyPS, branche `if (kind > 0.5)` du cuir,
// avant `return float4(leather + spec, 1.0)` :
//
//   leather += krackheadRimLeather(n, v);
//
// Pas dans `if (kind > 2.5)`.

enum KrackheadRimLeather {
    static let tempo = "Hard as Fuck"
    static let file = "pong-mac-ozzy-blocks.swift"
    static let fragment = "ozzyPS"
    static let branch = "kind > 0.5"

    static let shader = """
    inline float3 krackheadRimLeather(float3 n, float3 v) {
        float rim = pow(1.0 - saturate(dot(safeN(n), safeN(v))), 3.0);
        return float3(0.45, 0.32, 0.22) * rim * 0.35;
    }
    """
}
