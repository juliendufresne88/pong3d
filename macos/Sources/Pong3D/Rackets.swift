import CPong3D
import Foundation
import Metal
import simd

/* Raquettes 3D texturées (6 modèles) et balle texturée.
 * Géométrie procédurale : balayages de profils (cadre, manche, bras), disques (cordage, faces), dalles (lames).
 * Repère local : la tête occupe x ∈ [-1,1 ; 1,1], y ∈ [-0,7 ; 0,7] (= la boîte de collision, inchangée),
 * face avant vers +z, manche vers -x. Échelle uniforme = taille de la raquette / 2,2. */

private let racketShaderSrc = """
#include <metal_stdlib>
using namespace metal;

/* Même empreinte que GPUUniforms (Renderer.swift) : 336 octets, alignement 16.
 * viewProj 0, camera 64, light 80, params 96, lightColor 112, fog 128,
 * bgTop 144, bgBottom 160, accent 176, accent2 192, screen 208,
 * invViewProj 224, cc0 288, ballPos 304, ballRgb 320.
 * Un champ en moins décale la lumière et le brouillard. */
struct Uniforms {
    float4x4 viewProj;
    float4 camera;
    float4 light;
    float4 params;     // x ambiant, y temps, z pulsation, w monde
    float4 lightColor;
    float4 fog;        // rgb, densité
    float4 bgTop;
    float4 bgBottom;
    float4 accent;
    float4 accent2;
    float4 screen;     // largeur, hauteur, rapport, 0
    float4x4 invViewProj;
    float4 cc0;        // x = 1 si un HDRI de reflet est lié
    float4 ballPos;    // xyz, w intensité (0 hors Hard as Fuck)
    float4 ballRgb;    // rgb HDR, w = 1 en Hard as Fuck
    float4x4 lightViewProj;
};
struct Part {
    float4x4 model;
    float4 tint;   // rgb teinte
    float4 mat;    // x tranche, y echelle UV, z rugosite, w metal
    float4 fx;     // x lueur, y force normale, z double face, w seuil alpha
    float4 rim;    // rgb liseré, w intensite
};
struct TIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
    float2 uv  [[attribute(2)]];
    float4 tan [[attribute(3)]];
};
struct TOut {
    float4 pos [[position]];
    float3 world;
    float3 n;
    float3 t;
    float2 uv;
};

vertex TOut racketVS(TIn in [[stage_in]],
                     constant Uniforms &u [[buffer(1)]],
                     constant Part &p [[buffer(3)]]) {
    TOut o;
    float4 w = p.model * float4(in.pos, 1.0);
    o.pos = u.viewProj * w;
    o.world = w.xyz;
    o.n = normalize((p.model * float4(in.nrm, 0.0)).xyz);
    o.t = normalize((p.model * float4(in.tan.xyz, 0.0)).xyz);
    o.uv = in.uv;
    return o;
}

vertex float4 racketShadowVS(TIn in [[stage_in]],
                             constant Uniforms &u [[buffer(1)]],
                             constant Part &p [[buffer(3)]]) {
    float4 w = p.model * float4(in.pos, 1.0);
    return u.lightViewProj * w;
}

constexpr sampler smp(address::repeat, filter::linear, mip_filter::linear, max_anisotropy(8));
constexpr sampler smp16(address::repeat, filter::linear, mip_filter::linear, max_anisotropy(16));
constexpr sampler racketEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));

static float2 racketEquirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}

static float racketShadow(float3 world, constant Uniforms &u,
                          depth2d<float> map,
                          sampler shadowSamp) {
    if (u.cc0.z < 0.5) return 1.0;
    float4 lp = u.lightViewProj * float4(world, 1.0);
    float3 p = lp.xyz / max(lp.w, 1e-5);
    float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z < 0.0 || p.z > 1.0) return 1.0;
    float d = map.sample(shadowSamp, uv);
    return (p.z - 0.0015 > d) ? 0.38 : 1.0;
}

fragment float4 racketPS(TOut i [[stage_in]],
                         constant Uniforms &u [[buffer(1)]],
                         constant Part &p [[buffer(3)]],
                         texture2d_array<float> albT [[texture(0)]],
                         texture2d_array<float> nrmT [[texture(1)]],
                         texture2d<float> envMap [[texture(5)]],
                         depth2d<float> shadowMap [[texture(6)]],
                         sampler shadowSamp [[sampler(1)]]) {
    float2 uv = i.uv * p.mat.y;
    uint sl = uint(p.mat.x + 0.5);
    float4 alb = u.cc0.z > 0.5 ? albT.sample(smp16, uv, sl) : albT.sample(smp, uv, sl);
    if (alb.a < p.fx.w) discard_fragment();
    float4 nm = u.cc0.z > 0.5 ? nrmT.sample(smp16, uv, sl) : nrmT.sample(smp, uv, sl);
    float3 v = normalize(u.camera.xyz - i.world);
    float3 N = normalize(i.n);
    if (p.fx.z > 0.5 && dot(N, v) < 0.0) N = -N;
    float3 T = normalize(i.t - N * dot(i.t, N));
    float3 B = cross(N, T);
    float3 tn = nm.xyz * 2.0 - 1.0;
    tn.xy *= p.fx.y;
    float3 n = normalize(T * tn.x + B * tn.y + N * tn.z);

    float3 albLin = alb.rgb;
    float3 tintLin = p.tint.rgb;
    /* Atlas rgba8Unorm et teinte de pièce : affichage. Hard as Fuck
       linéarise albédo et teinte une fois avant l'éclairage. La rugosité
       (alpha) reste. Léger et Moyen gardent le sRGB. */
    if (u.cc0.z > 0.5) {
        albLin = pow(max(albLin, float3(0.0)), float3(2.2));
        tintLin = pow(max(tintLin, float3(0.0)), float3(2.2));
    }
    float3 base = albLin * tintLin;
    float metal = p.mat.w;
    float rough = clamp(nm.a * p.mat.z * 2.0, 0.06, 1.0);
    float3 F0 = mix(float3(0.04), base, metal);
    float3 diffc = base * (1.0 - metal);

    float3 l = normalize(u.light.xyz);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = u.lightColor.rgb;
    if (u.cc0.z > 0.5) lc = pow(max(lc, float3(0.0)), float3(2.2));
    float ndl = saturate(dot(n, l));
    float ndv = saturate(dot(n, v));
    float3 h = normalize(l + v);
    float nh = saturate(dot(n, h));
    float lh = saturate(dot(l, h));
    float a = rough * rough;
    float a2 = a * a;
    float dd = nh * nh * (a2 - 1.0) + 1.0;
    float D = a2 / (3.14159265 * dd * dd + 1e-5);
    float3 F = F0 + (1.0 - F0) * pow(1.0 - lh, 5.0);
    float3 spec = min(D * F / (4.0 * lh * lh + 0.05), float3(6.0)) * ndl;

    /* Fond d'éclairage : affichage. Hard as Fuck linéarise une fois.
       L'albédo et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = u.bgBottom.rgb, top = u.bgTop.rgb;
    if (u.cc0.z > 0.5) {
        bot = pow(max(bot, float3(0.0)), float3(2.2));
        top = pow(max(top, float3(0.0)), float3(2.2));
    }
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float3 ambient = 0.42 + 0.75 * hemi;
    float3 fillDir = normalize(v + float3(0.0, 0.7, 0.0));
    float fill = saturate(dot(n, fillDir)) * 0.38;
    float wrapL = saturate((dot(n, l) + 0.35) / 1.35);
    float3 col = diffc * (lc * (0.80 * wrapL + 0.25 * ndl) + lc * fill + ambient * 0.62);
    col += spec * lc * 0.9;

    float3 r = reflect(-v, n);
    float3 env = mix(bot, top, r.y * 0.5 + 0.5) * 1.5 + 0.30;
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        env = envMap.sample(racketEnv, racketEquirectUV(r), level(lod)).rgb;
    }
    float soft = pow(saturate(dot(r, l)), 14.0) * 0.9;
    float3 Fe = F0 + (1.0 - F0) * pow(1.0 - ndv, 5.0);
    col += (env + soft * lc) * Fe * (1.0 - rough * 0.85) * (0.35 + 0.65 * metal);

    float rim = pow(saturate(1.0 - ndv), 3.0);
    /* Liseré (pal.paddle_l / pal.paddle_r) : affichage. Hard as Fuck
       linéarise une fois avant les deux ajouts. p.rim.w reste.
       L'albédo, la teinte, la lumière, la palette et le brouillard
       sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 rimC = p.rim.rgb;
    if (u.cc0.z > 0.5) rimC = pow(max(rimC, float3(0.0)), float3(2.2));
    col += rim * rimC * p.rim.w;
    col += base * p.fx.x * 0.55;
    if (u.ballRgb.w > 0.5) {
        float y = dot(base, float3(0.2126, 0.7152, 0.0722));
        base = mix(float3(y), base, metal > 0.5 ? 1.15 : 1.55);
        col = mix(float3(dot(col, float3(0.2126, 0.7152, 0.0722))), col, 1.22);
        col += spec * (metal * 1.15);
        col += rimC * p.fx.x * 5.0;
        float3 toL = u.ballPos.xyz - i.world;
        float d2 = max(dot(toL, toL), 0.05);
        float3 L = toL * rsqrt(d2);
        float3 H = normalize(L + v);
        float sp = pow(saturate(dot(n, H)), mix(36.0, 120.0, metal));
        col += u.ballRgb.rgb * (u.ballPos.w / (1.0 + d2 * 0.10)) * (saturate(dot(n, L)) * base + sp * (0.35 + 1.8 * metal));
    }

    col *= racketShadow(i.world, u, shadowMap, shadowSamp);
    float d = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(d - 8.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    float3 fogC = u.fog.rgb;
    if (u.cc0.z > 0.5) fogC = pow(max(fogC, float3(0.0)), float3(2.2));
    col = mix(col, fogC, f * 0.85);
    return float4(col, 1.0);
}
"""

final class RacketKit {
    struct PartConst {
        var model: float4x4
        var tint: SIMD4<Float>
        var mat: SIMD4<Float>
        var fx: SIMD4<Float>
        var rim: SIMD4<Float>
    }

    /* Une pièce : plage d'indices + matériau. fixed/useSide : teinte = mélange couleur fixe / couleur du joueur. */
    struct Part {
        var first = 0, count = 0
        var slice: Float = 0
        var uvScale: Float = 1
        var rough: Float = 1
        var metal: Float = 0
        var nstr: Float = 1
        var twoSided: Float = 0
        var alphaCut: Float = 0
        var fixed = SIMD3<Float>(1, 1, 1)
        var useSide: Float = 0
        var rimK: Float = 0
        var glowK: Float = 0
    }

    let pipeline: MTLRenderPipelineState
    private var shadowPipeline: MTLRenderPipelineState?
    let vbuf: MTLBuffer
    let ibuf: MTLBuffer
    let albedo: MTLTexture
    let normal: MTLTexture
    var models: [[Part]] = []
    var ballParts: [Part] = []
    let texMs: Double

    // MARK: construction de maillage

    private final class MB {
        var verts: [Float] = []
        var idx: [UInt32] = []
        var base: UInt32 { UInt32(verts.count / 12) }
        func v(_ p: SIMD3<Float>, _ n: SIMD3<Float>, _ uv: SIMD2<Float>, _ t: SIMD3<Float>) {
            verts += [p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y, t.x, t.y, t.z, 1]
        }
        func tri(_ a: UInt32, _ b: UInt32, _ c: UInt32) { idx += [a, b, c] }

        /* Balayage d'une section elliptique (ry dans le plan, rz en profondeur) le long d'un chemin 2D. */
        func sweep(path: [SIMD2<Float>], closed: Bool, ry: [Float], rz: [Float], zc: Float = 0,
                   seg: Int = 14, uScale: Float = 1, vRep: Float = 1) {
            let n = path.count
            if n < 2 { return }
            var tans = [SIMD2<Float>](repeating: .zero, count: n)
            for i in 0..<n {
                let a = closed ? path[(i + n - 1) % n] : path[max(i - 1, 0)]
                let b = closed ? path[(i + 1) % n] : path[min(i + 1, n - 1)]
                let d = b - a
                let l = max(simd_length(d), 1e-6)
                tans[i] = d / l
            }
            let rings = closed ? n + 1 : n
            let b0 = base
            var s: Float = 0
            for ri in 0..<rings {
                let i = ri % n
                if ri > 0 {
                    let pi = (ri - 1) % n
                    s += simd_length(path[i] - path[pi])
                }
                let t = tans[i]
                let n2 = SIMD2<Float>(t.y, -t.x)
                let a = max(ry[i], 1e-3), c = max(rz[i], 1e-3)
                /* inclinaison de la normale selon la variation du rayon (fuseaux, bouts arrondis) */
                let i2 = min(i + 1, n - 1), i1 = max(i - 1, 0)
                let dl = max(simd_length(path[i2] - path[i1]), 1e-4)
                let dr = (ry[i2] - ry[i1]) / dl
                for j in 0...seg {
                    let ph = Float(j) / Float(seg) * 2 * .pi
                    let cp = cos(ph), sp = sin(ph)
                    let pos = SIMD3<Float>(path[i].x + n2.x * a * cp, path[i].y + n2.y * a * cp, zc + c * sp)
                    var nn = SIMD3<Float>(n2.x * cp / a, n2.y * cp / a, sp / c)
                    nn = simd_normalize(nn)
                    let tg = SIMD3<Float>(t.x, t.y, 0)
                    nn = simd_normalize(nn - tg * dr * abs(cp) * 0.9)
                    v(pos, nn, SIMD2<Float>(s * uScale, Float(j) / Float(seg) * vRep), tg)
                }
            }
            let stride = UInt32(seg + 1)
            for ri in 0..<(rings - 1) {
                for j in 0..<seg {
                    let a = b0 + UInt32(ri) * stride + UInt32(j)
                    let b = a + 1, c = a + stride, d = c + 1
                    tri(a, c, b); tri(b, c, d)
                }
            }
        }

        /* Disque plat rempli (éventail depuis le centre), face vers +z (sign=1) ou -z (sign=-1). */
        func disc(outline: [SIMD2<Float>], z: Float, sign: Float) {
            var c = SIMD2<Float>.zero
            for p in outline { c += p }
            c /= Float(outline.count)
            let b0 = base
            let nrm = SIMD3<Float>(0, 0, sign)
            let tg = SIMD3<Float>(sign, 0, 0)
            v(SIMD3<Float>(c.x, c.y, z), nrm, SIMD2<Float>(c.x * sign, c.y), tg)
            for p in outline { v(SIMD3<Float>(p.x, p.y, z), nrm, SIMD2<Float>(p.x * sign, p.y), tg) }
            let m = UInt32(outline.count)
            for i in 0..<m {
                let a = b0 + 1 + i, b = b0 + 1 + (i + 1) % m
                if sign > 0 { tri(b0, a, b) } else { tri(b0, b, a) }
            }
        }

        /* Paroi latérale d'une dalle entre z0 et z1. */
        func wall(outline: [SIMD2<Float>], z0: Float, z1: Float) {
            let n = outline.count
            let b0 = base
            var s: Float = 0
            for i in 0...n {
                let k = i % n
                if i > 0 { s += simd_length(outline[k] - outline[(i - 1) % n]) }
                let a = outline[(k + n - 1) % n], b = outline[(k + 1) % n]
                let t = simd_normalize(b - a)
                let nn = SIMD3<Float>(t.y, -t.x, 0)
                let tg = SIMD3<Float>(t.x, t.y, 0)
                v(SIMD3<Float>(outline[k].x, outline[k].y, z0), nn, SIMD2<Float>(s, 0), tg)
                v(SIMD3<Float>(outline[k].x, outline[k].y, z1), nn, SIMD2<Float>(s, (z1 - z0) * 4), tg)
            }
            for i in 0..<n {
                let a = b0 + UInt32(i) * 2, b = a + 1, c = a + 2, d = a + 3
                tri(a, c, b); tri(b, c, d)
            }
        }

        func sphere(lon: Int, lat: Int) {
            let b0 = base
            for j in 0...lat {
                let th = Float(j) / Float(lat) * .pi
                for i in 0...lon {
                    let ph = Float(i) / Float(lon) * 2 * .pi
                    let n = SIMD3<Float>(sin(th) * cos(ph), cos(th), sin(th) * sin(ph))
                    let t = SIMD3<Float>(-sin(ph), 0, cos(ph))
                    v(n * 0.5, n, SIMD2<Float>(Float(i) / Float(lon), Float(j) / Float(lat)), t)
                }
            }
            let st = UInt32(lon + 1)
            for j in 0..<lat {
                for i in 0..<lon {
                    let a = b0 + UInt32(j) * st + UInt32(i)
                    let b = a + 1, c = a + st, d = c + 1
                    tri(a, b, c); tri(b, d, c)
                }
            }
        }
    }

    // MARK: contours

    /* Super-ellipse (exposant n), éventuellement rétrécie vers le manche (taper) ; sens anti-horaire. */
    private static func outline(a: Float, b: Float, n: Float, taper: Float = 0, count: Int = 96) -> [SIMD2<Float>] {
        var pts: [SIMD2<Float>] = []
        for i in 0..<count {
            let t = Float(i) / Float(count) * 2 * .pi
            let c = cos(t), s = sin(t)
            let x = a * (c < 0 ? -1 : 1) * pow(abs(c), 2 / n)
            var y = b * (s < 0 ? -1 : 1) * pow(abs(s), 2 / n)
            let f = (x / a + 1) * 0.5
            y *= (1 - taper) + taper * f
            pts.append(SIMD2<Float>(x, y))
        }
        return pts
    }
    /* Décalage vers l'intérieur d'un contour convexe. */
    private static func inset(_ o: [SIMD2<Float>], _ d: Float) -> [SIMD2<Float>] {
        let n = o.count
        var r: [SIMD2<Float>] = []
        for i in 0..<n {
            let t = simd_normalize(o[(i + 1) % n] - o[(i + n - 1) % n])
            r.append(o[i] - SIMD2<Float>(t.y, -t.x) * d)
        }
        return r
    }
    private static func line(_ a: SIMD2<Float>, _ b: SIMD2<Float>, _ n: Int = 12) -> [SIMD2<Float>] {
        (0..<n).map { a + (b - a) * (Float($0) / Float(n - 1)) }
    }
    private static func ramp(_ n: Int, _ f: (Float) -> Float) -> [Float] { (0..<n).map { f(Float($0) / Float(n - 1)) } }

    // MARK: modèles

    private static func buildModels(_ mb: MB) -> ([[Part]], [Part]) {
        var all: [[Part]] = []
        func part(_ list: inout [Part], _ proto: Part, _ body: () -> Void) {
            var p = proto
            let i0 = mb.idx.count
            body()
            p.first = i0
            p.count = mb.idx.count - i0
            if p.count > 0 { list.append(p) }
        }
        let black = SIMD3<Float>(0.24, 0.23, 0.25)
        let W = 1.1 as Float, Hh = 0.7 as Float

        // 0 : ping-pong stylo (pen-hold) — bois nu au dos, caoutchouc à picots devant, manche en liège court
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.25)
            let o2 = inset(o, 0.03)
            part(&l, Part(slice: 0, uvScale: 0.55, rough: 1, nstr: 1)) {
                mb.disc(outline: o, z: -0.06, sign: -1); mb.wall(outline: o, z0: -0.06, z1: 0.06)
            }
            part(&l, Part(slice: 1, uvScale: 0.8, rough: 1, nstr: 1, useSide: 1, rimK: 0.5)) { mb.disc(outline: o2, z: 0.10, sign: 1) }
            part(&l, Part(slice: 1, uvScale: 0.8, rough: 1, fixed: black)) {
                mb.disc(outline: o2, z: 0.06, sign: -1); mb.wall(outline: o2, z0: 0.06, z1: 0.10)
            }
            part(&l, Part(slice: 0, uvScale: 0.55, rough: 1, nstr: 1)) { mb.disc(outline: o, z: 0.06, sign: 1) }
            let hp = line(SIMD2<Float>(-W + 0.04, 0), SIMD2<Float>(-W - 0.62, 0), 14)
            let r = ramp(14) { 0.10 + 0.05 * sin($0 * .pi) - 0.03 * $0 * $0 * $0 * 0 - ($0 > 0.9 ? ($0 - 0.9) * 1.0 : 0) }
            part(&l, Part(slice: 7, uvScale: 1.6, rough: 1, nstr: 1)) {
                mb.sweep(path: hp, closed: false, ry: r, rz: r.map { $0 * 0.95 }, uScale: 1.0, vRep: 1)
            }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, fixed: SIMD3<Float>(0.25, 0.25, 0.27), useSide: 0.5, rimK: 0.3)) {
                mb.sweep(path: [SIMD2<Float>(-W + 0.03, 0), SIMD2<Float>(-W - 0.1, 0)], closed: false,
                         ry: [0.115, 0.115], rz: [0.11, 0.11], uScale: 2.0)
            }
            all.append(l)
        }

        // 1 : ping-pong classique (shakehand) — caoutchouc des deux côtés, tranche, manche évasé en bois
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.25)
            let o2 = inset(o, 0.02)
            part(&l, Part(slice: 0, uvScale: 0.55, rough: 1, nstr: 1)) { mb.wall(outline: o, z0: -0.05, z1: 0.05) }
            part(&l, Part(slice: 0, uvScale: 0.55, rough: 1)) {
                mb.disc(outline: o, z: 0.05, sign: 1); mb.disc(outline: o, z: -0.05, sign: -1)
            }
            part(&l, Part(slice: 1, uvScale: 0.8, rough: 1, useSide: 1, rimK: 0.5)) { mb.disc(outline: o2, z: 0.095, sign: 1) }
            part(&l, Part(slice: 1, uvScale: 0.8, rough: 1, fixed: black)) {
                mb.disc(outline: o2, z: -0.095, sign: -1)
                mb.wall(outline: o2, z0: 0.05, z1: 0.095)
                mb.wall(outline: o2, z0: -0.095, z1: -0.05)
            }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, fixed: black)) {
                mb.sweep(path: o, closed: true, ry: Array(repeating: 0.022, count: o.count), rz: Array(repeating: 0.10, count: o.count),
                         seg: 8, uScale: 1.5)
            }
            let hp = line(SIMD2<Float>(-W + 0.06, 0), SIMD2<Float>(-W - 0.95, 0), 18)
            let ry = ramp(18) { t in 0.10 + 0.05 * sin(t * 2.2) + 0.07 * t * t - (t > 0.93 ? (t - 0.93) * 2.2 : 0) }
            let rz = ramp(18) { t in 0.075 + 0.015 * t - (t > 0.93 ? (t - 0.93) * 1.3 : 0) }
            part(&l, Part(slice: 0, uvScale: 0.9, rough: 1)) { mb.sweep(path: hp, closed: false, ry: ry, rz: rz, uScale: 1.2) }
            all.append(l)
        }

        // 2 : tennis — cadre en carbone, cordage tissé, gorge en Y, grip enroulé
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.0)
            let center = inset(o, 0.05)
            part(&l, Part(slice: 5, uvScale: 1.1, rough: 1, nstr: 1, fixed: SIMD3<Float>(1, 1, 1), useSide: 0.12, rimK: 0.45)) {
                mb.sweep(path: center, closed: true, ry: Array(repeating: 0.05, count: center.count),
                         rz: Array(repeating: 0.11, count: center.count), seg: 14, uScale: 2.0)
            }
            part(&l, Part(slice: 2, uvScale: 1.5, rough: 1, nstr: 2.0, twoSided: 1, alphaCut: 0.4)) {
                mb.disc(outline: inset(o, 0.085), z: 0.0, sign: 1)
            }
            /* gorge : deux bras puis tige */
            for sgn: Float in [1, -1] {
                let a = SIMD2<Float>(-0.80, sgn * 0.47)
                let b = SIMD2<Float>(-1.50, sgn * 0.06)
                part(&l, Part(slice: 5, uvScale: 1.1, rough: 1, useSide: 0.12, rimK: 0.45)) {
                    mb.sweep(path: line(a, b, 10), closed: false, ry: ramp(10) { 0.05 - 0.01 * $0 }, rz: ramp(10) { 0.10 - 0.015 * $0 }, uScale: 2.0)
                }
            }
            part(&l, Part(slice: 5, uvScale: 1.1, rough: 1, useSide: 0.12, rimK: 0.45)) {
                mb.sweep(path: line(SIMD2<Float>(-1.45, 0), SIMD2<Float>(-1.65, 0), 4), closed: false,
                         ry: [0.07, 0.07, 0.07, 0.07], rz: [0.09, 0.09, 0.09, 0.09], uScale: 2.0)
            }
            let gp = line(SIMD2<Float>(-1.62, 0), SIMD2<Float>(-2.42, 0), 16)
            let gr = ramp(16) { t in 0.082 + 0.012 * t - (t > 0.94 ? (t - 0.94) * 1.4 : 0) }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, fixed: SIMD3<Float>(0.9, 0.9, 0.9), useSide: 0.55, rimK: 0.4)) {
                mb.sweep(path: gp, closed: false, ry: gr, rz: gr.map { $0 * 0.86 }, seg: 12, uScale: 1.6)
            }
            part(&l, Part(slice: 4, uvScale: 1.0, rough: 1, metal: 0.9)) {
                mb.sweep(path: line(SIMD2<Float>(-2.40, 0), SIMD2<Float>(-2.48, 0), 3), closed: false,
                         ry: [0.082, 0.084, 0.0], rz: [0.075, 0.077, 0.0], uScale: 1)
            }
            all.append(l)
        }

        // 3 : padel — cadre carbone épais, mousse EVA perforée, gorge pleine, grip
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.8, taper: 0.28)
            let center = inset(o, 0.075)
            part(&l, Part(slice: 5, uvScale: 1.0, rough: 1, nstr: 1, useSide: 0.12, rimK: 0.45)) {
                mb.sweep(path: center, closed: true, ry: Array(repeating: 0.075, count: center.count),
                         rz: Array(repeating: 0.135, count: center.count), seg: 14, uScale: 1.6)
            }
            let inner = inset(o, 0.12)
            part(&l, Part(slice: 6, uvScale: 1.0, rough: 1, nstr: 1, twoSided: 1, alphaCut: 0.5, useSide: 1, rimK: 0.4)) {
                mb.disc(outline: inner, z: 0.06, sign: 1)
            }
            part(&l, Part(slice: 6, uvScale: 1.0, rough: 1, nstr: 1, twoSided: 1, alphaCut: 0.5, fixed: SIMD3<Float>(0.32, 0.32, 0.36), useSide: 0.25)) {
                mb.disc(outline: inner, z: -0.06, sign: -1)
            }
            let throat: [SIMD2<Float>] = [SIMD2<Float>(-1.50, -0.12), SIMD2<Float>(-0.80, -0.36),
                                          SIMD2<Float>(-0.80, 0.36), SIMD2<Float>(-1.50, 0.12)].reversed()
            part(&l, Part(slice: 5, uvScale: 1.6, rough: 1, useSide: 0.12, rimK: 0.30)) {
                let tc = Array(throat)
                mb.disc(outline: tc, z: 0.115, sign: 1); mb.disc(outline: tc, z: -0.115, sign: -1)
                mb.wall(outline: tc, z0: -0.115, z1: 0.115)
            }
            let gp = line(SIMD2<Float>(-1.48, 0), SIMD2<Float>(-2.38, 0), 16)
            let gr = ramp(16) { t in 0.105 + 0.012 * t - (t > 0.94 ? (t - 0.94) * 1.5 : 0) }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, fixed: SIMD3<Float>(0.9, 0.9, 0.9), useSide: 0.6, rimK: 0.4)) {
                mb.sweep(path: gp, closed: false, ry: gr, rz: gr.map { $0 * 0.72 }, seg: 12, uScale: 1.6)
            }
            all.append(l)
        }

        // 4 : plage (bois massif) — lame en contreplaqué, disque peint, chant en couleur, grip
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.1)
            part(&l, Part(slice: 0, uvScale: 0.5, rough: 1, nstr: 1)) {
                mb.disc(outline: o, z: 0.075, sign: 1); mb.disc(outline: o, z: -0.075, sign: -1)
                mb.wall(outline: o, z0: -0.075, z1: 0.075)
            }
            let paint = outline(a: 0.62, b: 0.40, n: 2.0)
            let paintC = paint.map { $0 + SIMD2<Float>(0.18, 0) }
            part(&l, Part(slice: 0, uvScale: 0.5, rough: 1, useSide: 0.88, rimK: 0.3)) {
                mb.disc(outline: paintC, z: 0.080, sign: 1); mb.disc(outline: paintC, z: -0.080, sign: -1)
            }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, useSide: 1, rimK: 0.8)) {
                mb.sweep(path: inset(o, 0.015), closed: true, ry: Array(repeating: 0.03, count: o.count),
                         rz: Array(repeating: 0.092, count: o.count), seg: 10, uScale: 1.5)
            }
            let gp = line(SIMD2<Float>(-W + 0.05, 0), SIMD2<Float>(-W - 0.98, 0), 18)
            let gr = ramp(18) { t in 0.11 + 0.035 * t * t - (t > 0.94 ? (t - 0.94) * 2.0 : 0) }
            part(&l, Part(slice: 3, uvScale: 1.0, rough: 1, fixed: SIMD3<Float>(0.35, 0.35, 0.37), useSide: 0.35, rimK: 0.3)) {
                mb.sweep(path: gp, closed: false, ry: gr, rz: gr.map { $0 * 0.80 }, seg: 12, uScale: 1.6)
            }
            all.append(l)
        }

        // 5 : badminton — cadre fin en métal brossé, cordage dense, tige carbone, grip
        do {
            var l: [Part] = []
            let o = outline(a: W, b: Hh, n: 2.0)
            let center = inset(o, 0.035)
            part(&l, Part(slice: 4, uvScale: 1.0, rough: 1, metal: 0.95, nstr: 1, useSide: 0.3, rimK: 0.8)) {
                mb.sweep(path: center, closed: true, ry: Array(repeating: 0.035, count: center.count),
                         rz: Array(repeating: 0.075, count: center.count), seg: 12, uScale: 2.0)
            }
            part(&l, Part(slice: 2, uvScale: 2.4, rough: 1, nstr: 2.0, twoSided: 1, alphaCut: 0.4)) {
                mb.disc(outline: inset(o, 0.06), z: 0.0, sign: 1)
            }
            for sgn: Float in [1, -1] {
                part(&l, Part(slice: 4, uvScale: 1.0, rough: 1, metal: 0.95, useSide: 0.3, rimK: 0.8)) {
                    mb.sweep(path: line(SIMD2<Float>(-0.90, sgn * 0.36), SIMD2<Float>(-1.36, sgn * 0.035), 8), closed: false,
                             ry: Array(repeating: 0.03, count: 8), rz: Array(repeating: 0.06, count: 8), seg: 10, uScale: 2.0)
                }
            }
            part(&l, Part(slice: 5, uvScale: 1.4, rough: 1, useSide: 0.12, rimK: 0.45)) {
                mb.sweep(path: line(SIMD2<Float>(-1.30, 0), SIMD2<Float>(-1.98, 0), 10), closed: false,
                         ry: Array(repeating: 0.034, count: 10), rz: Array(repeating: 0.034, count: 10), seg: 10, uScale: 2.0)
            }
            let gp = line(SIMD2<Float>(-1.92, 0), SIMD2<Float>(-2.55, 0), 14)
            let gr = ramp(14) { t in 0.062 + 0.008 * t - (t > 0.93 ? (t - 0.93) * 1.1 : 0) }
            part(&l, Part(slice: 3, uvScale: 1.3, rough: 1, fixed: SIMD3<Float>(0.9, 0.9, 0.9), useSide: 0.55, rimK: 0.5)) {
                mb.sweep(path: gp, closed: false, ry: gr, rz: gr.map { $0 * 0.85 }, seg: 10, uScale: 1.8)
            }
            all.append(l)
        }

        var ball: [Part] = []
        part(&ball, Part(slice: 8, uvScale: 1, rough: 1, nstr: 1, useSide: 0.65, rimK: 0.5, glowK: 1)) { mb.sphere(lon: 48, lat: 28) }
        return (all, ball)
    }

    /// `Uniforms` du nuanceur (336 o, alignement 16) doit coller à `GPUUniforms`,
    /// et `Part` (128 o) à `PartConst`. Sinon les constantes glissent dans le tampon.
    static func uniformLayoutMatchesRenderer() -> Bool {
        guard MemoryLayout<GPUUniforms>.stride == 400, MemoryLayout<GPUUniforms>.alignment == 16 else { return false }
        guard MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.viewProj) == 0,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.camera) == 64,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.light) == 80,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.params) == 96,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.lightColor) == 112,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.fog) == 128,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.bgTop) == 144,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.bgBottom) == 160,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.accent) == 176,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.accent2) == 192,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.screen) == 208,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.invViewProj) == 224,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.cc0) == 288,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.ballPos) == 304,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.ballRgb) == 320,
              MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.lightViewProj) == 336
        else { return false }
        guard MemoryLayout<PartConst>.stride == 128, MemoryLayout<PartConst>.alignment == 16 else { return false }
        guard MemoryLayout<PartConst>.offset(of: \PartConst.model) == 0,
              MemoryLayout<PartConst>.offset(of: \PartConst.tint) == 64,
              MemoryLayout<PartConst>.offset(of: \PartConst.mat) == 80,
              MemoryLayout<PartConst>.offset(of: \PartConst.fx) == 96,
              MemoryLayout<PartConst>.offset(of: \PartConst.rim) == 112
        else { return false }
        return true
    }

    // MARK: init

    init?(device: MTLDevice, queue: MTLCommandQueue) {
        guard RacketKit.uniformLayoutMatchesRenderer() else {
            fputs("Raquettes : Uniforms et GPUUniforms divergent (lumière / brouillard décalés).\n", stderr)
            return nil
        }
        guard let tex = ProcTex.build(device: device, queue: queue) else { return nil }
        albedo = tex.albedo
        normal = tex.normal
        texMs = tex.ms
        let mb = MB()
        let (m, b) = RacketKit.buildModels(mb)
        models = m
        ballParts = b
        guard let vb = device.makeBuffer(bytes: mb.verts, length: mb.verts.count * 4, options: .storageModeShared),
              let ib = device.makeBuffer(bytes: mb.idx, length: mb.idx.count * 4, options: .storageModeShared) else { return nil }
        vbuf = vb
        ibuf = ib

        let lib: MTLLibrary
        do { lib = try MetalPack.library(device: device, source: racketShaderSrc, needs: ["racketVS", "racketPS", "racketShadowVS"], options: nil) } catch {
            fputs("Shader raquettes : \(error)\n", stderr)
            return nil
        }
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3; vd.attributes[0].offset = 0; vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3; vd.attributes[1].offset = 12; vd.attributes[1].bufferIndex = 0
        vd.attributes[2].format = .float2; vd.attributes[2].offset = 24; vd.attributes[2].bufferIndex = 0
        vd.attributes[3].format = .float4; vd.attributes[3].offset = 32; vd.attributes[3].bufferIndex = 0
        vd.layouts[0].stride = 48
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = lib.makeFunction(name: "racketVS")
        d.fragmentFunction = lib.makeFunction(name: "racketPS")
        d.vertexDescriptor = vd
        RenderTarget.apply(d)
        do { pipeline = try device.makeRenderPipelineState(descriptor: d) } catch {
            fputs("Pipeline raquettes : \(error)\n", stderr)
            return nil
        }
        if GfxProfile.current.level == Int(PG_GFX_HARD), let shadowVS = lib.makeFunction(name: "racketShadowVS") {
            let sd = MTLRenderPipelineDescriptor()
            sd.vertexFunction = shadowVS
            sd.vertexDescriptor = vd
            sd.depthAttachmentPixelFormat = .depth32Float
            shadowPipeline = try? device.makeRenderPipelineState(descriptor: sd)
        }
    }

    /// Passe depth-only : la même géométrie, projetée par lightViewProj.
    func drawShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer, parts: [Part], model: float4x4) {
        guard let shadowPipeline else { return }
        enc.setRenderPipelineState(shadowPipeline)
        enc.setVertexBuffer(vbuf, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        for p in parts {
            var pc = PartConst(model: model,
                               tint: SIMD4<Float>(1, 1, 1, 1),
                               mat: SIMD4<Float>(p.slice, p.uvScale, p.rough, p.metal),
                               fx: SIMD4<Float>(0, p.nstr, p.twoSided, p.alphaCut),
                               rim: SIMD4<Float>(0, 0, 0, 0))
            enc.setVertexBytes(&pc, length: MemoryLayout<PartConst>.stride, index: 3)
            enc.drawIndexedPrimitives(type: .triangle, indexCount: p.count, indexType: .uint32,
                                      indexBuffer: ibuf, indexBufferOffset: p.first * 4)
        }
    }

    /* Dessine une liste de pièces avec la matrice modèle donnée. */
    func draw(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer, parts: [Part], model: float4x4,
              side: SIMD3<Float>, flash: Float, glow: Float = 0,
              shadowMap: MTLTexture? = nil, shadowSampler: MTLSamplerState? = nil,
              envMap: MTLTexture? = nil) {
        enc.setRenderPipelineState(pipeline)
        enc.setVertexBuffer(vbuf, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
        enc.setFragmentTexture(albedo, index: 0)
        enc.setFragmentTexture(normal, index: 1)
        if let envMap {
            enc.setFragmentTexture(envMap, index: 5)
        }
        if let shadowMap, let shadowSampler {
            enc.setFragmentTexture(shadowMap, index: 6)
            enc.setFragmentSamplerState(shadowSampler, index: 1)
        }
        for p in parts {
            let tint = p.fixed + (side - p.fixed) * p.useSide
            var pc = PartConst(model: model,
                               tint: SIMD4<Float>(tint, 1),
                               mat: SIMD4<Float>(p.slice, p.uvScale, p.rough, p.metal),
                               fx: SIMD4<Float>(flash * 0.8 + glow * p.glowK, p.nstr, p.twoSided, p.alphaCut),
                               rim: SIMD4<Float>(side, p.rimK))
            enc.setVertexBytes(&pc, length: MemoryLayout<PartConst>.stride, index: 3)
            enc.setFragmentBytes(&pc, length: MemoryLayout<PartConst>.stride, index: 3)
            enc.drawIndexedPrimitives(type: .triangle, indexCount: p.count, indexType: .uint32,
                                      indexBuffer: ibuf, indexBufferOffset: p.first * 4)
        }
    }
}
