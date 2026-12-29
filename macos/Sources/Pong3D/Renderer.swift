import CPong3D
import CoreGraphics
import CoreText
import Foundation
import Metal
import MetalKit
import simd

// v2 (intégration, Master-Bait) : matériaux + brouillard + ambiance hémisphérique,
// lueurs additives, balle sphérique avec traînée, particules, décor propre à
// chaque monde (pulsé sur le tempo de la musique), polices OFL (Audiowide, Exo 2)
// rendues par CoreText dans un atlas, HUD et menus à pages.

private let shaderSrc = """
#include <metal_stdlib>
using namespace metal;

constexpr sampler cc0Repeat(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(16));
/* Latlong : wrap en U (méridien 0/1), clamp en V (pôles). Le clamp des deux axes
   cousait une ligne verticale dans le ciel d'intro et les reflets PBR. */
constexpr sampler equirectSampler(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge);
constexpr sampler equirectSampler16(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));

float2 equirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}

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
    float4 ballPos;    // xyz monde, w intensité (0 = éteint, Léger / Moyen)
    float4 ballRgb;    // rgb HDR, w = 1 seulement en Hard as Fuck
    float4x4 lightViewProj;
};
float3 bgLin(float3 c, constant Uniforms &u) {
    if (u.cc0.z > 0.5) return pow(max(c, float3(0.0)), float3(2.2));
    return c;
}
float3 satLift(float3 c, float k) {
    float y = dot(c, float3(0.2126, 0.7152, 0.0722));
    return mix(float3(y), c, k);
}
float3 ballPoint(float3 n, float3 world, float3 v, float3 base, float rough, float metal, constant Uniforms &u) {
    float intens = u.ballPos.w;
    if (intens <= 0.001) return float3(0.0);
    float3 toL = u.ballPos.xyz - world;
    float d2 = max(dot(toL, toL), 0.05);
    float3 L = toL * rsqrt(d2);
    float3 H = L + v;
    float h2 = dot(H, H);
    H = h2 > 1e-8 ? H * rsqrt(h2) : float3(0.0, 1.0, 0.0);
    float shin = mix(28.0, 150.0, saturate(1.0 - rough));
    float sp = pow(saturate(dot(n, H)), shin);
    float ndl = saturate(dot(n, L));
    return u.ballRgb.rgb * (intens / (1.0 + d2 * 0.10)) * (ndl * base + sp * mix(0.22, 2.6, metal));
}
struct Instance {
    float4x4 model;
    float4 color;
    float4 extra;      // x lueur, y rôle CC0, z foule (type*32 + motif), w matière ou texture de cheveux
};
struct VIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
};
struct VOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float4 color;
    float4 extra;
};

vertex VOut meshVS(VIn in [[stage_in]],
                   constant Uniforms &u [[buffer(1)]],
                   const device Instance *inst [[buffer(2)]],
                   uint iid [[instance_id]]) {
    Instance it = inst[iid];
    VOut o;
    float4 w = it.model * float4(in.pos, 1.0);
    o.pos = u.viewProj * w;
    o.world = w.xyz;
    o.nrm = normalize((it.model * float4(in.nrm, 0.0)).xyz);
    o.color = it.color;
    o.extra = it.extra;
    return o;
}

vertex float4 shadowVS(VIn in [[stage_in]],
                       constant Uniforms &u [[buffer(1)]],
                       const device Instance *inst [[buffer(2)]],
                       uint iid [[instance_id]]) {
    Instance it = inst[iid];
    float4 w = it.model * float4(in.pos, 1.0);
    return u.lightViewProj * w;
}

float krackheadShadow(float3 world, constant Uniforms &u,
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

float3 safeN(float3 n) {
    float l2 = dot(n, n);
    return l2 > 1e-8 ? n * rsqrt(l2) : float3(0.0, 1.0, 0.0);
}

fragment float4 litPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                      texture2d<float> envMap [[texture(5)]],
                      depth2d<float> shadowMap [[texture(6)]],
                      sampler shadowSamp [[sampler(1)]]) {
    float3 n = safeN(i.nrm);
    float3 v = safeN(u.camera.xyz - i.world);
    float3 l = safeN(u.light.xyz);
    float ndl = dot(n, l);
    float wrap = saturate(ndl * 0.62 + 0.38);
    float ndv = saturate(dot(n, v));
    float3 h = safeN(l + v);
    float ndh = saturate(dot(n, h));
    float glow = saturate(i.extra.x);
    float rough = clamp(mix(0.52, 0.16, glow), 0.08, 0.9);
    if (i.color.a < 0.95) rough = min(rough, 0.30);
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = rough + 1.0;
    kk = (kk * kk) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    /* Teintes d'instance (arenasHex, arenaPalette) : affichage. Hard as Fuck
       les linéarise une fois avant l'éclairage. Léger et Moyen gardent le sRGB. */
    float3 base = i.color.rgb;
    if (u.cc0.z > 0.5) {
        base = pow(max(base, float3(0.0)), float3(2.2));
    }
    float3 f0 = mix(float3(0.04), base, saturate(glow * 0.45));
    float fres = pow(saturate(1.0 - ndv), 5.0);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = bgLin(u.lightColor.rgb, u);
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * 0.11) * lc;
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float a = max(u.params.x, 0.34);
    /* Fond et accents d'éclairage : affichage. Hard as Fuck linéarise une fois.
       L'albédo et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = bgLin(u.bgBottom.rgb, u);
    float3 top = bgLin(u.bgTop.rgb, u);
    float3 acc = bgLin(u.accent.rgb, u);
    float3 acc2 = bgLin(u.accent2.rgb, u);
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, safeN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 diff = base * (a * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - a * 0.55) + lc * fillL);
    float3 col = diff + spec
               + rim * 0.26 * mix(base, acc, 0.42)
               + rim * 0.08 * acc2
               + base * glow * 0.62 * pulse;
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float3 refl = reflect(-v, n);
        float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(equirectSampler16, equirectUV(refl), level(lod)).rgb;
        col += env * f0 * (1.0 - rough) * (0.25 + fres * 0.35);
    }
    /* Profondeur : contact au sol et bords. Les néons (lueur) gardent leur éclat. */
    float contact = saturate(i.world.y / 1.35);
    float edge = saturate(length(i.world.xz) / 24.0);
    float shade = mix(mix(0.86, 1.0, contact), 1.0, glow);
    shade *= mix(1.0, mix(0.84, 1.0, glow), edge * edge);
    col *= shade;
    col *= krackheadShadow(i.world, u, shadowMap, shadowSamp);
    float d = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(d - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    col = mix(col, bgLin(u.fog.rgb, u), f * (1.0 - saturate(glow * 0.85)));
    if (u.ballRgb.w > 0.5) {
        col = satLift(col, 1.18);
        col += ballPoint(n, i.world, v, base, rough, 0.08, u);
    }
    return float4(max(col, float3(0.0)), i.color.a);
}

/* Foule : matière, motif, peau et cheveux (extra.z / extra.w).
   Tête : extra.w = indice de visage + 1, paramètres dans FouleFaces (tampon une fois). */
float crowdHash(float3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}
float crowdMask(float3 p, float pat) {
    if (pat < 0.5) return 1.0;
    if (pat < 1.5) return 0.72 + 0.28 * step(0.5, fract(p.y * 7.0));
    if (pat < 2.5) {
        float a = step(0.55, fract(p.y * 6.0));
        float b = step(0.55, fract(p.z * 6.0));
        return 0.62 + 0.38 * max(a, b);
    }
    if (pat < 3.5) {
        float2 c = fract(p.yz * 8.0) - 0.5;
        return 0.70 + 0.30 * smoothstep(0.22, 0.05, length(c));
    }
    if (pat < 4.5) return 0.75 + 0.25 * saturate(sin(p.y * 14.0) * sin(p.z * 14.0));
    if (pat < 5.5) {
        float d = abs(fract(p.y * 5.0) - 0.5) + abs(fract(p.z * 5.0) - 0.5);
        return 0.65 + 0.35 * step(0.55, d);
    }
    if (pat < 6.5) return 0.70 + 0.30 * sin(p.y * 9.0 + sin(p.z * 4.0));
    if (pat < 7.5) return 0.60 + 0.40 * step(0.32, abs(fract(p.y * 4.0 + p.z * 4.0) - 0.5));
    if (pat < 8.5) {
        float c = step(0.5, fract(p.y * 8.0)) * step(0.5, fract(p.z * 8.0));
        return 0.55 + 0.45 * c;
    }
    return 0.68 + 0.32 * smoothstep(0.2, 0.05, abs(fract(p.y * 6.0 + p.z * 2.0) - 0.5));
}
float crowdRough(float kind, float mat) {
    if (kind > 2.5) {
        if (mat < 1.5) return 0.32;
        if (mat < 2.5) return 0.46;
        if (mat < 3.5) return 0.58;
        if (mat < 4.5) return 0.74;
        return 0.62;
    }
    if (kind > 1.5) return 0.50;
    if (mat < 1.5) return 0.78;
    if (mat < 2.5) return 0.88;
    if (mat < 3.5) return 0.64;
    if (mat < 4.5) return 0.34;
    if (mat < 5.5) return 0.22;
    if (mat < 6.5) return 0.82;
    if (mat < 7.5) return 0.55;
    if (mat < 8.5) return 0.42;
    if (mat < 9.5) return 0.90;
    return 0.38;
}

\(FouleFaceShader.metal)
fragment float4 crowdPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                        const device FouleFaceGPU *faces [[buffer(3)]],
                        constant float4 *faceFrame [[buffer(4)]],
                        texture2d<float> envMap [[texture(5)]],
                        depth2d<float> shadowMap [[texture(6)]],
                        sampler shadowSamp [[sampler(1)]]) {
    float z = max(i.extra.z, 0.0);
    float kind = floor(z * (1.0 / 32.0));
    if (kind > 1.5 && kind < 2.5 && i.extra.w >= 1.0) {
        float4 face = fouleFaceShade(i, u, faces, faceFrame, envMap);
        face.rgb *= krackheadShadow(i.world, u, shadowMap, shadowSamp);
        return face;
    }
    float pat = z - kind * 32.0;
    float mat = i.extra.w;
    float3 n = safeN(i.nrm);
    float3 v = safeN(u.camera.xyz - i.world);
    float3 l = safeN(u.light.xyz);
    float glow = saturate(i.extra.x);
    float3 tint = i.color.rgb;
    /* Teintes de foule (tissu, peau, cheveux) : affichage. Hard as Fuck
       les linéarise une fois. Léger et Moyen gardent le sRGB. */
    if (u.cc0.z > 0.5) {
        tint = pow(max(tint, float3(0.0)), float3(2.2));
    }
    float3 base = tint;
    float roughIn = 0.55;
    if (kind > 2.5) {
        float freq = 14.0 + mat * 6.0;
        float strand = abs(fract(i.world.y * freq + sin(i.world.x * (2.0 + mat)) * 0.35) - 0.5);
        float strandZ = abs(fract(i.world.z * freq * 0.65) - 0.5);
        float m = smoothstep(0.42, 0.05, min(strand, strandZ));
        base *= 0.62 + 0.50 * m;
        if (mat > 4.5) base = mix(base, tint * 0.85, 0.65);
        roughIn = crowdRough(kind, mat);
    } else if (kind > 1.5) {
        float pore = crowdHash(floor(i.world * 70.0));
        base *= 0.94 + 0.08 * pore;
        float3 scatter = float3(0.06, 0.015, 0.01);
        if (u.cc0.z > 0.5) {
            scatter = pow(max(scatter, float3(0.0)), float3(2.2));
        }
        base += scatter * saturate(0.55 - dot(n, l));
        roughIn = 0.50;
    } else {
        float weave = crowdHash(floor(i.world * float3(40.0, 48.0, 40.0)));
        base *= crowdMask(i.world, pat) * (0.90 + 0.12 * weave);
        if (mat > 2.5 && mat < 3.5) {
            float tw = abs(fract((i.world.y + i.world.z) * 18.0) - 0.5);
            base *= 0.86 + 0.20 * smoothstep(0.25, 0.02, tw);
        }
        if (mat > 8.5 && mat < 9.5) base *= 0.75 + 0.35 * crowdHash(floor(i.world * 12.0));
        roughIn = crowdRough(kind, mat);
    }
    float ndl = dot(n, l);
    float wrap = saturate(ndl * 0.62 + 0.38);
    float ndv = saturate(dot(n, v));
    float3 h = safeN(l + v);
    float ndh = saturate(dot(n, h));
    float rough = clamp(mix(roughIn, mix(0.52, 0.16, glow), 0.25), 0.06, 0.95);
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = rough + 1.0;
    kk = (kk * kk) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    float3 f0 = mix(float3(0.04), base, saturate(glow * 0.35 + (kind > 2.5 ? 0.12 : 0.0)));
    float fres = pow(saturate(1.0 - ndv), 5.0);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = bgLin(u.lightColor.rgb, u);
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * 0.11) * lc;
    if (kind > 2.5) {
        float3 tangent = safeN(float3(0.2 * sin(mat), 1.0, 0.15));
        float th = dot(tangent, h);
        float aniso = pow(saturate(1.0 - th * th), mix(28.0, 6.0, saturate(mat / 5.0)));
        spec += base * aniso * 0.35 * lc;
    }
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float a = max(u.params.x, 0.34);
    /* Fond et accents d'éclairage : affichage. Hard as Fuck linéarise une fois.
       L'albédo et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = bgLin(u.bgBottom.rgb, u);
    float3 top = bgLin(u.bgTop.rgb, u);
    float3 acc = bgLin(u.accent.rgb, u);
    float3 acc2 = bgLin(u.accent2.rgb, u);
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, safeN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 diff = base * (a * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - a * 0.55) + lc * fillL);
    float3 col = diff + spec
               + rim * 0.26 * mix(base, acc, 0.42)
               + rim * 0.08 * acc2
               + base * glow * 0.62 * pulse;
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float3 refl = reflect(-v, n);
        float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(equirectSampler16, equirectUV(refl), level(lod)).rgb;
        col += env * f0 * (1.0 - rough) * (0.22 + fres * 0.30);
    }
    float contact = saturate(i.world.y / 1.35);
    float edge = saturate(length(i.world.xz) / 24.0);
    float shade = mix(mix(0.86, 1.0, contact), 1.0, glow);
    shade *= mix(1.0, mix(0.84, 1.0, glow), edge * edge);
    col *= shade;
    col *= krackheadShadow(i.world, u, shadowMap, shadowSamp);
    float d = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(d - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    col = mix(col, bgLin(u.fog.rgb, u), f * (1.0 - saturate(glow * 0.85)));
    if (u.ballRgb.w > 0.5) {
        col = satLift(col, 1.48);
        col += ballPoint(n, i.world, v, base, rough, kind > 2.5 ? 0.25 : 0.04, u);
    }
    return float4(max(col, float3(0.0)), i.color.a);
}

fragment float4 glowPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float3 n = safeN(i.nrm);
    float3 v = safeN(u.camera.xyz - i.world);
    float ndv = saturate(abs(dot(n, v)));
    float core = pow(ndv, 2.05);
    float rim = pow(saturate(1.0 - ndv), 2.1) * saturate(i.extra.x) * 0.65;
    return float4(i.color.rgb * (core + rim) * i.color.a, 0.0);
}

struct BgOut { float4 pos [[position]]; float2 uv; };
vertex BgOut bgVS(uint id [[vertex_id]]) {
    float2 p = float2(float((id << 1) & 2), float(id & 2));
    BgOut o;
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 1.0, 1.0);
    o.uv = float2(p.x, 1.0 - p.y);
    return o;
}

static float hash21(float2 p) {
    p = fract(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
static float stars(float2 q, float k, float t, float th) {
    float2 c = floor(q * k);
    float2 f = fract(q * k) - 0.5;
    float h = hash21(c);
    if (h < th) return 0.0;
    float tw = 0.6 + 0.4 * sin(t * (1.0 + h * 3.0) + h * 40.0);
    return smoothstep(0.12, 0.0, length(f)) * tw;
}

fragment float4 bgPS(BgOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float2 uv = i.uv;
    float y = uv.y;
    float t = u.params.y;
    float beat = u.params.z;
    float asp = u.screen.z;
    float2 q = float2((uv.x - 0.5) * asp, y);
    int w = int(u.params.w + 0.5);
    /* Fond, accents et constantes néon / plage : affichage. Hard as Fuck
       linéarise chaque teinte une fois avant l'écriture. Léger et Moyen
       gardent le sRGB. Hors Espace, ce fond plein écran reste dessiné. */
    float3 bot = bgLin(u.bgBottom.rgb, u);
    float3 top = bgLin(u.bgTop.rgb, u);
    float3 col = mix(bot, top, saturate(y));
    float3 A = bgLin(u.accent.rgb, u), B = bgLin(u.accent2.rgb, u);

    if (w == 0) {
        /* Néon : soleil rayé, horizon, grille en perspective qui défile. */
        float hz = 0.42;
        float2 sc = float2(0.0, hz + 0.13);
        float r = 0.20;
        float ds = length(q - sc);
        float sun = smoothstep(r, r - 0.004, ds);
        float cut = (q.y < sc.y && fract(q.y * 38.0) < 0.38 * (sc.y - q.y) / r * 1.6) ? 0.0 : 1.0;
        col += mix(bgLin(float3(1.0, 0.85, 0.2), u), A, saturate((sc.y + r - q.y) / (2.0 * r))) * sun * cut;
        col += A * 0.35 * exp(-ds * 6.0) * (0.7 + 0.5 * beat);
        if (y < hz) {
            float dz = hz - y;
            float z = 1.0 / (dz + 0.015);
            float gx = (uv.x - 0.5) * asp * z * 0.9;
            float gz = z * 0.35 + t * 1.2;
            float lx = smoothstep(0.06, 0.0, abs(fract(gx) - 0.5) - 0.44);
            float lz = smoothstep(0.06, 0.0, abs(fract(gz) - 0.5) - 0.44);
            float fade = smoothstep(0.0, 0.25, dz);
            col = bot * 0.7 + (B * lx + A * lz) * 0.65 * fade * (0.8 + 0.6 * beat);
        }
        col += A * 0.5 * smoothstep(0.012, 0.0, abs(y - hz));
    } else if (w == 1) {
        /* Espace : trois couches d'étoiles, nébuleuse, planète. */
        float s = stars(q + float2(t * 0.004, 0), 60.0, t, 0.965) + stars(q + float2(t * 0.009, 0), 120.0, t, 0.975) * 0.7
                + stars(q, 22.0, t, 0.985) * 1.3;
        col += float3(s) * (0.9 + 0.3 * beat) * (1.0 - 0.9 * u.screen.w); /* section 04 : vieilles étoiles atténuées */
        float neb = sin(q.x * 3.1 + sin(q.y * 4.0 + t * 0.05) * 1.5) * sin(q.y * 2.3 - q.x * 1.2 + t * 0.03);
        col += mix(A, B, saturate(q.y)) * saturate(neb) * 0.18;
        float2 pc = float2(asp * 0.32, 0.22);
        float dp = length(q - pc);
        float pl = smoothstep(0.17, 0.165, dp);
        float sh = saturate(dot(normalize(float3(q - pc, 0.12)), normalize(float3(-0.6, 0.5, 0.6))));
        col = mix(col, mix(B * 0.15, B * 0.9, sh), pl);
        col += A * smoothstep(0.03, 0.0, abs(dp - 0.17)) * 0.6;
    } else if (w == 2) {
        /* Plage : coucher de soleil, mer qui scintille, nuages. */
        float hz = 0.36;
        float2 sc = float2(-asp * 0.18, hz + 0.08);
        float ds = length(q - sc);
        col = mix(bgLin(float3(1.0, 0.45, 0.35), u), top, saturate((y - hz) * 1.6));
        col = mix(col, bgLin(float3(0.35, 0.55, 0.95), u), saturate((y - 0.75) * 2.5));
        col += bgLin(float3(1.0, 0.85, 0.45), u) * smoothstep(0.13, 0.125, ds) + bgLin(float3(1.0, 0.6, 0.3), u) * exp(-ds * 4.0) * 0.5;
        float cl = sin(q.x * 6.0 + t * 0.05) * 0.5 + sin(q.x * 13.0 - t * 0.04) * 0.25;
        col = mix(col, bgLin(float3(1.0, 0.85, 0.85), u), smoothstep(0.02, 0.0, abs(y - 0.68 - cl * 0.04)) * 0.25);
        if (y < hz) {
            float d = hz - y;
            float3 sea = mix(bot, B * 0.6, saturate(d * 2.0));
            float wave = sin(20.8 / (d + 0.08) + t * 1.5 + sin(uv.x * 30.0) * 0.8);
            float glint = smoothstep(0.85, 1.0, wave) * exp(-abs(q.x - sc.x) * 3.0) * (0.6 + 0.6 * beat);
            col = sea + bgLin(float3(1.0, 0.85, 0.55), u) * glint;
        }
    } else if (w == 3) {
        /* Rétro arcade : pixels, étoiles carrées, damier, lignes de balayage. */
        float2 px = floor(float2(uv.x * 100.0 * asp, y * 100.0));
        float h = hash21(px);
        col = float3(0.0);
        if (h > 0.985) col += float3(1.0) * (0.5 + 0.5 * step(0.5, fract(t * (0.5 + h) + h * 9.0))) * (1.0 - 0.85 * u.screen.w);
        if (y < 0.30) {
            float dd = 0.31 - y + 0.02;
            float2 g = floor(float2((uv.x - 0.5) * asp / dd * 2.0, 1.0 / dd + t * 3.0));
            float ch = fmod(abs(g.x + g.y), 2.0);
            col = mix(A * 0.25, B * 0.15, ch) * smoothstep(0.0, 0.2, 0.30 - y);
        }
        col += A * 0.35 * step(abs(y - 0.30), 0.003);
        float fr = step(min(min(uv.x, 1.0 - uv.x), min(y, 1.0 - y)), 0.012);
        col = mix(col, B * (0.6 + 0.4 * beat), fr);
        col *= 0.82 + 0.18 * sin(i.pos.y * 3.14159);
    } else {
        /* Disco : rayons tournants, projecteurs, plancher qui s'allume au tempo. */
        float2 o = q - float2(0.0, 1.05);
        float ang = atan2(o.x, -o.y);
        float rays = smoothstep(0.35, 0.5, abs(fract(ang * 2.2 + t * 0.08) - 0.5) * 2.0);
        col += mix(A, B, fract(ang * 0.5 + 0.5)) * rays * 0.16 * (0.6 + 0.8 * beat);
        for (int k = 0; k < 5; k++) {
            float fk = float(k);
            float2 c = float2(sin(t * (0.3 + fk * 0.07) + fk * 2.0) * asp * 0.4, 0.55 + 0.3 * sin(t * 0.21 + fk));
            float3 sc = (k % 2 == 0) ? A : B;
            col += sc * smoothstep(0.12, 0.0, length(q - c)) * 0.35;
        }
        if (y < 0.28) {
            float dd = 0.30 - y + 0.05;
            float2 g = floor(float2((uv.x - 0.5) * asp * 1.6 / dd, y * 6.0 / dd));
            float h = hash21(g + floor(t * 2.0));
            float on = step(0.55, h);
            col = mix(col * 0.4, mix(A, B, h), on * (0.35 + 0.5 * beat) * smoothstep(0.0, 0.1, 0.28 - y));
        }
    }
    float2 vq = uv - 0.5;
    col *= 1.0 - dot(vq, vq) * 0.9;
    return float4(col, 1.0);
}

struct UIIn {
    float2 pos [[attribute(0)]];
    float2 uv  [[attribute(1)]];
    float4 col [[attribute(2)]];
};
struct UIOut { float4 pos [[position]]; float2 uv; float4 col; };
vertex UIOut uiVS(UIIn i [[stage_in]], constant float2 &screen [[buffer(1)]]) {
    UIOut o;
    float2 ndc;
    ndc.x = (i.pos.x / screen.x) * 2.0 - 1.0;
    ndc.y = 1.0 - (i.pos.y / screen.y) * 2.0;
    o.pos = float4(ndc, 0, 1);
    o.uv = i.uv;
    o.col = i.col;
    return o;
}
fragment float4 uiPS(UIOut i [[stage_in]], texture2d<float> font [[texture(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float a = i.uv.x < -0.5 ? 1.0 : font.sample(s, i.uv).r;
    return float4(i.col.rgb, i.col.a * a);
}

/* Intro : photo d'arène teintée par la palette. Le motif procédural reste le repli (bgPS). */
fragment float4 introSkyPS(BgOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                           texture2d<float> envMap [[texture(0)]]) {
    float2 uv = i.uv;
    float2 ndc = float2(uv.x * 2.0 - 1.0, uv.y * 2.0 - 1.0);
    float4 worldH = u.invViewProj * float4(ndc, 1.0, 1.0);
    float3 dir = safeN(worldH.xyz / max(worldH.w, 1e-5) - u.camera.xyz);
    float3 env = u.cc0.z > 0.5
        ? envMap.sample(equirectSampler16, equirectUV(dir)).rgb
        : envMap.sample(equirectSampler, equirectUV(dir)).rgb;
    float luma = max(dot(env, float3(0.2126, 0.7152, 0.0722)), 0.05);
    float3 rel = clamp(env / luma, 0.25, 2.4);
    /* Palette d'intro : affichage. Hard as Fuck linéarise ces uniformes
       une fois avant le mix. Le HDRI Hard est déjà linéaire. Léger et
       Moyen gardent le sRGB. */
    float3 bot = bgLin(u.bgBottom.rgb, u);
    float3 top = bgLin(u.bgTop.rgb, u);
    float3 acc = bgLin(u.accent.rgb, u);
    float3 acc2 = bgLin(u.accent2.rgb, u);
    float3 grade = mix(bot, top, saturate(uv.y));
    float3 tinted = grade * rel;
    tinted = mix(tinted, tinted * 0.65 + acc * 0.22 + acc2 * 0.13, 0.28);
    float3 col = mix(grade, tinted, 0.78);
    float2 vq = uv - 0.5;
    col *= 1.0 - dot(vq, vq) * 0.45;
    return float4(max(col, float3(0.0)), 1.0);
}

/* Projection par plan : coordonnées et dérivées calculées une fois par pixel, hors branche (échantillonnage par gradient).
   Face quasi axiale (poids dominant > 0,9) : un seul plan, 1 lecture par texture au lieu de 3. */
struct Tp {
    float2 uv[3];
    float2 dx[3];
    float2 dy[3];
    float3 w;
    int mode;   // 0 triplanaire, 1 plan YZ (x), 2 plan XZ (y), 3 plan XY (z)
};
Tp makeTp(float3 p, float3 w, float sc) {
    Tp t;
    t.uv[0] = p.zy * sc; t.uv[1] = p.xz * sc; t.uv[2] = p.xy * sc;
    for (int k = 0; k < 3; k++) { t.dx[k] = dfdx(t.uv[k]); t.dy[k] = dfdy(t.uv[k]); }
    t.w = w;
    t.mode = w.x > 0.9 ? 1 : (w.y > 0.9 ? 2 : (w.z > 0.9 ? 3 : 0));
    return t;
}
/* Échantillonneur lié par le Renderer : anisotropie 4× / 8× / 16× selon le palier Graphismes. */
float3 tpSample(texture2d<float> tex, sampler cc0Repeat, Tp t) {
    if (t.mode == 1) return tex.sample(cc0Repeat, t.uv[0], gradient2d(t.dx[0], t.dy[0])).rgb;
    if (t.mode == 2) return tex.sample(cc0Repeat, t.uv[1], gradient2d(t.dx[1], t.dy[1])).rgb;
    if (t.mode == 3) return tex.sample(cc0Repeat, t.uv[2], gradient2d(t.dx[2], t.dy[2])).rgb;
    float3 x = tex.sample(cc0Repeat, t.uv[0], gradient2d(t.dx[0], t.dy[0])).rgb;
    float3 y = tex.sample(cc0Repeat, t.uv[1], gradient2d(t.dx[1], t.dy[1])).rgb;
    float3 z = tex.sample(cc0Repeat, t.uv[2], gradient2d(t.dx[2], t.dy[2])).rgb;
    return x * t.w.x + y * t.w.y + z * t.w.z;
}
/* Normale « whiteout » : la normale tangente de chaque plan est ramenée dans le repère monde de ce plan, puis mélangée. */
float3 tpNormal(texture2d<float> tex, sampler cc0Repeat, Tp t, float3 ng, float strength) {
    float3 nx = float3(0.0), ny = float3(0.0), nz = float3(0.0);
    bool useX = t.mode == 0 || t.mode == 1, useY = t.mode == 0 || t.mode == 2, useZ = t.mode == 0 || t.mode == 3;
    if (useX) {
        float3 tn = tex.sample(cc0Repeat, t.uv[0], gradient2d(t.dx[0], t.dy[0])).rgb * 2.0 - 1.0;
        float3 b = float3(tn.xy * strength + ng.zy, abs(tn.z) * ng.x);
        nx = b.zyx;
    }
    if (useY) {
        float3 tn = tex.sample(cc0Repeat, t.uv[1], gradient2d(t.dx[1], t.dy[1])).rgb * 2.0 - 1.0;
        float3 b = float3(tn.xy * strength + ng.xz, abs(tn.z) * ng.y);
        ny = b.xzy;
    }
    if (useZ) {
        float3 tn = tex.sample(cc0Repeat, t.uv[2], gradient2d(t.dx[2], t.dy[2])).rgb * 2.0 - 1.0;
        nz = float3(tn.xy * strength + ng.xy, abs(tn.z) * ng.z);
    }
    float3 w = t.mode == 0 ? t.w : float3(t.mode == 1 ? 1.0 : 0.0, t.mode == 2 ? 1.0 : 0.0, t.mode == 3 ? 1.0 : 0.0);
    return safeN(nx * w.x + ny * w.y + nz * w.z);
}

/* Sol, métal ou verre : la couleur d'instance (palette du kit, accent) reste la teinte.
   La texture ne fait que moduler. extra.y = rôle (1 sol, 2 métal, 3 verre), extra.w = gain du reflet. */
fragment float4 pbrPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                      texture2d<float> albedoT [[texture(0)]],
                      texture2d<float> normalT [[texture(1)]],
                      texture2d<float> roughT [[texture(2)]],
                      texture2d<float> aoT [[texture(3)]],
                      texture2d<float> metalT [[texture(4)]],
                      texture2d<float> envMap [[texture(5)]],
                      depth2d<float> shadowMap [[texture(6)]],
                      sampler cc0Repeat [[sampler(0)]],
                      sampler shadowSamp [[sampler(1)]]) {
    float role = i.extra.y;
    float glow = saturate(i.extra.x);
    float sc = (role > 2.5) ? 0.12 : ((role > 1.5) ? 3.5 : 0.20);
    float3 nGeom = safeN(i.nrm);
    float3 axisW = abs(nGeom);
    axisW = axisW / max(axisW.x + axisW.y + axisW.z, 1e-4);
    Tp tp = makeTp(i.world, axisW, sc);
    /* Albédo sRGB : le GPU le décode en linéaire. Léger et Moyen le ramènent en affichage
       (le nuanceur y travaille en sRGB). Hard as Fuck (cc0.z) garde le linéaire :
       la cible rgba16Float est lue comme telle par gradePS. */
    float3 albLin = max(tpSample(albedoT, cc0Repeat, tp), float3(1e-4));
    float3 alb = u.cc0.z > 0.5 ? albLin : pow(albLin, float3(1.0 / 2.2));
    float3 n = tpNormal(normalT, cc0Repeat, tp, nGeom, 0.35);
    float roughS = dot(tpSample(roughT, cc0Repeat, tp), float3(0.3333));
    float ao = clamp(dot(tpSample(aoT, cc0Repeat, tp), float3(0.3333)), 0.0, 1.0);
    float metalness = clamp(dot(tpSample(metalT, cc0Repeat, tp), float3(0.3333)), 0.0, 1.0);
    float luma = max(dot(alb, float3(0.2126, 0.7152, 0.0722)), 0.05);
    float3 rel = clamp(alb / luma, 0.30, 2.2);
    float3 tint = i.color.rgb;
    /* Même source d'affichage que litPS. L'albédo Hard est déjà linéaire : on ne le repasse pas. */
    if (u.cc0.z > 0.5) {
        tint = pow(max(tint, float3(0.0)), float3(2.2));
    }
    float3 base = tint;
    if (role > 2.5) {
        base = mix(tint, tint * rel, 0.40);
        metalness = max(metalness, 0.65);
        roughS = min(roughS, 0.35);
    } else if (role > 1.5) {
        base = tint * mix(float3(1.0), rel, 0.70);
        base *= mix(1.0, ao, 0.45);
        metalness = max(metalness, 0.55);
    } else {
        base = tint * mix(float3(1.0), rel, 0.55);
        base *= mix(1.0, ao, 0.60);
        metalness *= 0.15;
    }
    float3 v = safeN(u.camera.xyz - i.world);
    float3 l = safeN(u.light.xyz);
    float ndl = dot(n, l);
    float wrap = saturate(ndl * 0.62 + 0.38);
    float ndv = saturate(dot(n, v));
    float3 h = safeN(l + v);
    float ndh = saturate(dot(n, h));
    float rough = clamp(mix(roughS, mix(0.52, 0.16, glow), 0.25), 0.05, 0.95);
    if (i.color.a < 0.95 && role > 2.5) rough = min(rough, 0.30);
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = rough + 1.0;
    kk = (kk * kk) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    float3 f0 = mix(float3(0.04), base, metalness);
    float fres = pow(saturate(1.0 - ndv), 5.0);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = bgLin(u.lightColor.rgb, u);
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * 0.11) * lc;
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float amb = max(u.params.x, 0.34);
    /* Fond et accents d'éclairage : affichage. Hard as Fuck linéarise une fois.
       L'albédo et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = bgLin(u.bgBottom.rgb, u);
    float3 top = bgLin(u.bgTop.rgb, u);
    float3 acc = bgLin(u.accent.rgb, u);
    float3 acc2 = bgLin(u.accent2.rgb, u);
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, safeN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 diff = base * (amb * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - amb * 0.55) + lc * fillL);
    float3 col = diff + spec
               + rim * 0.26 * mix(base, acc, 0.42)
               + rim * 0.08 * acc2
               + base * glow * 0.62 * pulse;
    float3 refl = reflect(-v, n);
    float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
    float3 env = u.cc0.z > 0.5
        ? envMap.sample(equirectSampler16, equirectUV(refl), level(lod)).rgb
        : envMap.sample(equirectSampler, equirectUV(refl), level(lod)).rgb;
    col += env * f0 * (1.0 - rough) * i.extra.w * u.cc0.x;
    float contact = saturate(i.world.y / 1.35);
    float edge = saturate(length(i.world.xz) / 24.0);
    float shade = mix(mix(0.86, 1.0, contact), 1.0, glow);
    shade *= mix(1.0, mix(0.84, 1.0, glow), edge * edge);
    col *= shade;
    col *= krackheadShadow(i.world, u, shadowMap, shadowSamp);
    float dist = length(u.camera.xyz - i.world);
    float fogA = saturate(1.0 - exp(-u.fog.w * max(dist - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    col = mix(col, bgLin(u.fog.rgb, u), fogA * (1.0 - saturate(glow * 0.85)));
    if (u.ballRgb.w > 0.5) {
        float varnish = role > 2.5 ? 0.92 : (role > 1.5 ? 0.82 : 0.38);
        float sharp = role < 1.5 ? min(rough, 0.16) : rough;
        col = satLift(col, role > 1.5 ? 1.2 : 1.28);
        col += ballPoint(n, i.world, v, base, sharp, varnish, u);
    }
    return float4(max(col, float3(0.0)), i.color.a);
}

/* Lueurs, traînée, particules, visée : un quad (6 sommets) à la place de la sphère UV 16×24
   (2304 sommets). Ruban si l'instance est très allongée (segment), sinon pastille face caméra.
   Le maillage sphère a un rayon 0,5 : le demi-axe visuel est donc 0,5 × l'échelle. */
struct GlowOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
    float glow;
    float ribbon;
};
vertex GlowOut glowQuadVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                          constant Uniforms &u [[buffer(1)]],
                          const device Instance *inst [[buffer(2)]]) {
    Instance it = inst[iid];
    float3 c0 = it.model[0].xyz;
    float3 c1 = it.model[1].xyz;
    float3 c2 = it.model[2].xyz;
    float3 pos = it.model[3].xyz;
    float sx = length(c0), sy = length(c1), sz = length(c2);
    float3 ax = sx > 1e-5 ? c0 / sx : float3(1.0, 0.0, 0.0);
    float3 ay = sy > 1e-5 ? c1 / sy : float3(0.0, 1.0, 0.0);
    float3 az = sz > 1e-5 ? c2 / sz : float3(0.0, 0.0, 1.0);
    float mx = max(sx, max(sy, sz));
    float mn = min(sx, min(sy, sz));
    bool ribbon = mn > 1e-5 && (mx / mn) > 3.5;
    float3 toCam = u.camera.xyz - pos;
    float3 right, up;
    if (ribbon) {
        int axis = 2;
        float al = sz;
        float width = max(sx, sy);
        if (sx >= sy && sx >= sz) { axis = 0; al = sx; width = max(sy, sz); }
        else if (sy >= sx && sy >= sz) { axis = 1; al = sy; width = max(sx, sz); }
        float3 dir = axis == 0 ? ax : (axis == 1 ? ay : az);
        float3 side = cross(dir, toCam);
        float sl = length(side);
        if (sl < 1e-4) { side = cross(dir, float3(0.0, 1.0, 0.0)); sl = length(side); }
        side = sl > 1e-4 ? side / sl : float3(1.0, 0.0, 0.0);
        right = side * (width * 0.5);
        up = dir * (al * 0.5);
    } else {
        float fl = length(toCam);
        float3 fwd = fl > 1e-4 ? toCam / fl : float3(0.0, 0.0, 1.0);
        float3 worldUp = abs(fwd.y) > 0.95 ? float3(1.0, 0.0, 0.0) : float3(0.0, 1.0, 0.0);
        right = normalize(cross(worldUp, fwd));
        up = cross(fwd, right);
        float s = mx * 0.5;
        right *= s;
        up *= s;
    }
    const float2 C[6] = { float2(-1.0, -1.0), float2(1.0, -1.0), float2(1.0, 1.0),
                          float2(-1.0, -1.0), float2(1.0, 1.0), float2(-1.0, 1.0) };
    float2 k = C[vid];
    GlowOut o;
    o.pos = u.viewProj * float4(pos + right * k.x + up * k.y, 1.0);
    o.uv = k;
    o.color = it.color;
    o.glow = it.extra.x;
    o.ribbon = ribbon ? 1.0 : 0.0;
    return o;
}
fragment float4 glowQuadPS(GlowOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float a;
    if (i.ribbon > 0.5) {
        float across = exp(-i.uv.x * i.uv.x * 3.2);
        float along = smoothstep(1.05, 0.62, abs(i.uv.y));
        a = across * along;
    } else {
        float r = length(i.uv);
        float core = exp(-r * r * 2.4);
        float rim = pow(saturate(1.0 - r), 1.8);
        a = (r > 1.0) ? 0.0 : (core * 0.9 + rim * 0.25);
    }
    float g = saturate(i.glow);
    /* Teintes de lueur (accents, raquettes, faisceaux, particules) : affichage.
       Hard as Fuck linéarise une fois avant l'écriture additive. L'alpha reste.
       Léger et Moyen gardent le sRGB. */
    float3 tint = bgLin(i.color.rgb, u);
    float3 col = tint * a * i.color.a * (0.75 + 0.55 * g);
    return float4(col, 0.0);
}
"""

/// Translation / rotation / échelle sans allocation tas : `pg_mat4_trs` écrit 16 flottants colonne par colonne, comme `float4x4`.
@inline(__always)
func trsMatrix(_ x: Float, _ y: Float, _ z: Float, _ rx: Float, _ ry: Float, _ rz: Float,
               _ sx: Float, _ sy: Float, _ sz: Float) -> float4x4 {
    var m = float4x4()
    withUnsafeMutablePointer(to: &m) {
        $0.withMemoryRebound(to: Float.self, capacity: 16) { pg_mat4_trs($0, x, y, z, rx, ry, rz, sx, sy, sz) }
    }
    return m
}

func mat4(_ m: [Float]) -> float4x4 {
    return float4x4(
        SIMD4<Float>(m[0], m[1], m[2], m[3]),
        SIMD4<Float>(m[4], m[5], m[6], m[7]),
        SIMD4<Float>(m[8], m[9], m[10], m[11]),
        SIMD4<Float>(m[12], m[13], m[14], m[15])
    )
}

struct GPUUniforms {
    var viewProj: float4x4
    var camera: SIMD4<Float>
    var light: SIMD4<Float>
    var params: SIMD4<Float>
    var lightColor: SIMD4<Float>
    var fog: SIMD4<Float>
    var bgTop: SIMD4<Float>
    var bgBottom: SIMD4<Float>
    var accent: SIMD4<Float>
    var accent2: SIMD4<Float>
    var screen: SIMD4<Float>
    var invViewProj: float4x4
    var cc0: SIMD4<Float>
    var ballPos: SIMD4<Float>
    var ballRgb: SIMD4<Float>
    var lightViewProj: float4x4
}

struct GPUInstance {
    var model: float4x4
    var color: SIMD4<Float>
    var extra: SIMD4<Float>
}

struct UIVert {
    var pos: SIMD2<Float>
    var uv: SIMD2<Float>
    var col: SIMD4<Float>
}

/// Petits effets visuels pilotés par le client (valeurs 0...1 qui retombent à 0).
struct FeedbackFX {
    var flash: Float = 0
    var color = SIMD3<Float>(1, 1, 1)
    var padL: Float = 0
    var padR: Float = 0
    var ball: Float = 0
    var beat: Float = 0
    var dt: Float = 0
}

private struct Particle {
    var pos: SIMD3<Float>
    var vel: SIMD3<Float>
    var life: Float
    var maxLife: Float
    var color: SIMD3<Float>
    var size: Float
    var kind: Int   /* 0 étincelle, 1 fumée, 2 feu, 3 énergie */
}

// MARK: - Polices (CoreText -> atlas)

private struct Glyph {
    var u0: Float, v0: Float, u1: Float, v1: Float
    var w: Float, h: Float, bx: Float, top: Float, adv: Float
}

enum FontKind: Int { case title = 0, body = 1 }

@MainActor
private final class FontAtlas {
    static let px: CGFloat = 64
    let texture: MTLTexture
    var glyphs: [[UInt32: Glyph]] = [[:], [:]]
    var ascent: [Float] = [48, 48]
    var loadedNames: [String] = ["", ""]

    static func fontDirs() -> [URL] {
        var dirs: [URL] = []
        if let r = Bundle.main.resourceURL { dirs.append(r.appendingPathComponent("fonts")) }
        let exe = URL(fileURLWithPath: CommandLine.arguments.first ?? ".").deletingLastPathComponent()
        dirs.append(exe.appendingPathComponent("../../assets/fonts"))
        dirs.append(URL(fileURLWithPath: FileManager.default.currentDirectoryPath).appendingPathComponent("assets/fonts"))
        return dirs
    }

    static func load(_ file: String, fallback: String, weight: Int?) -> (CTFont, String) {
        for d in fontDirs() {
            let url = d.appendingPathComponent(file)
            guard FileManager.default.fileExists(atPath: url.path),
                  let descs = CTFontManagerCreateFontDescriptorsFromURL(url as CFURL) as? [CTFontDescriptor],
                  var desc = descs.first else { continue }
            if let weight {
                /* Axe de graisse « wght » de la police variable. */
                let tag = NSNumber(value: 0x7767_6874 as UInt32)
                desc = CTFontDescriptorCreateCopyWithVariation(desc, tag, CGFloat(weight))
            }
            return (CTFontCreateWithFontDescriptor(desc, px, nil), file)
        }
        return (CTFontCreateWithName(fallback as CFString, px, nil), fallback)
    }

    init?(device: MTLDevice) {
        let W = 2048, H = 2048
        let (title, tn) = FontAtlas.load("Audiowide-Regular.ttf", fallback: "Avenir Next Heavy", weight: nil)
        let (body, bn) = FontAtlas.load("Exo2.ttf", fallback: "Avenir Next Demi Bold", weight: 600)
        loadedNames = [tn, bn]
        guard let ctx = CGContext(data: nil, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        ctx.setFillColor(gray: 0, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: W, height: H))
        ctx.setFillColor(gray: 1, alpha: 1)
        ctx.setShouldAntialias(true)
        var chars: [UInt32] = Array(32...126)
        let extra = "àâäáçéèêëíîïñóôöùûüúÿœæÀÂÄÁÇÉÈÊËÍÎÏÑÓÔÖÙÛÜÚŸŒÆ«»’‘“”–—…·×←→↑↓•‹›%°"
        chars += extra.unicodeScalars.map { $0.value }
        let pad = 3
        var mx = 0, my = 0, rowH = 0
        for (fi, font) in [title, body].enumerated() {
            ascent[fi] = Float(CTFontGetAscent(font))
            for cp in chars {
                guard cp <= 0xFFFF else { continue }
                var uc = UniChar(cp)
                var g: CGGlyph = 0
                /* Glyphe absent de la police du jeu (ex. flèches ← → ↑ ↓) : police système de repli,
                 * au lieu du '?' qu'affichait pg_glyph_fold (bug du menu Contrôles). */
                var font = font
                if !CTFontGetGlyphsForCharacters(font, &uc, &g, 1) || g == 0 {
                    guard let us = Unicode.Scalar(cp) else { continue }
                    let fb = CTFontCreateForString(font, String(Character(us)) as CFString, CFRange(location: 0, length: 1))
                    g = 0
                    if !CTFontGetGlyphsForCharacters(fb, &uc, &g, 1) || g == 0 { continue }
                    font = fb
                }
                var rect = CGRect.zero
                CTFontGetBoundingRectsForGlyphs(font, .horizontal, &g, &rect, 1)
                var adv = CGSize.zero
                CTFontGetAdvancesForGlyphs(font, .horizontal, &g, &adv, 1)
                if rect.width < 0.5 || rect.height < 0.5 {
                    glyphs[fi][cp] = Glyph(u0: 0, v0: 0, u1: 0, v1: 0, w: 0, h: 0, bx: 0, top: 0, adv: Float(adv.width))
                    continue
                }
                let cw = Int(ceil(rect.width)) + pad * 2
                let ch = Int(ceil(rect.height)) + pad * 2
                if mx + cw > W { mx = 0; my += rowH; rowH = 0 }
                if my + ch > H { break }
                let baseline = CGFloat(H - my - pad) - rect.maxY
                var pos = CGPoint(x: CGFloat(mx + pad) - rect.minX, y: baseline)
                CTFontDrawGlyphs(font, &g, &pos, 1, ctx)
                glyphs[fi][cp] = Glyph(
                    u0: Float(mx) / Float(W), v0: Float(my) / Float(H),
                    u1: Float(mx + cw) / Float(W), v1: Float(my + ch) / Float(H),
                    w: Float(cw), h: Float(ch), bx: Float(rect.minX) - Float(pad), top: Float(rect.maxY) + Float(pad),
                    adv: Float(adv.width))
                mx += cw
                rowH = max(rowH, ch)
            }
            mx = 0; my += rowH; rowH = 0
        }
        guard let data = ctx.data else { return nil }
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: W, height: H, mipmapped: false)
        desc.usage = [.shaderRead]
        desc.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: desc) else { return nil }
        tex.replace(region: MTLRegionMake2D(0, 0, W, H), mipmapLevel: 0, withBytes: data, bytesPerRow: W)
        texture = tex
    }

    func glyph(_ cp: UInt32, _ f: Int) -> Glyph? {
        if let g = glyphs[f][cp] { return g }
        if let g = glyphs[1 - f][cp] { return g }
        let fold = pg_glyph_fold(cp)
        if let g = glyphs[f][fold] { return g }
        return glyphs[f][63]
    }
}

// MARK: - Noms des touches (codes clavier macOS, position QWERTY)

func pgKeyName(_ code: Int) -> String {
    let names: [Int: String] = [
        0: "A", 1: "S", 2: "D", 3: "F", 4: "H", 5: "G", 6: "Z", 7: "X", 8: "C", 9: "V", 11: "B", 12: "Q", 13: "W",
        14: "E", 15: "R", 16: "Y", 17: "T", 18: "1", 19: "2", 20: "3", 21: "4", 22: "6", 23: "5", 24: "=", 25: "9",
        26: "7", 27: "-", 28: "8", 29: "0", 30: "]", 31: "O", 32: "U", 33: "[", 34: "I", 35: "P", 37: "L", 38: "J",
        39: "'", 40: "K", 41: ";", 42: "\\", 43: ",", 44: "/", 45: "N", 46: "M", 47: ".", 50: "`",
        36: "Entrée", 48: "Tab", 49: "Espace", 51: "Effacer", 53: "Échap", 76: "Entrée pavé",
        123: "Flèche ←", 124: "Flèche →", 125: "Flèche ↓", 126: "Flèche ↑", 115: "Début", 119: "Fin", 116: "Page ↑", 121: "Page ↓", 117: "Suppr",
        82: "Pavé 0", 83: "Pavé 1", 84: "Pavé 2", 85: "Pavé 3", 86: "Pavé 4", 87: "Pavé 5", 88: "Pavé 6",
        89: "Pavé 7", 91: "Pavé 8", 92: "Pavé 9", 65: "Pavé .", 67: "Pavé *", 69: "Pavé +", 75: "Pavé /", 78: "Pavé -",
        122: "F1", 120: "F2", 99: "F3", 118: "F4", 96: "F5", 97: "F6", 98: "F7", 100: "F8", 101: "F9", 109: "F10",
        103: "F11", 111: "F12",
    ]
    return names[code] ?? "Touche \(code)"
}

@MainActor
func pgActionKeys(_ game: UnsafeMutablePointer<PgGame>, _ action: Int) -> String {
    var parts: [String] = []
    for s in 0..<Int(PG_BIND_SLOTS) {
        let k = Int(pg_bind_get(game, Int32(action), Int32(s)))
        if k != Int(PG_KEYCODE_NONE) && k >= 0 { parts.append(pgKeyName(k)) }
    }
    return parts.isEmpty ? "-" : parts.joined(separator: " / ")
}

// MARK: - Rendu

@MainActor
final class MetalRenderer {
    let device: MTLDevice
    let queue: MTLCommandQueue
    let litPipeline: MTLRenderPipelineState
    let crowdPipeline: MTLRenderPipelineState
    let glowPipeline: MTLRenderPipelineState
    let bgPipeline: MTLRenderPipelineState
    let introPipeline: MTLRenderPipelineState
    let pbrPipeline: MTLRenderPipelineState
    let pbrOpaquePipeline: MTLRenderPipelineState
    let uiPipeline: MTLRenderPipelineState
    let depth: MTLDepthStencilState
    let depthRead: MTLDepthStencilState
    let depthOff: MTLDepthStencilState
    let cube: MTLBuffer
    let cubeCount: Int
    let sphere: MTLBuffer
    let sphereCount: Int
    /* Anneaux de 3 tampons : le GPU lit encore la trame N-1 pendant que le CPU écrit la trame N (voir FrameRing). */
    private let instancesRing: RingBuffer
    private let uniformsRing: RingBuffer
    private let uiVertsRing: RingBuffer
    var instances: MTLBuffer { instancesRing.current }
    var uniforms: MTLBuffer { uniformsRing.current }
    var uiVerts: MTLBuffer { uiVertsRing.current }
    private let atlas: FontAtlas
    /// Palier Graphismes figé dans les pipelines de ce renderer (format, MSAA) ; un autre palier = un autre renderer.
    let profile: GfxProfile
    /* Tampon d'instances par palier : 16 384 / 32 768 / 131 072 (12 Mo par tranche en Hard as Fuck). */
    let cap: Int
    var quality = GraphicsQuality.preset(.hardAsFuck)
    var inFlightSemaphore = FrameGate(frames: 3)
    private var frameBudget = FrameBudget()
    private var droppedFrames = 0
    private var memorylessDepth: MTLTexture?
    private var loggedDepthFallback = false
    var shadowMap: MTLTexture?
    var shadowSampler: MTLSamplerState?
    var frameEnv: MTLTexture?
    private var shadowPipeline: MTLRenderPipelineState?
    /// Instances GPU de la dernière image. Renseigné seulement si PONG3D_BENCH=1.
    var lastInstanceCount = 0
    var sections: [PongSection] = []
    var sectionsReplace: Set<String> = []
    /// Sections coupées par la commande de capture `mute` (mesure du coût GPU de chacune).
    var debugMuted: Set<String> = []
    var sectionCtx: SectionContext?
    var quit = QuitDialog()
    let fireworks = FireworksShow()
    let planet = PlanetTravel()
    let krackhead = KrackheadLogo()
    /// Nil hors de Hard as Fuck, ou si `PONG3D_SPECTACLE=0`.
    var hardSpec: HardSpectacle?
    var presentLit: MTLRenderPipelineState?
    var presentGlow: MTLRenderPipelineState?
    var presentUI: MTLRenderPipelineState?
    var titleHDR: [UIVert] = []
    var titleClock: Float = 0
    var hardFrame = false
    private var logoRing = 0
    private var introShotLogged = -1
    /// Ligne de diagnostic des 10 premières secondes. Vide ensuite.
    var introDebugLine = ""
    /// Bandeau du classement (chargé hors du fil de rendu).
    var lbStatus = ""
    var introSkipNote = ""
    weak var tournament: TournamentController?
    var bevelFrames = true
    var depthResetPipeline: MTLRenderPipelineState?
    var depthAlwaysWrite: MTLDepthStencilState?
    var rackets: RacketKit?
    var introRacketPoses: [IntroRacketPose] = []
    var castKit: CharacterKit?
    var starPipeline: MTLRenderPipelineState?
    var portraits: [Int: NSImage] = [:]
    var flagImgs: [String: NSImage] = [:]
    var loadShown: Double = 0
    let uiCap = 60000

    private var particles: [Particle] = []
    private var trail: [SIMD3<Float>] = []
    private var rng: UInt32 = 0x1234567
    var particlesOn = true
    var trailOn = true
    /* Cordage : creux visuel au point d'impact, puis retour. Âge en secondes. */
    private var stringFlex = [(SIMD2<Float>, Float)](repeating: (.zero, 10), count: 2)
    /* Liseré de plafond : 0 = repos, 1 = impact. */
    private var ceilFlash: Float = 0
    private var ballRotX: Float = 0
    private var ballRotY: Float = 0
    private var ballRotZ: Float = 0
    private var ballStripeIndex: Int = 1 /* Rouge très pétant par défaut */

    private static let ballStripeColors: [SIMD3<Float>] = [
        SIMD3(0.15, 1.00, 0.25), /* Vert fluorescent */
        SIMD3(1.00, 0.08, 0.08), /* Rouge très pétant */
        SIMD3(1.00, 0.42, 0.02), /* Orange très pétant */
        SIMD3(0.82, 0.68, 0.52), /* Brun très très clair */
        SIMD3(0.85, 0.87, 0.90), /* Gris très très clair */
        SIMD3(0.08, 0.55, 1.00), /* Bleu très pétant */
        SIMD3(1.00, 0.92, 0.06), /* Jaune très pétant */
    ]

    func cycleBallStripe() {
        ballStripeIndex = (ballStripeIndex + 1) % Self.ballStripeColors.count
    }
    private var ceilAt = SIMD2<Float>(0, 0)
    private var sawIntro = false
    private var introTrail: [SIMD3<Float>] = []
    private var introImpactBucket = -1
    /* Pour la souris : lignes du menu (pixels du drawable : x, y, l, h) et caméra de la dernière image. */
    var menuRows: [(Int, SIMD4<Float>)] = []
    var lastViewProj = matrix_identity_float4x4
    var padName = ""
    var hotRow = -1   /* ligne/bouton sous la souris (survol), posé par GameView */
    /* Transition du feuilletage d'arènes (0...1 = terminé). */
    var arenaSlideFrom = 0
    var arenaSlideTo = 0
    var arenaSlide: Float = 1
    var arenaSlideDir: Float = 1
    var arenaSlideClock: Float = 0
    /* Compte à rebours visuel aligné sur l'audio : 3, 2, 1, puis GO au lancer. */
    var serveCountWasLive = false
    var serveGoUntil: Float = -1
    /* Histoire d'arène tirée une fois par salle, pas à chaque image. */
    var storyArenaCached = Int.min
    var storyArenaLine = ""
    /* Transitions entre écrans de menu (glissement + fondu, horloge murale : indépendant du FPS). */
    static let navDuration: Double = 0.32
    var navKey = -1
    var navDepth: Float = 0
    var navT0: Double = 0
    var navDir: Float = 1
    var navOut: [UIVert] = []
    var navLastIn: [UIVert] = []
    var navHold: Double = -1   /* captures : fige la progression (0...1), -1 = libre */
    var navHeaderEnd = -1      /* fin de l'en-tête fixe (titre PONG 3D) dans ui, posé par drawMenu */
    var navLastBody: [UIVert] = []
    var navStaticHeader = false
    private var navScratch: [UIVert] = []

    init?(device: MTLDevice, profile: GfxProfile = GfxProfile.current, queue sharedQueue: MTLCommandQueue? = nil) {
        let shaderT0 = CACurrentMediaTime()
        self.device = device
        self.profile = profile
        self.cap = profile.instanceCap
        GfxProfile.current = profile
        RenderTarget.configure(profile, device: device)
        guard let queue = sharedQueue ?? device.makeCommandQueue(maxCommandBufferCount: InstanceBudget.framesInFlight) else { return nil }
        self.queue = queue
        guard let loaded = MetalShaderLibrary.load(device: device, source: shaderSrc, resourceName: "Pong3D") else {
            return nil
        }
        let lib = loaded.library

        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24

        func blended(_ d: MTLRenderPipelineDescriptor, additive: Bool) {
            RenderTarget.apply(d)
            d.colorAttachments[0].isBlendingEnabled = true
            if additive {
                d.colorAttachments[0].sourceRGBBlendFactor = .one
                d.colorAttachments[0].destinationRGBBlendFactor = .one
                d.colorAttachments[0].sourceAlphaBlendFactor = .zero
                d.colorAttachments[0].destinationAlphaBlendFactor = .one
            } else {
                d.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
                d.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
                d.colorAttachments[0].sourceAlphaBlendFactor = .one
                d.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
            }
        }

        let litDesc = MTLRenderPipelineDescriptor()
        litDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        litDesc.fragmentFunction = lib.makeFunction(name: "litPS")
        litDesc.vertexDescriptor = vd
        blended(litDesc, additive: false)

        let glowDesc = MTLRenderPipelineDescriptor()
        glowDesc.vertexFunction = lib.makeFunction(name: "glowQuadVS")
        glowDesc.fragmentFunction = lib.makeFunction(name: "glowQuadPS")
        blended(glowDesc, additive: true)

        let bgDesc = MTLRenderPipelineDescriptor()
        bgDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        bgDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        RenderTarget.apply(bgDesc)

        let introDesc = MTLRenderPipelineDescriptor()
        introDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        introDesc.fragmentFunction = lib.makeFunction(name: "introSkyPS")
        RenderTarget.apply(introDesc)

        let pbrDesc = MTLRenderPipelineDescriptor()
        pbrDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        pbrDesc.fragmentFunction = lib.makeFunction(name: "pbrPS")
        pbrDesc.vertexDescriptor = vd
        blended(pbrDesc, additive: false)
        let pbrOpaqueDesc = pbrDesc.copy() as! MTLRenderPipelineDescriptor
        pbrOpaqueDesc.colorAttachments[0].isBlendingEnabled = false

        let crowdDesc = MTLRenderPipelineDescriptor()
        crowdDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        crowdDesc.fragmentFunction = lib.makeFunction(name: "crowdPS")
        crowdDesc.vertexDescriptor = vd
        blended(crowdDesc, additive: false)

        let drDesc = MTLRenderPipelineDescriptor()
        drDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        drDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        RenderTarget.apply(drDesc)
        drDesc.colorAttachments[0].writeMask = []
        let drPipe = try? device.makeRenderPipelineState(descriptor: drDesc)
        let uiVD = MTLVertexDescriptor()
        uiVD.attributes[0].format = .float2
        uiVD.attributes[0].offset = 0
        uiVD.attributes[0].bufferIndex = 0
        uiVD.attributes[1].format = .float2
        uiVD.attributes[1].offset = 8
        uiVD.attributes[1].bufferIndex = 0
        uiVD.attributes[2].format = .float4
        uiVD.attributes[2].offset = 16
        uiVD.attributes[2].bufferIndex = 0
        uiVD.layouts[0].stride = 32
        let uiDesc = MTLRenderPipelineDescriptor()
        uiDesc.vertexFunction = lib.makeFunction(name: "uiVS")
        uiDesc.fragmentFunction = lib.makeFunction(name: "uiPS")
        uiDesc.vertexDescriptor = uiVD
        blended(uiDesc, additive: false)

        do {
            litPipeline = try device.makeRenderPipelineState(descriptor: litDesc)
            crowdPipeline = try device.makeRenderPipelineState(descriptor: crowdDesc)
            glowPipeline = try device.makeRenderPipelineState(descriptor: glowDesc)
            bgPipeline = try device.makeRenderPipelineState(descriptor: bgDesc)
            introPipeline = try device.makeRenderPipelineState(descriptor: introDesc)
            pbrPipeline = try device.makeRenderPipelineState(descriptor: pbrDesc)
            pbrOpaquePipeline = try device.makeRenderPipelineState(descriptor: pbrOpaqueDesc)
            uiPipeline = try device.makeRenderPipelineState(descriptor: uiDesc)
            if profile.level == Int(PG_GFX_HARD) {
                func flat(_ d: MTLRenderPipelineDescriptor) -> MTLRenderPipelineState? {
                    let c = d.copy() as! MTLRenderPipelineDescriptor
                    c.rasterSampleCount = 1
                    return try? device.makeRenderPipelineState(descriptor: c)
                }
                presentLit = flat(litDesc)
                presentGlow = flat(glowDesc)
                presentUI = flat(uiDesc)
            }
        } catch {
            fputs("Pipeline Metal : \(error)\n", stderr)
            return nil
        }

        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        let rd = MTLDepthStencilDescriptor()
        rd.depthCompareFunction = .less
        rd.isDepthWriteEnabled = false
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        guard let depth = device.makeDepthStencilState(descriptor: on),
              let depthRead = device.makeDepthStencilState(descriptor: rd),
              let depthOff = device.makeDepthStencilState(descriptor: off) else { return nil }
        self.depth = depth
        self.depthRead = depthRead
        self.depthOff = depthOff
        let aw = MTLDepthStencilDescriptor()
        aw.depthCompareFunction = .always
        aw.isDepthWriteEnabled = true
        self.depthAlwaysWrite = device.makeDepthStencilState(descriptor: aw)
        self.depthResetPipeline = drPipe
        if profile.level == Int(PG_GFX_HARD) {
            shadowMap = KrackheadM5Ceiling.shadowMap(device)
            shadowSampler = KrackheadM5Ceiling.shadowSampler(device)
            let sd = MTLRenderPipelineDescriptor()
            sd.vertexFunction = lib.makeFunction(name: "shadowVS")
            sd.vertexDescriptor = vd
            sd.depthAttachmentPixelFormat = .depth32Float
            shadowPipeline = try? device.makeRenderPipelineState(descriptor: sd)
        }

        var cv = [PgVert](repeating: PgVert(), count: 64)
        let cn = Int(cv.withUnsafeMutableBufferPointer { pg_mesh_cube($0.baseAddress, 64) })
        let sn0 = Int(pg_mesh_sphere(nil, 0, profile.sphereStacks, profile.sphereSlices))
        var sv = [PgVert](repeating: PgVert(), count: max(sn0, 1))
        let sn = Int(sv.withUnsafeMutableBufferPointer {
            pg_mesh_sphere($0.baseAddress, Int32(sn0), profile.sphereStacks, profile.sphereSlices)
        })
        guard cn > 0, sn > 0,
              let cube = device.makeBuffer(bytes: cv, length: cn * MemoryLayout<PgVert>.stride, options: .storageModeShared),
              let sphere = device.makeBuffer(bytes: sv, length: sn * MemoryLayout<PgVert>.stride, options: .storageModeShared)
        else { return nil }
        self.cube = cube
        self.cubeCount = cn
        self.sphere = sphere
        self.sphereCount = sn

        guard let instances = RingBuffer(device: device, length: cap * MemoryLayout<GPUInstance>.stride, label: "instances"),
              let uniforms = RingBuffer(device: device, length: MemoryLayout<GPUUniforms>.stride, label: "uniforms"),
              let uiVerts = RingBuffer(device: device, length: uiCap * MemoryLayout<UIVert>.stride, label: "ui"),
              let atlas = FontAtlas(device: device) else { return nil }
        self.instancesRing = instances
        self.uniformsRing = uniforms
        self.uiVertsRing = uiVerts
        self.atlas = atlas
        /* Après RenderTarget.configure : le pipeline reprend le format (RGBA16F en Hard as Fuck) et le MSAA. */
        self.rackets = RacketKit(device: device, queue: queue)
        if let r = self.rackets {
            let fmt = RenderTarget.colorFormat == .rgba16Float ? "RGBA16F" : "BGRA8"
            fputs(String(format: "Raquettes 3D : %d modèles, %@ MSAA %d×, textures en %.0f ms\n",
                         r.models.count, fmt, RenderTarget.sampleCount, r.texMs), stderr)
        } else {
            fputs("Raquettes 3D : indisponibles, repli géométrie simple.\n", stderr)
        }
        TextureLibrary.configure(device: device)
        TextureLibrary.setAnisotropy(profile.anisotropy)
        if profile.preloadAllKits { TextureLibrary.preloadArenaKits() }
        self.castKit = CharacterKit(device: device, queue: queue)
        if let k = self.castKit {
            fputs(String(format: "Personnages Hard as Fuck : texture2DArray %d tranches en %.0f ms\n",
                         CharacterDetail.sliceCount, k.texMs), stderr)
        }
        Bench.shadersMs = max(0, (CACurrentMediaTime() - shaderT0) * 1000 - Bench.procMs)
        if profile.level == Int(PG_GFX_HARD), presentUI != nil, presentLit != nil, presentGlow != nil {
            hardSpec = HardSpectacle(device: device)
            titleHDR.reserveCapacity(4096)
        }
        fireworks.setup(device: device)
        planet.setup(device: device)
        krackhead.setup(device: device)
        let kit = SectionKit(device: device, queue: queue, cube: cube, cubeCount: cubeCount,
                             sphere: sphere, sphereCount: sphereCount, uniforms: uniforms.bufs[0])
        for sec in PongSectionRegistry.make() {
            if sec.setup(kit) {
                sections.append(sec)
                sectionsReplace.formUnion(sec.replaces)
                fputs("Section \(sec.id) branchée\n", stderr)
            } else {
                fputs("Section \(sec.id) ignorée (setup a échoué)\n", stderr)
            }
        }
        FouleFaceBank.prepare(device)
        if profile.level == Int(PG_GFX_HARD) { KrackheadFaceBank.prepare(device) }
    }

    var fontNames: [String] { atlas.loadedNames }

    func applyQuality(_ preset: GraphicsPreset) {
        quality = preset
        inFlightSemaphore = FrameGate(frames: preset.inFlightFrames)
        let heavy = preset.heavyPassesEnabled ? "allumés" : "éteints (P0 d'abord)"
        fputs(String(format: "Graphisme : %@ (%d) — %d Hz, tampon GPU %d, cible %d×%d, budget p99 %.2f ms. HDR/MSAA/ombres/bloom : %@.\n",
                     preset.title, preset.tier.rawValue, preset.targetFPS, preset.inFlightFrames,
                     preset.nativeWidth, preset.nativeHeight, preset.p99BudgetMs, heavy), stderr)
    }

    /// Profondeur memoryless, hors de `draw` (zéro allocation Metal dans la frame).
    func resizeTargets(width: Int, height: Int) {
        guard width > 0, height > 0 else { return }
        if let d = memorylessDepth, d.width == width, d.height == height { return }
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: width, height: height, mipmapped: false)
        desc.storageMode = .memoryless
        desc.usage = [.renderTarget]
        if let tex = device.makeTexture(descriptor: desc) {
            memorylessDepth = tex
        } else if !loggedDepthFallback {
            loggedDepthFallback = true
            fputs("Profondeur memoryless indisponible, repli MTKView (storeAction dontCare).\n", stderr)
        }
    }

    private func noteDroppedFrame() {
        droppedFrames += 1
        if droppedFrames == 1 || droppedFrames % 120 == 0 {
            fputs("Graphisme : image sautée (GPU occupé, thread principal non bloqué) total=\(droppedFrames)\n", stderr)
        }
    }

    private func recordFrame(_ cpuMs: Double) {
        frameBudget.add(cpuMs)
        let n = frameBudget.count
        guard n == 120 || (n > 120 && n % 120 == 0) else { return }
        let p = frameBudget.p99
        if p > quality.p99BudgetMs {
            fputs(String(format: "Graphisme : p99 CPU encode %.2f ms > budget %.2f ms (%@)\n",
                         p, quality.p99BudgetMs, quality.title), stderr)
        }
    }

    // MARK: particules

    private func rnd() -> Float {
        rng ^= rng << 13
        rng ^= rng >> 17
        rng ^= rng << 5
        return Float(rng & 0xFFFF) / 65535.0
    }

    func burst(at p: SIMD3<Float>, color: SIMD3<Float>, count: Int, speed: Float) {
        emit(at: p, color: color, count: count, speed: speed, life: 0.5, size: 0.11, kind: 0, up: 0.35)
    }

    /// Impact : étincelles, fumée, feu et énergie. En Hard as Fuck, le mélange suit la salle.
    func impact(at p: SIMD3<Float>, color: SIMD3<Float>, power: Float, arena: Int = -1) {
        if hardSpec != nil {
            let pw = min(max(power, 0.15), 2.4)
            hardSpec?.burst(at: p, color: color, count: Int(16 + 24 * pw), speed: 4.2 + 3.8 * pw)
        }
        guard particlesOn else { return }
        if CharacterDetail.hardAsFuck, castKit != nil, arena >= 0 {
            let b = CharacterDetail.burst(for: CharacterDetail.ballStyle(arena: arena), power: power)
            if b.sparkN > 0 { emit(at: p, color: b.spark, count: b.sparkN, speed: b.speed, life: 0.40, size: 0.07, kind: 0, up: b.up) }
            if b.smokeN > 0 { emit(at: p, color: b.smoke, count: b.smokeN, speed: max(0.8, b.speed * 0.35), life: 0.90, size: 0.16, kind: 1, up: max(b.up, 0.55)) }
            if b.fireN > 0 { emit(at: p, color: b.fire, count: b.fireN, speed: b.speed * 0.62, life: 0.36, size: 0.09, kind: 2, up: b.up + 0.35) }
            if b.energyN > 0 { emit(at: p, color: b.energy, count: b.energyN, speed: b.speed * 0.75, life: 0.55, size: 0.10, kind: 3, up: b.up * 0.45) }
            return
        }
        let pw = min(max(power, 0.15), 2.4)
        let hot = color + (SIMD3<Float>(1, 1, 1) - color) * 0.5
        let ash = color * 0.42
        emit(at: p, color: hot, count: Int(6 + 14 * pw), speed: 5.2 * pw, life: 0.40, size: 0.07, kind: 0, up: 0.40)
        emit(at: p, color: ash, count: Int(3 + 6 * pw), speed: 1.5, life: 0.90, size: 0.16, kind: 1, up: 0.85)
        if pw > 0.75 {
            emit(at: p, color: hot, count: Int(3 + 5 * pw), speed: 3.0 * pw, life: 0.36, size: 0.09, kind: 2, up: 1.15)
        }
        emit(at: p, color: color, count: Int(2 + 4 * pw), speed: 3.8, life: 0.55, size: 0.10, kind: 3, up: 0.25)
    }

    private func emit(at p: SIMD3<Float>, color: SIMD3<Float>, count: Int, speed: Float, life: Float, size: Float, kind: Int, up: Float) {
        let n = Int((Float(count) * profile.particleBoost).rounded())
        guard particlesOn, n > 0 else { return }
        let capN = profile.particleCap
        if particles.count + n > capN { particles.removeFirst(min(particles.count, particles.count + n - capN)) }
        for _ in 0..<min(n, capN) {
            let th = rnd() * 6.2831853
            let ph = (rnd() - 0.2) * 2.6
            let s = speed * (0.35 + rnd() * 0.85)
            var v = SIMD3<Float>(cos(th) * cos(ph), sin(ph) * 0.55 + up, sin(th) * cos(ph)) * s
            if kind == 1 { v.y = abs(v.y) * 0.35 + 0.35 }
            let lf = life * (0.65 + rnd() * 0.7)
            let tint = color + (SIMD3<Float>(1, 1, 1) - color) * (rnd() * 0.22)
            particles.append(Particle(pos: p, vel: v, life: lf, maxLife: lf, color: tint,
                                      size: size * (0.7 + rnd() * 0.6), kind: kind))
        }
    }

    /// Anneau d'énergie pendant l'intro seulement. Effacé dès le menu, pour ne pas couvrir l'interface.
    /// Les plans p01–p20 ont leur propre décor : l'anneau ne tourne que si `emitRing` est vrai.
    private func syncIntroSpectacle(phase: Int32, time: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                                    emitRing: Bool) {
        if phase == PG_PHASE_INTRO {
            sawIntro = true
            guard emitRing, particlesOn, !planet.active else { return }
            let capN = profile.introParticleCap
            let perFrame = max(2, Int((6 * profile.particleBoost).rounded()))
            for i in 0..<perFrame {
                if particles.count >= capN { particles.removeFirst() }
                let a = time * 1.55 + Float(i) * 1.05 + rnd() * 0.15
                let ring: Float = 2.2 + rnd() * 4.4
                let y = 0.2 + rnd() * (2.4 + sin(time * 1.3 + Float(i)) * 0.35)
                let p = SIMD3<Float>(cos(a) * ring, y, sin(a) * ring * 0.7)
                let tang = SIMD3<Float>(-sin(a), 0.45 + rnd() * 0.9, cos(a))
                let kind = (i % 3 == 0) ? 3 : ((i % 3 == 1) ? 0 : 2)
                let col = (i % 2 == 0) ? accent : accent2
                let lf = 0.65 + rnd() * 0.45
                particles.append(Particle(pos: p, vel: tang * (1.1 + rnd() * 2.2), life: lf, maxLife: lf,
                                          color: col, size: 0.07 + rnd() * 0.1, kind: kind))
            }
        } else if sawIntro {
            sawIntro = false
            particles.removeAll(keepingCapacity: true)
        }
    }

    private func stepParticles(_ dt: Float) {
        if !particlesOn { particles.removeAll(); return }
        guard dt > 0 else { return }
        var keep: [Particle] = []
        keep.reserveCapacity(particles.count)
        for var p in particles {
            p.life -= dt
            if p.life <= 0 { continue }
            switch p.kind {
            case 1:
                p.vel.y += 0.9 * dt
                p.vel *= (1 - 1.05 * dt)
                p.size += 0.5 * dt
            case 2:
                p.vel.y += 1.6 * dt
                p.vel *= (1 - 0.85 * dt)
                p.size *= (1 - 0.65 * dt)
            case 3:
                let sw = dt * 5.5
                let c = cos(sw), s = sin(sw)
                let x = p.vel.x, z = p.vel.z
                p.vel.x = x * c - z * s
                p.vel.z = x * s + z * c
                p.vel *= (1 - 0.3 * dt)
            default:
                p.vel.y -= 9.0 * dt
                p.vel *= (1 - 1.35 * dt)
            }
            p.pos += p.vel * dt
            if p.kind <= 1 && p.pos.y < 0.04 {
                p.pos.y = 0.04
                p.vel.y = abs(p.vel.y) * (p.kind == 0 ? 0.32 : 0.08)
            }
            if p.size < 0.02 { continue }
            keep.append(p)
        }
        particles = keep
    }

    // MARK: géométrie

    func trs(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, ry: Float = 0) -> float4x4 {
        pongTRS(x, y, z, sx, sy, sz, ry: ry)
    }

    func trsAxis(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, rx: Float = 0, ry: Float = 0) -> float4x4 {
        pongTRS(x, y, z, sx, sy, sz, rx: rx, ry: ry)
    }

    func rot3D(_ rx: Float, _ ry: Float, _ rz: Float) -> float3x3 {
        let cx = cos(rx), sx = sin(rx)
        let cy = cos(ry), sy = sin(ry)
        let cz = cos(rz), sz = sin(rz)
        let rX = float3x3(SIMD3(1, 0, 0), SIMD3(0, cx, sx), SIMD3(0, -sx, cx))
        let rY = float3x3(SIMD3(cy, 0, -sy), SIMD3(0, 1, 0), SIMD3(sy, 0, cy))
        let rZ = float3x3(SIMD3(cz, sz, 0), SIMD3(-sz, cz, 0), SIMD3(0, 0, 1))
        return rY * rX * rZ
    }

    func trs3D(_ pos: SIMD3<Float>, _ scale: SIMD3<Float>, _ R: float3x3) -> float4x4 {
        let c0 = R.columns.0 * scale.x
        let c1 = R.columns.1 * scale.y
        let c2 = R.columns.2 * scale.z
        return float4x4(
            SIMD4(c0.x, c0.y, c0.z, 0),
            SIMD4(c1.x, c1.y, c1.z, 0),
            SIMD4(c2.x, c2.y, c2.z, 0),
            SIMD4(pos.x, pos.y, pos.z, 1)
        )
    }

    /// Segment lumineux aligné sur a→b (traînée). Le rayon local Z suit le segment.
    func appendStreak(_ glow: inout [GPUInstance], _ a: SIMD3<Float>, _ b: SIMD3<Float>,
                      _ thick: Float, _ color: SIMD3<Float>, _ alpha: Float) {
        let d = b - a
        let len = simd_length(d)
        if len < 0.001 || alpha < 0.02 || thick < 0.001 { return }
        let mid = (a + b) * 0.5
        let yaw = atan2(d.x, d.z)
        let pitch = -asin(min(1, max(-1, d.y / len)))
        glow.append(inst(trsAxis(mid.x, mid.y, mid.z, thick, thick, len, rx: pitch, ry: yaw), color, alpha))
    }

    /// 0 d'un côté de la ligne centrale (x = 0), 1 de l'autre.
    /// Le Z des raquettes est figé aux bouts : la ligne qu'elles franchissent vraiment est x = 0.
    private func reverseMix(_ x: Float) -> Float {
        let u = min(1, max(0, (x + 1.6) / 3.2))
        return u * u * (3 - 2 * u)
    }

    /// Creux du cordage (mètres, vers l'arrière) autour du dernier impact.
    private func stringDent(_ x: Float, _ y: Float, side: Int) -> Float {
        let hit = stringFlex[side].0
        let age = stringFlex[side].1
        if age > 0.32 { return 0 }
        let env = sin((age / 0.32) * .pi)
        let dx = x - hit.x, dy = y - hit.y
        let fall = exp(-(dx * dx + dy * dy) / 0.16)
        return env * fall * 0.18
    }

    func noteStringHit(side: Int, ball: SIMD3<Float>, paddle: SIMD3<Float>, ownPositiveZ: Bool) {
        guard side == 0 || side == 1 else { return }
        var lx = ball.x - paddle.x
        let ly = ball.y - paddle.y
        if ownPositiveZ { lx = -lx }
        stringFlex[side] = (SIMD2<Float>(lx, ly), 0)
    }

    func noteCeilingHit(at ball: SIMD3<Float>) {
        ceilFlash = 1
        ceilAt = SIMD2<Float>(ball.x, ball.z)
    }

    /// Droitier : face ouverte d'un côté au service. Gaucher : l'autre côté.
    private func serveFaceYaw(_ game: UnsafeMutablePointer<PgGame>, side: Int32, serveMs: Int32) -> Float {
        guard serveMs > 0, let info = pg_char_get(pg_char_id(game, side)) else { return 0 }
        return info.pointee.left_handed != 0 ? 0.42 : -0.42
    }

    /// Raquettes texturées dans la carte d'ombre 4096. Même pose que le dessin couleur.
    private func castTexturedRackets(_ enc: MTLRenderCommandEncoder,
                                     game: UnsafeMutablePointer<PgGame>, bv: PgView,
                                     ps: SIMD3<Float>, padL: SIMD3<Float>, padR: SIMD3<Float>) {
        guard let rk = rackets, !rk.models.isEmpty else { return }
        let raw = Int(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
        let mi = (raw >= 0 && raw < rk.models.count) ? raw : min(1, rk.models.count - 1)
        let parts = rk.models[mi]
        let sc = ps.x / 2.2
        func placed(_ p: SIMD3<Float>, ownPositiveZ: Bool, side: Int32) -> float4x4 {
            let serveShown: Int32 = pg_replay_active(game) != 0 ? 0 : bv.serve_ms
            let face = (ownPositiveZ ? Float.pi : 0) + serveFaceYaw(game, side: side, serveMs: serveShown)
            return trsAxis(p.x, p.y, p.z, sc, sc, sc, ry: face)
        }
        enc.setCullMode(.none)
        enc.setDepthStencilState(depth)
        rk.drawShadow(enc, uniforms: uniforms, parts: parts,
                      model: placed(padL, ownPositiveZ: false, side: Int32(PG_SIDE_LEFT)))
        rk.drawShadow(enc, uniforms: uniforms, parts: parts,
                      model: placed(padR, ownPositiveZ: true, side: Int32(PG_SIDE_RIGHT)))
    }

    /// Raquettes d'intro dans la carte d'ombre 4096. Même pose que drawIntroRackets.
    private func castIntroRackets(_ enc: MTLRenderCommandEncoder) {
        guard let rk = rackets, !rk.models.isEmpty, !introRacketPoses.isEmpty else { return }
        enc.setCullMode(.none)
        enc.setDepthStencilState(depth)
        for pose in introRacketPoses {
            let kind = min(max(pose.kind, 0), rk.models.count - 1)
            rk.drawShadow(enc, uniforms: uniforms, parts: rk.models[kind], model: pose.model)
        }
    }

    /// Raquettes texturées, joueur et adversaire (jeu et replay : `pg_view` recopie les deux).
    /// Tête dans la boîte de collision (x ∈ [-1,1 ; 1,1], y ∈ [-0,7 ; 0,7] en local),
    /// échelle uniforme = largeur / 2,2, face +z vers le filet, manche vers −x, lacet de service.
    private func drawTexturedRackets(_ enc: MTLRenderCommandEncoder,
                                     game: UnsafeMutablePointer<PgGame>, bv: PgView,
                                     ps: SIMD3<Float>, padL: SIMD3<Float>, padR: SIMD3<Float>,
                                     colL: SIMD3<Float>, colR: SIMD3<Float>, fx: FeedbackFX) {
        guard let rk = rackets, !rk.models.isEmpty else { return }
        let raw = Int(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
        let mi = (raw >= 0 && raw < rk.models.count) ? raw : min(1, rk.models.count - 1)
        let parts = rk.models[mi]
        let sc = ps.x / 2.2
        func placed(_ p: SIMD3<Float>, ownPositiveZ: Bool, side: Int32) -> float4x4 {
            let serveShown: Int32 = pg_replay_active(game) != 0 ? 0 : bv.serve_ms
            let face = (ownPositiveZ ? Float.pi : 0) + serveFaceYaw(game, side: side, serveMs: serveShown)
            return trsAxis(p.x, p.y, p.z, sc, sc, sc, ry: face)
        }
        enc.setCullMode(.none)
        enc.setDepthStencilState(depth)
        rk.draw(enc, uniforms: uniforms, parts: parts,
                model: placed(padL, ownPositiveZ: false, side: Int32(PG_SIDE_LEFT)),
                side: colL, flash: fx.padL, shadowMap: shadowMap, shadowSampler: shadowSampler,
                envMap: frameEnv)
        rk.draw(enc, uniforms: uniforms, parts: parts,
                model: placed(padR, ownPositiveZ: true, side: Int32(PG_SIDE_RIGHT)),
                side: colR, flash: fx.padR, shadowMap: shadowMap, shadowSampler: shadowSampler,
                envMap: frameEnv)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        enc.setCullMode(.none)
    }

    /// Raquette de tennis : cadre ovale, cordage, manche fuselé, écusson au dos.
    /// Le revers est une rotation autour du manche quand x franchit le milieu.
    private func appendTennisRacket(_ dst: inout [GPUInstance], at p: SIMD3<Float>, size ps: SIMD3<Float>,
                                    color: SIMD3<Float>, ownPositiveZ: Bool, serveYaw: Float, side: Int,
                                    lockFace: Bool = false) {
        let a = max(ps.x * 0.46, 0.35)
        let b = max(ps.y * 0.44, 0.28)
        let face: Float = (ownPositiveZ ? .pi : 0) + serveYaw
        /* Au centre, le revers mélange à 90° et couche le cordage : depuis l'orbite
         * du ralenti la raquette n'est plus qu'une arête. On la garde de face. */
        let flip: Float = lockFace ? 0 : reverseMix(p.x) * .pi
        var world = matrix_identity_float4x4
        world.columns.3 = SIMD4<Float>(p.x, p.y, p.z, 1)
        let orient = float4x4(simd_quatf(angle: face, axis: SIMD3<Float>(0, 1, 0)))
            * float4x4(simd_quatf(angle: flip, axis: SIMD3<Float>(1, 0, 0)))
        let xf = world * orient
        let frame = color * 0.22 + SIMD3<Float>(0.08, 0.08, 0.09)
        let string = SIMD3<Float>(0.92, 0.90, 0.82)
        let grip = SIMD3<Float>(0.18, 0.12, 0.08)
        func put(_ m: float4x4, _ c: SIMD3<Float>, glow: Float = 0.12) {
            dst.append(inst(xf * m, c, 1, glow: glow))
        }
        let n = 28
        let tube: Float = 0.05
        for i in 0..<n {
            let t0 = Float(i) / Float(n) * 2 * .pi
            let t1 = Float(i + 1) / Float(n) * 2 * .pi
            let x0 = cos(t0) * a, y0 = sin(t0) * b
            let x1 = cos(t1) * a, y1 = sin(t1) * b
            let dx = x1 - x0, dy = y1 - y0
            let len = max(sqrt(dx * dx + dy * dy), 0.02)
            var local = matrix_identity_float4x4
            local.columns.3 = SIMD4<Float>((x0 + x1) * 0.5, (y0 + y1) * 0.5, 0, 1)
            let seg = float4x4(simd_quatf(angle: atan2(dy, dx), axis: SIMD3<Float>(0, 0, 1)))
            put(local * seg * trs(0, 0, 0, len, tube, tube * 1.2), frame, glow: 0.22)
        }
        let parts = 5
        for i in -4...4 {
            let x = Float(i) * a * 0.18
            let half = b * sqrt(max(0, 1 - (x / a) * (x / a))) * 0.86
            if half <= 0.05 { continue }
            for s in 0..<parts {
                let y0 = -half + (2 * half) * Float(s) / Float(parts)
                let y1 = -half + (2 * half) * Float(s + 1) / Float(parts)
                let ym = (y0 + y1) * 0.5
                put(trs(x, ym, -stringDent(x, ym, side: side), 0.012, (y1 - y0) * 1.08, 0.008), string, glow: 0.05)
            }
        }
        for j in -5...5 {
            let y = Float(j) * b * 0.15
            let half = a * sqrt(max(0, 1 - (y / b) * (y / b))) * 0.86
            if half <= 0.05 { continue }
            for s in 0..<parts {
                let x0 = -half + (2 * half) * Float(s) / Float(parts)
                let x1 = -half + (2 * half) * Float(s + 1) / Float(parts)
                let xm = (x0 + x1) * 0.5
                put(trs(xm, y, -stringDent(xm, y, side: side), (x1 - x0) * 1.08, 0.012, 0.008), string, glow: 0.05)
            }
        }
        let gripLen = b * 1.15
        let segs = 6
        for s in 0..<segs {
            let t = Float(s) / Float(segs - 1)
            let taper = 0.09 * (1 - 0.35 * t)
            let x = -a * 0.72 - gripLen * t
            put(trs(x, 0, 0, gripLen / Float(segs) * 1.05, taper, taper * 0.82),
                t > 0.82 ? SIMD3<Float>(0.85, 0.72, 0.25) : grip, glow: 0.08)
        }
        put(trs(-a * 0.55, b * 0.22, 0, 0.22, 0.045, 0.07), frame, glow: 0.15)
        put(trs(-a * 0.55, -b * 0.22, 0, 0.22, 0.045, 0.07), frame, glow: 0.15)
        /* Écusson : uniquement sur la face arrière (z local négatif). */
        put(trs(0.05, 0.02, -0.07, 0.22, 0.28, 0.012), SIMD3<Float>(0.95, 0.82, 0.28), glow: 0.55)
        put(trs(0.05, 0.02, -0.078, 0.10, 0.12, 0.012), color, glow: 0.9)
    }

    /// Balle mate / texturée (non lumineuse) avec rotation 3D réelle, repères de surface et traînée + tourbillon d'effet.
    private func appendVisibleBall(_ lit: inout [GPUInstance], _ glow: inout [GPUInstance],
                                   _ shell: inout [GPUInstance],
                                   ball: SIMD3<Float>, rad: Float, flash: Float,
                                   arena: Int, detailed: Bool,
                                   rotX: Float, rotY: Float, rotZ: Float,
                                   hdr: SIMD3<Float>? = nil, vel: SIMD3<Float> = .zero,
                                   spinXY: SIMD2<Float> = .zero) {
        let speed = simd_length(vel)
        let spinMag = simd_length(spinXY)
        let effectColor = hdr ?? SIMD3<Float>(0.35, 0.75, 1.0)
        if speed > 0.5 {
            let dir = vel / speed
            let speedK = min(speed / 24, 1)
            for ti in 1...5 {
                let f = Float(ti)
                let tp = ball - dir * (rad * (1.4 + f * 1.35 * (0.6 + 0.8 * speedK)))
                let ts = rad * max(0.35, 1.45 - f * 0.20)
                let ta = (0.36 - f * 0.055) * (0.5 + 0.5 * speedK)
                glow.append(inst(trs(tp.x, tp.y, tp.z, ts, ts, ts), effectColor * (0.9 + 0.5 * flash), max(0.04, ta)))
            }
        }
        /* Tourbillon d'effet visible autour de la balle quand il y a du spin (topspin / backspin / courbe). */
        if spinMag > 0.30 {
            let spinK = min(spinMag / 6.0, 1.0)
            let swirlCol = spinXY.y > 0.2 ? SIMD3<Float>(1.0, 0.45, 0.15) : (spinXY.y < -0.2 ? SIMD3<Float>(0.20, 0.85, 1.0) : effectColor)
            let orbitR = rad * 1.55
            for si in 0..<4 {
                let a = rotY * 1.6 + rotX * 1.4 + Float(si) * (.pi * 0.5)
                let ox = cos(a) * orbitR
                let oy = sin(a) * orbitR * 0.75
                let oz = sin(a + rotZ) * orbitR * 0.55
                let s = rad * (0.24 + 0.14 * spinK)
                glow.append(inst(trs(ball.x + ox, ball.y + oy, ball.z + oz, s, s, s), swirlCol * 1.15, 0.45 * spinK))
            }
        }
        let R = rot3D(rotX, rotY, rotZ)
        let stripeCol = Self.ballStripeColors[ballStripeIndex % Self.ballStripeColors.count]
        let whiteBall = SIMD3<Float>(0.96, 0.96, 0.96)
        if detailed {
            shell.append(castInst(trs3D(ball, SIMD3<Float>(repeating: rad * 2), R),
                                  whiteBall, 1, region: CharacterDetail.regBall,
                                  slice: Float(min(max(arena, 0), CharacterDetail.ballSliceCount - 1)),
                                  rough: 0.25, glow: 0.0))
        } else {
            lit.append(inst(trs3D(ball, SIMD3<Float>(repeating: rad * 2), R), whiteBall, 1, glow: 0.0))
        }
        lit.append(inst(trs3D(ball, SIMD3<Float>(rad * 0.20, rad * 2.08, rad * 2.08), R), stripeCol, 1, glow: 0.0))
        lit.append(inst(trs3D(ball, SIMD3<Float>(rad * 2.08, rad * 0.16, rad * 2.08), R), stripeCol, 1, glow: 0.0))
        /* 6 repères contrastés collés à la surface pour voir nettement la rotation sur elle-même. */
        let axes: [SIMD3<Float>] = [
            SIMD3(1, 0, 0), SIMD3(-1, 0, 0),
            SIMD3(0, 1, 0), SIMD3(0, -1, 0),
            SIMD3(0, 0, 1), SIMD3(0, 0, -1),
        ]
        for (k, ax) in axes.enumerated() {
            let p = ball + (R * ax) * (rad * 0.94)
            let s = rad * (k % 2 == 0 ? 0.34 : 0.26)
            lit.append(inst(trs3D(p, SIMD3<Float>(s, s, s), R), stripeCol, 1, glow: 0.0))
        }
    }

    /// Liseré lumineux sur le bord haut du volume de jeu. Il s'allume au rebond au plafond.
    private func appendCeilingStrip(_ glow: inout [GPUInstance], bv: PgView, accent: SIMD3<Float>) {
        let hw = bv.court_wid * 0.5
        let hl = bv.court_len * 0.5
        let y = bv.court_ht
        let hot = min(1, 0.18 + 0.75 * ceilFlash)
        let col = accent * (0.45 + 0.55 * ceilFlash) + SIMD3<Float>(0.25, 0.2, 0.12) * ceilFlash
        let t: Float = 0.07
        glow.append(inst(trs(0, y, -hl, bv.court_wid, t, t), col, hot, glow: 0.35 + ceilFlash))
        glow.append(inst(trs(0, y, hl, bv.court_wid, t, t), col, hot, glow: 0.35 + ceilFlash))
        glow.append(inst(trs(-hw, y, 0, t, t, bv.court_len), col, hot, glow: 0.35 + ceilFlash))
        glow.append(inst(trs(hw, y, 0, t, t, bv.court_len), col, hot, glow: 0.35 + ceilFlash))
        if hardFrame { appendHardBeams(&glow, bv: bv, time: bv.time_sec, accent: accent, accent2: SIMD3<Float>(0.95, 0.55, 0.25)) }
        if ceilFlash > 0.02 {
            glow.append(inst(trs(ceilAt.x, y, ceilAt.y, 0.7, 0.1, 0.7),
                             SIMD3<Float>(1, 0.92, 0.7), 0.9 * ceilFlash, glow: 1.4))
        }
    }

    /// Faisceaux de projecteur et halos colorés. Uniquement Hard as Fuck : quelques rubans additifs.
    private func appendOneBeam(_ glow: inout [GPUInstance], _ x: Float, _ z: Float, _ yLamp: Float,
                               _ tint: SIMD3<Float>, _ time: Float, _ i: Float, _ ht: Float) {
        let pulse = 0.82 + 0.18 * sin(time * 1.7)
        let wob = sin(time * 0.6 + i) * 0.18
        let col = tint * (3.4 * pulse)
        glow.append(inst(trs(x + wob, ht * 0.55 + 1.1, z, 0.42, ht * 0.92, 0.42), col, 0.20))
        glow.append(inst(trs(x, yLamp, z, 1.7, 1.7, 1.7), col * 1.35, 0.50))
        glow.append(inst(trs(x, yLamp, z, 0.28, 0.28, 0.28), SIMD3<Float>(repeating: 6.5), 0.95))
    }

    private func appendHardBeams(_ glow: inout [GPUInstance], bv: PgView, time: Float,
                                 accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let y = bv.court_ht + 3.4
        let ht = bv.court_ht
        appendOneBeam(&glow, -bv.court_wid * 0.42, -bv.court_len * 0.35, y, accent, time, 0, ht)
        appendOneBeam(&glow, bv.court_wid * 0.42, -bv.court_len * 0.35, y, accent2, time, 1, ht)
        appendOneBeam(&glow, -bv.court_wid * 0.42, bv.court_len * 0.35, y, accent2, time, 2, ht)
        appendOneBeam(&glow, bv.court_wid * 0.42, bv.court_len * 0.35, y, accent, time, 3, ht)
        appendOneBeam(&glow, 0, -bv.court_len * 0.15, y, SIMD3<Float>(1, 0.92, 0.72), time, 4, ht)
        appendOneBeam(&glow, 0, bv.court_len * 0.15, y, SIMD3<Float>(0.72, 0.86, 1), time, 5, ht)
    }

    /// `role` : 0 couleur plate, 1 sol sportif, 2 métal brossé, 3 verre. Ignoré si la texture manque.
    func inst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, glow: Float = 0, role: Float = 0, env: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, role, 0, env))
    }

    /// Instance du passage personnages / balle. `extra` = lueur, région, tranche, rugosité.
    func castInst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, region: Float, slice: Float, rough: Float, glow: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, region, slice, rough))
    }

    /// Retire les instances marquées d'un lot. Si le matériau n'est pas chargé, elles restent dans le lot plat.
    private func peelCc0(_ src: inout [GPUInstance], court: inout [GPUInstance], metal: inout [GPUInstance],
                         glass: inout [GPUInstance], courtOn: Bool, metalOn: Bool, glassOn: Bool) {
        var keep: [GPUInstance] = []
        keep.reserveCapacity(src.count)
        for i in src {
            let r = i.extra.y
            if courtOn && r > 0.5 && r < 1.5 { court.append(i) }
            else if metalOn && r >= 1.5 && r < 2.5 { metal.append(i) }
            else if glassOn && r >= 2.5 && r < 3.5 { glass.append(i) }
            else { keep.append(i) }
        }
        src = keep
    }

    /// `extra.z > 0` : spectateur (matière, motif, peau ou cheveux). Le reste reste sur le pipeline plat.
    private func splitCrowd(_ items: [GPUInstance]) -> (plain: [GPUInstance], crowd: [GPUInstance]) {
        var plain: [GPUInstance] = []
        var crowd: [GPUInstance] = []
        plain.reserveCapacity(items.count)
        for item in items {
            if item.extra.z > 0.5 { crowd.append(item) } else { plain.append(item) }
        }
        return (plain, crowd)
    }

    /// Priorité d'abord, sur toutes les voies, puis le reste dans la limite `cap - max(priorité, 256)`.
    private func packInstances(_ lanes: [([GPUInstance], [GPUInstance])], into buf: MTLBuffer) -> [(Int, Int)] {
        let limit = profile.level == Int(PG_GFX_HARD) ? KrackheadCrowdCeiling.instanceCap : InstanceBudget.cap
        let kept = InstanceBudget.admit(lanes.map { InstanceLane(priorityCount: $0.0.count, restCount: $0.1.count) }, cap: limit)
        var all: [GPUInstance] = []
        var total = 0
        for lane in lanes { total += lane.0.count + lane.1.count }
        all.reserveCapacity(min(cap, total))
        var ranges: [(Int, Int)] = []
        ranges.reserveCapacity(lanes.count)
        for (i, lane) in lanes.enumerated() {
            let start = all.count
            let pk = kept[i].priorityKept
            let rk = kept[i].restKept
            if pk > 0 { all.append(contentsOf: lane.0.prefix(pk)) }
            if rk > 0 { all.append(contentsOf: lane.1.prefix(rk)) }
            ranges.append((start, all.count - start))
        }
        if !all.isEmpty {
            all.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    buf.contents().copyMemory(from: base, byteCount: all.count * MemoryLayout<GPUInstance>.stride)
                }
            }
        }
        return ranges
    }

    // MARK: texte

    func cstr(_ p: UnsafePointer<CChar>?) -> String {
        guard let p else { return "" }
        return String(cString: p)
    }

    func panel(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ w: Float, _ h: Float, _ c: SIMD4<Float>) {
        let u = SIMD2<Float>(-1, -1)
        ui.append(UIVert(pos: SIMD2(x, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y + h), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y + h), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x, y + h), uv: u, col: c))
    }

    func frame(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ w: Float, _ h: Float, _ fill: SIMD4<Float>,
                       _ edge: SIMD4<Float>, _ t: Float) {
        /* Section 7 : tous les cadres de menu passent par le biseau en relief. */
        if bevelFrames { bevelFrame(&ui, x, y, w, h, fill, edge, t); return }
        let side = SIMD4<Float>(edge.x, edge.y, edge.z, edge.w * 0.6)
        panel(&ui, x, y, w, h, fill)
        panel(&ui, x, y, w, t, edge)
        panel(&ui, x, y + h - t, w, t, edge)
        panel(&ui, x, y, t, h, side)
        panel(&ui, x + w - t, y, t, h, side)
    }

    func measure(_ s: String, _ size: Float, _ f: FontKind = .body) -> Float {
        let k = size / Float(FontAtlas.px)
        var w: Float = 0
        for sc in s.unicodeScalars {
            if let g = atlas.glyph(sc.value, f.rawValue) { w += g.adv * k }
        }
        return w
    }

    /// y = haut de la ligne. Renvoie l'abscisse de fin.
    @discardableResult
    func text(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                      _ f: FontKind = .body, shadow: Bool = true) -> Float {
        let k = size / Float(FontAtlas.px)
        if shadow {
            ui.reserveCapacity(ui.count + s.utf8.count * 12)
            let o = max(1.5, size * 0.05)
            text(&ui, x + o, y + o, size, s, SIMD4<Float>(0, 0, 0, c.w * 0.55), f, shadow: false)
        }
        var pen = x
        let base = y + atlas.ascent[f.rawValue] * k
        for sc in s.unicodeScalars {
            guard let g = atlas.glyph(sc.value, f.rawValue) else { continue }
            if g.w > 0 {
                let x0 = pen + g.bx * k
                let y0 = base - g.top * k
                let x1 = x0 + g.w * k
                let y1 = y0 + g.h * k
                ui.append(UIVert(pos: SIMD2(x0, y0), uv: SIMD2(g.u0, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y0), uv: SIMD2(g.u1, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y1), uv: SIMD2(g.u1, g.v1), col: c))
                ui.append(UIVert(pos: SIMD2(x0, y0), uv: SIMD2(g.u0, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y1), uv: SIMD2(g.u1, g.v1), col: c))
                ui.append(UIVert(pos: SIMD2(x0, y1), uv: SIMD2(g.u0, g.v1), col: c))
            }
            pen += g.adv * k
        }
        return pen
    }

    func textC(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                       _ f: FontKind = .body) {
        text(&ui, cx - measure(s, size, f) * 0.5, y, size, s, c, f)
    }

    func textR(_ ui: inout [UIVert], _ rx: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                       _ f: FontKind = .body) {
        text(&ui, rx - measure(s, size, f), y, size, s, c, f)
    }

    /// Réduit puis coupe avec une ellipse pour tenir dans `maxW`.
    func fitted(_ s: String, _ size: Float, _ maxW: Float, _ f: FontKind = .body) -> (String, Float) {
        if s.isEmpty || maxW <= 4 { return (s, size) }
        var sz = size
        let floor = max(8, size * 0.62)
        while sz > floor + 0.2 && measure(s, sz, f) > maxW { sz *= 0.9 }
        if measure(s, sz, f) <= maxW { return (s, sz) }
        let ell = "…"
        var t = s
        while t.count > 1 && measure(t + ell, sz, f) > maxW { t.removeLast() }
        while let last = t.last, last == " " || last == "," || last == "·" || last == "-" || last == "—" {
            t.removeLast()
        }
        if t.isEmpty { return (ell, sz) }
        return (t + ell, sz)
    }

    func textFit(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                 _ f: FontKind = .body, maxWidth: Float) {
        let (t, sz) = fitted(s, size, maxWidth, f)
        if t.isEmpty { return }
        text(&ui, x, y, sz, t, c, f)
    }

    func textCFit(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                  _ f: FontKind = .body, maxWidth: Float) {
        let (t, sz) = fitted(s, size, maxWidth, f)
        if t.isEmpty { return }
        textC(&ui, cx, y, sz, t, c, f)
    }

    /// 3 au-dessus de 1500 ms, 2 jusqu'à 1000, 1 jusqu'au lancer, GO ensuite. Même paliers que l'audio.
    func serveCountdownLabel(_ ms: Int32) -> String {
        if ms > 1500 { return "3" }
        if ms > 1000 { return "2" }
        if ms > 0 { return "1" }
        return "GO"
    }

    func arenaStoryLine(_ index: Int) -> String {
        if index != storyArenaCached {
            storyArenaCached = index
            storyArenaLine = StoryBook.arene(index)
        }
        return storyArenaLine
    }

    /// Titre lumineux : halo en couleur d'accent puis texte.
    func glowTitle(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String,
                           _ a: SIMD3<Float>, _ b: SIMD3<Float>, _ pulse: Float) {
        let w = measure(s, size, .title)
        let x = cx - w * 0.5
        let r = size * (0.035 + 0.02 * pulse)
        let offs: [(Float, Float)] = [(-r, 0), (r, 0), (0, -r), (0, r), (-r, -r), (r, r)]
        for (dx, dy) in offs {
            text(&ui, x + dx, y + dy, size, s, SIMD4<Float>(a, 0.22), .title, shadow: false)
        }
        text(&ui, x, y, size, s, SIMD4<Float>(b * 0.35 + SIMD3<Float>(repeating: 0.65), 1), .title)
    }

    /// Titre Hard as Fuck : dégradé saturé, copie HDR (bloom), balayage spéculaire, reflet au sol.
    func spectacularTitle(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String,
                          _ accent: SIMD3<Float>, _ accent2: SIMD3<Float>, _ pulse: Float,
                          gain: Float, reflect: Bool, alpha: Float = 1) {
        guard hardFrame, !s.isEmpty else {
            glowTitle(&ui, cx, y, size, s, accent, accent2, pulse)
            return
        }
        let k = size / Float(FontAtlas.px)
        let w = measure(s, size, .title)
        var pen = cx - w * 0.5
        let baseY = y + atlas.ascent[FontKind.title.rawValue] * k
        let sweep = titleClock * 0.37 - floor(titleClock * 0.37)
        var index = 0
        var sum = SIMD3<Float>(repeating: 0)
        for sc in s.unicodeScalars {
            defer { index += 1 }
            guard let g = atlas.glyph(sc.value, FontKind.title.rawValue), g.w > 0 else { pen += (atlas.glyph(sc.value, FontKind.title.rawValue)?.adv ?? 0) * k; continue }
            let x0 = pen + g.bx * k
            let y0 = baseY - g.top * k
            let x1 = x0 + g.w * k
            let y1 = y0 + g.h * k
            let h = titleClock * 0.55 + Float(index) * 0.46
            var col = SIMD3<Float>(0.55 + 0.45 * sin(h), 0.22 + 0.78 * sin(h + 2.094), 0.32 + 0.68 * sin(h + 4.189))
            col = col * 0.40 + accent * 0.32 + accent2 * 0.28
            let luma = col.x * 0.2126 + col.y * 0.7152 + col.z * 0.0722
            col = SIMD3<Float>(repeating: luma) + (col - SIMD3<Float>(repeating: luma)) * 1.65
            sum += col
            pushQuad(&ui, hdr: false, x0, y0, x1, y1, SIMD4<Float>(col, alpha), g.u0, g.v0, g.u1, g.v1, false)
            pushQuad(&ui, hdr: true, x0, y0, x1, y1, SIMD4<Float>(col * gain * max(alpha, 0.2), alpha), g.u0, g.v0, g.u1, g.v1, false)
            let halo = size * 0.072
            let haloC = SIMD4<Float>(col * gain * 0.65, 0.85)
            pushQuad(&ui, hdr: true, x0 - halo, y0, x1 - halo, y1, haloC, g.u0, g.v0, g.u1, g.v1, false)
            pushQuad(&ui, hdr: true, x0 + halo, y0, x1 + halo, y1, haloC, g.u0, g.v0, g.u1, g.v1, false)
            pushQuad(&ui, hdr: true, x0, y0 - halo, x1, y1 - halo, haloC, g.u0, g.v0, g.u1, g.v1, false)
            pushQuad(&ui, hdr: true, x0, y0 + halo, x1, y1 + halo, haloC, g.u0, g.v0, g.u1, g.v1, false)
            if reflect {
                /* Bande courte sous les lettres : le nom du studio reste lisible en dessous. */
                let gap = size * 0.03
                let rh = min(y1 - y0, size * 0.16)
                if y1 + gap + rh < y + size * 1.12 {
                    let fade = SIMD4<Float>(col, 0.20 * alpha)
                    pushQuad(&ui, hdr: false, x0, y1 + gap, x1, y1 + gap + rh, fade, g.u0, g.v0, g.u1, g.v1, true)
                    pushQuad(&ui, hdr: true, x0, y1 + gap, x1, y1 + gap + rh, SIMD4<Float>(col * gain * 0.22, 0.22), g.u0, g.v0, g.u1, g.v1, true)
                }
            }
            pen += g.adv * k
        }
        let gx = cx - w * 0.5 + sweep * w
        let gw = max(2, size * 0.16)
        let gy0 = y
        let gy1 = y + size
        let glint = SIMD4<Float>(1, 1, 1, 0.55)
        ui.append(UIVert(pos: SIMD2(gx, gy0), uv: SIMD2(-1, -1), col: glint))
        ui.append(UIVert(pos: SIMD2(gx + gw, gy0), uv: SIMD2(-1, -1), col: glint))
        ui.append(UIVert(pos: SIMD2(gx + gw, gy1), uv: SIMD2(-1, -1), col: glint))
        ui.append(UIVert(pos: SIMD2(gx, gy0), uv: SIMD2(-1, -1), col: glint))
        ui.append(UIVert(pos: SIMD2(gx + gw, gy1), uv: SIMD2(-1, -1), col: glint))
        ui.append(UIVert(pos: SIMD2(gx, gy1), uv: SIMD2(-1, -1), col: glint))
        if titleHDR.count + 6 <= 4096 {
            let hg = SIMD4<Float>(repeating: gain * 1.4)
            let h4 = SIMD4<Float>(hg.x, hg.y, hg.z, 0.85)
            titleHDR.append(UIVert(pos: SIMD2(gx, gy0), uv: SIMD2(-1, -1), col: h4))
            titleHDR.append(UIVert(pos: SIMD2(gx + gw, gy0), uv: SIMD2(-1, -1), col: h4))
            titleHDR.append(UIVert(pos: SIMD2(gx + gw, gy1), uv: SIMD2(-1, -1), col: h4))
            titleHDR.append(UIVert(pos: SIMD2(gx, gy0), uv: SIMD2(-1, -1), col: h4))
            titleHDR.append(UIVert(pos: SIMD2(gx + gw, gy1), uv: SIMD2(-1, -1), col: h4))
            titleHDR.append(UIVert(pos: SIMD2(gx, gy1), uv: SIMD2(-1, -1), col: h4))
        }
        let avg = sum / Float(max(index, 1))
        hardSpec?.setTitle(anchor: SIMD2<Float>(cx, y + size * 0.45), mode: (reflect || gain >= 5) ? 2 : 1, color: avg)
    }

    /// « PONG 3D » discret en jeu : coin haut gauche, s'il ne mange pas le tableau des scores.
    func hudWordmark(_ ui: inout [UIVert], W: Float, H: Float, u: Float,
                     accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float) {
        let label = cstr(pg_ui(Int32(PG_UI_TITLE))).uppercased()
        let sz: Float = 20 * u
        let tw = measure(label, sz, .title)
        let boardLeft = (W - 720 * u) * 0.5
        guard 28 * u + tw + 16 * u < boardLeft else { return }
        spectacularTitle(&ui, 28 * u + tw * 0.5, 14 * u, sz, label, accent, accent2, beat, gain: 2.2, reflect: false)
    }

    private func pushQuad(_ ui: inout [UIVert], hdr: Bool, _ xa: Float, _ ya: Float, _ xb: Float, _ yb: Float,
                          _ c: SIMD4<Float>, _ u0: Float, _ v0: Float, _ u1: Float, _ v1: Float, _ flipV: Bool) {
        let p0 = flipV ? SIMD2(u0, v1) : SIMD2(u0, v0)
        let p1 = flipV ? SIMD2(u1, v1) : SIMD2(u1, v0)
        let p2 = flipV ? SIMD2(u1, v0) : SIMD2(u1, v1)
        let p3 = flipV ? SIMD2(u0, v0) : SIMD2(u0, v1)
        let vA = UIVert(pos: SIMD2(xa, ya), uv: p0, col: c)
        let vB = UIVert(pos: SIMD2(xb, ya), uv: p1, col: c)
        let vC = UIVert(pos: SIMD2(xb, yb), uv: p2, col: c)
        let vD = UIVert(pos: SIMD2(xa, yb), uv: p3, col: c)
        if hdr {
            if titleHDR.count + 6 <= 4096 {
                titleHDR.append(vA); titleHDR.append(vB); titleHDR.append(vC)
                titleHDR.append(vA); titleHDR.append(vC); titleHDR.append(vD)
            }
        } else {
            ui.append(vA); ui.append(vB); ui.append(vC)
            ui.append(vA); ui.append(vC); ui.append(vD)
        }
    }

    private func drawTitleHDR(_ enc: MTLRenderCommandEncoder, W: Float, H: Float) {
        guard !titleHDR.isEmpty, let spec = hardSpec else { return }
        let n = min(titleHDR.count, 4096)
        /* titleHDR entre dans rgba16Float avant beginPresent. uiPS est aussi
           l'interface du drawable : linéariser ici, côté CPU, seulement ce lot.
           L'alpha reste. Léger et Moyen ne passent pas par titleHDR. */
        var lin = Array(titleHDR.prefix(n))
        for i in lin.indices {
            let c = lin[i].col
            lin[i].col = SIMD4<Float>(pow(max(c.x, 0), 2.2), pow(max(c.y, 0), 2.2), pow(max(c.z, 0), 2.2), c.w)
        }
        lin.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                spec.titleRing.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
            }
        }
        var screen = SIMD2<Float>(W, H)
        enc.setRenderPipelineState(uiPipeline)
        enc.setDepthStencilState(depthOff)
        enc.setVertexBuffer(spec.titleRing.current, offset: 0, index: 0)
        enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
        enc.setFragmentTexture(atlas.texture, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
    }

    /// Cartouche de la cinématique (114 s, 20 plans). Rien hors de PG_PHASE_INTRO.
    private func drawIntroOverlay(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, bv: PgView,
                                  W: Float, H: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let elapsed = Float(pg_intro_elapsed_ms(game)) / 1000
        let shot = Int(pg_intro_line(game))
        if shot != introShotLogged {
            introShotLogged = shot
            let title = String(cString: pg_intro_text(game))
            let sid = String(cString: pg_intro_shot_id(game))
            fputs("Intro \(sid) t=\(String(format: "%.2f", elapsed)) s — \(title)\n", stderr)
        }
        let unit = pg_intro_shot_unit(game)
        let dur = max(1, Float(pg_intro_duration_ms()) / 1000)
        let fadeIn = min(1, max(0, unit / 0.12))
        let fadeOut = min(1, max(0, (1 - unit) / 0.10))
        let a = fadeIn * fadeOut
        let settle = min(1, max(0, (elapsed - (dur - 1.6)) / 1.2))
        let bar = 82 * u * (1 - settle)
        /* 0:00–0:02 : noir absolu, avant que les roches de cire ne s'assemblent. */
        if shot == 0 && elapsed < 2.4 {
            let black = elapsed < 2 ? Float(1) : max(0, (2.4 - elapsed) / 0.4)
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, black))
        }
        if bar > 0.5 {
            panel(&ui, 0, 0, W, bar, SIMD4<Float>(0, 0, 0, 0.88))
            panel(&ui, 0, H - bar, W, bar, SIMD4<Float>(0, 0, 0, 0.88))
        }
        /* p15 : blackout d'un battement avant l'entrée d'Ozzy. Le carton reste par-dessus. */
        if shot == 14 && unit < 0.16 {
            let black = 1 - unit / 0.16
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, black * 0.94))
        }
        let it = cstr(bv.intro_text)
        if a > 0.02 && !it.isEmpty && !(shot == 0 && elapsed < 1.6) {
            var size: Float = (shot == 0 ? 46 : (shot >= 18 ? 78 : 54)) * u
            let maxW = W * 0.86
            let mw = measure(it, size, .title)
            if mw > maxW && mw > 0 { size *= maxW / mw }
            let w = measure(it, size, .title)
            let x = W * 0.5 - w * 0.5
            let y = H * (shot == 0 ? 0.62 : 0.16)
            let titleCard = hardFrame && it.range(of: "PONG 3D", options: .caseInsensitive) != nil
            if titleCard {
                spectacularTitle(&ui, W * 0.5, y, size, it, accent, accent2, 0.6, gain: 5.6, reflect: false, alpha: a)
            } else {
                let halo = SIMD4<Float>(accent * 1.45, 0.72 * a)
                let spread = max(2.2, size * 0.055)
                let offs: [(Float, Float)] = [
                    (-spread, 0), (spread, 0), (0, -spread), (0, spread),
                    (-spread * 0.7, -spread * 0.7), (spread * 0.7, -spread * 0.7),
                    (-spread * 0.7, spread * 0.7), (spread * 0.7, spread * 0.7)
                ]
                for (dx, dy) in offs {
                    text(&ui, x + dx, y + dy, size, it, halo, .title, shadow: false)
                }
                let ink = accent2 * 0.18 + SIMD3<Float>(0.90, 0.91, 0.94)
                text(&ui, x, y, size, it, SIMD4<Float>(ink, a), .title, shadow: false)
            }
            let sub = cstr(pg_intro_subtitle(game))
            if !sub.isEmpty {
                textC(&ui, W * 0.5, y + size * 1.15, 24 * u, sub, SIMD4<Float>(0.82, 0.86, 0.92, a))
            }
            let uw = w * 0.55
            panel(&ui, (W - uw) * 0.5, y + size * 1.02, uw, max(2, 3 * u), SIMD4<Float>(accent2, 0.75 * a))
        }
        appendIntroDebug(&ui, W: W, H: H)
        if elapsed >= 4 && settle < 0.85 {
            let ha = min(1, (elapsed - 4) / 0.35) * (1 - settle)
            textC(&ui, W * 0.5, H - bar - 28 * u, 18 * u, cstr(pg_ui(Int32(PG_UI_SKIP_HINT))),
                  SIMD4<Float>(0.78, 0.82, 0.90, ha * 0.85))
        }
    }

    // MARK: dessin

    /// Bandeau des 10 premières secondes : état de l'intro, plan, temps, raison d'un skip.
    private func appendIntroDebug(_ ui: inout [UIVert], W: Float, H: Float) {
        guard !introDebugLine.isEmpty else { return }
        let u = H / 900
        panel(&ui, 12 * u, 10 * u, W - 24 * u, 34 * u, SIMD4<Float>(0, 0, 0, 0.86))
        textC(&ui, W * 0.5, 18 * u, 16 * u, introDebugLine, SIMD4<Float>(1, 0.95, 0.35, 1))
    }

    /// Acte 0 : logo 3D dès la première image. Pas de ciel, pas de cartouche, pas de fondu 0,32 s.
    private func drawKrackheadOpening(view: MTKView, rpd: MTLRenderPassDescriptor, cmd: MTLCommandBuffer,
                                      drawable: MTLDrawable, fx: FeedbackFX) {
        rpd.colorAttachments[0].clearColor = MTLClearColor(red: 0.01, green: 0.012, blue: 0.02, alpha: 1)
        rpd.colorAttachments[0].loadAction = .clear
        let W = Float(view.drawableSize.width)
        let H = Float(view.drawableSize.height)
        var hardOpen = false
        if profile.level == Int(PG_GFX_HARD), let spec = hardSpec,
           spec.arm(width: Int(W), height: Int(H)), presentUI != nil {
            hardOpen = spec.redirect(rpd)
        }
        guard var enc = cmd.makeRenderCommandEncoder(descriptor: rpd) else { return }
        krackhead.encode(enc, aspect: W / max(H, 1), ring: logoRing)
        logoRing = (logoRing + 1) % 3
        var uiPipe = uiPipeline
        if hardOpen, let spec = hardSpec {
            enc.endEncoding()
            if let next = spec.beginPresent(cmd, target: drawable.texture) {
                enc = next
                uiPipe = presentUI ?? uiPipeline
            } else {
                cmd.present(drawable)
                cmd.commit()
                krackhead.advance(fx.dt)
                return
            }
        }
        do {
            var ui: [UIVert] = []
            appendIntroDebug(&ui, W: W, H: H)
            if !ui.isEmpty {
                let n = min(ui.count, uiCap)
                ui.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        uiVerts.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
                    }
                }
                var screen = SIMD2<Float>(W, H)
                enc.setRenderPipelineState(uiPipe)
                enc.setDepthStencilState(depthOff)
                enc.setVertexBuffer(uiVerts, offset: 0, index: 0)
                enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
                enc.setFragmentTexture(atlas.texture, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
            }
        }
        if krackhead.showSkipHint {
            var ui: [UIVert] = []
            let u = H / 900
            textC(&ui, W * 0.5, H - 36 * u, 16 * u, cstr(pg_ui(Int32(PG_UI_SKIP_HINT))),
                  SIMD4<Float>(0.78, 0.82, 0.90, 0.78))
            if !ui.isEmpty {
                let n = min(ui.count, uiCap)
                ui.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        uiVerts.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
                    }
                }
                var screen = SIMD2<Float>(W, H)
                enc.setRenderPipelineState(uiPipe)
                enc.setDepthStencilState(depthOff)
                enc.setVertexBuffer(uiVerts, offset: 0, index: 0)
                enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
                enc.setFragmentTexture(atlas.texture, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
            }
        }
        enc.endEncoding()
        cmd.present(drawable)
        cmd.commit()
        krackhead.advance(fx.dt)
    }

    /// Vue orthographique depuis la lumière, pour la carte d'ombre 4096.
    private func shadowMatrix(_ light: SIMD3<Float>) -> float4x4 {
        var dir = light
        let len = simd_length(dir)
        dir = len > 1e-4 ? dir / len : SIMD3<Float>(0, 1, 0)
        let eye = dir * 48
        let target = SIMD3<Float>(0, 1.2, 0)
        var up = SIMD3<Float>(0, 1, 0)
        if abs(simd_dot(dir, up)) > 0.94 { up = SIMD3<Float>(0, 0, 1) }
        let f = simd_normalize(target - eye)
        let s = simd_normalize(simd_cross(f, up))
        let u = simd_cross(s, f)
        let view = float4x4(columns: (
            SIMD4<Float>(s.x, u.x, -f.x, 0),
            SIMD4<Float>(s.y, u.y, -f.y, 0),
            SIMD4<Float>(s.z, u.z, -f.z, 0),
            SIMD4<Float>(-simd_dot(s, eye), -simd_dot(u, eye), simd_dot(f, eye), 1)
        ))
        let extent: Float = 28
        let nearZ: Float = 1
        let farZ: Float = 96
        let ortho = float4x4(columns: (
            SIMD4<Float>(1 / extent, 0, 0, 0),
            SIMD4<Float>(0, 1 / extent, 0, 0),
            SIMD4<Float>(0, 0, 1 / (nearZ - farZ), 0),
            SIMD4<Float>(0, 0, nearZ / (nearZ - farZ), 1)
        ))
        return ortho * view
    }

    func draw(view: MTKView, game: UnsafeMutablePointer<PgGame>, fx: FeedbackFX = FeedbackFX()) {
        /* Triple tampon : si les N images sont encore sur le GPU, on saute sans attendre.
           Le drawable est demandé avec un délai nul (réglage de la vue) pour ne pas bloquer non plus. */
        guard inFlightSemaphore.tryAcquire() else {
            noteDroppedFrame()
            return
        }
        let gate = inFlightSemaphore
        var submitted = false
        defer { if !submitted { gate.release() } }
        let t0 = DispatchTime.now().uptimeNanoseconds
        guard let drawable = view.currentDrawable,
              let rpd = view.currentRenderPassDescriptor,
              let cmd = queue.makeCommandBuffer() else { return }
        FrameRing.begin(cmd)
        hardFrame = false
        titleHDR.removeAll(keepingCapacity: true)
        var logoCover = krackhead.presenting
        if logoCover {
            var probe = PgView()
            pg_view(game, &probe)
            /* p01 = le logo (0–10 s). Dès p02, la cinématique et ses cartons passent devant. */
            if probe.phase != PG_PHASE_INTRO || probe.intro_line > 0 {
                krackhead.dismiss()
                logoCover = false
            }
        }
        if logoCover {
            cmd.addCompletedHandler { _ in gate.release() }
            submitted = true
            drawKrackheadOpening(view: view, rpd: rpd, cmd: cmd, drawable: drawable, fx: fx)
            return
        }
        let sceneW = rpd.colorAttachments[0].texture?.width ?? Int(view.drawableSize.width)
        let sceneH = rpd.colorAttachments[0].texture?.height ?? Int(view.drawableSize.height)
        if let spec = hardSpec, spec.arm(width: sceneW, height: sceneH),
           presentUI != nil, presentLit != nil, presentGlow != nil {
            hardFrame = spec.redirect(rpd)
        }
        guard var enc = cmd.makeRenderCommandEncoder(descriptor: rpd) else { return }
        var post = false

        var bv = PgView()
        pg_view(game, &bv)
        Nibbles3D.shared.beginFrame()
        var pal = PgPalette()
        pg_world_palette(bv.world, &pal)
        func v3(_ t: (Float, Float, Float)) -> SIMD3<Float> { SIMD3<Float>(t.0, t.1, t.2) }
        let accent = v3(pal.accent), accent2 = v3(pal.accent2)
        let beat = fx.beat
        let introOn = !Nibbles3D.shared.isActive && bv.phase == PG_PHASE_INTRO
        let introLine = Int(bv.intro_line)
        let introUnit: Float = introOn ? pg_intro_shot_unit(game) : 0
        let liveArena = Int(pg_arena_current(game))
        let shownArena = introOn
            ? Int(pg_intro_arena_at(Int32(introLine), introUnit, Int32(liveArena)))
            : liveArena
        func introHides(_ id: String) -> Bool {
            guard introOn else { return false }
            if id == "03-foule" { return false }
            return pg_intro_section_enabled(Int32(introLine), introUnit, id) == 0
        }

        var eye: [Float] = [0, 0, 0]
        var tgt: [Float] = [0, 0, 0]
        var upv: [Float] = [0, 1, 0]
        var fov: Float = 50
        var ldir: [Float] = [0, 1, 0]
        var lcol: [Float] = [1, 1, 1]
        var amb: Float = 0.18
        eye.withUnsafeMutableBufferPointer { e in
            tgt.withUnsafeMutableBufferPointer { t in
                upv.withUnsafeMutableBufferPointer { u in
                    pg_scene_camera(game, e.baseAddress, t.baseAddress, u.baseAddress, &fov)
                }
            }
        }
        applyTransitCamera(game, phase: bv.phase, eye: &eye, tgt: &tgt, fov: &fov)
        if introOn {
            var de = [Float](repeating: 0, count: 3)
            var dtg = [Float](repeating: 0, count: 3)
            var dfov: Float = 0
            pg_intro_camera_delta(Int32(introLine), introUnit, &de, &dtg, &dfov)
            eye[0] += de[0]; eye[1] += de[1]; eye[2] += de[2]
            tgt[0] += dtg[0]; tgt[1] += dtg[1]; tgt[2] += dtg[2]
            fov += dfov
            planet.syncIntroGlobe(on: pg_intro_globe(Int32(introLine)) != 0, unit: introUnit,
                                  arena: max(0, shownArena))
            if introLine == 0 {
                /* Séquence d'ouverture : grosse balle fracassant la vitre + logo Krackhead, passe à droite de l'oreille, puis suivi vers le joueur au centre et recul de 50 % avant le plan suivant */
                let u = introUnit
                if u < 0.60 {
                    eye[0] = 0; eye[1] = 2.6; eye[2] = 8.4
                    tgt[0] = 0; tgt[1] = 2.2; tgt[2] = 0.0
                    fov = 52
                } else if u < 0.82 {
                    let k = (u - 0.60) / 0.22
                    let s = k * k * (3 - 2 * k)
                    eye[0] = 0 * (1 - s) + 3.6 * s
                    eye[1] = 2.6 * (1 - s) + 2.8 * s
                    eye[2] = 8.4 * (1 - s) + 4.8 * s
                    tgt[0] = 0
                    tgt[1] = 2.2 * (1 - s) + 1.45 * s
                    tgt[2] = 0
                    fov = 52 - 6 * s
                } else {
                    let k = (u - 0.82) / 0.18
                    let s = k * k * (3 - 2 * k)
                    let pull = 1.0 + 0.50 * s
                    eye[0] = 3.6 * pull
                    eye[1] = 1.45 + (2.8 - 1.45) * pull
                    eye[2] = 4.8 * pull
                    tgt[0] = 0; tgt[1] = 1.45; tgt[2] = 0
                    fov = 46 + 8 * s
                }
            } else if pg_intro_ozzy(Int32(introLine)) != 0 {
                /* Plan rapproché sur Ozzy et sa pipe fumante, avec recul de 50 % avant de passer au plan suivant */
                let mode = pg_intro_mode(Int32(introLine))
                let dramatic = mode == Int32(PG_INTRO_MODE_OZZY)
                let scale: Float = dramatic ? 1.0 : 1.28
                let ozX: Float = dramatic ? (bv.court_wid * 0.5 + 2.0) : (bv.court_wid * 0.5 + 1.5)
                let ozY: Float = dramatic ? 1.2 : 0.0
                let ozZ: Float = dramatic ? 0.0 : 0.2
                tgt[0] = ozX; tgt[1] = ozY + 1.38 * scale; tgt[2] = ozZ
                let k = max(0, min(1, (introUnit - 0.45) / 0.55))
                let pull = 1.0 + 0.50 * (k * k * (3 - 2 * k))
                eye[0] = tgt[0] + (dramatic ? -3.1 : 1.0) * pull
                eye[1] = tgt[1] + 0.65 * scale * pull
                eye[2] = tgt[2] + (dramatic ? 2.3 : 3.4) * pull
                fov = 46
            } else {
                /* Caméra d'intro moins serrée sur les personnages avec recul de 50 % avant la transition */
                let k = max(0, min(1, (introUnit - 0.50) / 0.50))
                let s = k * k * (3 - 2 * k)
                let zoomBack: Float = 0.68 * (1.0 + 0.50 * s)
                for j in 0..<3 { eye[j] = tgt[j] + (eye[j] - tgt[j]) * zoomBack }
            }
        } else {
            planet.syncIntroGlobe(on: false, unit: 0, arena: 0)
        }
        planet.update(dt: min(max(fx.dt, 0), 0.1))
        planet.applyRoomCamera(eye: &eye, tgt: &tgt, fov: &fov)
        if pg_replay_active(game) != 0 {
            let ang = pg_replay_orbit(game)
            let radius: Float = 20
            eye[0] = sin(ang) * radius
            eye[1] = 12
            eye[2] = cos(ang) * radius
            tgt[0] = -6
            tgt[1] = 2.2
            tgt[2] = 0
            fov = 52
        }
        ldir.withUnsafeMutableBufferPointer { d in
            lcol.withUnsafeMutableBufferPointer { c in
                pg_scene_light(game, d.baseAddress, c.baseAddress, &amb)
            }
        }
        var gradeOn = false
        var gTop = SIMD3<Float>(0, 0, 0), gBot = SIMD3<Float>(0, 0, 0)
        var gAcc = SIMD3<Float>(0, 0, 0), gAcc2 = SIMD3<Float>(0, 0, 0)
        var gFog = SIMD3<Float>(0, 0, 0)
        var gFogD: Float = 0.031
        if introOn {
            let w = pg_intro_light_weight(Int32(introLine), introUnit)
            if pg_intro_grade_on(Int32(introLine)) != 0 {
                var top = [Float](repeating: 0, count: 3)
                var bot = [Float](repeating: 0, count: 3)
                var ac = [Float](repeating: 0, count: 3)
                var ac2 = [Float](repeating: 0, count: 3)
                var fogc = [Float](repeating: 0, count: 3)
                var lit = [Float](repeating: 0, count: 3)
                var dens: Float = 0.031
                var ambG: Float = amb
                pg_intro_grade_colors(Int32(introLine), &top, &bot, &ac, &ac2, &fogc, &lit, &dens, &ambG)
                gradeOn = true
                gTop = SIMD3(top[0], top[1], top[2])
                gBot = SIMD3(bot[0], bot[1], bot[2])
                gAcc = SIMD3(ac[0], ac[1], ac[2])
                gAcc2 = SIMD3(ac2[0], ac2[1], ac2[2])
                gFog = SIMD3(fogc[0], fogc[1], fogc[2])
                gFogD = dens
                lcol[0] = lit[0]; lcol[1] = lit[1]; lcol[2] = lit[2]
                amb = ambG
            } else if w > 0.001 {
                var rgb = [Float](repeating: 1, count: 3)
                var ambT: Float = amb
                pg_intro_light_tint(Int32(introLine), &rgb, &ambT)
                lcol[0] = lcol[0] * (1 - w) + rgb[0] * w
                lcol[1] = lcol[1] * (1 - w) + rgb[1] * w
                lcol[2] = lcol[2] * (1 - w) + rgb[2] * w
                amb = amb * (1 - w) + ambT * w
            }
        }

        if Nibbles3D.shared.isActive {
            let cam = Nibbles3D.shared.camera(courtWid: bv.court_wid, courtLen: bv.court_len, courtHt: bv.court_ht)
            eye = [cam.eye.x, cam.eye.y, cam.eye.z]
            tgt = [cam.target.x, cam.target.y, cam.target.z]
            upv = [0, 1, 0]
            fov = 48
        }

        let W = Float(view.drawableSize.width)
        let H = Float(view.drawableSize.height)
        let aspect = W / max(H, 1)
        var proj = [Float](repeating: 0, count: 16)
        var look = [Float](repeating: 0, count: 16)
        var vp = [Float](repeating: 0, count: 16)
        proj.withUnsafeMutableBufferPointer { pg_mat4_perspective($0.baseAddress, fov, aspect, 0.1, 300) }
        look.withUnsafeMutableBufferPointer { lk in
            eye.withUnsafeBufferPointer { e in
                tgt.withUnsafeBufferPointer { tg in
                    upv.withUnsafeBufferPointer { u in
                        pg_mat4_look_at(lk.baseAddress, e.baseAddress, tg.baseAddress, u.baseAddress)
                    }
                }
            }
        }
        vp.withUnsafeMutableBufferPointer { o in
            proj.withUnsafeBufferPointer { a in
                look.withUnsafeBufferPointer { b in
                    pg_mat4_mul(o.baseAddress, a.baseAddress, b.baseAddress)
                }
            }
        }

        let vpMat = mat4(vp)
        lastViewProj = vpMat
        menuRows.removeAll()
        let kitNow = Int(pg_arena_kit(Int32(shownArena)))
        let introHdriTex = introOn ? TextureLibrary.hdri(Cc0Pack.introName(shot: Int(bv.intro_line))) : nil
        let arenaHdriTex = TextureLibrary.hdri(Cc0Pack.arenaHdri(kit: kitNow))
        let envTex = introHdriTex ?? arenaHdriTex
        frameEnv = envTex ?? TextureLibrary.neutralEnv
        var uni = GPUUniforms(
            viewProj: vpMat,
            camera: SIMD4<Float>(eye[0], eye[1], eye[2], 1),
            light: SIMD4<Float>(ldir[0], ldir[1], ldir[2], 1),
            params: SIMD4<Float>(amb, bv.time_sec, beat, Float(bv.world)),
            lightColor: SIMD4<Float>(lcol[0], lcol[1], lcol[2], 1),
            fog: SIMD4<Float>(gradeOn ? gFog : v3(pal.fog), gradeOn ? gFogD : 0.031),
            bgTop: SIMD4<Float>(gradeOn ? gTop : simd_min(v3(pal.bg_top) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            bgBottom: SIMD4<Float>(gradeOn ? gBot : simd_min(v3(pal.bg_bottom) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            accent: SIMD4<Float>(gradeOn ? gAcc : accent, 1),
            accent2: SIMD4<Float>(gradeOn ? gAcc2 : accent2, 1),
            screen: SIMD4<Float>(W, H, aspect, sectionsReplace.contains("stars") ? 1 : 0),
            invViewProj: vpMat.inverse,
            cc0: SIMD4<Float>(envTex == nil ? 0 : 1, introOn ? 1 : 0, shadowMap == nil ? 0 : 1, 0),
            ballPos: .zero,
            ballRgb: .zero,
            lightViewProj: shadowMatrix(SIMD3<Float>(ldir[0], ldir[1], ldir[2]))
        )
        uniforms.contents().copyMemory(from: &uni, byteCount: MemoryLayout<GPUUniforms>.stride)

        syncIntroSpectacle(phase: bv.phase, time: bv.time_sec, accent: accent, accent2: accent2, emitRing: false)
        stepParticles(fx.dt)
        fireworks.update(dt: fx.dt)
        let vdt = min(max(fx.dt, 0), 0.1)
        for i in 0..<2 { stringFlex[i].1 += vdt }
        ceilFlash = max(0, ceilFlash - vdt * 1.7)
        let ball = SIMD3<Float>(bv.ball.0, bv.ball.1, bv.ball.2)
        let playing = bv.phase == PG_PHASE_PLAY || bv.phase == PG_PHASE_PAUSE
        let replayingEarly = pg_replay_active(game) != 0
        if bv.phase == PG_PHASE_PLAY && trailOn {
            /* Le cœur pose déjà une position distincte à chaque image de ralenti.
             * On n'efface la traînée que sur une vraie téléportation, pas sur le pas de 8 ms. */
            if let last = trail.first, simd_distance(last, ball) > 4 { trail.removeAll() }
            if !replayingEarly || trail.first.map({ simd_distance($0, ball) > 1e-5 }) ?? true {
                trail.insert(ball, at: 0)
            }
            if trail.count > profile.trailSegments { trail.removeLast(trail.count - profile.trailSegments) }
        } else if !playing || !trailOn {
            trail.removeAll()
        }

        var opaqueCubes: [GPUInstance] = []
        var transCubes: [GPUInstance] = []
        var litSpheres: [GPUInstance] = []
        var transSpheres: [GPUInstance] = []
        var glow: [GPUInstance] = []
        var charCubes: [GPUInstance] = []
        var charTrans: [GPUInstance] = []
        var ballShell: [GPUInstance] = []
        let detailedCast = castKit != nil
        let arenaNow = Int(pg_arena_current(game))
        opaqueCubes.reserveCapacity(16000)
        litSpheres.reserveCapacity(8000)
        glow.reserveCapacity(4000)
        /* Priorité : la balle, les raquettes et la table. La foule ne peut pas prendre ces slots. */
        var priorityOpaque: [GPUInstance] = []
        var priorityTrans: [GPUInstance] = []
        var prioritySpheres: [GPUInstance] = []
        var priorityTransSpheres: [GPUInstance] = []
        var priorityGlow: [GPUInstance] = []

        var sceneBoxes = [PgSceneBox](repeating: PgSceneBox(), count: 32)
        let nBoxes = Int(sceneBoxes.withUnsafeMutableBufferPointer { pg_scene_boxes(game, $0.baseAddress, 32) })
        var tableBoxes: [GPUInstance] = []
        for k in 0..<min(nBoxes, sceneBoxes.count) {
            let b = sceneBoxes[k]
            tableBoxes.append(inst(trs(b.pos.0, b.pos.1, b.pos.2, b.size.0, b.size.1, b.size.2),
                                   SIMD3<Float>(b.rgba.0, b.rgba.1, b.rgba.2), b.rgba.3, glow: b.glow))
        }
        /* Contexte commun des sections (arène affichée, caméra, temps). */
        let ctx = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                     vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2,
                                     arenaOverride: introOn ? shownArena : nil)
        sectionCtx = ctx
        for sec in sections { sec.recolorTable(&tableBoxes, ctx) }
        /* Gymnase : le plateau du monde Néon est violet. Ici, érable doré et lignes crème. */
        if introOn, tableBoxes.count > 13 {
            let mode = Int(pg_intro_mode(Int32(introLine)))
            if mode == Int(PG_INTRO_MODE_GYM) || mode == Int(PG_INTRO_MODE_QUEBEC) || mode == Int(PG_INTRO_MODE_QC4) {
                let maple = SIMD3<Float>(0.86, 0.58, 0.28)
                let cream = SIMD3<Float>(0.97, 0.95, 0.90)
                tableBoxes[0].color = SIMD4<Float>(maple, 1)
                for i in [1, 10, 11, 12, 13] where i < tableBoxes.count {
                    let a = tableBoxes[i].color.w
                    tableBoxes[i].color = SIMD4<Float>(cream, max(a, 0.92))
                }
            }
        }
        /* Les bandes LNH remplacent les deux murs translucides et leurs rails.
           La table reste prioritaire : la foule ne peut pas prendre ses slots. */
        let rinkOn = sections.contains { $0.id == "rink-lnh" }
        for (k, i) in tableBoxes.enumerated() {
            if rinkOn && RinkScene.hidesBox(k) { continue }
            if i.color.w >= 0.999 { priorityOpaque.append(i) } else { priorityTrans.append(i) }
        }

        /* Raquettes : matériau lumineux + halo additif. */
        func whiten(_ c: SIMD3<Float>, _ k: Float) -> SIMD3<Float> { c + (SIMD3<Float>(1, 1, 1) - c) * min(max(k, 0), 1) * 0.8 }
        let ps = SIMD3<Float>(bv.paddle_size.0, bv.paddle_size.1, bv.paddle_size.2)
        let replaying = pg_replay_active(game) != 0
        func onCourt(_ p: SIMD3<Float>) -> SIMD3<Float> {
            guard replaying else { return p }
            let limit = max(1, bv.court_len * 0.5 - 0.2)
            let z = min(limit, max(-limit, p.z))
            let y = max(p.y, 0.45)
            return SIMD3<Float>(p.x, y, z)
        }
        let padL = onCourt(SIMD3<Float>(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2))
        let padR = onCourt(SIMD3<Float>(bv.paddle_r.0, bv.paddle_r.1, bv.paddle_r.2))
        let colL = whiten(v3(pal.paddle_l), fx.padL), colR = whiten(v3(pal.paddle_r), fx.padR)
        let useRackets = rackets != nil
        /* Le ralenti rejoue l'échange : pas la pose de service (serve_ms figé après le point). */
        let serveShown: Int32 = replaying ? 0 : bv.serve_ms
        if !useRackets {
            appendTennisRacket(&priorityOpaque, at: padL, size: ps, color: colL, ownPositiveZ: false,
                               serveYaw: serveFaceYaw(game, side: Int32(PG_SIDE_LEFT), serveMs: serveShown), side: 0,
                               lockFace: replaying)
            appendTennisRacket(&priorityOpaque, at: padR, size: ps, color: colR, ownPositiveZ: true,
                               serveYaw: serveFaceYaw(game, side: Int32(PG_SIDE_RIGHT), serveMs: serveShown), side: 1,
                               lockFace: replaying)
        }
        let haloK: Float = useRackets ? 0.30 : 1.0
        priorityGlow.append(inst(trs(padL.x, padL.y, padL.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_l), (0.35 + 0.6 * fx.padL) * haloK))
        priorityGlow.append(inst(trs(padR.x, padR.y, padR.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_r), (0.35 + 0.6 * fx.padR) * haloK))
        if hardFrame && fx.padL > 0.04 {
            priorityGlow.append(inst(trs(padL.x, padL.y, padL.z, ps.x * 2.3, ps.y * 2.6, 1.5), v3(pal.paddle_l) * (4.2 * fx.padL), 0.62))
        }
        if hardFrame && fx.padR > 0.04 {
            priorityGlow.append(inst(trs(padR.x, padR.y, padR.z, ps.x * 2.3, ps.y * 2.6, 1.5), v3(pal.paddle_r) * (4.2 * fx.padR), 0.62))
        }

        /* Balle : coque texturée par salle, ou cuir mat si le tableau n'est pas là.
           Pendant l'échange, Ozzy et le dernier rebond, une balle scénarisée remplace la balle au repos. */
        var drawBall = ball
        var scriptedBall = false
        if introOn {
            var sp = [Float](repeating: 0, count: 3)
            if pg_intro_script_ball(Int32(introLine), introUnit, &sp) != 0 {
                scriptedBall = true
                drawBall = SIMD3<Float>(sp[0], sp[1], sp[2])
            }
        }
        let rad = bv.ball_radius * (1 + 0.35 * fx.ball)
        let ballArena = introOn ? shownArena : arenaNow
        let shellSpin = replaying ? bv.ball_roll : (drawBall.x * 1.8 + drawBall.z * 1.2)
        let ballVel = SIMD3<Float>(bv.ball_vel.0, bv.ball_vel.1, bv.ball_vel.2)
        let ballLook = hardFrame ? HardSpectacle.ballLook(vel: ballVel,
                                                      spinX: bv.ball_spin.0, spinY: bv.ball_spin.1) : nil
        let ballSpeed01 = ballLook?.speed ?? 0
        let introK: Float = introOn ? 0.55 : 1
        if let ballLook {
            var bp = SIMD4<Float>(drawBall.x, drawBall.y, drawBall.z, (7.5 + 14 * ballLook.speed + 6 * fx.ball) * introK)
            /* ballLook.color (cool, hot, mag) : affichage. Hard as Fuck linéarise
               une fois avant le facteur d'intensité. ballRgb.w reste.
               La traînée lit encore la couleur d'affichage : glowQuadPS la linéarise. */
            let lookLin = SIMD3<Float>(pow(max(ballLook.color.x, 0), 2.2),
                                       pow(max(ballLook.color.y, 0), 2.2),
                                       pow(max(ballLook.color.z, 0), 2.2))
            var bc = SIMD4<Float>(lookLin * (2.5 + 2.0 * ballLook.speed) * introK, 1)
            let raw = uniforms.contents()
            let oPos = MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.ballPos)!
            let oRgb = MemoryLayout<GPUUniforms>.offset(of: \GPUUniforms.ballRgb)!
            withUnsafeBytes(of: bp) { raw.advanced(by: oPos).copyMemory(from: $0.baseAddress!, byteCount: 16) }
            withUnsafeBytes(of: bc) { raw.advanced(by: oRgb).copyMemory(from: $0.baseAddress!, byteCount: 16) }
        }
        let invR = 1.0 / max(rad, 0.05)
        if introOn {
            ballRotX += 3.1 * fx.dt
            ballRotY += 4.3 * fx.dt
            ballRotZ += 2.6 * fx.dt
        } else if replaying {
            ballRotY = bv.ball_roll
            ballRotX = bv.ball_roll * 0.7
            ballRotZ = bv.ball_roll * 0.4
        } else {
            ballRotX += (bv.ball_spin.1 * 2.8 + ballVel.z * invR * 0.55) * fx.dt
            ballRotY += (bv.ball_spin.0 * 3.0 + ballVel.x * invR * 0.45) * fx.dt
            ballRotZ += (-ballVel.x * invR * 0.45 + bv.ball_spin.0 * 1.1) * fx.dt
        }
        appendVisibleBall(&prioritySpheres, &priorityGlow, &ballShell, ball: drawBall, rad: rad, flash: fx.ball,
                          arena: ballArena, detailed: detailedCast,
                          rotX: ballRotX, rotY: ballRotY, rotZ: ballRotZ,
                          hdr: ballLook.map { $0.color * introK }, vel: ballVel,
                          spinXY: SIMD2<Float>(bv.ball_spin.0, bv.ball_spin.1))
        let shadowK = max(0.15, 1 - drawBall.y / 6)
        /* Contour sombre derrière la balle (lisible sur les tables aux drapeaux clairs). */
        if playing {
            let toB = simd_normalize(ball - SIMD3<Float>(eye[0], eye[1], eye[2]))
            let cp = ball + toB * rad * 1.25
            let d = rad * 2.75
            priorityTransSpheres.append(inst(trs(cp.x, cp.y, cp.z, d, d, d), SIMD3<Float>(0.02, 0.02, 0.05), 0.62))
        }
        priorityTransSpheres.append(inst(trs(drawBall.x, 0.012, drawBall.z, rad * 2.6, 0.01, rad * 2.6), SIMD3<Float>(0, 0, 0), 0.45 * shadowK))
        if introOn && introLine == 0 {
            /* Grosse balle fracassant la vitre noire + logo Krackhead Productions, passant à droite de l'oreille vers l'arène */
            let u = introUnit
            if u < 0.35 {
                /* Mur de verre noir intact devant le fond */
                priorityTrans.append(inst(trs(0, 2.2, 0.2, 16, 9, 0.08), SIMD3<Float>(0.02, 0.02, 0.04), 0.92))
                let bz = -14.0 + (u / 0.35) * 14.0
                let spin = u * 18.0
                prioritySpheres.append(inst(trsMatrix(0, 2.2, bz, spin, spin * 1.2, spin * 0.7, 2.7, 2.7, 2.7),
                                            SIMD3<Float>(0.96, 0.96, 0.96), 0.0))
            } else {
                let k = (u - 0.35) / 0.65
                /* Éclats de vitre noire et de lettres Krackhead qui volent */
                for si in 0..<36 {
                    let ang = Float(si) * 0.4363 + Float(si % 5) * 0.3
                    let spd = 3.5 + Float(si % 7) * 1.4
                    let sx = cos(ang) * spd * k
                    let sy = 2.2 + sin(ang) * spd * k - 3.8 * k * k
                    let sz = 0.2 + (2.5 + Float(si % 4) * 1.8) * k
                    let spin = k * (8.0 + Float(si % 5) * 3.0)
                    let dark = (si % 3 != 0)
                    let col = dark ? SIMD3<Float>(0.04, 0.04, 0.06) : accent
                    let m = trsMatrix(sx, sy, sz, spin, spin * 0.7, spin * 1.3, 0.48, 0.36, 0.06)
                    if dark { priorityTrans.append(inst(m, col, max(0.05, 0.88 * (1 - k)))) }
                    else { priorityGlow.append(inst(m, col, max(0.15, 0.65 * (1 - k)))) }
                }
                if u < 0.62 {
                    /* La grosse balle passe à droite de l'oreille */
                    let p = (u - 0.35) / 0.27
                    let bx = 0.0 + 0.95 * p
                    let by = 2.2 + 0.12 * p
                    let bz = 0.0 + 8.6 * p
                    let spin = u * 24.0
                    prioritySpheres.append(inst(trsMatrix(bx, by, bz, spin, spin * 1.3, spin * 0.9, 2.7, 2.7, 2.7),
                                                SIMD3<Float>(0.96, 0.96, 0.96), 0.0))
                } else {
                    /* La balle file au centre de l'arène pour être attrapée par le joueur en gros plan avec clin d'œil */
                    let p = min(1.0, (u - 0.62) / 0.20)
                    let bx = 0.95 * (1 - p)
                    let by = 2.32 * (1 - p) + 1.45 * p
                    let bz = 8.6 * (1 - p)
                    let radNow: Float = 1.35 * (1 - p) + 0.22 * p
                    let spin = u * 20.0
                    prioritySpheres.append(inst(trsMatrix(bx, by, bz, spin, spin * 1.2, spin * 0.8, radNow * 2, radNow * 2, radNow * 2),
                                                SIMD3<Float>(0.96, 0.96, 0.96), 0.0))
                    /* Joueur en gros plan au centre qui attrape la balle et fait un clin d'œil (u = 0.78..0.90) */
                    let wink = (u >= 0.78 && u <= 0.90)
                    priorityGlow.append(inst(trs(0, 0.95, 0, 0.56, 1.05, 0.30), accent, 0.25))
                    prioritySpheres.append(inst(trs(0, 1.72, 0, 0.44, 0.44, 0.44), SIMD3<Float>(0.86, 0.70, 0.56), 0.05))
                    priorityGlow.append(inst(trs(-0.08, 1.76, 0.20, 0.06, 0.06, 0.04), SIMD3<Float>(0.05, 0.05, 0.08), 0.05))
                    priorityGlow.append(inst(trs(0.08, 1.76, 0.20, 0.07, wink ? 0.015 : 0.06, 0.04), SIMD3<Float>(0.05, 0.05, 0.08), 0.05))
                }
            }
        }
        appendCeilingStrip(&glow, bv: bv, accent: accent)
        /* Cadre de balles Pong 3D multicolores tournantes autour de l'écran : intro seulement, jamais pendant le jeu */
        if introOn {
            let eyeV = SIMD3<Float>(eye[0], eye[1], eye[2])
            let tgtV = SIMD3<Float>(tgt[0], tgt[1], tgt[2])
            let upV  = SIMD3<Float>(upv[0], upv[1], upv[2])
            let fwd  = simd_normalize(tgtV - eyeV)
            let right = simd_normalize(simd_cross(fwd, upV))
            let camUp = simd_cross(right, fwd)
            let dist: Float = 3.4
            let halfH = dist * tan(fov * .pi / 360.0)
            let halfW = halfH * max(aspect, 0.5)
            let bxEdge = halfW * 0.90
            let byEdge = halfH * 0.89
            let bRad = halfH * 0.050
            let nx = 14, ny = 8
            let borderColors: [SIMD3<Float>] = [
                SIMD3(0.15, 1.00, 0.25), SIMD3(1.00, 0.08, 0.12), SIMD3(1.00, 0.42, 0.04),
                SIMD3(0.88, 0.72, 0.54), SIMD3(0.85, 0.88, 0.92), SIMD3(0.08, 0.48, 1.00),
                SIMD3(1.00, 0.92, 0.08)
            ]
            var idx = 0
            func emitBorderBall(_ u: Float, _ v: Float) {
                let pos = eyeV + fwd * dist + right * u + camUp * v
                let col = borderColors[idx % borderColors.count]
                let spin = Float(bv.time_sec) * 3.4 + Float(idx) * 0.45
                let m = trsMatrix(pos.x, pos.y, pos.z, spin, spin * 1.3, spin * 0.8, bRad * 2, bRad * 2, bRad * 2)
                prioritySpheres.append(inst(m, col, 0.18))
                idx += 1
            }
            for ix in 0...nx {
                let tx = -bxEdge + (2 * bxEdge) * Float(ix) / Float(nx)
                emitBorderBall(tx, byEdge)
            }
            for iy in 1..<ny {
                let ty = byEdge - (2 * byEdge) * Float(iy) / Float(ny)
                emitBorderBall(bxEdge, ty)
            }
            for ix in 0...nx {
                let tx = bxEdge - (2 * bxEdge) * Float(ix) / Float(nx)
                emitBorderBall(tx, -byEdge)
            }
            for iy in 1..<ny {
                let ty = -byEdge + (2 * byEdge) * Float(iy) / Float(ny)
                emitBorderBall(-bxEdge, ty)
            }
        }
        /* Deux grosses balles 3D texturées tournant sur l'axe vertical aux extrémités du menu, OU les 6 raquettes classiques en bas de l'écran */
        let onMenuPage = (bv.phase == PG_PHASE_TITLE || bv.phase == PG_PHASE_ARENA || bv.phase == PG_PHASE_SELECT)
        if onMenuPage {
            let eyeV = SIMD3<Float>(eye[0], eye[1], eye[2])
            let tgtV = SIMD3<Float>(tgt[0], tgt[1], tgt[2])
            let upV  = SIMD3<Float>(upv[0], upv[1], upv[2])
            let fwd  = simd_normalize(tgtV - eyeV)
            let right = simd_normalize(simd_cross(fwd, upV))
            let camUp = simd_cross(right, fwd)
            let dist: Float = 5.0
            let halfH = dist * tan(fov * .pi / 360.0)
            let halfW = halfH * max(aspect, 0.5)
            let page = pg_menu_page(game)
            if page == Int32(PG_PAGE_PADDLE) || bv.phase == PG_PHASE_SELECT {
                let pModel = Int(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
                let rY = -halfH * 0.86
                let rXSpan = halfW * 0.78
                let rScale: Float = 0.32
                /* Les 6 modèles classiques, dans l'ordre du menu (0 stylo … 5 badminton). */
                for ri in 0..<6 {
                    let frac = (Float(ri) / 5.0) * 2.0 - 1.0
                    let pos = eyeV + fwd * dist + right * (frac * rXSpan) + camUp * rY
                    let spin = Float(bv.time_sec) * 1.8 + Float(ri) * 0.45
                    let chosen = ri == pModel
                    let rCol = chosen ? accent : ((ri % 2 == 0) ? v3(pal.paddle_l) : v3(pal.paddle_r))
                    let mFace = trsMatrix(pos.x, pos.y, pos.z, 0.35, spin, 0, rScale * 1.0, rScale * 1.25, rScale * 0.14)
                    let mRim  = trsMatrix(pos.x, pos.y, pos.z, 0.35, spin, 0, rScale * 1.12, rScale * 1.36, rScale * 0.08)
                    let mGrip = trsMatrix(pos.x, pos.y - rScale * 0.82, pos.z, 0.35, spin, 0, rScale * 0.22, rScale * 0.55, rScale * 0.12)
                    priorityOpaque.append(inst(mFace, rCol, 1.0, glow: chosen ? 0.55 : 0.22))
                    priorityOpaque.append(inst(mRim, accent, 1.0, glow: chosen ? 0.55 : 0.28))
                    priorityOpaque.append(inst(mGrip, SIMD3<Float>(0.22, 0.16, 0.10), 1.0, glow: 0.05))
                }
            } else {
                let bRad = halfH * 0.21
                let spinY = Float(bv.time_sec) * 2.2
                for sideSign: Float in [-1.0, 1.0] {
                    let pos = eyeV + fwd * dist + right * (sideSign * halfW * 0.78)
                    appendVisibleBall(&prioritySpheres, &priorityGlow, &ballShell, ball: pos, rad: bRad, flash: 0,
                                      arena: arenaNow, detailed: true,
                                      rotX: 0, rotY: spinY * sideSign, rotZ: 0,
                                      hdr: nil, vel: .zero, spinXY: .zero)
                }
            }
            /* Drapeau haute définition animé par le vent, centré au premier plan dans le menu d'accueil / Votre nom */
            if page == Int32(PG_PAGE_MAIN) || page == Int32(PG_PAGE_IDENTITY) {
                let fDist: Float = 3.2
                let fHalfH = fDist * tan(fov * .pi / 360.0)
                let fW: Float = fHalfH * 0.52
                let fH: Float = fW * 0.62
                let fCenter = eyeV + fwd * fDist - camUp * (fHalfH * 0.78)
                let cIdx = Int(max(0, pg_opt_get(game, Int32(PG_OPT_WORLD))))
                let cPal: [[SIMD3<Float>]] = [
                    [SIMD3(0.05, 0.32, 0.78), SIMD3(0.96, 0.97, 0.99), SIMD3(0.05, 0.32, 0.78)],
                    [SIMD3(0.86, 0.12, 0.14), SIMD3(0.96, 0.97, 0.99), SIMD3(0.86, 0.12, 0.14)],
                    [SIMD3(0.08, 0.56, 0.24), SIMD3(0.96, 0.97, 0.99), SIMD3(0.84, 0.14, 0.16)],
                    [SIMD3(0.08, 0.28, 0.68), SIMD3(0.96, 0.97, 0.99), SIMD3(0.84, 0.14, 0.16)],
                    [SIMD3(0.94, 0.74, 0.12), SIMD3(0.12, 0.12, 0.16), SIMD3(0.84, 0.16, 0.14)]
                ]
                let stripes = cPal[cIdx % cPal.count]
                let cols = 18
                let rows = 3
                let cellW = fW / Float(cols)
                let cellH = fH / Float(rows)
                for r in 0..<rows {
                    let baseC = stripes[r % stripes.count]
                    for c in 0..<cols {
                        let u = Float(c) / Float(cols - 1)
                        let wind = sin(Float(bv.time_sec) * 5.2 - u * 5.4 + Float(r) * 0.35) * (0.045 * (0.25 + u))
                        let p = fCenter + right * ((u - 0.5) * fW) + camUp * ((0.5 - (Float(r) + 0.5) / Float(rows)) * fH) + fwd * wind
                        let shade = 0.88 + 0.22 * cos(Float(bv.time_sec) * 5.2 - u * 5.4)
                        priorityGlow.append(inst(trs(p.x, p.y, p.z, cellW * 1.05, cellH * 1.05, 0.015), baseC * shade, 0.55))
                    }
                }
            }
        }
        /* Véhicules volants dans le ciel (dont une escadrille à 2× la vitesse des autres) */
        for vi in 0..<6 {
            let express = (vi >= 3)
            let spd: Float = express ? 13.0 : 6.5
            let span: Float = 72.0
            let vx = fmod(Float(bv.time_sec) * spd + Float(vi) * 14.0, span) - span * 0.5
            let vy: Float = 9.5 + Float(vi % 3) * 2.4
            let vz: Float = -28.0 - Float(vi % 3) * 4.5
            let vCol = express ? accent : accent2
            priorityOpaque.append(inst(trs(vx, vy, vz, 1.6, 0.34, 0.55), vCol, 1.0, glow: 0.45))
            priorityGlow.append(inst(trs(vx - 0.9, vy, vz, 0.45, 0.22, 0.32), SIMD3<Float>(0.4, 0.9, 1.0), 0.95))
        }
        /* Surface et toit complet en plexiglas au-dessus de la table et des bordures avec reflets et marques d'usure.
           Vue du dessus en Pong 3D : le toit (verre PBR, métal 0,65) couvre toute la table et éblouit.
           On le masque alors, et on le garde dès que Nibbles 3D se joue dessus. */
        if bv.court_wid > 1 && bv.court_len > 1 {
            let cw = bv.court_wid
            let cl = bv.court_len
            let topY = max(bv.court_ht, 2.8)
            let showRoof = Nibbles3D.plexiRoofVisible(
                camera: pg_opt_get(game, Int32(PG_OPT_CAMERA)),
                introOn: introOn,
                replay: pg_replay_active(game) != 0,
                planet: planet.active)
            if showRoof {
                var mTop = inst(trs(0, topY, 0, cw + 0.3, 0.04, cl + 0.3), SIMD3<Float>(0.78, 0.90, 1.0), 0.18)
                mTop.extra.y = 3.0
                priorityTrans.append(mTop)
                /* Reflets obliques et marques d'usure visibles sur le plexiglas du dessus */
                for ui in 0..<5 {
                    let ux = (Float(ui) - 2.0) * (cw * 0.22)
                    let uz = sin(Float(ui) * 1.7) * (cl * 0.28)
                    priorityTrans.append(inst(trsMatrix(ux, topY + 0.025, uz, 0, 0.42, 0, 1.35, 0.008, 0.06),
                                              SIMD3<Float>(0.92, 0.96, 1.0), 0.22))
                }
            }
            var mDeck = inst(trs(0, 0.035, 0, cw, 0.015, cl), SIMD3<Float>(0.82, 0.92, 1.0), 0.14)
            mDeck.extra.y = 3.0
            priorityTrans.append(mDeck)
        }
        appendNibbles3D(opaque: &priorityOpaque, glow: &priorityGlow,
                        courtWid: bv.court_wid, courtLen: bv.court_len, courtHt: bv.court_ht)
        if introOn && pg_intro_trails(Int32(introLine)) != 0 {
            introTrail.insert(drawBall, at: 0)
            if introTrail.count > 16 { introTrail.removeLast(introTrail.count - 16) }
            if introTrail.count > 2 {
                let n = Float(introTrail.count)
                for k in 1..<introTrail.count {
                    var rgb = [Float](repeating: 0, count: 3)
                    pg_intro_trail_rgb(Int32(k), &rgb)
                    let col = SIMD3<Float>(rgb[0], rgb[1], rgb[2])
                    let f = 1 - Float(k) / n
                    let mul: Float = hardFrame ? 1.8 : 1
                    appendStreak(&glow, introTrail[k], introTrail[k - 1], rad * (0.55 + 1.4 * f), col * mul, 0.72 * f)
                }
            }
            if pg_intro_sparks(Int32(introLine)) != 0 {
                let bucket = Int(bv.time_sec * 6)
                if bucket != introImpactBucket {
                    introImpactBucket = bucket
                    var rgb = [Float](repeating: 0, count: 3)
                    pg_intro_trail_rgb(Int32(bucket), &rgb)
                    impact(at: drawBall, color: SIMD3<Float>(rgb[0], rgb[1], rgb[2]), power: 1.05, arena: shownArena)
                }
            }
        } else if introTrail.count > 0 || introImpactBucket >= 0 {
            introTrail.removeAll(keepingCapacity: true)
            introImpactBucket = -1
        }
        if !scriptedBall && trail.count > 2 {
            if detailedCast {
                let st = CharacterDetail.ballStyle(arena: arenaNow)
                let mul: Float = hardFrame ? (2.6 + 4.2 * ballSpeed01) : 1
                for k in 1..<trail.count {
                    for s in CharacterDetail.trailStamps(style: st, index: k, count: trail.count, radius: rad) where !s.gap {
                        appendStreak(&glow, trail[k], trail[k - 1], s.thick, s.color * mul, s.alpha)
                        if hardFrame {
                            appendStreak(&glow, trail[k], trail[k - 1], s.thick * 2.4, s.color * mul * 0.42, s.alpha * 0.55)
                        }
                    }
                }
            } else {
                let n = Float(trail.count)
                let ballCol = v3(pal.ball)
                for k in 1..<trail.count {
                    let f = 1 - Float(k) / n
                    let c = accent * (1 - f) + ballCol * f
                    let thick = rad * (0.32 + 1.25 * f)
                    let mul: Float = hardFrame ? (2.6 + 4.2 * ballSpeed01) : 1
                    appendStreak(&glow, trail[k], trail[k - 1], thick * 2.2, accent2 * mul, 0.14 * f)
                    appendStreak(&glow, trail[k], trail[k - 1], thick, c * mul, 0.58 * f)
                }
            }
        }
        for p in particles {
            let f = max(0, p.life / max(p.maxLife, 0.001))
            let s = p.size * (0.45 + 0.55 * f)
            switch p.kind {
            case 1:
                glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 3.3, s * 2.1, s * 3.3), p.color * 0.65, 0.26 * f))
            case 2:
                glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 2.6, s * 2.6, s * 2.6), p.color, 0.72 * f, glow: 0.85))
                litSpheres.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 0.5, s * 0.5, s * 0.5), p.color, 1, glow: 1.25))
            case 3:
                glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 2.1, s * 2.1, s * 2.1), p.color, 0.5 * f, glow: 1.05))
                glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 4.0, s * 4.0, s * 4.0), p.color, 0.16 * f))
            default:
                glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 1.5, s * 1.5, s * 1.5), p.color, 0.88 * f, glow: 1.0))
                litSpheres.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 0.42, s * 0.42, s * 0.42), p.color, 1, glow: 1.05))
            }
        }
        /* Aide de visée : pointillés lumineux de la trajectoire prévue après le coup. */
        if bv.phase == PG_PHASE_PLAY {
            var pts = [Float](repeating: 0, count: Int(PG_AIM_MAX) * 3)
            let na = Int(pts.withUnsafeMutableBufferPointer { buf in
                buf.baseAddress!.withMemoryRebound(to: (Float, Float, Float).self, capacity: Int(PG_AIM_MAX)) { p in
                    pg_aim_path(game, p, Int32(PG_AIM_MAX))
                }
            })
            if na >= 2 {
                let col = accent
                for i in 0..<(na - 1) {
                    /* Pointillés : un segment sur deux, qui s'estompent. */
                    if i % 2 == 1 { continue }
                    let a = SIMD3<Float>(pts[i * 3], pts[i * 3 + 1], pts[i * 3 + 2])
                    let b = SIMD3<Float>(pts[(i + 1) * 3], pts[(i + 1) * 3 + 1], pts[(i + 1) * 3 + 2])
                    let mid = (a + b) * 0.5
                    let d = simd_distance(a, b)
                    let fade = max(0.15, 1 - Float(i) / Float(max(na - 1, 1)))
                    let rads: Float = 0.11 + 0.04 * fade
                    glow.append(inst(trs(mid.x, mid.y, mid.z, rads * 2, rads * 2, max(d, 0.08)), col, 0.55 * fade + 0.15 * beat))
                    glow.append(inst(trs(a.x, a.y, a.z, rads * 2.8, rads * 2.8, rads * 2.8), col, 0.7 * fade))
                }
            }
        }
        /* Décor 3D propre au monde. Pendant l'intro il attend p20, pour ne pas
           coller les piliers du monde par défaut sur le gymnase ou le globe. */
        let t = bv.time_sec
        let menuFrame = !introOn || pg_intro_menu_settle(Int32(introLine)) != 0
        if menuFrame && bv.world == Int32(PG_WORLD_DISCO) {
            let y = bv.court_ht + 3.2
            litSpheres.append(inst(trs(0, y, 0, 2.2, 2.2, 2.2, ry: t * 0.8), SIMD3<Float>(0.85, 0.85, 0.9), 1, glow: 0.3 + beat))
            glow.append(inst(trs(0, y, 0, 6, 6, 6), accent, 0.25 + 0.35 * beat))
        } else if menuFrame && (bv.world == Int32(PG_WORLD_NEON) || bv.world == Int32(PG_WORLD_RETRO)) {
            /* Piliers lumineux aux quatre coins. */
            let hx = bv.court_wid * 0.5 + 0.6, hz = bv.court_len * 0.5 + 0.6
            let corners: [(Float, Float)] = [(-1, -1), (1, -1), (-1, 1), (1, 1)]
            for (sx, sz) in corners {
                opaqueCubes.append(inst(trs(sx * hx, bv.court_ht * 0.5, sz * hz, 0.25, bv.court_ht, 0.25),
                                        sz < 0 ? accent : accent2, 1, glow: 1.0))
            }
        } else if menuFrame && bv.world == Int32(PG_WORLD_PLAGE) {
            /* Ballons de plage posés hors du terrain. */
            let spots: [(Float, Float)] = [(-9.5, -4), (9.0, 3), (-8.5, 6)]
            for (k, s) in spots.enumerated() {
                litSpheres.append(inst(trs(s.0, 0.7, s.1, 1.4, 1.4, 1.4, ry: t * 0.3 + Float(k)),
                                       k % 2 == 0 ? accent : accent2, 1, glow: 0.1))
            }
        } else if menuFrame && bv.world == Int32(PG_WORLD_ESPACE) {
            for k in 0..<6 {
                let a = t * 0.15 + Float(k) * 1.047
                let p = SIMD3<Float>(cos(a) * 15, 4 + sin(a * 2) * 1.5, sin(a) * 15)
                litSpheres.append(inst(trs(p.x, p.y, p.z, 0.8, 0.8, 0.8), k % 2 == 0 ? accent : accent2, 1, glow: 0.6))
            }
        }
        if menuFrame && !sectionsReplace.contains("stars") { appendStars(&glow, time: t, beat: beat) }
        if introOn {
            if pg_intro_flying_cars(Int32(introLine)) != 0 && !sectionsReplace.contains("wirecity") {
                appendWireCity(&glow, &opaqueCubes, time: t, accent: accent, accent2: accent2)
            }
        } else if !sectionsReplace.contains("wirecity") {
            appendWireCity(&glow, &opaqueCubes, time: t, accent: accent, accent2: accent2)
        }
        if introOn {
            if pg_intro_shell_on(Int32(introLine), introUnit) != 0 {
                appendArena(&opaqueCubes, &glow, &transCubes, game: game, bv: bv, time: t,
                            accent: accent, accent2: accent2, arenaOverride: shownArena)
            }
        } else {
            appendArena(&opaqueCubes, &glow, &transCubes, game: game, bv: bv, time: t, accent: accent, accent2: accent2)
        }
        if introOn {
            /* p15 dessine Ozzy par le caméo (entrée au filet). Les autres plans le posent dans appendIntroCast. */
            if pg_intro_ozzy(Int32(introLine)) != 0 && Int(pg_intro_mode(Int32(introLine))) == Int(PG_INTRO_MODE_OZZY) {
                var toss: Float = 0
                let tossing = pg_intro_toss(Int32(introLine), introUnit, &toss) != 0
                appendCameos(&opaqueCubes, &glow, &litSpheres, game: game, bv: bv, time: t,
                             detailed: detailedCast, cast: &charCubes, forceOzzy: true, onlyOzzy: true,
                             tossU: tossing ? toss : nil)
            }
            appendIntroCast(&glow, &opaqueCubes, game: game, bv: bv, time: t,
                            eye: SIMD3<Float>(eye[0], eye[1], eye[2]),
                            detailed: detailedCast, cast: &charCubes)
        } else {
            appendCameos(&opaqueCubes, &glow, &litSpheres, game: game, bv: bv, time: t,
                         detailed: detailedCast, cast: &charCubes)
            appendCharacters(&glow, &opaqueCubes, game: game, bv: bv, time: t, eyeZ: eye[2],
                             detailed: detailedCast, cast: &charCubes)
        }
        if introOn {
            appendIntroCinema(&opaqueCubes, &glow, &litSpheres, game: game, accent: accent, accent2: accent2)
        }
        if !useRackets { appendPaddleModels(&opaqueCubes, game: game, bv: bv, colL: colL, colR: colR, ps: ps, padL: padL, padR: padR, fx: fx) }
        if !sections.isEmpty {
            let c2 = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                        vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2,
                                        arenaOverride: introOn ? shownArena : nil)
            sectionCtx = c2
            var sb = SectionBatches(opaqueCubes: opaqueCubes, litSpheres: litSpheres, transCubes: transCubes,
                                    transSpheres: transSpheres, glow: glow)
            for sec in sections where !debugMuted.contains(sec.id) && !introHides(sec.id) { sec.append(&sb, c2) }
            opaqueCubes = sb.opaqueCubes; litSpheres = sb.litSpheres; transCubes = sb.transCubes
            transSpheres = sb.transSpheres; glow = sb.glow
        }

        /* Couloir de vue : en mode « derrière la raquette », on dégage le décor
           entre l'œil et la ligne de fond (fondu / masque), sans toucher à la table. */
        /* L'orbite du replay n'est pas la caméra « derrière ». Ce couloir masquerait
           la raquette et l'avatar du côté où l'œil passe. */
        if pg_replay_active(game) == 0 && pg_opt_get(game, Int32(PG_OPT_CAMERA)) == Int32(PG_CAM_DERRIERE) {
            let e = SIMD3<Float>(eye[0], eye[1], eye[2])
            let cl = bv.court_len > 0 ? bv.court_len : 20
            CameraCorridor.fadeOpaqueToTrans(&opaqueCubes, &transCubes, eye: e, courtLen: cl)
            CameraCorridor.fadeOpaqueToTrans(&litSpheres, &transSpheres, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&transCubes, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&transSpheres, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&glow, eye: e, courtLen: cl)
            CameraCorridor.fadeOpaqueToTrans(&charCubes, &charTrans, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&charTrans, eye: e, courtLen: cl)
        }

        /* Section 1 : pongiste qui pleure, dessiné après l'interface (par-dessus le voile). */
        var qCubes: [GPUInstance] = [], qSph: [GPUInstance] = [], qGlow: [GPUInstance] = []
        appendCryingPlayer(&qCubes, &qSph, &qGlow, eye: SIMD3<Float>(eye[0], eye[1], eye[2]), tgt: SIMD3<Float>(tgt[0], tgt[1], tgt[2]))

        /* Sol, métal et verre CC0 : retirés du lot plat seulement si le JPEG est là. */
        let courtMat = TextureLibrary.material(Cc0Pack.court(kit: kitNow))
        let metalMat = TextureLibrary.material(Cc0Pack.metal(kit: kitNow))
        let glassMat = TextureLibrary.material(Cc0Pack.glass(world: Int(bv.world), kit: kitNow))
        let canPbr = TextureLibrary.neutralEnv != nil
        var courtItems: [GPUInstance] = []
        var metalItems: [GPUInstance] = []
        var glassItems: [GPUInstance] = []
        peelCc0(&opaqueCubes, court: &courtItems, metal: &metalItems, glass: &glassItems,
                courtOn: canPbr && !courtMat.isFallback, metalOn: canPbr && !metalMat.isFallback,
                glassOn: canPbr && !glassMat.isFallback)
        peelCc0(&transCubes, court: &courtItems, metal: &metalItems, glass: &glassItems,
                courtOn: canPbr && !courtMat.isFallback, metalOn: canPbr && !metalMat.isFallback,
                glassOn: canPbr && !glassMat.isFallback)

        peelCc0(&priorityOpaque, court: &courtItems, metal: &metalItems, glass: &glassItems,
                courtOn: canPbr && !courtMat.isFallback, metalOn: canPbr && !metalMat.isFallback,
                glassOn: canPbr && !glassMat.isFallback)
        peelCc0(&priorityTrans, court: &courtItems, metal: &metalItems, glass: &glassItems,
                courtOn: canPbr && !courtMat.isFallback, metalOn: canPbr && !metalMat.isFallback,
                glassOn: canPbr && !glassMat.isFallback)
        let op = splitCrowd(opaqueCubes)
        let sp = splitCrowd(litSpheres)
        let tc = splitCrowd(transCubes)
        let ts = splitCrowd(transSpheres)
        let gl = splitCrowd(glow)

        /* Priorité (balle, raquettes, table, persos) avant la foule. 256 slots restent au jeu. */
        var all: [GPUInstance] = []
        all.reserveCapacity(min(cap, 65536))
        var truncated = 0
        func pushLot(_ items: [GPUInstance]) -> (Int, Int) {
            let start = all.count
            let room = max(0, cap - start)
            if items.count > room { truncated += items.count - room }
            all.append(contentsOf: items.prefix(room))
            return (start, all.count - start)
        }
        let rCourt = pushLot(courtItems.filter { $0.color.w >= 0.999 })
        let rMetal = pushLot(metalItems.filter { $0.color.w >= 0.999 })
        let rCourtT = pushLot(courtItems.filter { $0.color.w < 0.999 })
        let rMetalT = pushLot(metalItems.filter { $0.color.w < 0.999 })
        let rGlass = pushLot(glassItems)
        var charWire: [GPUInstance] = []
        if playing && !charCubes.isEmpty {
            let eyeV = SIMD3<Float>(eye[0], eye[1], eye[2])
            let ray = padL - eyeV
            let rayLen2 = max(0.01, simd_length_squared(ray))
            var kept: [GPUInstance] = []
            kept.reserveCapacity(charCubes.count)
            for instItem in charCubes {
                let p = SIMD3<Float>(instItem.model.columns.3.x, instItem.model.columns.3.y, instItem.model.columns.3.z)
                let tProj = simd_dot(p - eyeV, ray) / rayLen2
                let closest = eyeV + ray * tProj
                if tProj > 0.05 && tProj < 0.98 && simd_length(p - closest) < 0.75 {
                    charWire.append(instItem)
                } else {
                    kept.append(instItem)
                }
            }
            charCubes = kept
        }
        let rChar = pushLot(charCubes)
        let rCharW = pushLot(charWire)
        let rCharT = pushLot(charTrans)
        let rBall = pushLot(ballShell)
        let rPlayOpaque = pushLot(priorityOpaque + op.plain)
        let rPlaySph = pushLot(prioritySpheres + sp.plain)
        let rPlayTrans = pushLot(priorityTrans + tc.plain)
        let rPlayTransS = pushLot(priorityTransSpheres + ts.plain)
        let rPlayGlow = pushLot(priorityGlow + gl.plain)
        var restLeft = max(0, cap - max(all.count, InstanceBudget.priorityReserve))
        func pushRest(_ items: [GPUInstance]) -> (Int, Int) {
            let start = all.count
            let n = min(items.count, restLeft)
            if items.count > n { truncated += items.count - n }
            if n > 0 { all.append(contentsOf: items.prefix(n)) }
            restLeft -= n
            return (start, n)
        }
        let rCrowdC = pushRest(op.crowd)
        let rCrowdS = pushRest(sp.crowd)
        let rCrowdT = pushRest(tc.crowd)
        let rCrowdTS = pushRest(ts.crowd)
        let rCrowdG = pushRest(gl.crowd)
        let rQCubes = pushRest(qCubes)
        let rQSph = pushRest(qSph)
        let rQGlow = pushRest(qGlow)
        #if DEBUG
        if truncated > 0 { fputs("Renderer : \(truncated) instances tronquées (cap \(cap))\n", stderr) }
        #endif
        if !all.isEmpty {
            all.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    instances.contents().copyMemory(from: base, byteCount: all.count * MemoryLayout<GPUInstance>.stride)
                }
            }
        }


        if let map = shadowMap, let pipe = shadowPipeline, let samp = shadowSampler {
            enc.endEncoding()
            if let shadowEnc = cmd.makeRenderCommandEncoder(descriptor: KrackheadM5Ceiling.shadowPass(map)) {
                shadowEnc.setRenderPipelineState(pipe)
                shadowEnc.setDepthStencilState(depth)
                shadowEnc.setCullMode(.none)
                let shadowStride = MemoryLayout<GPUInstance>.stride
                func cast(_ r: (Int, Int), _ mesh: MTLBuffer, _ count: Int) {
                    guard r.1 > 0 else { return }
                    shadowEnc.setVertexBuffer(mesh, offset: 0, index: 0)
                    shadowEnc.setVertexBuffer(uniforms, offset: 0, index: 1)
                    shadowEnc.setVertexBuffer(instances, offset: r.0 * shadowStride, index: 2)
                    shadowEnc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: count, instanceCount: r.1)
                }
                cast(rPlayOpaque, cube, cubeCount)
                cast(rCrowdC, cube, cubeCount)
                cast(rCourt, cube, cubeCount)
                cast(rMetal, cube, cubeCount)
                cast(rCourtT, cube, cubeCount)
                cast(rMetalT, cube, cubeCount)
                cast(rGlass, cube, cubeCount)
                cast(rPlaySph, sphere, sphereCount)
                cast(rCrowdS, sphere, sphereCount)
                cast(rChar, cube, cubeCount)
                cast(rCharW, cube, cubeCount)
                cast(rCharT, cube, cubeCount)
                cast(rPlayTrans, cube, cubeCount)
                cast(rPlayTransS, sphere, sphereCount)
                cast(rCrowdT, cube, cubeCount)
                cast(rCrowdTS, sphere, sphereCount)
                cast(rBall, sphere, sphereCount)
                castTexturedRackets(shadowEnc, game: game, bv: bv, ps: ps, padL: padL, padR: padR)
                castIntroRackets(shadowEnc)
                shadowEnc.setRenderPipelineState(pipe)
                shadowEnc.setDepthStencilState(depth)
                shadowEnc.setCullMode(.none)
                for sec in sections where !debugMuted.contains(sec.id) && !introHides(sec.id) {
                    shadowEnc.setRenderPipelineState(pipe)
                    sec.castShadow(shadowEnc, uniforms: uniforms)
                }
                shadowEnc.endEncoding()
            }
            guard let next = cmd.makeRenderCommandEncoder(descriptor: rpd) else { return }
            enc = next
            enc.setFragmentTexture(map, index: 6)
            enc.setFragmentSamplerState(samp, index: 1)
        }
        if let env = frameEnv ?? TextureLibrary.neutralEnv {
            enc.setFragmentTexture(env, index: 5)
        }

        let showIntroHdri = introOn && introHdriTex != nil
        /* Monde Espace : cielPS opaque recouvre tout l'écran. Dessiner bgPS avant serait un fragment plein écran jeté. */
        let espaceOpaqueSky = bv.world == Int32(PG_WORLD_ESPACE) && sections.contains { $0 is SectionCielEspace }
        if showIntroHdri, let tex = introHdriTex {
            enc.setRenderPipelineState(introPipeline)
            enc.setDepthStencilState(depthOff)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.setFragmentTexture(tex, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        } else if !sectionsReplace.contains("skybg"), !(sectionCtx.map { c in sections.contains { $0.coversSkyOpaque(c) } } ?? false) {
            enc.setRenderPipelineState(bgPipeline)
            enc.setDepthStencilState(depthOff)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        let sc0 = sectionCtx
        if !showIntroHdri, let c = sc0 {
            for sec in sections where !debugMuted.contains(sec.id) && !introHides(sec.id) {
                enc.setDepthStencilState(depthOff)
                enc.setCullMode(.none)
                sec.drawSky(enc, c)
            }
        }

        let stride = MemoryLayout<GPUInstance>.stride
        func drawRange(_ r: (Int, Int), _ mesh: MTLBuffer, _ count: Int) {
            guard r.1 > 0 else { return }
            enc.setVertexBuffer(mesh, offset: 0, index: 0)
            enc.setVertexBuffer(uniforms, offset: 0, index: 1)
            enc.setVertexBuffer(instances, offset: r.0 * stride, index: 2)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: count, instanceCount: r.1)
        }
        let envBound = envTex ?? TextureLibrary.neutralEnv
        func drawPbr(_ r: (Int, Int), _ mat: PongMaterial, opaque: Bool = false) {
            guard r.1 > 0, let envBound else { return }
            enc.setRenderPipelineState(opaque ? pbrOpaquePipeline : pbrPipeline)
            enc.setVertexBuffer(cube, offset: 0, index: 0)
            enc.setVertexBuffer(uniforms, offset: 0, index: 1)
            enc.setVertexBuffer(instances, offset: r.0 * stride, index: 2)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.setFragmentTexture(mat.albedo, index: 0)
            enc.setFragmentTexture(mat.normal, index: 1)
            enc.setFragmentTexture(mat.rough, index: 2)
            enc.setFragmentTexture(mat.ao, index: 3)
            enc.setFragmentTexture(mat.metal, index: 4)
            enc.setFragmentTexture(envBound, index: 5)
            enc.setFragmentSamplerState(TextureLibrary.sampler, index: 0)
            if let map = shadowMap, let samp = shadowSampler {
                enc.setFragmentTexture(map, index: 6)
                enc.setFragmentSamplerState(samp, index: 1)
            }
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: r.1)
        }
        func drawGlow(_ r: (Int, Int)) {
            guard r.1 > 0 else { return }
            enc.setRenderPipelineState(post ? (presentGlow ?? glowPipeline) : glowPipeline)
            enc.setVertexBuffer(uniforms, offset: 0, index: 1)
            enc.setVertexBuffer(instances, offset: r.0 * stride, index: 2)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: r.1)
        }
        enc.setCullMode(.none)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        if let map = shadowMap, let samp = shadowSampler {
            enc.setFragmentTexture(map, index: 6)
            enc.setFragmentSamplerState(samp, index: 1)
        }
        if profile.level == Int(PG_GFX_HARD) {
            KrackheadFaceBank.bind(enc, ball: ball, slot: FrameRing.slot)
        } else {
            FouleFaceBank.bind(enc, ball: ball)
        }
        drawRange(rPlayOpaque, cube, cubeCount)
        drawTexturedRackets(enc, game: game, bv: bv, ps: ps, padL: padL, padR: padR,
                            colL: colL, colR: colR, fx: fx)
        enc.setRenderPipelineState(crowdPipeline)
        drawRange(rCrowdC, cube, cubeCount)
        drawPbr(rCourt, courtMat, opaque: true)
        drawPbr(rMetal, metalMat, opaque: true)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        drawRange(rPlaySph, sphere, sphereCount)
        enc.setRenderPipelineState(crowdPipeline)
        drawRange(rCrowdS, sphere, sphereCount)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        castKit?.draw(enc, uniforms: uniforms, instances: instances, byteOffset: rChar.0 * stride,
                      count: rChar.1, mesh: cube, meshVerts: cubeCount,
                      shadowMap: shadowMap, shadowSampler: shadowSampler, envMap: frameEnv)
        if rCharW.1 > 0 {
            enc.setTriangleFillMode(.lines)
            castKit?.draw(enc, uniforms: uniforms, instances: instances, byteOffset: rCharW.0 * stride,
                          count: rCharW.1, mesh: cube, meshVerts: cubeCount,
                          shadowMap: shadowMap, shadowSampler: shadowSampler, envMap: frameEnv)
            enc.setTriangleFillMode(.fill)
        }
        if !introRacketPoses.isEmpty {
            enc.setDepthStencilState(depth)
            enc.setCullMode(.none)
            drawIntroRackets(enc)
        }
        castKit?.draw(enc, uniforms: uniforms, instances: instances, byteOffset: rBall.0 * stride,
                      count: rBall.1, mesh: sphere, meshVerts: sphereCount,
                      shadowMap: shadowMap, shadowSampler: shadowSampler, envMap: frameEnv)
        enc.setRenderPipelineState(litPipeline)
        if let c = sc0, !sections.isEmpty {
            for sec in sections where !debugMuted.contains(sec.id) && !introHides(sec.id) {
                enc.setDepthStencilState(depth)
                enc.setCullMode(.none)
                sec.drawOpaque(enc, c)
            }
            enc.setRenderPipelineState(litPipeline)
            enc.setCullMode(.none)
        }
        enc.setDepthStencilState(depthRead)
        enc.setRenderPipelineState(litPipeline)
        drawRange(rPlayTrans, cube, cubeCount)
        enc.setRenderPipelineState(crowdPipeline)
        drawRange(rCrowdT, cube, cubeCount)
        enc.setRenderPipelineState(litPipeline)
        drawRange(rPlayTransS, sphere, sphereCount)
        enc.setRenderPipelineState(crowdPipeline)
        drawRange(rCrowdTS, sphere, sphereCount)
        drawPbr(rCourtT, courtMat)
        drawPbr(rMetalT, metalMat)
        drawPbr(rGlass, glassMat)
        enc.setDepthStencilState(depthRead)
        castKit?.draw(enc, uniforms: uniforms, instances: instances, byteOffset: rCharT.0 * stride,
                      count: rCharT.1, mesh: cube, meshVerts: cubeCount,
                      shadowMap: shadowMap, shadowSampler: shadowSampler, envMap: frameEnv)
        drawGlow(rPlayGlow)
        enc.setRenderPipelineState(glowPipeline)
        drawRange(rCrowdG, sphere, sphereCount)
        if let c = sc0 {
            for sec in sections where !debugMuted.contains(sec.id) && !introHides(sec.id) {
                enc.setDepthStencilState(depthRead)
                enc.setCullMode(.none)
                sec.drawAdditive(enc, c)
            }
        }
        fireworks.draw(enc, viewProj: mat4(vp), W: W, H: H, time: bv.time_sec)
        planet.draw(enc, W: W, H: H, beat: beat, envMap: frameEnv)

        // MARK: interface
        titleClock = bv.time_sec
        if hardFrame { hardSpec?.beginFrame() }
        var ui: [UIVert] = []
        let u = H / 900
        appendIntroDebug(&ui, W: W, H: H)
        let white = SIMD4<Float>(1, 1, 1, 1)

        /* Éclats plein écran des gerbes : tout premier de la pile d'interface, donc SOUS les
           menus, le HUD et les écrans de tournoi (au plus un éclat toutes les 0,34 s, très doux). */
        if fireworks.active {
            let tf = fireworks.elapsed
            for (ft, fc) in fireworks.flashes where tf - ft >= 0 && tf - ft < 0.14 {
                panel(&ui, 0, 0, W, H, SIMD4<Float>(fc, 0.07 * (1 - (tf - ft) / 0.14)))
            }
        }
        let soft = SIMD4<Float>(0.86, 0.88, 0.95, 1)
        let dimText = SIMD4<Float>(0.70, 0.74, 0.82, 1)
        let panelFill = SIMD4<Float>(v3(pal.bg_bottom) * 0.6, 0.78)
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)

        if fx.flash > 0.01 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(fx.color, min(fx.flash, 1) * 0.28))
        }

        if bv.phase != PG_PHASE_PLAY && bv.phase != PG_PHASE_PAUSE {
            serveCountWasLive = false
            serveGoUntil = -1
        }
        var navStart = ui.count
        if bv.phase == PG_PHASE_INTRO {
            drawIntroOverlay(&ui, game: game, bv: bv, W: W, H: H, u: u, accent: accent, accent2: accent2)
        } else if bv.phase == PG_PHASE_TITLE {
            drawMenu(&ui, game: game, bv: bv, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat,
                     panelFill: panelFill)
        } else if bv.phase == PG_PHASE_SELECT {
            drawCharacterSelect(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill, time: bv.time_sec)
        } else if bv.phase == PG_PHASE_ARENA {
            drawArenaPick(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
        } else if bv.phase == PG_PHASE_BRIEFING {
            drawBriefing(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
        } else if bv.phase == PG_PHASE_TRANSIT {
            drawTransit(&ui, game: game, W: W, H: H, u: u, accent: accent)
        } else {
            /* Tableau des scores en haut au centre. */
            let bw = 720 * u, bh = 128 * u
            let bx = (W - bw) * 0.5, by = 18 * u
            frame(&ui, bx, by, bw, bh, panelFill, SIMD4<Float>(accent, 0.8), 3 * u)
            let cl = SIMD4<Float>(v3(pal.paddle_l), 1), cr = SIMD4<Float>(v3(pal.paddle_r), 1)
            var nl = cstr(bv.name_l), nr = cstr(bv.name_r)
            if bv.players == 1 {
                let lvl = cstr(pg_opt_text(Int32(PG_OPT_AI), bv.ai_level))
                if bv.ai_side == Int32(PG_SIDE_LEFT) { nl += " (\(lvl))" } else { nr += " (\(lvl))" }
            }
            text(&ui, bx + 24 * u, by + 14 * u, 22 * u, nl, cl)
            textR(&ui, bx + bw - 24 * u, by + 14 * u, 22 * u, nr, cr)
            let rL = hudRank(game, Int(PG_SIDE_LEFT)), rR = hudRank(game, Int(PG_SIDE_RIGHT))
            text(&ui, bx + 24 * u, by + 38 * u, 14 * u, rL, dimText)
            textR(&ui, bx + bw - 24 * u, by + 38 * u, 14 * u, rR, dimText)
            let ping = Int(pg_net_ping_ms(game))
            if pg_net_role(game) != Int32(PG_NET_OFF) {
                let ps = ping < 0 ? "Ping : —" : "Ping : \(ping) ms"
                textC(&ui, W * 0.5, by + bh + 4 * u, 14 * u, ps, dimText)
            }
            let sz: Float = 70 * u
            textR(&ui, W * 0.5 - 34 * u, by + 30 * u, sz, "\(bv.score_l)", white, .title)
            textC(&ui, W * 0.5, by + 30 * u, sz, "-", B4, .title)
            text(&ui, W * 0.5 + 34 * u, by + 30 * u, sz, "\(bv.score_r)", white, .title)
            var rule = "\(cstr(pg_ui(Int32(PG_UI_TARGET)))) \(bv.target)"
            if bv.win_by_2 != 0 { rule += ", \(cstr(pg_ui(Int32(PG_UI_WINBY2))))" }
            text(&ui, bx + 24 * u, by + bh - 36 * u, 20 * u, rule, dimText)
            if bv.series > 1 {
                textR(&ui, bx + bw - 24 * u, by + bh - 36 * u, 20 * u,
                      "\(cstr(pg_ui(Int32(PG_UI_SERIES)))) \(bv.games_l) - \(bv.games_r)  (sur \(bv.series))", dimText)
            }
            if bv.rally >= 2 {
                let pulse = 1 + 0.08 * beat
                text(&ui, 30 * u, H - 90 * u, 34 * u * pulse, "\(cstr(pg_ui(Int32(PG_UI_RALLY)))) \(bv.rally)", B4, .title)
            }
            if pg_replay_active(game) != 0 {
                let rbw = 640 * u
                let rbh = 40 * u
                let rbx = (W - rbw) * 0.5
                let rby = H - 108 * u
                panel(&ui, rbx, rby, rbw, rbh, SIMD4<Float>(0, 0, 0, 0.62))
                textC(&ui, W * 0.5, rby + 10 * u, 20 * u, "REPLAY — Une touche pour passer",
                      SIMD4<Float>(0.95, 0.93, 0.82, 1))
            } else if bv.phase == PG_PHASE_PLAY && bv.serve_ms > 0 {
                serveCountWasLive = true
                serveGoUntil = -1
                textC(&ui, W * 0.5, H * 0.46, 72 * u, serveCountdownLabel(bv.serve_ms), white, .title)
            } else if bv.phase == PG_PHASE_PLAY && serveCountWasLive {
                if serveGoUntil < 0 { serveGoUntil = bv.time_sec + 0.45 }
                if bv.time_sec < serveGoUntil {
                    textC(&ui, W * 0.5, H * 0.46, 72 * u, "GO", white, .title)
                } else {
                    serveCountWasLive = false
                    serveGoUntil = -1
                }
            }
            if bv.phase == PG_PHASE_PLAY {
                textR(&ui, W - 26 * u, H - 50 * u, 20 * u, "\(pgActionKeys(game, 9)) : menu   ·   \(pgActionKeys(game, 8)) : pause", dimText)
            }

            if bv.phase == PG_PHASE_PAUSE {
                navStart = ui.count
                drawPauseMenu(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
            } else if bv.phase == PG_PHASE_OVER {
                let pw = 880 * u, ph = 330 * u
                let py = H * 0.34
                frame(&ui, (W - pw) * 0.5, py, pw, ph, panelFill, A4, 3 * u)
                let wc = bv.winner == Int32(PG_SIDE_LEFT) ? v3(pal.paddle_l) : v3(pal.paddle_r)
                glowTitle(&ui, W * 0.5, py + 28 * u, 58 * u, cstr(bv.result_text), wc, wc, beat)
                textC(&ui, W * 0.5, py + 120 * u, 48 * u, "\(bv.score_l)  -  \(bv.score_r)", white, .title)
                let d = Int(pg_rank_player_delta(game))
                if d != 0 {
                    let s = d > 0 ? "Elo \(d > 0 ? "+" : "")\(d)" : "Elo \(d)"
                    textC(&ui, W * 0.5, py + 175 * u, 22 * u, s, d > 0 ? B4 : SIMD4<Float>(1, 0.5, 0.5, 1))
                }
                if bv.series > 1 {
                    textC(&ui, W * 0.5, py + 196 * u, 24 * u, "\(cstr(pg_ui(Int32(PG_UI_SERIES)))) \(bv.games_l) - \(bv.games_r)", soft)
                }
                let hint = (bv.series > 1 && bv.series_over == 0) ? PG_UI_NEXT_GAME : PG_UI_BACK_MENU
                textC(&ui, W * 0.5, py + 250 * u, 24 * u, cstr(pg_ui(Int32(hint))), B4)
            }
        }

        applyNavTransition(&ui, from: navStart, game: game, bv: bv, W: W, u: u)
        if let c = sc0 { for sec in sections { sec.drawUI(&ui, c) } }
        if fireworks.active {
            let te = fireworks.elapsed
            if fireworks.grand && te < fireworks.duration {
                let a = min(1, te / 0.6) * min(1, (fireworks.duration - te) / 0.8)
                glowTitle(&ui, W * 0.5, H * 0.165, 96 * u, "LA COUPE !", SIMD3<Float>(1, 0.8, 0.25), SIMD3<Float>(1, 1, 1), beat)
                textC(&ui, W * 0.5, H * 0.165 + 104 * u, 28 * u, "Champion du Tournoi des Nations", SIMD4<Float>(1, 0.95, 0.8, a))
            }
        }
        if let tc = tournament {
            drawTournament(&ui, tc, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)
        }
        if planet.active {
            /* Pendant le voyage : pas de menus, seulement le cartouche du globe. */
            ui.removeAll(keepingCapacity: true)
            titleHDR.removeAll(keepingCapacity: true)
            if let (l1, l2) = planet.label() {
                let a = min(1, (planet.planetAlpha - 0.6) / 0.3)
                frame(&ui, W * 0.5 - 300 * u, H - 150 * u, 600 * u, 96 * u, SIMD4<Float>(0.02, 0.04, 0.10, 0.78 * a), SIMD4<Float>(accent, a), 2.5 * u)
                textC(&ui, W * 0.5, H - 132 * u, 34 * u, l1, SIMD4<Float>(1, 1, 1, a))
                textC(&ui, W * 0.5, H - 88 * u, 22 * u, l2, SIMD4<Float>(0.75, 0.85, 1, a))
            }
        }
        if hardFrame && !planet.active && bv.phase != PG_PHASE_TITLE && bv.phase != PG_PHASE_INTRO {
            hudWordmark(&ui, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)
        }
        var uiTop: [UIVert] = []
        drawQuitConfirm(&ui, &uiTop, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)

        if hardFrame, let spec = hardSpec {
            spec.placeLamps(wid: bv.court_wid, len: bv.court_len, ht: bv.court_ht)
            spec.step(dt: fx.dt)
            if spec.reveal > 0.02 && titleHDR.count + 6 <= 4096 {
                let a = spec.reveal * spec.reveal
                let c = SIMD4<Float>(7.5 * a, 7.0 * a, 6.2 * a, 0.42)
                let uv = SIMD2<Float>(-1, -1)
                titleHDR.append(UIVert(pos: SIMD2(0, 0), uv: uv, col: c))
                titleHDR.append(UIVert(pos: SIMD2(W, 0), uv: uv, col: c))
                titleHDR.append(UIVert(pos: SIMD2(W, H), uv: uv, col: c))
                titleHDR.append(UIVert(pos: SIMD2(0, 0), uv: uv, col: c))
                titleHDR.append(UIVert(pos: SIMD2(W, H), uv: uv, col: c))
                titleHDR.append(UIVert(pos: SIMD2(0, H), uv: uv, col: c))
            }
            drawTitleHDR(enc, W: W, H: H)
            spec.encodeSparks(enc, uniforms: uniforms, depthRead: depthRead, screen: SIMD2<Float>(W, H))
            enc.endEncoding()
            if let next = spec.beginPresent(cmd, target: drawable.texture) {
                enc = next
                post = true
            } else {
                cmd.addCompletedHandler { _ in gate.release() }
                cmd.present(drawable)
                cmd.commit()
                submitted = true
                return
            }
        }

        let uiPipe = post ? (presentUI ?? uiPipeline) : uiPipeline
        if !ui.isEmpty {
            let n = min(ui.count, uiCap)
            ui.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    uiVerts.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
                }
            }
            var screen = SIMD2<Float>(W, H)
            enc.setRenderPipelineState(uiPipe)
            enc.setDepthStencilState(depthOff)
            enc.setVertexBuffer(uiVerts, offset: 0, index: 0)
            enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
            enc.setFragmentTexture(atlas.texture, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
        }
        if quit.open {
            /* Pongiste 3D au-dessus du voile (profondeur effacée pour lui : il est devant tout). */
            enc.setCullMode(.none)
            if !post, let dr = depthResetPipeline, let aw = depthAlwaysWrite {
                enc.setRenderPipelineState(dr)
                enc.setDepthStencilState(aw)
                enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            enc.setRenderPipelineState(post ? (presentLit ?? litPipeline) : litPipeline)
            enc.setDepthStencilState(depth)
            drawRange(rQCubes, cube, cubeCount)
            drawRange(rQSph, sphere, sphereCount)
            drawGlow(rQGlow)
            let off = min(ui.count, uiCap)
            let n2 = min(uiTop.count, uiCap - off)
            if n2 > 0 {
                uiTop.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        (uiVerts.contents() + off * MemoryLayout<UIVert>.stride).copyMemory(from: base, byteCount: n2 * MemoryLayout<UIVert>.stride)
                    }
                }
                var screen = SIMD2<Float>(W, H)
                enc.setRenderPipelineState(uiPipe)
                enc.setDepthStencilState(depthOff)
                enc.setVertexBuffer(uiVerts, offset: off * MemoryLayout<UIVert>.stride, index: 0)
                enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
                enc.setFragmentTexture(atlas.texture, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n2)
            }
        }

        if BenchTelemetry.enabled {
            var extra = 0
            for sec in sections {
                if let ville = sec as? SectionVille { extra += ville.benchExtraInstances }
            }
            if fireworks.active { extra += fireworks.count }
            lastInstanceCount = all.count + extra
        }

        enc.endEncoding()
        cmd.addCompletedHandler { _ in gate.release() }
        cmd.present(drawable)
        if Bench.enabled {
            cmd.addCompletedHandler { buf in
                let ms = (buf.gpuEndTime - buf.gpuStartTime) * 1000
                if ms.isFinite, ms >= 0 { Bench.noteGPU(ms) }
            }
        }
        cmd.commit()
        submitted = true
        recordFrame(Double(DispatchTime.now().uptimeNanoseconds &- t0) / 1_000_000)
    }

    private func drawMenu(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, bv: PgView, W: Float, H: Float, u: Float,
                          accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float, panelFill: SIMD4<Float>) {
        if pg_menu_page(game) == Int32(PG_PAGE_ARENA) {
            drawArenaPick(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
            return
        }
        if pg_menu_page(game) == Int32(PG_PAGE_BOARD) {
            drawLeaderboard(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
            return
        }
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let soft = SIMD4<Float>(0.88, 0.90, 0.96, 1)
        let dimText = SIMD4<Float>(0.66, 0.70, 0.80, 1)
        spectacularTitle(&ui, W * 0.5, 46 * u, 118 * u, cstr(pg_ui(Int32(PG_UI_TITLE))).uppercased(), accent, accent2, beat, gain: 6.2, reflect: true)
        textC(&ui, W * 0.5, 186 * u, 26 * u, cstr(pg_ui(Int32(PG_UI_COMPANY))), B4)
        navHeaderEnd = ui.count   /* l'en-tête reste fixe entre deux pages du menu */

        let page = Int(pg_menu_page(game))
        let n = Int(pg_menu_count(game))
        let cur = Int(pg_menu_cursor(game))
        let py: Float = n > 9 ? 232 * u : 250 * u
        /* Hauteur de ligne bornée : le panneau ne déborde jamais sur l'aide en bas à droite. */
        let rowH: Float = min(n > 9 ? 40 * u : 50 * u, (H - 62 * u - py - 96 * u) / Float(max(n, 1)))
        let pw: Float = 840 * u
        let px = (W - pw) * 0.5
        let ph = 76 * u + Float(n) * rowH + 20 * u
        frame(&ui, px, py, pw, ph, panelFill, SIMD4<Float>(accent, 0.85), 3 * u)
        let ptitle = page == Int(PG_PAGE_MAIN) ? "Menu" : cstr(pg_menu_page_title(Int32(page)))
        text(&ui, px + 30 * u, py + 18 * u, 34 * u, ptitle, A4, .title)
        if page != Int(PG_PAGE_MAIN) {
            /* Bouton « ‹ Retour » cliquable (comme Échap) : revient à l'écran précédent. */
            let bw = 150 * u, bh = 38 * u
            let bx = px + pw - bw - 22 * u, by = py + 18 * u
            let hot = backHot
            frame(&ui, bx, by, bw, bh, hot ? SIMD4<Float>(accent, 0.35) : panelFill, hot ? B4 : SIMD4<Float>(accent, 0.7), 1.5 * u)
            textC(&ui, bx + bw * 0.5, by + 8 * u, 19 * u, "‹ Retour", hot ? SIMD4<Float>(1, 1, 1, 1) : soft)
            menuRows.append((1003, SIMD4<Float>(bx, by, bw, bh)))
        }
        let fs: Float = n > 9 ? 23 * u : 27 * u
        for i in 0..<n {
            let y = py + 76 * u + Float(i) * rowH
            let kind = Int(pg_menu_kind(game, Int32(i)))
            let arg = Int(pg_menu_arg(game, Int32(i)))
            let sel = i == cur
            menuRows.append((i, SIMD4<Float>(px + 14 * u, y - 4 * u, pw - 28 * u, rowH - 4 * u)))
            /* Chaque ligne est un vrai bouton : cadre sur toute la zone cliquable, surbrillance au survol. */
            if sel {
                let a = 0.22 + 0.10 * beat
                frame(&ui, px + 14 * u, y - 4 * u, pw - 28 * u, rowH - 6 * u, SIMD4<Float>(accent, a), B4, 2 * u)
                panel(&ui, px + 14 * u, y - 4 * u, 6 * u, rowH - 6 * u, B4)
            } else {
                frame(&ui, px + 14 * u, y - 4 * u, pw - 28 * u, rowH - 6 * u, SIMD4<Float>(0, 0, 0, 0.18),
                      SIMD4<Float>(accent, 0.28), 1 * u)
            }
            let label = cstr(pg_menu_label(game, Int32(i)))
            let lc = sel ? SIMD4<Float>(1, 1, 1, 1) : soft
            var lx = px + 36 * u
            if kind == Int(PG_ITEM_WORLD) {
                var wp = PgPalette()
                pg_world_palette(Int32(arg), &wp)
                panel(&ui, lx, y + 4 * u, 14 * u, fs * 0.9, SIMD4<Float>(wp.accent.0, wp.accent.1, wp.accent.2, 1))
                panel(&ui, lx + 16 * u, y + 4 * u, 14 * u, fs * 0.9, SIMD4<Float>(wp.accent2.0, wp.accent2.1, wp.accent2.2, 1))
                lx += 42 * u
            }
            if kind == Int(PG_ITEM_PLAY) {
                text(&ui, lx, y - 3 * u, fs * 1.15, label, sel ? B4 : soft, .title)
            } else {
                text(&ui, lx, y, fs, label, lc)
            }
            var value: String
            if kind == Int(PG_ITEM_BIND) {
                value = Int(bv.bind_capture) == arg ? "…" : pgActionKeys(game, arg)
            } else {
                value = cstr(pg_menu_value(game, Int32(i)))
            }
            if kind == Int(PG_ITEM_PAGE) { value += value.isEmpty ? "›" : "  ›" }
            if sel && (kind == Int(PG_ITEM_OPTION) || kind == Int(PG_ITEM_PLAY)) && !value.isEmpty {
                value = "‹  " + value + "  ›"
            }
            if !value.isEmpty {
                textR(&ui, px + pw - 36 * u, y, fs, value, sel ? B4 : dimText)
            }
        }
        let curKind = Int(pg_menu_kind(game, Int32(cur)))
        if bv.bind_capture >= 0 {
            navHint(&ui, W: W, H: H, u: u, "Appuyez sur la touche · Échap : annuler")
        } else if page == Int(PG_PAGE_CONTROLS) && curKind == Int(PG_ITEM_BIND) {
            navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · Entrée : touche · Échap Retour")
        } else if pg_net_code_row(game) != 0 {
            navHint(&ui, W: W, H: H, u: u, "Tapez le code ou l'IP · Entrée : rejoindre · ⌫ efface")
        } else if page == Int(PG_PAGE_NET) && pg_net_role(game) == Int32(PG_NET_HOST) {
            navHint(&ui, W: W, H: H, u: u, "Partagez le code ou l'IP · Échap : menu (l'écoute continue)")
        } else if page == Int(PG_PAGE_MAIN) {
            navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · Entrée OK · Échap Quitter")
        } else if page == Int(PG_PAGE_IDENTITY) {
            navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · ←→ Lettre ou pays · Entrée OK · Échap Retour")
        } else {
            navHint(&ui, W: W, H: H, u: u, cstr(pg_ui(Int32(PG_UI_MENU_HINT))))
        }

        if bv.bind_capture >= 0 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, 0.55))
            let cw = 900 * u, ch = 230 * u
            frame(&ui, (W - cw) * 0.5, (H - ch) * 0.5, cw, ch, panelFill, B4, 3 * u)
            textC(&ui, W * 0.5, (H - ch) * 0.5 + 34 * u, 40 * u, cstr(pg_action_name(bv.bind_capture)), A4, .title)
            textC(&ui, W * 0.5, (H - ch) * 0.5 + 120 * u, 25 * u, cstr(pg_ui(Int32(PG_UI_CAPTURE))), soft)
            textC(&ui, W * 0.5, (H - ch) * 0.5 + 166 * u, 19 * u, "Mode modification : lettres, chiffres et flèches acceptés",
                  SIMD4<Float>(accent2, 0.6 + 0.4 * beat))
        }
    }

    /// Top 10 : rang, nom, score, pays (pastille + code), victoires / défaites, ratio.
    private func drawLeaderboard(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, W: Float, H: Float, u: Float,
                                 accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float, panelFill: SIMD4<Float>) {
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let soft = SIMD4<Float>(0.88, 0.90, 0.96, 1)
        let dim = SIMD4<Float>(0.66, 0.70, 0.80, 1)
        glowTitle(&ui, W * 0.5, 36 * u, 92 * u, "CLASSEMENT", accent, accent2, beat)
        textC(&ui, W * 0.5, 128 * u, 20 * u, lbStatus.isEmpty ? "Classement" : lbStatus, B4)
        navHeaderEnd = ui.count
        let n = Int(pg_menu_count(game))
        let cur = Int(pg_menu_cursor(game))
        let pw = min(W - 80 * u, 1180 * u)
        let px = (W - pw) * 0.5
        let py = 168 * u
        let rowH = min(46 * u, (H - py - 120 * u) / Float(max(n + 1, 1)))
        let ph = 78 * u + Float(n) * rowH + 16 * u
        frame(&ui, px, py, pw, ph, panelFill, SIMD4<Float>(accent, 0.85), 3 * u)
        text(&ui, px + 28 * u, py + 16 * u, 28 * u, "Top 10", A4, .title)
        let hx = px + 24 * u
        let hy = py + 58 * u
        text(&ui, hx, hy, 15 * u, "Rang", dim)
        text(&ui, hx + 90 * u, hy, 15 * u, "Joueur", dim)
        text(&ui, hx + pw * 0.48, hy, 15 * u, "Score", dim)
        text(&ui, hx + pw * 0.62, hy, 15 * u, "Pays", dim)
        text(&ui, hx + pw * 0.78, hy, 15 * u, "V/D", dim)
        textR(&ui, px + pw - 28 * u, hy, 15 * u, "%", dim)
        for i in 0..<n {
            let y = py + 78 * u + Float(i) * rowH
            let sel = i == cur
            let kind = Int(pg_menu_kind(game, Int32(i)))
            let arg = Int(pg_menu_arg(game, Int32(i)))
            menuRows.append((i, SIMD4<Float>(px + 14 * u, y, pw - 28 * u, rowH - 4 * u)))
            if sel {
                frame(&ui, px + 14 * u, y, pw - 28 * u, rowH - 6 * u, SIMD4<Float>(accent, 0.22 + 0.10 * beat), B4, 2 * u)
            }
            if arg >= 430, arg < 440 {
                var namePtr: UnsafePointer<CChar>?
                var ccPtr: UnsafePointer<CChar>?
                var score: Int32 = 0, wins: Int32 = 0, losses: Int32 = 0, played: Int32 = 0
                if pg_lb_view_fields(game, Int32(arg - 430), &namePtr, &ccPtr, &score, &wins, &losses, &played) != 0,
                   let namePtr, let ccPtr {
                    let name = String(cString: namePtr)
                    let cc = String(cString: ccPtr)
                    let ratio = played > 0 ? (wins * 100) / played : 0
                    text(&ui, hx, y + 6 * u, 22 * u, "#\(arg - 429)", sel ? B4 : soft)
                    text(&ui, hx + 90 * u, y + 6 * u, 22 * u, name, sel ? SIMD4<Float>(1, 1, 1, 1) : soft)
                    text(&ui, hx + pw * 0.48, y + 6 * u, 22 * u, "\(score)", sel ? B4 : soft)
                    panel(&ui, hx + pw * 0.62, y + 8 * u, 22 * u, 16 * u, SIMD4<Float>(flagColor(cc), 1))
                    text(&ui, hx + pw * 0.62 + 28 * u, y + 6 * u, 20 * u, canonicalFlagLabel(cc), sel ? B4 : dim)
                    text(&ui, hx + pw * 0.78, y + 6 * u, 20 * u, "\(wins)-\(losses)", dim)
                    textR(&ui, px + pw - 28 * u, y + 6 * u, 20 * u, "\(ratio) %", dim)
                }
            } else {
                let label = cstr(pg_menu_label(game, Int32(i)))
                let value = cstr(pg_menu_value(game, Int32(i)))
                text(&ui, hx, y + 6 * u, 20 * u, label, sel ? SIMD4<Float>(1, 1, 1, 1) : soft)
                if !value.isEmpty {
                    textR(&ui, px + pw - 28 * u, y + 6 * u, 18 * u, value, sel ? B4 : dim)
                }
            }
            _ = kind
        }
        navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · Entrée sur Retour · Échap Retour")
    }
}

// MARK: - Navigation des menus : aide en bas à droite, pause, transitions (30 nov. 2026)

extension MetalRenderer {
    /// Aide de navigation compacte, alignée en bas à droite, sur une pastille sombre (jamais hors écran).
    func navHint(_ ui: inout [UIVert], W: Float, H: Float, u: Float, _ s: String) {
        var fs: Float = 16 * u
        let maxW = W * 0.62
        var w = measure(s, fs)
        if w > maxW { fs *= maxW / w; w = maxW }
        let pad: Float = 10 * u
        let x = W - 18 * u - w - pad * 2, y = H - 18 * u - fs - pad * 1.2
        panel(&ui, x, y, w + pad * 2, fs + pad * 1.2, SIMD4<Float>(0, 0, 0, 0.45))
        textR(&ui, W - 18 * u - pad, y + pad * 0.45, fs, s, SIMD4<Float>(0.80, 0.84, 0.92, 1))
        if !padName.isEmpty {
            textR(&ui, W - 18 * u - pad, y - 20 * u, 13 * u, "Manette : \(padName)", SIMD4<Float>(0.66, 0.70, 0.80, 1))
        }
    }

    /// Survol du bouton Retour (id 1003) : posé par GameView à chaque image.
    var backHot: Bool { hotRow == 1003 }

    /// Menu de pause (Échap en jeu) : Reprendre / Menu principal / Quitter le jeu.
    func drawPauseMenu(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, W: Float, H: Float, u: Float,
                       accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float, panelFill: SIMD4<Float>) {
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let soft = SIMD4<Float>(0.88, 0.90, 0.96, 1)
        let n = Int(PG_PAUSE_COUNT), cur = Int(pg_pause_cursor(game))
        let pw = 560 * u, rowH = 58 * u
        let ph = 130 * u + Float(n) * rowH + 16 * u
        let px = (W - pw) * 0.5, py = (H - ph) * 0.5
        frame(&ui, px, py, pw, ph, panelFill, A4, 3 * u)
        glowTitle(&ui, W * 0.5, py + 20 * u, 70 * u, cstr(pg_ui(Int32(PG_UI_PAUSE))), accent, accent2, beat)
        menuRows.removeAll()
        for i in 0..<n {
            let y = py + 124 * u + Float(i) * rowH
            let bx = px + 40 * u, bw = pw - 80 * u, bh = rowH - 12 * u
            let sel = i == cur
            if sel {
                frame(&ui, bx, y, bw, bh, SIMD4<Float>(accent, 0.25 + 0.10 * beat), B4, 2 * u)
            } else {
                frame(&ui, bx, y, bw, bh, SIMD4<Float>(0, 0, 0, 0.2), SIMD4<Float>(accent, 0.35), 1 * u)
            }
            textC(&ui, W * 0.5, y + 9 * u, 26 * u, cstr(pg_pause_label(Int32(i))), sel ? SIMD4<Float>(1, 1, 1, 1) : soft)
            menuRows.append((i, SIMD4<Float>(bx, y, bw, bh)))
        }
        navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · Entrée OK · Échap Reprendre")
    }

    /// Clé d'écran de menu (-1 hors menus) et profondeur (sens du glissement : vers l'avant / en arrière).
    func navScreen(_ game: UnsafeMutablePointer<PgGame>, _ bv: PgView) -> (Int, Float) {
        let ph = Int(bv.phase)
        switch ph {
        case Int(PG_PHASE_TITLE):
            let page = Int(pg_menu_page(game))
            let d: Float = page == Int(PG_PAGE_MAIN) ? 0 : (page == Int(PG_PAGE_CAMEOS) ? 2 : 1)
            return (ph * 1000 + page, d)
        case Int(PG_PHASE_SELECT):
            let pk = Int(pg_char_picking(game))
            return (ph * 1000 + pk, 3 + Float(pk) * 0.5)
        case Int(PG_PHASE_ARENA): return (ph * 1000, 4)
        case Int(PG_PHASE_BRIEFING):
            let pg = Int(pg_briefing_page_index(game))
            return (ph * 1000 + pg, 5 + Float(pg) * 0.1)
        case Int(PG_PHASE_PAUSE): return (ph * 1000, 0.5)
        default: return (-1, 0)
        }
    }

    /// Glissement + fondu entre deux écrans de menu (≈ 320 ms, easing cubique, horloge murale).
    /// Purement visuel : les entrées sont traitées par le cœur immédiatement (aucune perdue ni doublée) ;
    /// les zones cliquables suivent le glissement.
    func applyNavTransition(_ ui: inout [UIVert], from start: Int, game: UnsafeMutablePointer<PgGame>,
                            bv: PgView, W: Float, u: Float) {
        let (key, depth) = navScreen(game, bv)
        let headerEnd = navHeaderEnd
        navHeaderEnd = -1
        guard key >= 0, start <= ui.count else { navKey = -1; navOut = []; return }
        let split = (headerEnd >= start && headerEnd <= ui.count) ? headerEnd : start
        let now = CACurrentMediaTime()
        if key != navKey {
            /* Entre deux pages du menu titre, l'en-tête (PONG 3D) ne bouge pas : seul le panneau glisse. */
            let samePhaseTitle = navKey >= 0 && navKey / 1000 == key / 1000 && key / 1000 == Int(PG_PHASE_TITLE)
            navStaticHeader = samePhaseTitle && split > start
            if navKey >= 0 {
                navOut = navStaticHeader ? navLastBody : navLastIn
                navDir = depth >= navDepth ? 1 : -1
            } else {
                navOut = []
                navDir = 1
            }
            navKey = key
            navDepth = depth
            navT0 = now
        }
        /* Copies dans des tableaux réutilisés : pas d'allocation par image une fois la transition finie. */
        navLastIn.removeAll(keepingCapacity: true)
        navLastIn.append(contentsOf: ui[start...])
        navLastBody.removeAll(keepingCapacity: true)
        navLastBody.append(contentsOf: ui[split...])
        let animFrom = navStaticHeader ? split : start
        var p = min(1, max(0, (now - navT0) / MetalRenderer.navDuration))
        if navHold >= 0 { p = min(1, navHold) }
        guard p < 1 else { if !navOut.isEmpty { navOut = [] }; return }
        let fresh = ui[animFrom...]
        let t = Float(p)
        let e = t < 0.5 ? 4 * t * t * t : 1 - pow(-2 * t + 2, 3) / 2
        let slide = 140 * u
        let inDx = navDir * (1 - e) * slide
        let outDx = -navDir * e * slide
        navScratch.removeAll(keepingCapacity: true)
        navScratch.reserveCapacity(navOut.count + fresh.count)
        for var v in navOut { v.pos.x += outDx; v.col.w *= (1 - e); navScratch.append(v) }
        for var v in fresh { v.pos.x += inDx; v.col.w *= e; navScratch.append(v) }
        ui.removeSubrange(animFrom...)
        ui.append(contentsOf: navScratch)
        menuRows = menuRows.map { ($0.0, SIMD4<Float>($0.1.x + inDx, $0.1.y, $0.1.z, $0.1.w)) }
    }
}

/// Synchronisation CPU/GPU : trois trames en vol au plus, un tampon par trame.
/// `begin` attend qu'une tranche se libère, passe à la suivante et la rend à la fin de la commande GPU.
enum FrameRing {
    static let count = 3
    nonisolated(unsafe) private(set) static var slot = 0
    private static let semaphore = DispatchSemaphore(value: count)

    private static let gpuLock = NSLock()
    nonisolated(unsafe) private static var gpuSum: Double = 0
    nonisolated(unsafe) private static var gpuMax: Double = 0
    nonisolated(unsafe) private static var gpuN = 0

    static func begin(_ cmd: MTLCommandBuffer) {
        semaphore.wait()
        slot = (slot + 1) % count
        cmd.addCompletedHandler { cb in
            let ms = (cb.gpuEndTime - cb.gpuStartTime) * 1000
            if ms > 0 {
                gpuLock.lock(); gpuSum += ms; gpuMax = max(gpuMax, ms); gpuN += 1; gpuLock.unlock()
            }
            semaphore.signal()
        }
    }

    /// Temps GPU moyen et maximal (ms) depuis le dernier appel, pour `fps.txt`.
    static func takeGpuStats() -> (avg: Double, max: Double) {
        gpuLock.lock(); defer { gpuLock.unlock() }
        let r = (gpuN > 0 ? gpuSum / Double(gpuN) : 0, gpuMax)
        gpuSum = 0; gpuMax = 0; gpuN = 0
        return r
    }
}

/// Un tampon partagé par tranche de `FrameRing` ; `current` est celui que le CPU peut écrire pour la trame en cours.
final class RingBuffer {
    let bufs: [MTLBuffer]
    var current: MTLBuffer { bufs[FrameRing.slot] }

    init?(device: MTLDevice, length: Int, label: String = "") {
        var b: [MTLBuffer] = []
        for i in 0..<FrameRing.count {
            guard let x = device.makeBuffer(length: length, options: .storageModeShared) else { return nil }
            x.label = label.isEmpty ? nil : "\(label)#\(i)"
            b.append(x)
        }
        bufs = b
    }

    func contents() -> UnsafeMutableRawPointer { current.contents() }
}
