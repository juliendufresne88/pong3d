import CoreGraphics
import CoreText
import Foundation
import Metal
import simd

// Acte 0 — logo 3D « Krackhead Productions » (plan 1, 0–10 s).
//
// Nom officiel unique : Krackhead Productions. Jamais une autre graphie.
//
// Première image (t = 0) : le mot entier est déjà là, opacité 1.
// Aucun fondu d'entrée de 0,32 s. Pas de bgPS, pas de ciel, pas de cartouche 2D.
// Fond studio presque noir, faisceau froid, matière 100 % cire concassée.
//
// Horloge client (le cœur reste à 5,0 s, contrat de core/src/intro.c) :
//   0,00–2,00  caméra fixe, logo complet, faisceau froid, poussière
//   2,00–8,00  travelling bas (dérivée nulle aux bornes), roches libres qui se posent
//   8,00–10,00 balle sur la barre du K puis le dos du P, lettres qui vibrent,
//              éclats de cire, ralenti de 0,25 s sur le second rebond
//   dès 4,00   « Une touche pour passer l'intro »
//
// Matière : Worley 3D deux octaves (28 et 56), arêtes cassées, rugosité cireuse
// 0,25–0,55, clearcoat, SSS blanc laiteux (wrap + transmittance en half),
// micro-éclats en quads instanciés (4096 poussières + 8192 éclats).
// Léger et Moyen : tonemap ACES, drawable bgra8Unorm.
// Hard as Fuck : la cire sort en linéaire, le grade EDR passe ensuite.

enum KrackheadPlan1 {
    static let studioName = "Krackhead Productions"
    static let duration: Float = 10
    static let holdEnd: Float = 2
    static let dollyEnd: Float = 8
    static let ballStart: Float = 8
    static let hintAt: Float = 4
    /// Pas de fondu d'entrée. La valeur historique 0,32 s ne s'applique pas à ce logo.
    static let entranceFade: Float = 0
    static let slowStart: Float = 8.70
    static let slowDuration: Float = 0.25
    static let slowRate: Float = 0.18
    static let hitKReal: Float = 8.40

    /// Temps moteur de la balle. Entre 8,70 et 8,95 le mouvement avance à 18 % :
    /// le second rebond dure un quart de seconde.
    static func ballMotion(_ real: Float) -> Float {
        let a = slowStart
        let d = slowDuration
        if real <= a { return real }
        if real >= a + d { return a + d * slowRate + (real - (a + d)) }
        return a + (real - a) * slowRate
    }

    static var hitPReal: Float {
        // Contact P au milieu de la fenêtre de ralenti.
        slowStart + slowDuration * 0.5
    }
}

private struct KVert {
    var px: Float
    var py: Float
    var pz: Float
    var nx: Float
    var ny: Float
    var nz: Float
    var letter: Float
    var seed: Float
}

private struct LogoUniforms {
    var viewProj: float4x4
    var invView: float4x4
    var camera: SIMD4<Float>
    var keyDir: SIMD4<Float>
    var keyColor: SIMD4<Float>
    var rimDir: SIMD4<Float>
    var rimColor: SIMD4<Float>
    var params: SIMD4<Float>
    var act: SIMD4<Float>
    var hit: SIMD4<Float>
}

private let krackheadShaderSrc = """
#include <metal_stdlib>
using namespace metal;

constexpr sampler iblS(filter::linear, mip_filter::linear, address::clamp_to_edge);
constexpr sampler iblS16(filter::linear, mip_filter::linear, address::clamp_to_edge, max_anisotropy(16));

inline float hash13(float3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}
inline float3 hash33(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
inline float4 worley3(float3 p) {
    float3 i = floor(p), f = fract(p);
    float f1 = 8.0, f2 = 8.0, wid = 0.0;
    for (int z = -1; z <= 1; z++)
    for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
        float3 g = float3(x, y, z);
        float3 o = hash33(i + g);
        float3 r = g + o - f;
        float d = dot(r, r);
        if (d < f1) { f2 = f1; f1 = d; wid = hash13(i + g); }
        else if (d < f2) f2 = d;
    }
    return float4(sqrt(f1), sqrt(f2), wid, 0.0);
}

struct LogoUniforms {
    float4x4 viewProj;
    float4x4 invView;
    float4 camera;
    float4 keyDir;
    float4 keyColor;
    float4 rimDir;
    float4 rimColor;
    float4 params;   // x temps, y puissance SSS, z clearcoat, w poussière
    float4 act;      // xyz impact K, w âge K (négatif avant l'impact)
    float4 hit;      // xyz impact P, w âge P
};
struct LogoIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
    float2 aux [[attribute(2)]];
};
struct LogoOut {
    float4 clip [[position]];
    float3 world;
    float3 nrm;
    float seed;
};

vertex LogoOut logoVS(LogoIn in [[stage_in]], constant LogoUniforms &u [[buffer(1)]]) {
    LogoOut o;
    float3 p = in.pos;
    float3 n = in.nrm;
    // La table (aux.x < 0) ne vibre pas. Les lettres, si : chaque impact
    // secoue le voisinage puis s'éteint. À t = 0 les âges sont négatifs.
    if (in.aux.x >= 0.0) {
        float kv = u.act.w >= 0.0 ? exp(-u.act.w * 7.0) * sin(u.act.w * 52.0 + in.aux.y * 6.283) : 0.0;
        float pv = u.hit.w >= 0.0 ? exp(-u.hit.w * 6.5) * sin(u.hit.w * 47.0 + in.aux.y * 5.1) : 0.0;
        float dk = length(p - u.act.xyz);
        float dp = length(p - u.hit.xyz);
        p += n * (kv * exp(-dk * 2.3) * 0.06 + pv * exp(-dp * 2.3) * 0.065);
    }
    o.world = p;
    o.clip = u.viewProj * float4(p, 1.0);
    o.nrm = n;
    o.seed = in.aux.y;
    return o;
}

fragment half4 logoWaxPS(LogoOut i [[stage_in]],
                         constant LogoUniforms &u [[buffer(1)]],
                         texturecube<half> ibl [[texture(0)]],
                         constant float &hard [[buffer(4)]]) {
    float3 n0 = normalize(i.nrm);
    float3 V = normalize(u.camera.xyz - i.world);
    float3 wp = i.world * 28.0 + float3(0.0, u.params.x * 0.05, 0.0);
    float4 w = worley3(wp);
    float4 wHi = worley3(i.world * 56.0 + float3(0.0, u.params.x * 0.05, 0.0));
    float edge = saturate((w.y - w.x) * 4.0);
    edge = saturate(edge * 0.62 + (wHi.y - wHi.x) * 3.1);
    float height = saturate(0.65 - w.x * 1.4);
    float3 px = worley3(wp + float3(0.02, 0.0, 0.0)).xyz;
    float3 py = worley3(wp + float3(0.0, 0.02, 0.0)).xyz;
    float3 n = normalize(n0 + float3(w.x - px.x, w.x - py.x, 0.25) * 1.8);

    half3 ivory = half3(0.93h, 0.91h, 0.86h);
    half3 chalk = half3(0.98h, 0.97h, 0.94h);
    half3 waxtr = half3(0.89h, 0.87h, 0.80h);
    /* Albédo de la cire : affichage. Hard as Fuck linéarise une fois
       avant le mix. Le sample du cube studio est déjà linéaire.
       Léger et Moyen gardent le sRGB. */
    if (hard > 0.5) {
        ivory = half3(pow(max(float3(ivory), float3(0.0)), float3(2.2)));
        chalk = half3(pow(max(float3(chalk), float3(0.0)), float3(2.2)));
        waxtr = half3(pow(max(float3(waxtr), float3(0.0)), float3(2.2)));
    }
    half cell = half(saturate(w.z * 0.75 + wHi.z * 0.25));
    half3 albedo = mix(mix(ivory, chalk, cell), waxtr, half(0.25 + 0.35 * edge));
    albedo *= half(0.85 + 0.15 * height);

    half rough = half(mix(0.25, 0.55, w.z * 0.45 + wHi.z * 0.25 + edge * 0.30));
    half coat = half(u.params.z) * half(0.35 + 0.25 * (1.0 - edge));

    float3 L = normalize(u.keyDir.xyz);
    float3 lightPos = float3(0.0, 3.4, 0.6);
    float3 axis = normalize(float3(0.0, -3.4, -0.6));
    float cone = saturate((dot(normalize(i.world - lightPos), axis) - 0.50) / 0.45);
    float beam = 0.62 + 0.38 * cone;
    float ndl = saturate(dot(n, L)) * beam;
    float ndv = saturate(dot(n, V));
    float3 H = normalize(L + V);
    float ndh = saturate(dot(n, H));
    float a = float(rough) * float(rough);
    float d = ndh * ndh * (a - 1.0) + 1.0;
    float D = a / max(3.14159265 * d * d, 1e-4);
    float F = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
    half3 spec = half3(D * F * 0.25);

    float wrap = saturate(ndl * 0.55 + 0.45);
    float distort = 0.35;
    float3 Lt = normalize(L + n * distort);
    float trans = pow(saturate(dot(V, -Lt)), max(u.params.y, 1.5));
    half3 sss = albedo * half3(1.0h, 0.97h, 0.92h) *
                half(0.28 * wrap + 0.55 * trans + 0.12 * trans * trans);

    half3 hemi = mix(half3(0.04h, 0.045h, 0.06h), half3(0.16h, 0.17h, 0.19h), half(n.y * 0.5 + 0.5));
    half3 diff = albedo * (hemi + half(ndl) * half3(u.keyColor.rgb));
    float rim = pow(1.0 - ndv, 3.0) * saturate(dot(n, normalize(u.rimDir.xyz)));
    half3 col = diff + sss + spec * half3(u.keyColor.rgb) + half(coat) * spec * 1.8h
              + half(rim) * half3(u.rimColor.rgb);

    float3 R = reflect(-V, n);
    half3 env = hard > 0.5
        ? half3(ibl.sample(iblS16, float3(R), level(float(rough) * 5.0)).rgb)
        : half3(ibl.sample(iblS, float3(R), level(float(rough) * 5.0)).rgb);
    if (hard > 0.5) {
        env = half3(pow(max(float3(env), float3(0.0)), float3(2.2)));
    }
    col += env * half(F) * half(0.35 + 0.65 * coat);

    float3 hdr = max(float3(col), float3(0.0));
    if (hard > 0.5) {
        return half4(half3(hdr), 1.0h);
    }
    // Léger et Moyen : ACES, drawable bgra8.
    float3 aces = (hdr * (2.51 * hdr + 0.03)) / (hdr * (2.43 * hdr + 0.59) + 0.14);
    return half4(half3(saturate(aces)), 1.0h);
}

constexpr sampler logoTableEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));
float2 logoTableEquirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}
fragment half4 logoTablePS(LogoOut i [[stage_in]], constant LogoUniforms &u [[buffer(1)]],
                           texture2d<float> envMap [[texture(5)]],
                           constant float &hard [[buffer(4)]]) {
    float3 n = normalize(i.nrm);
    float3 L = normalize(u.keyDir.xyz);
    float ndl = saturate(dot(n, L));
    float2 xz = i.world.xz - float2(0.15, -0.35);
    float blob = exp(-pow(xz.x / 2.15, 2.0) - pow(xz.y / 0.42, 2.0));
    float3 base = float3(0.015, 0.028, 0.022);
    float line = smoothstep(0.018, 0.0, abs(i.world.z)) * smoothstep(2.3, 2.1, abs(i.world.x));
    base = mix(base, float3(0.08, 0.09, 0.085), line);
    base *= mix(1.0, 0.35, blob);
    float3 col = base * (0.22 + 0.55 * ndl) * float3(u.keyColor.rgb) * 0.35;
    float3 V = normalize(u.camera.xyz - i.world);
    float ndv = saturate(dot(n, V));
    col += float3(0.25, 0.32, 0.42) * pow(1.0 - ndv, 3.0) * 0.15;
    if (hard > 0.5) {
        float3 R = reflect(-V, n);
        float lod = 0.55 * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(logoTableEnv, logoTableEquirectUV(R), level(lod)).rgb;
        float fres = pow(1.0 - ndv, 5.0);
        col += env * (0.04 + 0.18 * fres);
    }
    if (hard > 0.5) {
        return half4(half3(max(col, float3(0.0))), 1.0h);
    }
    return half4(half3(saturate(col)), 1.0h);
}

struct BeamOut { float4 clip [[position]]; float along; };
vertex BeamOut logoBeamVS(uint vid [[vertex_id]], constant LogoUniforms &u [[buffer(1)]]) {
    uint seg = vid / 3u;
    uint c = vid % 3u;
    float a0 = float(seg) * 0.2617994;
    float a1 = float(seg + 1u) * 0.2617994;
    float3 apex = float3(0.0, 3.4, 0.6);
    float3 ring0 = float3(sin(a0) * 2.55, -1.25, cos(a0) * 1.25);
    float3 ring1 = float3(sin(a1) * 2.55, -1.25, cos(a1) * 1.25);
    float3 p = c == 0u ? apex : (c == 1u ? ring0 : ring1);
    BeamOut o;
    o.clip = u.viewProj * float4(p, 1.0);
    o.along = c == 0u ? 0.0 : 1.0;
    return o;
}
fragment float4 logoBeamPS(BeamOut i [[stage_in]], constant float &hard [[buffer(4)]]) {
    float g = 0.55 * (1.0 - 0.65 * i.along);
    float3 col = float3(0.55, 0.68, 1.0) * g;
    if (hard > 0.5) {
        col = pow(max(col, float3(0.0)), float3(2.2));
        return float4(col, 0.0);
    }
    return float4(col, 0.0);
}

struct ShardOut { float4 clip [[position]]; float2 uv; half4 col; float kind; float3 world; };
vertex ShardOut logoShardVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                            constant LogoUniforms &u [[buffer(1)]]) {
    const float2 C[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
    float2 q = C[vid];
    float h = hash13(float3(float(iid) * 0.17, float(iid) * 0.07, 3.1));
    float h2 = hash13(float3(float(iid) * 0.13, 1.7, 0.4));
    float h3 = hash13(float3(0.2, float(iid) * 0.19, 8.0));
    float t = u.params.x;
    float3 right = u.invView[0].xyz;
    float3 up = u.invView[1].xyz;
    float3 pos = float3(0.0);
    float size = 0.02;
    float alpha = 0.0;
    float kind = 0.0;
    half3 tint = half3(0.95h, 0.93h, 0.88h);
    if (iid < 4096u) {
        float colx = (h - 0.5) * 3.4;
        float y = fract(h2 + t * (0.035 + h3 * 0.04)) * 4.2 - 1.4;
        float z = (h3 - 0.5) * 1.3;
        pos = float3(colx, y, z);
        size = 0.010 + h * 0.012;
        float shaft = exp(-colx * colx * 0.55 - z * z * 1.4);
        alpha = shaft * (0.10 + 0.22 * h2) * u.params.w;
        kind = 0.0;
    } else if (iid < 8192u) {
        float slot = h;
        float start = 2.0 + slot * 3.2;
        float dur = 1.15 + h2 * 1.35;
        float ufall = saturate((t - start) / dur);
        float x = (h2 - 0.5) * 4.4;
        float z = (h3 - 0.5) * 0.35;
        float y = mix(1.8 + h * 1.6, -0.15 + (h3 - 0.5) * 0.5, ufall * ufall);
        pos = float3(x, y, z);
        size = 0.022 + h * 0.028;
        alpha = (t >= 2.0 && ufall < 1.0) ? 0.92 : 0.0;
        kind = 1.0;
        tint = mix(half3(0.97h, 0.96h, 0.93h), half3(0.86h, 0.84h, 0.76h), half(h3));
    } else {
        bool onP = h > 0.48;
        float age = onP ? u.hit.w : u.act.w;
        float3 origin = onP ? u.hit.xyz : u.act.xyz;
        float3 dir = normalize(float3(h2 * 2.0 - 1.0, 0.35 + h3, h * 2.0 - 1.0));
        float sp = 0.55 + h * 1.15;
        pos = origin + dir * sp * max(age, 0.0) + float3(0.0, -1.35, 0.0) * age * age;
        size = 0.016 + h2 * 0.03;
        alpha = (age >= 0.0 && age < 1.15) ? (1.0 - age / 1.15) : 0.0;
        kind = 1.0;
    }
    float3 wpos = pos + (right * q.x + up * q.y) * size;
    ShardOut o;
    if (alpha <= 0.001) {
        o.clip = float4(4.0, 4.0, 1.0, 1.0);
        o.uv = q;
        o.col = half4(0.0h);
        o.kind = kind;
        o.world = wpos;
        return o;
    }
    o.clip = u.viewProj * float4(wpos, 1.0);
    o.uv = q;
    o.col = half4(tint, half(alpha));
    o.kind = kind;
    o.world = wpos;
    return o;
}
fragment half4 logoShardPS(ShardOut i [[stage_in]],
                           constant LogoUniforms &u [[buffer(1)]],
                           texturecube<half> ibl [[texture(0)]],
                           constant float &hard [[buffer(4)]]) {
    float2 uv = i.uv;
    float a;
    if (i.kind > 0.5) {
        float facet = max(abs(uv.x) * 0.85 + abs(uv.y) * 0.25, abs(uv.y) * 0.9);
        a = i.col.a > 0.01h ? step(facet, 0.92) * float(i.col.a) : 0.0;
    } else {
        a = smoothstep(1.0, 0.15, length(uv)) * float(i.col.a);
    }
    half3 rgb = i.col.rgb;
    if (hard > 0.5) {
        rgb = half3(pow(max(float3(rgb), float3(0.0)), float3(2.2)));
    }
    if (hard > 0.5 && i.kind > 0.5) {
        float3 V = normalize(u.camera.xyz - i.world);
        float3 n = normalize(V + float3(uv.x * 0.55, uv.y * 0.40, 0.20));
        float3 R = reflect(-V, n);
        half3 env = ibl.sample(iblS16, R, level(2.0)).rgb;
        env = half3(pow(max(float3(env), float3(0.0)), float3(2.2)));
        rgb += env * 0.28h;
    }
    if (hard > 0.5) {
        return half4(rgb * half(a), half(a));
    }
    return half4(rgb * half(a), half(a));
}

struct BallOut { float4 clip [[position]]; float3 world; float3 nrm; };
vertex BallOut logoBallVS(LogoIn in [[stage_in]],
                          constant LogoUniforms &u [[buffer(1)]],
                          constant float4x4 &model [[buffer(2)]],
                          constant float4 &stretch [[buffer(3)]]) {
    float3 p = in.pos;
    float3 v = stretch.xyz;
    float vlen = length(v);
    if (vlen > 1e-3) {
        float3 d = v / vlen;
        p += d * dot(p, d) * stretch.w;
    }
    float3 w = (model * float4(p, 1.0)).xyz;
    float3 n = normalize((model * float4(in.nrm, 0.0)).xyz);
    BallOut o;
    o.world = w;
    o.clip = u.viewProj * float4(w, 1.0);
    o.nrm = n;
    return o;
}
constexpr sampler logoBallEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));
float2 logoBallEquirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}
fragment half4 logoBallPS(BallOut i [[stage_in]], constant LogoUniforms &u [[buffer(1)]],
                          texture2d<float> envMap [[texture(5)]],
                          constant float &hard [[buffer(4)]]) {
    float3 n = normalize(i.nrm);
    float3 V = normalize(u.camera.xyz - i.world);
    float3 L = normalize(u.keyDir.xyz);
    float ndl = saturate(dot(n, L));
    float ndv = saturate(dot(n, V));
    float wrap = saturate(ndl * 0.45 + 0.55);
    half3 alb = half3(0.96h, 0.96h, 0.94h);
    half3 col = alb * half(0.18 + 0.82 * wrap) * half3(u.keyColor.rgb);
    float3 H = normalize(L + V);
    float spec = pow(saturate(dot(n, H)), 48.0) * 0.55;
    col += half3(spec);
    col += half3(0.25h, 0.32h, 0.45h) * half(pow(1.0 - ndv, 2.4));
    if (hard > 0.5) {
        float3 R = reflect(-V, n);
        float lod = 0.18 * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(logoBallEnv, logoBallEquirectUV(R), level(lod)).rgb;
        float fres = pow(1.0 - ndv, 5.0);
        col += half3(env) * half(0.08 + 0.42 * fres);
    }
    float3 hdr = max(float3(col), float3(0.0));
    if (hard > 0.5) {
        return half4(half3(hdr), 1.0h);
    }
    float3 aces = (hdr * (2.51 * hdr + 0.03)) / (hdr * (2.43 * hdr + 0.59) + 0.14);
    return half4(half3(saturate(aces)), 1.0h);
}
"""

private enum KrackheadMesh {
    struct Built {
        var logo: [KVert]
        var logoIdx: [UInt16]
        var table: [KVert]
        var tableIdx: [UInt16]
        var ball: [KVert]
        var kHit: SIMD3<Float>
        var pHit: SIMD3<Float>
    }

    static func make() -> Built? {
        for step in [Float(0.034), 0.046, 0.064] {
            if let b = build(step: step), b.logo.count <= 64000, b.logoIdx.count >= 12 {
                return b
            }
        }
        return nil
    }

    private static func font() -> CTFont {
        let dirs = fontDirs()
        for d in dirs {
            let url = d.appendingPathComponent("Audiowide-Regular.ttf")
            guard FileManager.default.fileExists(atPath: url.path),
                  let descs = CTFontManagerCreateFontDescriptorsFromURL(url as CFURL) as? [CTFontDescriptor],
                  let desc = descs.first else { continue }
            return CTFontCreateWithFontDescriptor(desc, 1, nil)
        }
        return CTFontCreateWithName("AvenirNext-Heavy" as CFString, 1, nil)
    }

    private static func fontDirs() -> [URL] {
        var dirs: [URL] = []
        if let r = Bundle.main.resourceURL { dirs.append(r.appendingPathComponent("fonts")) }
        let exe = URL(fileURLWithPath: CommandLine.arguments.first ?? ".").deletingLastPathComponent()
        dirs.append(exe.appendingPathComponent("../../assets/fonts"))
        dirs.append(URL(fileURLWithPath: FileManager.default.currentDirectoryPath).appendingPathComponent("assets/fonts"))
        return dirs
    }

    private struct Slot {
        var ch: Character
        var stem: SIMD3<Float>
    }

    private static func build(step: Float) -> Built? {
        let face = font()
        let lines = KrackheadPlan1.studioName.split(separator: " ").map(String.init)
        guard lines.count == 2 else { return nil }
        let baselines: [CGFloat] = [0.98, 0.0]
        let depth: Float = 0.24
        let hz = depth * 0.5
        let bevel: Float = 0.035
        var verts: [KVert] = []
        var indices: [UInt16] = []
        var slots: [Slot] = []
        var letter: Float = 0

        for (li, line) in lines.enumerated() {
            let width = lineWidth(line, face)
            var pen = -width * 0.5
            let base = baselines[li]
            for ch in line {
                if ch == " " {
                    pen += 0.33
                    continue
                }
                guard let (glyph, adv) = glyphAdvance(ch, face) else { continue }
                let before = verts.count
                appendGlyph(glyph, face, pen: pen, baseline: base, letter: letter,
                            depth: depth, bevel: bevel, step: step, verts: &verts, indices: &indices)
                if verts.count > before {
                    var minX = Float.greatestFiniteMagnitude
                    var maxX = -Float.greatestFiniteMagnitude
                    var minY = Float.greatestFiniteMagnitude
                    var maxY = -Float.greatestFiniteMagnitude
                    for v in verts[before...] {
                        minX = min(minX, v.px); maxX = max(maxX, v.px)
                        minY = min(minY, v.py); maxY = max(maxY, v.py)
                    }
                    let stemX: Float
                    let stemY: Float
                    if ch == "K" {
                        stemX = minX + (maxX - minX) * 0.16
                        stemY = (minY + maxY) * 0.5
                    } else if ch == "P" {
                        stemX = maxX - (maxX - minX) * 0.28
                        stemY = minY + (maxY - minY) * 0.62
                    } else {
                        stemX = (minX + maxX) * 0.5
                        stemY = (minY + maxY) * 0.5
                    }
                    slots.append(Slot(ch: ch, stem: SIMD3(stemX, stemY, hz)))
                }
                pen += adv
                letter += 1
            }
        }
        guard verts.count >= 36, indices.count >= 12 else { return nil }

        var bmin = SIMD3<Float>(repeating: .greatestFiniteMagnitude)
        var bmax = SIMD3<Float>(repeating: -.greatestFiniteMagnitude)
        for v in verts {
            let p = SIMD3(v.px, v.py, v.pz)
            bmin = simd_min(bmin, p)
            bmax = simd_max(bmax, p)
        }
        let center = (bmin + bmax) * 0.5
        let span = max(bmax.x - bmin.x, 0.001)
        let scale = 4.8 / span
        for i in verts.indices {
            verts[i].px = (verts[i].px - center.x) * scale
            verts[i].py = (verts[i].py - center.y) * scale
            verts[i].pz = (verts[i].pz - center.z) * scale
        }
        func map(_ p: SIMD3<Float>) -> SIMD3<Float> { (p - center) * scale }
        var kHit = SIMD3<Float>(-1.6, 0.35, 0.08)
        var pHit = SIMD3<Float>(1.5, -0.35, 0.08)
        for s in slots {
            let m = map(s.stem)
            if s.ch == "K" && kHit.x < -1.5 { kHit = m }
            if s.ch == "P" { pHit = m; break }
        }
        if let k = slots.first(where: { $0.ch == "K" }) { kHit = map(k.stem) }
        if let p = slots.first(where: { $0.ch == "P" }) { pHit = map(p.stem) }

        var tableV: [KVert] = []
        var tableI: [UInt16] = []
        appendBox(center: SIMD3(0, -1.18, 0.05), half: SIMD3(3.15, 0.045, 1.15),
                  verts: &tableV, indices: &tableI)
        let ball = uvSphere(stacks: 8, slices: 12)
        return Built(logo: verts, logoIdx: indices, table: tableV, tableIdx: tableI,
                     ball: ball, kHit: kHit, pHit: pHit)
    }

    private static func lineWidth(_ s: String, _ face: CTFont) -> CGFloat {
        var w: CGFloat = 0
        for ch in s {
            if ch == " " { w += 0.33; continue }
            w += glyphAdvance(ch, face)?.1 ?? 0.5
        }
        return w
    }

    private static func glyphAdvance(_ ch: Character, _ face: CTFont) -> (CGGlyph, CGFloat)? {
        let units = Array(String(ch).utf16)
        guard !units.isEmpty else { return nil }
        var glyphs = [CGGlyph](repeating: 0, count: units.count)
        let ok = units.withUnsafeBufferPointer { ub in
            glyphs.withUnsafeMutableBufferPointer { gb in
                CTFontGetGlyphsForCharacters(face, ub.baseAddress!, gb.baseAddress!, units.count)
            }
        }
        guard ok, glyphs[0] != 0 else { return nil }
        var g = glyphs[0]
        var adv = CGSize.zero
        CTFontGetAdvancesForGlyphs(face, .horizontal, &g, &adv, 1)
        return (g, adv.width)
    }

    private static func appendGlyph(_ glyph: CGGlyph, _ face: CTFont, pen: CGFloat, baseline: CGFloat,
                                    letter: Float, depth: Float, bevel: Float, step: Float,
                                    verts: inout [KVert], indices: inout [UInt16]) {
        var xf = CGAffineTransform(translationX: pen, y: baseline)
        guard let path = CTFontCreatePathForGlyph(face, glyph, &xf), !path.isEmpty else { return }
        var sink = PathSink()
        path.applyWithBlock { elem in
            let e = elem.pointee
            let pts = e.points
            switch e.type {
            case .moveToPoint:
                sink.move(v2(pts[0]))
            case .addLineToPoint:
                sink.line(v2(pts[0]))
            case .addQuadCurveToPoint:
                sink.quad(v2(pts[0]), v2(pts[1]))
            case .addCurveToPoint:
                sink.cubic(v2(pts[0]), v2(pts[1]), v2(pts[2]))
            case .closeSubpath:
                sink.close()
            @unknown default:
                break
            }
        }
        sink.close()
        let contours = sink.contours.filter { abs(polygonArea($0)) > 1e-5 && $0.count >= 3 }
        guard !contours.isEmpty else { return }
        let hz = depth * 0.5
        for c in contours {
            let ccw = polygonArea(c) > 0
            let insetC = inset(c, bevel)
            let useBevel = abs(polygonArea(insetC)) > abs(polygonArea(c)) * 0.3
                && (polygonArea(insetC) > 0) == ccw
            let cap = useBevel ? insetC : c
            let zFront = hz
            let zSide = useBevel ? hz - bevel * 0.85 : hz
            fill(cap, z: zFront, normalZ: 1, letter: letter, flip: false, step: step, verts: &verts, indices: &indices)
            fill(c, z: -hz, normalZ: -1, letter: letter, flip: true, step: step, verts: &verts, indices: &indices)
            wall(c, z0: -hz, z1: zSide, ccw: ccw, letter: letter, bevel: false, verts: &verts, indices: &indices)
            if useBevel {
                bevelRing(outer: c, inner: cap, z0: zSide, z1: zFront, ccw: ccw, letter: letter,
                          verts: &verts, indices: &indices)
            }
        }
    }

    private static func v2(_ p: CGPoint) -> SIMD2<Float> { SIMD2(Float(p.x), Float(p.y)) }

    private final class PathSink {
        var contours: [[SIMD2<Float>]] = []
        var cur: [SIMD2<Float>] = []
        var last = SIMD2<Float>(0, 0)
        var open = false
        func move(_ p: SIMD2<Float>) {
            close()
            cur = [p]
            last = p
            open = true
        }
        func line(_ p: SIMD2<Float>) {
            if !open { move(p); return }
            if simd_length(p - last) < 1.5e-4 { return }
            cur.append(p)
            last = p
        }
        func quad(_ c: SIMD2<Float>, _ p: SIMD2<Float>) {
            let a = last
            let n = 5
            for i in 1...n {
                let t = Float(i) / Float(n)
                let u = 1 - t
                line(u * u * a + 2 * u * t * c + t * t * p)
            }
        }
        func cubic(_ c1: SIMD2<Float>, _ c2: SIMD2<Float>, _ p: SIMD2<Float>) {
            let a = last
            let n = 6
            for i in 1...n {
                let t = Float(i) / Float(n)
                let u = 1 - t
                line(u * u * u * a + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * p)
            }
        }
        func close() {
            if cur.count >= 3 { contours.append(cur) }
            cur = []
            open = false
        }
    }

    private static func polygonArea(_ c: [SIMD2<Float>]) -> Float {
        var a: Float = 0
        for i in 0..<c.count {
            let p = c[i]
            let q = c[(i + 1) % c.count]
            a += p.x * q.y - q.x * p.y
        }
        return a * 0.5
    }

    private static func inset(_ c: [SIMD2<Float>], _ dist: Float) -> [SIMD2<Float>] {
        let ccw = polygonArea(c) > 0
        let n = c.count
        var o: [SIMD2<Float>] = []
        o.reserveCapacity(n)
        for i in 0..<n {
            let prev = c[(i + n - 1) % n]
            let p = c[i]
            let next = c[(i + 1) % n]
            func outward(_ a: SIMD2<Float>, _ b: SIMD2<Float>) -> SIMD2<Float> {
                let d = b - a
                let len = simd_length(d)
                if len < 1e-6 { return .zero }
                let dir = d / len
                return ccw ? SIMD2(dir.y, -dir.x) : SIMD2(-dir.y, dir.x)
            }
            var on = outward(prev, p) + outward(p, next)
            let len = simd_length(on)
            if len < 1e-5 {
                o.append(p)
            } else {
                on /= len
                o.append(p - on * dist)
            }
        }
        return o
    }

    private static func spans(_ contours: [[SIMD2<Float>]], _ y: Float) -> [(Float, Float)] {
        var xs: [Float] = []
        for c in contours {
            let n = c.count
            for i in 0..<n {
                let a = c[i]
                let b = c[(i + 1) % n]
                let cross = (a.y <= y && b.y > y) || (b.y <= y && a.y > y)
                if !cross { continue }
                let t = (y - a.y) / (b.y - a.y)
                xs.append(a.x + (b.x - a.x) * t)
            }
        }
        xs.sort()
        var out: [(Float, Float)] = []
        var i = 0
        while i + 1 < xs.count {
            if xs[i + 1] - xs[i] > 1e-4 { out.append((xs[i], xs[i + 1])) }
            i += 2
        }
        return out
    }

    private static func fill(_ contour: [SIMD2<Float>], z: Float, normalZ: Float, letter: Float, flip: Bool,
                             step: Float, verts: inout [KVert], indices: inout [UInt16]) {
        var minY = Float.greatestFiniteMagnitude
        var maxY = -Float.greatestFiniteMagnitude
        for p in contour {
            minY = min(minY, p.y)
            maxY = max(maxY, p.y)
        }
        if maxY - minY < step { return }
        let contours = [contour]
        var y = minY + step * 0.5
        while y < maxY {
            let y1 = min(y + step, maxY - 1e-4)
            let s0 = spans(contours, y)
            let s1 = spans(contours, y1)
            let n = min(s0.count, s1.count)
            if n > 0 {
                for k in 0..<n {
                    let a = s0[k], b = s1[k]
                    let p00 = SIMD3<Float>(a.0, y, z)
                    let p10 = SIMD3<Float>(a.1, y, z)
                    let p11 = SIMD3<Float>(b.1, y1, z)
                    let p01 = SIMD3<Float>(b.0, y1, z)
                    let nrm = SIMD3<Float>(0, 0, normalZ)
                    if !flip {
                        tri(p00, p10, p11, nrm, letter, &verts, &indices)
                        tri(p00, p11, p01, nrm, letter, &verts, &indices)
                    } else {
                        tri(p00, p11, p10, nrm, letter, &verts, &indices)
                        tri(p00, p01, p11, nrm, letter, &verts, &indices)
                    }
                }
            }
            y += step
        }
    }

    private static func wall(_ c: [SIMD2<Float>], z0: Float, z1: Float, ccw: Bool, letter: Float, bevel: Bool,
                             verts: inout [KVert], indices: inout [UInt16]) {
        let n = c.count
        for i in 0..<n {
            let a = c[i]
            let b = c[(i + 1) % n]
            let d = b - a
            let len = simd_length(d)
            if len < 1e-4 { continue }
            let dir = d / len
            let out = ccw ? SIMD2<Float>(dir.y, -dir.x) : SIMD2<Float>(-dir.y, dir.x)
            let nrm = simd_normalize(SIMD3<Float>(out.x, out.y, bevel ? 0.45 : 0))
            let a0 = SIMD3<Float>(a.x, a.y, z0)
            let b0 = SIMD3<Float>(b.x, b.y, z0)
            let b1 = SIMD3<Float>(b.x, b.y, z1)
            let a1 = SIMD3<Float>(a.x, a.y, z1)
            if ccw {
                tri(a0, b0, b1, nrm, letter, &verts, &indices)
                tri(a0, b1, a1, nrm, letter, &verts, &indices)
            } else {
                tri(a0, b1, b0, nrm, letter, &verts, &indices)
                tri(a0, a1, b1, nrm, letter, &verts, &indices)
            }
        }
    }

    private static func bevelRing(outer: [SIMD2<Float>], inner: [SIMD2<Float>], z0: Float, z1: Float,
                                 ccw: Bool, letter: Float,
                                 verts: inout [KVert], indices: inout [UInt16]) {
        guard outer.count == inner.count else { return }
        wallPairs(outer, inner, z0: z0, z1: z1, ccw: ccw, letter: letter, verts: &verts, indices: &indices)
    }

    private static func wallPairs(_ outer: [SIMD2<Float>], _ inner: [SIMD2<Float>], z0: Float, z1: Float,
                                  ccw: Bool, letter: Float,
                                  verts: inout [KVert], indices: inout [UInt16]) {
        let n = outer.count
        for i in 0..<n {
            let a = outer[i]
            let b = outer[(i + 1) % n]
            let ai = inner[i]
            let bi = inner[(i + 1) % n]
            let d = b - a
            let len = simd_length(d)
            if len < 1e-4 { continue }
            let dir = d / len
            let out = ccw ? SIMD2<Float>(dir.y, -dir.x) : SIMD2<Float>(-dir.y, dir.x)
            let nrm = simd_normalize(SIMD3<Float>(out.x, out.y, 0.85))
            let a0 = SIMD3<Float>(a.x, a.y, z0)
            let b0 = SIMD3<Float>(b.x, b.y, z0)
            let b1 = SIMD3<Float>(bi.x, bi.y, z1)
            let a1 = SIMD3<Float>(ai.x, ai.y, z1)
            if ccw {
                tri(a0, b0, b1, nrm, letter, &verts, &indices)
                tri(a0, b1, a1, nrm, letter, &verts, &indices)
            } else {
                tri(a0, b1, b0, nrm, letter, &verts, &indices)
                tri(a0, a1, b1, nrm, letter, &verts, &indices)
            }
        }
    }

    private static func tri(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ c: SIMD3<Float>, _ n: SIMD3<Float>,
                            _ letter: Float, _ verts: inout [KVert], _ indices: inout [UInt16]) {
        let base = verts.count
        if base > 64000 { return }
        let seed = Float((base * 17) % 97) / 97
        func v(_ p: SIMD3<Float>) -> KVert {
            KVert(px: p.x, py: p.y, pz: p.z, nx: n.x, ny: n.y, nz: n.z, letter: letter, seed: seed)
        }
        verts.append(v(a)); verts.append(v(b)); verts.append(v(c))
        indices.append(UInt16(base))
        indices.append(UInt16(base + 1))
        indices.append(UInt16(base + 2))
    }

    private static func appendBox(center c: SIMD3<Float>, half h: SIMD3<Float>,
                                  verts: inout [KVert], indices: inout [UInt16]) {
        let faces: [(SIMD3<Float>, SIMD3<Float>, SIMD3<Float>)] = [
            (SIMD3(0, 1, 0), SIMD3(1, 0, 0), SIMD3(0, 0, 1)),
            (SIMD3(0, -1, 0), SIMD3(1, 0, 0), SIMD3(0, 0, -1)),
            (SIMD3(1, 0, 0), SIMD3(0, 0, 1), SIMD3(0, 1, 0)),
            (SIMD3(-1, 0, 0), SIMD3(0, 0, -1), SIMD3(0, 1, 0)),
            (SIMD3(0, 0, 1), SIMD3(1, 0, 0), SIMD3(0, 1, 0)),
            (SIMD3(0, 0, -1), SIMD3(-1, 0, 0), SIMD3(0, 1, 0)),
        ]
        for (n, u, v) in faces {
            let o = SIMD3(n.x * h.x, n.y * h.y, n.z * h.z)
            let uu = SIMD3(u.x * h.x, u.y * h.y, u.z * h.z)
            let vv = SIMD3(v.x * h.x, v.y * h.y, v.z * h.z)
            let p = c + o
            tri(p - uu - vv, p + uu - vv, p + uu + vv, n, -1, &verts, &indices)
            tri(p - uu - vv, p + uu + vv, p - uu + vv, n, -1, &verts, &indices)
        }
    }

    private static func uvSphere(stacks: Int, slices: Int) -> [KVert] {
        var verts: [KVert] = []
        func p(_ th: Float, _ ph: Float) -> SIMD3<Float> {
            SIMD3(sin(th) * cos(ph), cos(th), sin(th) * sin(ph))
        }
        for i in 0..<stacks {
            let th0 = Float(i) / Float(stacks) * Float.pi
            let th1 = Float(i + 1) / Float(stacks) * Float.pi
            for j in 0..<slices {
                let ph0 = Float(j) / Float(slices) * 2 * Float.pi
                let ph1 = Float(j + 1) / Float(slices) * 2 * Float.pi
                let a = p(th0, ph0), b = p(th0, ph1), c = p(th1, ph0), d = p(th1, ph1)
                func push(_ q: SIMD3<Float>) {
                    verts.append(KVert(px: q.x, py: q.y, pz: q.z, nx: q.x, ny: q.y, nz: q.z, letter: 0, seed: 0))
                }
                push(a); push(c); push(b)
                push(b); push(c); push(d)
            }
        }
        return verts
    }
}

@MainActor
final class KrackheadLogo {
    static let studioName = KrackheadPlan1.studioName
    private(set) var time: Float = 0
    private(set) var ready = false
    private var dismissed = false
    var presenting: Bool { ready && !dismissed && time < KrackheadPlan1.duration }
    var showSkipHint: Bool { presenting && time >= KrackheadPlan1.hintAt }

    private var waxPipe: MTLRenderPipelineState?
    private var tablePipe: MTLRenderPipelineState?
    private var beamPipe: MTLRenderPipelineState?
    private var shardPipe: MTLRenderPipelineState?
    private var ballPipe: MTLRenderPipelineState?
    private var depthOn: MTLDepthStencilState?
    private var depthRead: MTLDepthStencilState?
    private var depthOff: MTLDepthStencilState?
    private var logoVB: MTLBuffer?
    private var logoIB: MTLBuffer?
    private var logoIndexCount = 0
    private var tableVB: MTLBuffer?
    private var tableIB: MTLBuffer?
    private var tableIndexCount = 0
    private var ballVB: MTLBuffer?
    private var ballCount = 0
    private var uni: [MTLBuffer] = []
    private var ibl: MTLTexture?
    private var kHit = SIMD3<Float>(-1.6, 0.4, 0.1)
    private var pHit = SIMD3<Float>(1.4, -0.3, 0.1)
    private var prevBall = SIMD3<Float>(0, 0, 0)
    private var havePrevBall = false

    func setup(device: MTLDevice) {
        guard MemoryLayout<LogoUniforms>.stride == 256, MemoryLayout<KVert>.stride == 32 else {
            fputs("KrackheadLogo : alignement CPU/GPU inattendu\n", stderr)
            return
        }
        guard let built = KrackheadMesh.make() else {
            fputs("KrackheadLogo : maillage vide\n", stderr)
            return
        }
        kHit = built.kHit
        pHit = built.pHit
        do {
            let lib = try device.makeLibrary(source: krackheadShaderSrc, options: KrackheadM5Ceiling.compileOptions())
            let vd = MTLVertexDescriptor()
            vd.attributes[0].format = .float3
            vd.attributes[0].offset = 0
            vd.attributes[0].bufferIndex = 0
            vd.attributes[1].format = .float3
            vd.attributes[1].offset = 12
            vd.attributes[1].bufferIndex = 0
            vd.attributes[2].format = .float2
            vd.attributes[2].offset = 24
            vd.attributes[2].bufferIndex = 0
            vd.layouts[0].stride = 32

            func pipe(_ vs: String, _ ps: String, vertex: Bool, blend: Int) throws -> MTLRenderPipelineState {
                let d = MTLRenderPipelineDescriptor()
                d.vertexFunction = lib.makeFunction(name: vs)
                d.fragmentFunction = lib.makeFunction(name: ps)
                if vertex { d.vertexDescriptor = vd }
                RenderTarget.apply(d)
                if blend != 0, let ca = d.colorAttachments[0] {
                    ca.isBlendingEnabled = true
                    if blend == 1 {
                        ca.sourceRGBBlendFactor = .one
                        ca.destinationRGBBlendFactor = .one
                        ca.sourceAlphaBlendFactor = .zero
                        ca.destinationAlphaBlendFactor = .one
                    } else {
                        ca.sourceRGBBlendFactor = .one
                        ca.destinationRGBBlendFactor = .oneMinusSourceAlpha
                        ca.sourceAlphaBlendFactor = .one
                        ca.destinationAlphaBlendFactor = .oneMinusSourceAlpha
                    }
                }
                return try device.makeRenderPipelineState(descriptor: d)
            }
            waxPipe = try pipe("logoVS", "logoWaxPS", vertex: true, blend: 0)
            tablePipe = try pipe("logoVS", "logoTablePS", vertex: true, blend: 0)
            beamPipe = try pipe("logoBeamVS", "logoBeamPS", vertex: false, blend: 1)
            shardPipe = try pipe("logoShardVS", "logoShardPS", vertex: false, blend: 2)
            ballPipe = try pipe("logoBallVS", "logoBallPS", vertex: true, blend: 0)
        } catch {
            fputs("KrackheadLogo : \(error)\n", stderr)
            return
        }
        logoVB = device.makeBuffer(bytes: built.logo, length: built.logo.count * MemoryLayout<KVert>.stride, options: .storageModeShared)
        logoIB = device.makeBuffer(bytes: built.logoIdx, length: built.logoIdx.count * MemoryLayout<UInt16>.stride, options: .storageModeShared)
        logoIndexCount = built.logoIdx.count
        tableVB = device.makeBuffer(bytes: built.table, length: built.table.count * MemoryLayout<KVert>.stride, options: .storageModeShared)
        tableIB = device.makeBuffer(bytes: built.tableIdx, length: built.tableIdx.count * MemoryLayout<UInt16>.stride, options: .storageModeShared)
        tableIndexCount = built.tableIdx.count
        ballVB = device.makeBuffer(bytes: built.ball, length: built.ball.count * MemoryLayout<KVert>.stride, options: .storageModeShared)
        ballCount = built.ball.count
        uni = (0..<3).compactMap { _ in
            device.makeBuffer(length: MemoryLayout<LogoUniforms>.stride, options: .storageModeShared)
        }
        ibl = Self.studioCube(device)
        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        let rd = MTLDepthStencilDescriptor()
        rd.depthCompareFunction = .lessEqual
        rd.isDepthWriteEnabled = false
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        depthOn = device.makeDepthStencilState(descriptor: on)
        depthRead = device.makeDepthStencilState(descriptor: rd)
        depthOff = device.makeDepthStencilState(descriptor: off)
        ready = logoVB != nil && logoIB != nil && waxPipe != nil && uni.count == 3 && ibl != nil
        if ready {
            fputs("KrackheadLogo : \(logoIndexCount / 3) triangles, \(KrackheadPlan1.studioName), fondu entrée \(KrackheadPlan1.entranceFade) s\n", stderr)
        }
    }

    func advance(_ dt: Float) {
        guard presenting else { return }
        var d = dt
        if d < 0 { d = 0 }
        if d > 0.05 { d = 0.05 }
        time += d
        if time >= KrackheadPlan1.duration {
            time = KrackheadPlan1.duration
            dismissed = true
        }
    }

    func dismiss() { dismissed = true }

    func encode(_ enc: MTLRenderCommandEncoder, aspect: Float, ring: Int) {
        guard ready, let wax = waxPipe, let table = tablePipe, let beam = beamPipe, let shards = shardPipe,
              let ballPipe, let logoVB, let logoIB, let tableVB, let tableIB, let ibl,
              let depthOn, let depthRead, let depthOff,
              ring >= 0, ring < uni.count else { return }
        var block = uniforms(aspect: aspect)
        withUnsafeBytes(of: &block) { raw in
            if let base = raw.baseAddress {
                uni[ring].contents().copyMemory(from: base, byteCount: MemoryLayout<LogoUniforms>.stride)
            }
        }
        let ub = uni[ring]

        enc.setCullMode(.none)
        enc.setFrontFacing(.counterClockwise)
        if tableIndexCount > 0 {
            enc.setRenderPipelineState(table)
            enc.setDepthStencilState(depthOn)
            enc.setVertexBuffer(tableVB, offset: 0, index: 0)
            enc.setVertexBuffer(ub, offset: 0, index: 1)
            enc.setFragmentBuffer(ub, offset: 0, index: 1)
            var hardTable: Float = GfxProfile.current.level == GfxProfile.hard.level ? 1 : 0
            enc.setFragmentBytes(&hardTable, length: MemoryLayout<Float>.stride, index: 4)
            enc.setFragmentTexture(TextureLibrary.hdri(Cc0Pack.introName(shot: 0)) ?? TextureLibrary.neutralEnv, index: 5)
            enc.drawIndexedPrimitives(type: .triangle, indexCount: tableIndexCount, indexType: .uint16,
                                      indexBuffer: tableIB, indexBufferOffset: 0)
        }
        enc.setCullMode(.none)
        enc.setRenderPipelineState(beam)
        enc.setDepthStencilState(depthOff)
        enc.setVertexBuffer(ub, offset: 0, index: 1)
        var hardBeam: Float = GfxProfile.current.level == GfxProfile.hard.level ? 1 : 0
        enc.setFragmentBytes(&hardBeam, length: MemoryLayout<Float>.stride, index: 4)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 24 * 3)

        enc.setCullMode(.none)
        enc.setRenderPipelineState(wax)
        enc.setDepthStencilState(depthOn)
        enc.setVertexBuffer(logoVB, offset: 0, index: 0)
        enc.setVertexBuffer(ub, offset: 0, index: 1)
        enc.setFragmentBuffer(ub, offset: 0, index: 1)
        var hardWax: Float = GfxProfile.current.level == GfxProfile.hard.level ? 1 : 0
        enc.setFragmentBytes(&hardWax, length: MemoryLayout<Float>.stride, index: 4)
        enc.setFragmentTexture(ibl, index: 0)
        enc.drawIndexedPrimitives(type: .triangle, indexCount: logoIndexCount, indexType: .uint16,
                                  indexBuffer: logoIB, indexBufferOffset: 0)

        if time >= KrackheadPlan1.ballStart && time < KrackheadPlan1.duration, let ballVB {
            let sample = ballSample(time)
            var model = translate(sample.pos) * float4x4(diagonal: SIMD4(0.095, 0.095, 0.095, 1))
            var stretch = SIMD4<Float>(0, 0, 0, 0)
            if havePrevBall {
                let vel = sample.pos - prevBall
                let sp = simd_length(vel)
                if sp > 1e-4 {
                    stretch = SIMD4(vel / sp, min(sp * 6.0, 0.85))
                }
            }
            prevBall = sample.pos
            havePrevBall = true
            enc.setRenderPipelineState(ballPipe)
            enc.setDepthStencilState(depthOn)
            enc.setVertexBuffer(ballVB, offset: 0, index: 0)
            enc.setVertexBuffer(ub, offset: 0, index: 1)
            enc.setVertexBytes(&model, length: MemoryLayout<float4x4>.stride, index: 2)
            enc.setVertexBytes(&stretch, length: MemoryLayout<SIMD4<Float>>.stride, index: 3)
            enc.setFragmentBuffer(ub, offset: 0, index: 1)
            var hard: Float = GfxProfile.current.level == GfxProfile.hard.level ? 1 : 0
            enc.setFragmentBytes(&hard, length: MemoryLayout<Float>.stride, index: 4)
            enc.setFragmentTexture(TextureLibrary.hdri(Cc0Pack.introName(shot: 0)) ?? TextureLibrary.neutralEnv, index: 5)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: ballCount)
        } else {
            havePrevBall = false
        }

        enc.setCullMode(.none)
        enc.setRenderPipelineState(shards)
        enc.setDepthStencilState(depthRead)
        enc.setVertexBuffer(ub, offset: 0, index: 1)
        enc.setFragmentBuffer(ub, offset: 0, index: 1)
        var hardShards: Float = GfxProfile.current.level == GfxProfile.hard.level ? 1 : 0
        enc.setFragmentBytes(&hardShards, length: MemoryLayout<Float>.stride, index: 4)
        enc.setFragmentTexture(ibl, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: 12288)
    }

    private func uniforms(aspect: Float) -> LogoUniforms {
        let t = time
        let dolly = smooth(KrackheadPlan1.holdEnd, KrackheadPlan1.dollyEnd, t)
        let eye0 = SIMD3<Float>(0, 0.22, 8.6)
        let tgt0 = SIMD3<Float>(0, -0.05, 0)
        let eye1 = SIMD3<Float>(0.20, -0.42, 6.15)
        let tgt1 = SIMD3<Float>(0, -0.28, 0)
        var eye = mix3(eye0, eye1, dolly)
        var tgt = mix3(tgt0, tgt1, dolly)
        let fov = mixf(30, 32, dolly) * Float.pi / 180
        let kAge: Float = t >= KrackheadPlan1.hitKReal ? t - KrackheadPlan1.hitKReal : -1
        let pAge: Float = t >= KrackheadPlan1.hitPReal ? t - KrackheadPlan1.hitPReal : -1
        var shake: Float = 0
        if kAge >= 0 { shake += sin(kAge * 54) * exp(-kAge * 6) * 0.018 }
        if pAge >= 0 { shake += sin(pAge * 48) * exp(-pAge * 5.5) * 0.022 }
        eye.x += shake
        tgt.y += shake * 0.35
        let (view, inv, _) = look(eye, tgt, SIMD3(0, 1, 0))
        let proj = perspective(fov, max(aspect, 0.1), 0.08, 80)
        var flicker: Float = 1
        if kAge >= 0 { flicker += 0.16 * sin(kAge * 72) * exp(-kAge * 5) }
        if pAge >= 0 { flicker += 0.20 * sin(pAge * 64) * exp(-pAge * 4.5) }
        let key = SIMD3<Float>(0.62, 0.74, 1.0) * max(0.45, flicker)
        let rim = SIMD3<Float>(0.45, 0.58, 0.95)
        return LogoUniforms(
            viewProj: proj * view,
            invView: inv,
            camera: SIMD4(eye, 1),
            keyDir: SIMD4(simd_normalize(SIMD3<Float>(0.08, 0.86, 0.50)), 1),
            keyColor: SIMD4(key, 1),
            rimDir: SIMD4(simd_normalize(SIMD3<Float>(-0.25, 0.35, -0.90)), 1),
            rimColor: SIMD4(rim, 1),
            params: SIMD4(t, 2.2, 0.72, t < 2 ? 0.45 : 1),
            act: SIMD4(kHit, kAge),
            hit: SIMD4(pHit, pAge)
        )
    }

    private struct BallSample { var pos: SIMD3<Float> }

    private func ballSample(_ real: Float) -> BallSample {
        let m = KrackheadPlan1.ballMotion(real)
        let enter = kHit + SIMD3<Float>(1.7, 0.95, 1.55)
        let hitK = kHit + SIMD3<Float>(0.02, 0.04, 0.16)
        let approach = pHit + SIMD3<Float>(0.55, 0.42, 0.85)
        let hitP = pHit + SIMD3<Float>(0.04, 0.03, 0.18)
        let exit = pHit + SIMD3<Float>(-0.35, 0.2, -3.4)
        let keys: [(Float, SIMD3<Float>)] = [
            (8.00, enter),
            (8.40, hitK),
            (8.70, approach),
            (KrackheadPlan1.ballMotion(KrackheadPlan1.hitPReal), hitP),
            (9.85, exit),
        ]
        if m <= keys[0].0 { return BallSample(pos: keys[0].1) }
        for i in 0..<(keys.count - 1) where m >= keys[i].0 && m <= keys[i + 1].0 {
            let span = max(keys[i + 1].0 - keys[i].0, 1e-4)
            let u = (m - keys[i].0) / span
            let s = u * u * (3 - 2 * u)
            return BallSample(pos: mix3(keys[i].1, keys[i + 1].1, s))
        }
        return BallSample(pos: keys[keys.count - 1].1)
    }

    private func look(_ eye: SIMD3<Float>, _ center: SIMD3<Float>, _ up: SIMD3<Float>) -> (float4x4, float4x4, SIMD3<Float>) {
        let f = simd_normalize(center - eye)
        let s = simd_normalize(simd_cross(f, up))
        let u = simd_cross(s, f)
        let view = float4x4(columns: (
            SIMD4(s.x, u.x, -f.x, 0),
            SIMD4(s.y, u.y, -f.y, 0),
            SIMD4(s.z, u.z, -f.z, 0),
            SIMD4(-simd_dot(s, eye), -simd_dot(u, eye), simd_dot(f, eye), 1)
        ))
        let inv = float4x4(columns: (
            SIMD4(s.x, s.y, s.z, 0),
            SIMD4(u.x, u.y, u.z, 0),
            SIMD4(-f.x, -f.y, -f.z, 0),
            SIMD4(eye.x, eye.y, eye.z, 1)
        ))
        return (view, inv, s)
    }

    private func perspective(_ fovy: Float, _ aspect: Float, _ near: Float, _ far: Float) -> float4x4 {
        let y = 1 / tan(fovy * 0.5)
        let x = y / aspect
        let a = far / (near - far)
        let b = near * far / (near - far)
        return float4x4(columns: (
            SIMD4(x, 0, 0, 0),
            SIMD4(0, y, 0, 0),
            SIMD4(0, 0, a, -1),
            SIMD4(0, 0, b, 0)
        ))
    }

    private func translate(_ t: SIMD3<Float>) -> float4x4 {
        float4x4(columns: (
            SIMD4(1, 0, 0, 0),
            SIMD4(0, 1, 0, 0),
            SIMD4(0, 0, 1, 0),
            SIMD4(t.x, t.y, t.z, 1)
        ))
    }

    private func smooth(_ a: Float, _ b: Float, _ x: Float) -> Float {
        let t = min(1, max(0, (x - a) / max(b - a, 1e-5)))
        return t * t * (3 - 2 * t)
    }
    private func mixf(_ a: Float, _ b: Float, _ t: Float) -> Float { a + (b - a) * t }
    private func mix3(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> { a + (b - a) * t }

    private static func studioCube(_ device: MTLDevice) -> MTLTexture? {
        let size = 16
        let desc = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba8Unorm, size: size, mipmapped: true)
        desc.usage = [.shaderRead]
        desc.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: desc) else { return nil }
        for face in 0..<6 {
            var bytes = [UInt8](repeating: 0, count: size * size * 4)
            for y in 0..<size {
                for x in 0..<size {
                    let i = (y * size + x) * 4
                    var r: UInt8 = 8, g: UInt8 = 10, b: UInt8 = 16
                    if face == 2 {
                        r = 186; g = 198; b = 230
                    } else if face == 4 {
                        r = 36; g = 42; b = 58
                    }
                    bytes[i] = r; bytes[i + 1] = g; bytes[i + 2] = b; bytes[i + 3] = 255
                }
            }
            tex.replace(region: MTLRegionMake2D(0, 0, size, size), mipmapLevel: 0, slice: face,
                        withBytes: bytes, bytesPerRow: size * 4, bytesPerImage: size * size * 4)
        }
        if let q = device.makeCommandQueue(), let cmd = q.makeCommandBuffer(), let blit = cmd.makeBlitCommandEncoder() {
            blit.generateMipmaps(for: tex)
            blit.endEncoding()
            cmd.commit()
            cmd.waitUntilCompleted()
        }
        return tex
    }
}
