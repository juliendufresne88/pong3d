// Krackhead Productions.
// Couture visible sur le cuir seulement. Le rim n'est pas changé.
// krackheadHairRim n'est pas réécrit. Pas un drawPrimitives.
//
// Dans ozzyPS, bloc `if (kind > 0.5)`, avant `return float4(leather + spec, 1.0)` :
//
//   leather += krackheadStitch(i.world.xy);

enum KrackheadStitch {
    static let tempo = "Hard as Fuck"
    static let fragment = "ozzyPS"
    static let branch = "kind > 0.5"

    static let shader = """
    inline float3 krackheadStitch(float2 xy) {
        float row = abs(fract(xy.y * 14.0) - 0.5);
        float dash = step(0.35, frac(xy.x * 22.0));
        float stitch = (1.0 - smoothstep(0.0, 0.04, row)) * dash;
        return float3(0.55, 0.48, 0.40) * stitch;
    }
    """
}
