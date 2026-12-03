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

constexpr sampler cc0Repeat(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(4));
constexpr sampler cc0Clamp(filter::linear, address::clamp_to_edge);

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
};
struct Instance {
    float4x4 model;
    float4 color;
    float4 extra;      // x lueur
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

float3 safeN(float3 n) {
    float l2 = dot(n, n);
    return l2 > 1e-8 ? n * rsqrt(l2) : float3(0.0, 1.0, 0.0);
}

fragment float4 litPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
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
    float3 f0 = mix(float3(0.04), i.color.rgb, saturate(glow * 0.45));
    float fres = pow(saturate(1.0 - ndv), 5.0);
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * 0.11) * u.lightColor.rgb;
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float a = max(u.params.x, 0.34);
    float3 hemi = mix(u.bgBottom.rgb, u.bgTop.rgb, n.y * 0.5 + 0.5);
    float3 base = i.color.rgb;
    float3 lc = u.lightColor.rgb;
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, safeN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 diff = base * (a * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - a * 0.55) + lc * fillL);
    float3 col = diff + spec
               + rim * 0.26 * mix(base, u.accent.rgb, 0.42)
               + rim * 0.08 * u.accent2.rgb
               + base * glow * 0.62 * pulse;
    /* Profondeur : contact au sol et bords. Les néons (lueur) gardent leur éclat. */
    float contact = saturate(i.world.y / 1.35);
    float edge = saturate(length(i.world.xz) / 24.0);
    float shade = mix(mix(0.86, 1.0, contact), 1.0, glow);
    shade *= mix(1.0, mix(0.84, 1.0, glow), edge * edge);
    col *= shade;
    float d = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(d - 6.0, 0.0)));
    col = mix(col, u.fog.rgb, f * (1.0 - saturate(glow * 0.85)));
    return float4(max(col, float3(0.0)), i.color.a);
}

/* Nuanceur dédié aux roches de cire blanche concassée (Acte 0 Krackhead Productions) :
 * micro-grain cristallin triplanaire dès la frame 1, lumière rasante, spéculaire GGX
 * sur les arêtes de clivage et translucidité cire chaude (subsurface scattering). */
static float waxHash31(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 19.19);
    return fract((p.x + p.y) * p.z);
}
static float waxNoise3(float3 p) {
    float3 i = floor(p);
    float3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n00 = mix(waxHash31(i + float3(0,0,0)), waxHash31(i + float3(1,0,0)), f.x);
    float n10 = mix(waxHash31(i + float3(0,1,0)), waxHash31(i + float3(1,1,0)), f.x);
    float n01 = mix(waxHash31(i + float3(0,0,1)), waxHash31(i + float3(1,0,1)), f.x);
    float n11 = mix(waxHash31(i + float3(0,1,1)), waxHash31(i + float3(1,1,1)), f.x);
    return mix(mix(n00, n10, f.y), mix(n01, n11, f.y), f.z);
}
fragment float4 waxRockPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float3 n = safeN(i.nrm);
    float3 v = safeN(u.camera.xyz - i.world);
    /* Micro-grain cristallin procédural 3D : aucune attente de texture JPEG sur la frame 1. */
    float g0 = waxNoise3(i.world * 7.5);
    float g1 = waxNoise3(i.world * 21.0 + float3(3.1, 7.4, 1.7));
    float grain = g0 * 0.65 + g1 * 0.35;
    float3 nPert = safeN(n + float3(g0 - 0.5, g1 - 0.5, (g0 - g1) * 0.6) * 0.16);

    /* Lumière rasante qui balaie lentement la sculpture de cire. */
    float sweep = sin(u.params.y * 0.55) * 0.42;
    float3 keyDir = safeN(float3(0.82 + sweep * 0.25, 0.38, 0.42 - sweep * 0.30));
    float3 rimDir = safeN(float3(-0.78, 0.48, -0.40));

    float ndl = dot(nPert, keyDir);
    float ndv = saturate(dot(nPert, v));
    float wrap = saturate(ndl * 0.58 + 0.42);
    float backScatter = pow(saturate(dot(v, -keyDir) * 0.5 + 0.5), 2.6) * (0.35 + 0.65 * (1.0 - ndv));

    /* GGX spéculaire net sur les facettes de cire clivée. */
    float rough = clamp(0.24 + grain * 0.22, 0.16, 0.50);
    float3 h = safeN(keyDir + v);
    float ndh = saturate(dot(nPert, h));
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = (rough + 1.0) * (rough + 1.0) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    float fres = pow(saturate(1.0 - ndv), 5.0);
    float3 spec = (0.048 + 0.952 * fres) * (D * Gv * Gl * 0.18) * float3(1.0, 0.97, 0.91);

    float3 albedo = i.color.rgb * (0.94 + 0.08 * grain);
    float3 shadowTint = float3(0.58, 0.63, 0.72);
    float3 keyCol = float3(1.02, 0.98, 0.92);
    float3 sssCol = float3(1.00, 0.91, 0.74);
    float rim = pow(saturate(1.0 - ndv), 2.3) * saturate(dot(nPert, rimDir) * 0.5 + 0.65);

    float3 col = albedo * mix(shadowTint, keyCol, wrap)
               + albedo * sssCol * backScatter * 0.34
               + spec
               + rim * float3(0.58, 0.80, 0.98) * 0.34
               + i.extra.x * float3(0.45, 0.86, 1.0) * 0.58;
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
    float3 col = mix(u.bgBottom.rgb, u.bgTop.rgb, saturate(y));
    float3 A = u.accent.rgb, B = u.accent2.rgb;

    if (w == 0) {
        /* Néon : soleil rayé, horizon, grille en perspective qui défile. */
        float hz = 0.42;
        float2 sc = float2(0.0, hz + 0.13);
        float r = 0.20;
        float ds = length(q - sc);
        float sun = smoothstep(r, r - 0.004, ds);
        float cut = (q.y < sc.y && fract(q.y * 38.0) < 0.38 * (sc.y - q.y) / r * 1.6) ? 0.0 : 1.0;
        col += mix(float3(1.0, 0.85, 0.2), A, saturate((sc.y + r - q.y) / (2.0 * r))) * sun * cut;
        col += A * 0.35 * exp(-ds * 6.0) * (0.7 + 0.5 * beat);
        if (y < hz) {
            float dz = hz - y;
            float z = 1.0 / (dz + 0.015);
            float gx = (uv.x - 0.5) * asp * z * 0.9;
            float gz = z * 0.35 + t * 1.2;
            float lx = smoothstep(0.06, 0.0, abs(fract(gx) - 0.5) - 0.44);
            float lz = smoothstep(0.06, 0.0, abs(fract(gz) - 0.5) - 0.44);
            float fade = smoothstep(0.0, 0.25, dz);
            col = u.bgBottom.rgb * 0.7 + (B * lx + A * lz) * 0.65 * fade * (0.8 + 0.6 * beat);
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
        col = mix(float3(1.0, 0.45, 0.35), u.bgTop.rgb, saturate((y - hz) * 1.6));
        col = mix(col, float3(0.35, 0.55, 0.95), saturate((y - 0.75) * 2.5));
        col += float3(1.0, 0.85, 0.45) * smoothstep(0.13, 0.125, ds) + float3(1.0, 0.6, 0.3) * exp(-ds * 4.0) * 0.5;
        float cl = sin(q.x * 6.0 + t * 0.05) * 0.5 + sin(q.x * 13.0 - t * 0.04) * 0.25;
        col = mix(col, float3(1.0, 0.85, 0.85), smoothstep(0.02, 0.0, abs(y - 0.68 - cl * 0.04)) * 0.25);
        if (y < hz) {
            float d = hz - y;
            float3 sea = mix(u.bgBottom.rgb, B * 0.6, saturate(d * 2.0));
            float wave = sin(20.8 / (d + 0.08) + t * 1.5 + sin(uv.x * 30.0) * 0.8);
            float glint = smoothstep(0.85, 1.0, wave) * exp(-abs(q.x - sc.x) * 3.0) * (0.6 + 0.6 * beat);
            col = sea + float3(1.0, 0.85, 0.55) * glint;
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

float2 equirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}

/* Intro : photo d'arène teintée par la palette. Le motif procédural reste le repli (bgPS). */
fragment float4 introSkyPS(BgOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                           texture2d<float> envMap [[texture(0)]]) {
    float2 uv = i.uv;
    float2 ndc = float2(uv.x * 2.0 - 1.0, uv.y * 2.0 - 1.0);
    float4 worldH = u.invViewProj * float4(ndc, 1.0, 1.0);
    float3 dir = safeN(worldH.xyz / max(worldH.w, 1e-5) - u.camera.xyz);
    float3 env = envMap.sample(cc0Clamp, equirectUV(dir)).rgb;
    float luma = max(dot(env, float3(0.2126, 0.7152, 0.0722)), 0.05);
    float3 rel = clamp(env / luma, 0.25, 2.4);
    float3 grade = mix(u.bgBottom.rgb, u.bgTop.rgb, saturate(uv.y));
    float3 tinted = grade * rel;
    tinted = mix(tinted, tinted * 0.65 + u.accent.rgb * 0.22 + u.accent2.rgb * 0.13, 0.28);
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
float3 tpSample(texture2d<float> tex, Tp t) {
    if (t.mode == 1) return tex.sample(cc0Repeat, t.uv[0], gradient2d(t.dx[0], t.dy[0])).rgb;
    if (t.mode == 2) return tex.sample(cc0Repeat, t.uv[1], gradient2d(t.dx[1], t.dy[1])).rgb;
    if (t.mode == 3) return tex.sample(cc0Repeat, t.uv[2], gradient2d(t.dx[2], t.dy[2])).rgb;
    float3 x = tex.sample(cc0Repeat, t.uv[0], gradient2d(t.dx[0], t.dy[0])).rgb;
    float3 y = tex.sample(cc0Repeat, t.uv[1], gradient2d(t.dx[1], t.dy[1])).rgb;
    float3 z = tex.sample(cc0Repeat, t.uv[2], gradient2d(t.dx[2], t.dy[2])).rgb;
    return x * t.w.x + y * t.w.y + z * t.w.z;
}
/* Normale « whiteout » : la normale tangente de chaque plan est ramenée dans le repère monde de ce plan, puis mélangée. */
float3 tpNormal(texture2d<float> tex, Tp t, float3 ng, float strength) {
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
                      texture2d<float> envMap [[texture(5)]]) {
    float role = i.extra.y;
    float glow = saturate(i.extra.x);
    float sc = (role > 2.5) ? 0.12 : ((role > 1.5) ? 3.5 : 0.20);
    float3 nGeom = safeN(i.nrm);
    float3 axisW = abs(nGeom);
    axisW = axisW / max(axisW.x + axisW.y + axisW.z, 1e-4);
    Tp tp = makeTp(i.world, axisW, sc);
    float3 alb = tpSample(albedoT, tp);
    float3 n = tpNormal(normalT, tp, nGeom, 0.35);
    float roughS = dot(tpSample(roughT, tp), float3(0.3333));
    float ao = clamp(dot(tpSample(aoT, tp), float3(0.3333)), 0.0, 1.0);
    float metalness = clamp(dot(tpSample(metalT, tp), float3(0.3333)), 0.0, 1.0);
    float luma = max(dot(alb, float3(0.2126, 0.7152, 0.0722)), 0.05);
    float3 rel = clamp(alb / luma, 0.30, 2.2);
    float3 tint = i.color.rgb;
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
    float3 spec = (f0 + (1.0 - f0) * fres) * (D * Gv * Gl * 0.11) * u.lightColor.rgb;
    float rim = pow(saturate(1.0 - ndv), 2.4);
    float amb = max(u.params.x, 0.34);
    float3 hemi = mix(u.bgBottom.rgb, u.bgTop.rgb, n.y * 0.5 + 0.5);
    float3 lc = u.lightColor.rgb;
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, safeN(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 diff = base * (amb * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - amb * 0.55) + lc * fillL);
    float3 col = diff + spec
               + rim * 0.26 * mix(base, u.accent.rgb, 0.42)
               + rim * 0.08 * u.accent2.rgb
               + base * glow * 0.62 * pulse;
    float3 refl = reflect(-v, n);
    float3 env = envMap.sample(cc0Clamp, equirectUV(refl)).rgb;
    col += env * f0 * (1.0 - rough) * i.extra.w * u.cc0.x;
    float contact = saturate(i.world.y / 1.35);
    float edge = saturate(length(i.world.xz) / 24.0);
    float shade = mix(mix(0.86, 1.0, contact), 1.0, glow);
    shade *= mix(1.0, mix(0.84, 1.0, glow), edge * edge);
    col *= shade;
    float dist = length(u.camera.xyz - i.world);
    float fogA = saturate(1.0 - exp(-u.fog.w * max(dist - 6.0, 0.0)));
    col = mix(col, u.fog.rgb, fogA * (1.0 - saturate(glow * 0.85)));
    return float4(max(col, float3(0.0)), i.color.a);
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
    let waxRockPipeline: MTLRenderPipelineState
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
    /* Tampon d'instances : 65 536 (6 Mo par tranche) ; le plafond de 16 384 effaçait sol, métal et verre PBR dans les arènes denses. */
    let cap = 65536
    var sections: [PongSection] = []
    var sectionsReplace: Set<String> = []
    var sectionCtx: SectionContext?
    var quit = QuitDialog()
    let fireworks = FireworksShow()
    let planet = PlanetTravel()
    let introShow: IntroShow?
    weak var tournament: TournamentController?
    var bevelFrames = true
    var depthResetPipeline: MTLRenderPipelineState?
    var depthAlwaysWrite: MTLDepthStencilState?
    var rackets: RacketKit?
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
    private var ceilAt = SIMD2<Float>(0, 0)
    private var sawIntro = false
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

    init?(device: MTLDevice) {
        self.device = device
        guard let queue = device.makeCommandQueue() else { return nil }
        self.queue = queue
        let lib: MTLLibrary
        do {
            lib = try device.makeLibrary(source: shaderSrc, options: MTLCompileOptions())
        } catch {
            fputs("Nuanceurs Metal : \(error)\n", stderr)
            return nil
        }

        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24

        func blended(_ d: MTLRenderPipelineDescriptor, additive: Bool) {
            d.colorAttachments[0].pixelFormat = .bgra8Unorm
            d.depthAttachmentPixelFormat = .depth32Float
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

        let waxDesc = MTLRenderPipelineDescriptor()
        waxDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        waxDesc.fragmentFunction = lib.makeFunction(name: "waxRockPS")
        waxDesc.vertexDescriptor = vd
        blended(waxDesc, additive: false)

        let glowDesc = MTLRenderPipelineDescriptor()
        glowDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        glowDesc.fragmentFunction = lib.makeFunction(name: "glowPS")
        glowDesc.vertexDescriptor = vd
        blended(glowDesc, additive: true)

        let bgDesc = MTLRenderPipelineDescriptor()
        bgDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        bgDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        bgDesc.colorAttachments[0].pixelFormat = .bgra8Unorm
        bgDesc.depthAttachmentPixelFormat = .depth32Float

        let introDesc = MTLRenderPipelineDescriptor()
        introDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        introDesc.fragmentFunction = lib.makeFunction(name: "introSkyPS")
        introDesc.colorAttachments[0].pixelFormat = .bgra8Unorm
        introDesc.depthAttachmentPixelFormat = .depth32Float

        let pbrDesc = MTLRenderPipelineDescriptor()
        pbrDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        pbrDesc.fragmentFunction = lib.makeFunction(name: "pbrPS")
        pbrDesc.vertexDescriptor = vd
        blended(pbrDesc, additive: false)
        let pbrOpaqueDesc = pbrDesc.copy() as! MTLRenderPipelineDescriptor
        pbrOpaqueDesc.colorAttachments[0].isBlendingEnabled = false

        let drDesc = MTLRenderPipelineDescriptor()
        drDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        drDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        drDesc.colorAttachments[0].pixelFormat = .bgra8Unorm
        drDesc.colorAttachments[0].writeMask = []
        drDesc.depthAttachmentPixelFormat = .depth32Float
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
            waxRockPipeline = try device.makeRenderPipelineState(descriptor: waxDesc)
            glowPipeline = try device.makeRenderPipelineState(descriptor: glowDesc)
            bgPipeline = try device.makeRenderPipelineState(descriptor: bgDesc)
            introPipeline = try device.makeRenderPipelineState(descriptor: introDesc)
            pbrPipeline = try device.makeRenderPipelineState(descriptor: pbrDesc)
            pbrOpaquePipeline = try device.makeRenderPipelineState(descriptor: pbrOpaqueDesc)
            uiPipeline = try device.makeRenderPipelineState(descriptor: uiDesc)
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

        var cv = [PgVert](repeating: PgVert(), count: 64)
        let cn = Int(cv.withUnsafeMutableBufferPointer { pg_mesh_cube($0.baseAddress, 64) })
        let sn0 = Int(pg_mesh_sphere(nil, 0, 16, 24))
        var sv = [PgVert](repeating: PgVert(), count: max(sn0, 1))
        let sn = Int(sv.withUnsafeMutableBufferPointer { pg_mesh_sphere($0.baseAddress, Int32(sn0), 16, 24) })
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
        /* RacketKit (9 textures 1024² + mipmaps bloquants) n'est jamais dessiné : on ne l'instancie pas
         * tant que `rackets?.draw` n'est pas branché, ce qui libère la VRAM et le démarrage (P0-10 / P1-7). */
        fireworks.setup(device: device)
        planet.setup(device: device)
        introShow = IntroShow(device: device)
        TextureLibrary.configure(device: device)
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
    }

    var fontNames: [String] { atlas.loadedNames }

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

    /// Impact : étincelles, fumée, feu et énergie, tous teintés par la couleur donnée (palette).
    func impact(at p: SIMD3<Float>, color: SIMD3<Float>, power: Float) {
        guard particlesOn else { return }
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
        guard particlesOn, count > 0 else { return }
        for _ in 0..<count {
            if particles.count >= 500 { particles.removeFirst() }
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
    private func syncIntroSpectacle(phase: Int32, act: Int32, time: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        if phase == PG_PHASE_INTRO && act >= Int32(PG_INTRO_ACT_CITY) {
            sawIntro = true
            guard particlesOn, !planet.active else { return }
            let capN = 360
            for i in 0..<6 {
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
        } else if phase != PG_PHASE_INTRO && sawIntro {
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
        trsAxis(x, y, z, sx, sy, sz, ry: ry)
    }

    func trsAxis(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, rx: Float = 0, ry: Float = 0) -> float4x4 {
        trsMatrix(x, y, z, rx, ry, 0, sx, sy, sz)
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

    /// Raquette de tennis : cadre ovale, cordage, manche fuselé, écusson au dos.
    /// Le revers est une rotation autour du manche quand x franchit le milieu.
    private func appendTennisRacket(_ dst: inout [GPUInstance], at p: SIMD3<Float>, size ps: SIMD3<Float>,
                                    color: SIMD3<Float>, ownPositiveZ: Bool, serveYaw: Float, side: Int) {
        let a = max(ps.x * 0.46, 0.35)
        let b = max(ps.y * 0.44, 0.28)
        let face: Float = (ownPositiveZ ? .pi : 0) + serveYaw
        let flip = reverseMix(p.x) * .pi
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

    /// Balle mate : noyau sombre, méridien, équateur et grain qui tournent avec le déplacement.
    private func appendVisibleBall(_ lit: inout [GPUInstance], _ glow: inout [GPUInstance],
                                   ball: SIMD3<Float>, rad: Float, flash: Float) {
        let core = SIMD3<Float>(0.30, 0.25, 0.20)
        let shade = SIMD3<Float>(0.12, 0.10, 0.08)
        let lite = SIMD3<Float>(0.58, 0.50, 0.40)
        lit.append(inst(trs(ball.x, ball.y, ball.z, rad * 2, rad * 2, rad * 2), core, 1, glow: 0.18 + flash * 0.3))
        let spin = ball.x * 1.8 + ball.z * 1.2
        lit.append(inst(trs(ball.x, ball.y, ball.z, rad * 0.18, rad * 2.04, rad * 2.04, ry: spin), shade, 1, glow: 0.04))
        lit.append(inst(trs(ball.x, ball.y, ball.z, rad * 2.04, rad * 0.14, rad * 2.04, ry: spin * 0.4), lite, 1, glow: 0.06))
        for k in 0..<6 {
            let a = spin + Float(k) * 1.047
            let b = sin(Float(k) * 1.7) * 0.9
            let n = SIMD3<Float>(cos(a) * cos(b), sin(b), sin(a) * cos(b))
            let p = ball + simd_normalize(n) * rad * 0.9
            let s = rad * (k % 2 == 0 ? 0.32 : 0.2)
            lit.append(inst(trs(p.x, p.y, p.z, s, s * 0.7, s), k % 2 == 0 ? shade : lite, 1, glow: 0.05))
        }
        glow.append(inst(trs(ball.x, ball.y, ball.z, rad * 3.1, rad * 3.1, rad * 3.1), core, 0.22 + 0.18 * flash))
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
        if ceilFlash > 0.02 {
            glow.append(inst(trs(ceilAt.x, y, ceilAt.y, 0.7, 0.1, 0.7),
                             SIMD3<Float>(1, 0.92, 0.7), 0.9 * ceilFlash, glow: 1.4))
        }
    }

    /// `role` : 0 couleur plate, 1 sol sportif, 2 métal brossé, 3 verre. Ignoré si la texture manque.
    func inst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, glow: Float = 0, role: Float = 0, env: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, role, 0, env))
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

    private func introQuality(game: UnsafeMutablePointer<PgGame>) -> IntroQuality {
        _ = game
        /* Branché sur PG_OPT_GFX dès que cursor/pong3d-mac-gfx-modes-803a est disponible ;
         * d'ici là, on garde le niveau maximal (Hard as Fuck) sur macOS. */
        return .hardAsFuck
    }

    private func wrapText(_ s: String, maxWidth: Float, size: Float, font: FontKind = .body) -> [String] {
        let words = s.split(separator: " ").map(String.init)
        guard !words.isEmpty else { return [] }
        var lines: [String] = []
        var cur = ""
        for w in words {
            let cand = cur.isEmpty ? w : "\(cur) \(w)"
            if measure(cand, size, font) <= maxWidth || cur.isEmpty {
                cur = cand
            } else {
                lines.append(cur)
                cur = w
            }
        }
        if !cur.isEmpty { lines.append(cur) }
        return lines
    }

    /// Cartouche d'intro 6 actes : zéro fondu noir à t=0 (la sculpture 3D est visible dès la frame 1),
    /// cartouche chapitre en haut à gauche, sous-titre narratif en bas, et invite de passage en 2 temps.
    private func drawIntroOverlay(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, bv: PgView,
                                  W: Float, H: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        let act = max(0, Int(bv.intro_act))
        let ap = min(max(bv.intro_act_progress, 0), 1)
        let settle: Float = (act >= Int(PG_INTRO_ACT_TITLE) && ap > 0.72) ? min(1, (ap - 0.72) / 0.26) : 0
        let bar = 50 * u * (1 - settle)
        if bar > 0.5 {
            panel(&ui, 0, 0, W, bar, SIMD4<Float>(0.01, 0.015, 0.03, 0.90))
            panel(&ui, 0, H - bar, W, bar, SIMD4<Float>(0.01, 0.015, 0.03, 0.90))
        }

        let fadeAct: Float
        if act == 0 {
            /* Jamais de fondu depuis 0 à t=0 : lisible dès la toute première frame. */
            fadeAct = ap > 0.88 ? max(0, (1 - ap) / 0.12) : 1
        } else {
            let fi = min(1, ap / 0.10)
            let fo = ap > 0.90 ? max(0, (1 - ap) / 0.10) : 1
            fadeAct = fi * fo * (1 - settle * 0.9)
        }

        /* Cartouche chapitre en haut à gauche + barre de progression de l'acte. */
        let actTitle = cstr(bv.intro_text)
        let actCount = max(1, Int(pg_intro_act_count()))
        let roman = ["I", "II", "III", "IV", "V", "VI"]
        let tag = "ACTE \(act < roman.count ? roman[act] : "\(act + 1)") / \(roman.count)"
        let pillLabel = actTitle.isEmpty ? tag : "\(tag)  ·  \(actTitle)"
        let pillFont: Float = 16 * u
        let pillW = min(W * 0.64, measure(pillLabel, pillFont, .title) + 34 * u)
        let pillH: Float = 36 * u
        let pillX: Float = 28 * u
        let pillY: Float = bar + 14 * u
        let pillA = max(act == 0 ? 0.92 : 0, fadeAct) * (1 - settle)
        if pillA > 0.02 {
            frame(&ui, pillX, pillY, pillW, pillH,
                  SIMD4<Float>(0.03, 0.04, 0.08, 0.72 * pillA),
                  SIMD4<Float>(accent, 0.72 * pillA), max(1.5, 1.8 * u))
            text(&ui, pillX + 16 * u, pillY + 8 * u, pillFont, pillLabel,
                 SIMD4<Float>(0.93, 0.96, 1.0, pillA), .title)
            panel(&ui, pillX + 2 * u, pillY + pillH - 3 * u, (pillW - 4 * u) * ap, 2.5 * u,
                  SIMD4<Float>(accent2, 0.92 * pillA))
        }

        /* Révélation du grand titre « PONG 3D » sur l'acte final (Acte 0 garde la place au monument 3D). */
        if act == Int(PG_INTRO_ACT_TITLE) && fadeAct > 0.03 {
            let reveal = min(1, ap / 0.25) * (1 - settle)
            let titleStr = "PONG 3D"
            var tSize: Float = 86 * u
            let mw = measure(titleStr, tSize, .title)
            if mw > W * 0.80 && mw > 0 { tSize *= (W * 0.80) / mw }
            let tx = W * 0.5 - measure(titleStr, tSize, .title) * 0.5
            let ty = H * 0.22
            let spread = max(2, tSize * 0.04)
            for (dx, dy) in [(-spread, 0), (spread, 0), (0, -spread), (0, spread)] as [(Float, Float)] {
                text(&ui, tx + dx, ty + dy, tSize, titleStr, SIMD4<Float>(accent, 0.34 * reveal), .title, shadow: false)
            }
            text(&ui, tx, ty, tSize, titleStr, SIMD4<Float>(0.96, 0.98, 1.0, reveal), .title, shadow: false)
            let uw = measure(titleStr, tSize, .title) * 0.68
            panel(&ui, (W - uw) * 0.5, ty + tSize * 1.04, uw, max(2.5, 3.5 * u), SIMD4<Float>(accent2, 0.88 * reveal))
        }

        /* Sous-titre narratif en bas au centre. */
        let sub = cstr(bv.intro_subtitle)
        let subA = (act == 0 ? 1.0 : fadeAct) * (1 - settle)
        if subA > 0.02 && !sub.isEmpty {
            let subSize: Float = 21 * u
            let maxSubW = min(W * 0.72, 860 * u)
            let lines = wrapText(sub, maxWidth: maxSubW - 44 * u, size: subSize, font: .body)
            let lineH = subSize * 1.32
            let boxH = max(46 * u, Float(lines.count) * lineH + 22 * u)
            let longest = lines.map { measure($0, subSize, .body) }.max() ?? 0
            let boxW = min(maxSubW, max(320 * u, longest + 52 * u))
            let bx = (W - boxW) * 0.5
            let by = H - bar - boxH - 18 * u
            frame(&ui, bx, by, boxW, boxH,
                  SIMD4<Float>(0.02, 0.03, 0.06, 0.78 * subA),
                  SIMD4<Float>(accent2, 0.58 * subA), max(1.5, 1.8 * u))
            for (idx, line) in lines.enumerated() {
                textC(&ui, W * 0.5, by + 11 * u + Float(idx) * lineH, subSize, line,
                      SIMD4<Float>(0.94, 0.96, 1.0, subA), .body)
            }
        }

        /* Invite de passage (masquée pendant le délai de grâce, armée au 1er appui). */
        if pg_intro_can_skip(game) != 0 && settle < 0.85 {
            let armed = bv.intro_skip_armed != 0
            let prompt = armed ? "Appuyez encore pour passer l'intro" : "Échap / Entrée / Clic : passer"
            let pSize: Float = (armed ? 17 : 15) * u
            let pw = measure(prompt, pSize, armed ? .title : .body) + 28 * u
            let ph: Float = 32 * u
            let px = W - pw - 26 * u
            let py = H - bar - ph - 18 * u
            let pulse = armed ? (0.72 + 0.28 * sin(bv.time_sec * 8.5)) : 0.78
            let edgeCol = armed ? accent2 : SIMD3<Float>(0.55, 0.64, 0.78)
            frame(&ui, px, py, pw, ph,
                  SIMD4<Float>(0.03, 0.04, 0.08, 0.76 * (1 - settle)),
                  SIMD4<Float>(edgeCol, pulse * (1 - settle)), max(1.5, 1.6 * u))
            textC(&ui, px + pw * 0.5, py + 7 * u, pSize, prompt,
                  SIMD4<Float>(armed ? 1.0 : 0.84, armed ? 0.97 : 0.88, armed ? 0.88 : 0.94, pulse * (1 - settle)),
                  armed ? .title : .body)
        }
        _ = actCount
    }

    // MARK: dessin

    func draw(view: MTKView, game: UnsafeMutablePointer<PgGame>, fx: FeedbackFX = FeedbackFX()) {
        guard let drawable = view.currentDrawable,
              let rpd = view.currentRenderPassDescriptor,
              let cmd = queue.makeCommandBuffer(),
              let enc = cmd.makeRenderCommandEncoder(descriptor: rpd) else { return }
        FrameRing.begin(cmd)

        var bv = PgView()
        pg_view(game, &bv)
        let introOn = bv.phase == PG_PHASE_INTRO
        let introAct = introOn ? Int(bv.intro_act) : -1
        let showcaseWorld: Int32 = (introOn && introAct == Int(PG_INTRO_ACT_WORLDS))
            ? Int32(min(Int(PG_WORLD_COUNT) - 1, max(0, Int(bv.intro_act_progress * Float(PG_WORLD_COUNT)))))
            : bv.world
        var pal = PgPalette()
        pg_world_palette(showcaseWorld, &pal)
        func v3(_ t: (Float, Float, Float)) -> SIMD3<Float> { SIMD3<Float>(t.0, t.1, t.2) }
        let accent = v3(pal.accent), accent2 = v3(pal.accent2)
        let beat = fx.beat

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
        planet.update(dt: min(max(fx.dt, 0), 0.1))
        planet.applyRoomCamera(eye: &eye, tgt: &tgt, fov: &fov)
        ldir.withUnsafeMutableBufferPointer { d in
            lcol.withUnsafeMutableBufferPointer { c in
                pg_scene_light(game, d.baseAddress, c.baseAddress, &amb)
            }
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
        let kitNow = Int(pg_arena_kit(pg_arena_current(game)))
        let introHdriTex = (introOn && introAct >= Int(PG_INTRO_ACT_ARENAS))
            ? TextureLibrary.hdri(Cc0Pack.introName(line: introAct, time: bv.time_sec))
            : nil
        let arenaHdriTex = TextureLibrary.hdri(Cc0Pack.arenaHdri(kit: kitNow))
        let envTex = introHdriTex ?? arenaHdriTex
        var uni = GPUUniforms(
            viewProj: vpMat,
            camera: SIMD4<Float>(eye[0], eye[1], eye[2], 1),
            light: SIMD4<Float>(ldir[0], ldir[1], ldir[2], 1),
            params: SIMD4<Float>(amb, bv.time_sec, beat, Float(showcaseWorld)),
            lightColor: SIMD4<Float>(lcol[0], lcol[1], lcol[2], 1),
            fog: SIMD4<Float>(v3(pal.fog), 0.031),
            bgTop: SIMD4<Float>(simd_min(v3(pal.bg_top) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            bgBottom: SIMD4<Float>(simd_min(v3(pal.bg_bottom) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            accent: SIMD4<Float>(accent, 1),
            accent2: SIMD4<Float>(accent2, 1),
            screen: SIMD4<Float>(W, H, aspect, sectionsReplace.contains("stars") ? 1 : 0),
            invViewProj: vpMat.inverse,
            cc0: SIMD4<Float>(envTex == nil ? 0 : 1, introOn ? 1 : 0, 0, 0)
        )
        uniforms.contents().copyMemory(from: &uni, byteCount: MemoryLayout<GPUUniforms>.stride)

        syncIntroSpectacle(phase: bv.phase, act: bv.intro_act, time: bv.time_sec, accent: accent, accent2: accent2)
        stepParticles(fx.dt)
        fireworks.update(dt: fx.dt)
        let vdt = min(max(fx.dt, 0), 0.1)
        for i in 0..<2 { stringFlex[i].1 += vdt }
        ceilFlash = max(0, ceilFlash - vdt * 1.7)
        let showArenaStage = !introOn || introAct >= Int(PG_INTRO_ACT_ARENAS)
        let showActorsStage = !introOn || introAct >= Int(PG_INTRO_ACT_LEAGUE)
        let showCityStage = !introOn || introAct >= Int(PG_INTRO_ACT_CITY)
        let quality = introQuality(game: game)

        var opaqueCubes: [GPUInstance] = []
        var transCubes: [GPUInstance] = []
        var litSpheres: [GPUInstance] = []
        var transSpheres: [GPUInstance] = []
        var glow: [GPUInstance] = []
        var waxBatches: [[GPUInstance]] = [[], [], []]
        var rallyPose: IntroRallyPose? = nil

        if introOn, let show = introShow {
            if introAct == Int(PG_INTRO_ACT_STUDIO) {
                show.appendAct0(bv: bv, quality: quality, waxBatches: &waxBatches, glow: &glow)
            } else {
                let pose = show.appendStoryActs(bv: bv, quality: quality, accent: accent, accent2: accent2,
                                                opaqueCubes: &opaqueCubes, litSpheres: &litSpheres, glow: &glow)
                if pose.active { rallyPose = pose }
            }
        }

        let ball = rallyPose?.ballPos ?? SIMD3<Float>(bv.ball.0, bv.ball.1, bv.ball.2)
        let playing = bv.phase == PG_PHASE_PLAY || bv.phase == PG_PHASE_PAUSE
        if bv.phase == PG_PHASE_PLAY && trailOn {
            if let last = trail.first, simd_distance(last, ball) > 4 { trail.removeAll() }
            trail.insert(ball, at: 0)
            if trail.count > 34 { trail.removeLast() }
        } else if !playing || !trailOn {
            trail.removeAll()
        }

        let activeSections: [PongSection]
        if introOn {
            if introAct == Int(PG_INTRO_ACT_STUDIO) {
                activeSections = sections.filter { $0.id == "A5-ciel-espace" || $0.id == "04-etoiles" }
            } else if introAct == Int(PG_INTRO_ACT_CITY) {
                activeSections = sections.filter { $0.id == "A5-ciel-espace" || $0.id == "04-etoiles" || $0.id == "05-ville" }
            } else {
                activeSections = sections
            }
        } else {
            activeSections = sections
        }

        var sceneBoxes = [PgSceneBox](repeating: PgSceneBox(), count: 32)
        let nBoxes = showArenaStage ? Int(sceneBoxes.withUnsafeMutableBufferPointer { pg_scene_boxes(game, $0.baseAddress, 32) }) : 0
        var tableBoxes: [GPUInstance] = []
        for k in 0..<min(nBoxes, sceneBoxes.count) {
            let b = sceneBoxes[k]
            tableBoxes.append(inst(trs(b.pos.0, b.pos.1, b.pos.2, b.size.0, b.size.1, b.size.2),
                                   SIMD3<Float>(b.rgba.0, b.rgba.1, b.rgba.2), b.rgba.3, glow: b.glow))
        }
        /* Contexte commun des sections (arène affichée, caméra, temps). */
        let ctx = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                     vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2)
        sectionCtx = ctx
        for sec in activeSections { sec.recolorTable(&tableBoxes, ctx) }
        for i in tableBoxes {
            if i.color.w >= 0.999 { opaqueCubes.append(i) } else { transCubes.append(i) }
        }

        /* Raquettes : matériau lumineux + halo additif. */
        func whiten(_ c: SIMD3<Float>, _ k: Float) -> SIMD3<Float> { c + (SIMD3<Float>(1, 1, 1) - c) * min(max(k, 0), 1) * 0.8 }
        let ps = SIMD3<Float>(bv.paddle_size.0, bv.paddle_size.1, bv.paddle_size.2)
        let padL = rallyPose?.padL ?? SIMD3<Float>(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2)
        let padR = rallyPose?.padR ?? SIMD3<Float>(bv.paddle_r.0, bv.paddle_r.1, bv.paddle_r.2)
        let padLFlash = max(fx.padL, rallyPose?.hitL ?? 0)
        let padRFlash = max(fx.padR, rallyPose?.hitR ?? 0)
        let ballFlash = max(fx.ball, max(rallyPose?.hitL ?? 0, rallyPose?.hitR ?? 0))
        let colL = whiten(v3(pal.paddle_l), padLFlash), colR = whiten(v3(pal.paddle_r), padRFlash)
        let useRackets = rackets != nil
        if showActorsStage {
            appendTennisRacket(&opaqueCubes, at: padL, size: ps, color: colL, ownPositiveZ: false,
                               serveYaw: serveFaceYaw(game, side: Int32(PG_SIDE_LEFT), serveMs: bv.serve_ms), side: 0)
            appendTennisRacket(&opaqueCubes, at: padR, size: ps, color: colR, ownPositiveZ: true,
                               serveYaw: serveFaceYaw(game, side: Int32(PG_SIDE_RIGHT), serveMs: bv.serve_ms), side: 1)
            let haloK: Float = useRackets ? 0.30 : 1.0
            glow.append(inst(trs(padL.x, padL.y, padL.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_l), (0.35 + 0.6 * padLFlash) * haloK))
            glow.append(inst(trs(padR.x, padR.y, padR.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_r), (0.35 + 0.6 * padRFlash) * haloK))

            /* Balle : cuir mat sombre, bandes et grain pour la lire en mouvement. */
            let rad = bv.ball_radius * (1 + 0.35 * ballFlash)
            appendVisibleBall(&litSpheres, &glow, ball: ball, rad: rad, flash: ballFlash)
            let shadowK = max(0.15, 1 - ball.y / 6)
            /* Contour sombre derrière la balle (lisible sur les tables aux drapeaux clairs). */
            if playing {
                let toB = simd_normalize(ball - SIMD3<Float>(eye[0], eye[1], eye[2]))
                let cp = ball + toB * rad * 1.25
                let d = rad * 2.75
                transSpheres.append(inst(trs(cp.x, cp.y, cp.z, d, d, d), SIMD3<Float>(0.02, 0.02, 0.05), 0.62))
            }
            transSpheres.append(inst(trs(ball.x, 0.012, ball.z, rad * 2.6, 0.01, rad * 2.6), SIMD3<Float>(0, 0, 0), 0.45 * shadowK))
        }
        if showArenaStage {
            appendCeilingStrip(&glow, bv: bv, accent: accent)
        }
        if trail.count > 2 {
            let rad = bv.ball_radius * (1 + 0.35 * ballFlash)
            let n = Float(trail.count)
            let ballCol = v3(pal.ball)
            for k in 1..<trail.count {
                let f = 1 - Float(k) / n
                let c = accent * (1 - f) + ballCol * f
                let thick = rad * (0.32 + 1.25 * f)
                appendStreak(&glow, trail[k], trail[k - 1], thick * 2.2, accent2, 0.14 * f)
                appendStreak(&glow, trail[k], trail[k - 1], thick, c, 0.58 * f)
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
        /* Décor 3D propre au monde. */
        let t = bv.time_sec
        if showArenaStage {
            if showcaseWorld == Int32(PG_WORLD_DISCO) {
                let y = bv.court_ht + 3.2
                litSpheres.append(inst(trs(0, y, 0, 2.2, 2.2, 2.2, ry: t * 0.8), SIMD3<Float>(0.85, 0.85, 0.9), 1, glow: 0.3 + beat))
                glow.append(inst(trs(0, y, 0, 6, 6, 6), accent, 0.25 + 0.35 * beat))
            } else if showcaseWorld == Int32(PG_WORLD_NEON) || showcaseWorld == Int32(PG_WORLD_RETRO) {
                /* Piliers lumineux aux quatre coins. */
                let hx = bv.court_wid * 0.5 + 0.6, hz = bv.court_len * 0.5 + 0.6
                let corners: [(Float, Float)] = [(-1, -1), (1, -1), (-1, 1), (1, 1)]
                for (sx, sz) in corners {
                    opaqueCubes.append(inst(trs(sx * hx, bv.court_ht * 0.5, sz * hz, 0.25, bv.court_ht, 0.25),
                                            sz < 0 ? accent : accent2, 1, glow: 1.0))
                }
            } else if showcaseWorld == Int32(PG_WORLD_PLAGE) {
                /* Ballons de plage posés hors du terrain. */
                let spots: [(Float, Float)] = [(-9.5, -4), (9.0, 3), (-8.5, 6)]
                for (k, s) in spots.enumerated() {
                    litSpheres.append(inst(trs(s.0, 0.7, s.1, 1.4, 1.4, 1.4, ry: t * 0.3 + Float(k)),
                                           k % 2 == 0 ? accent : accent2, 1, glow: 0.1))
                }
            } else if showcaseWorld == Int32(PG_WORLD_ESPACE) {
                for k in 0..<6 {
                    let a = t * 0.15 + Float(k) * 1.047
                    let p = SIMD3<Float>(cos(a) * 15, 4 + sin(a * 2) * 1.5, sin(a) * 15)
                    litSpheres.append(inst(trs(p.x, p.y, p.z, 0.8, 0.8, 0.8), k % 2 == 0 ? accent : accent2, 1, glow: 0.6))
                }
            }
        }
        if !sectionsReplace.contains("stars") { appendStars(&glow, time: t, beat: beat) }
        if showCityStage && !sectionsReplace.contains("wirecity") { appendWireCity(&glow, &opaqueCubes, time: t, accent: accent, accent2: accent2) }
        if showArenaStage {
            appendArena(&opaqueCubes, &glow, &transCubes, game: game, bv: bv, time: t, accent: accent, accent2: accent2)
        }
        if showActorsStage {
            appendCameos(&opaqueCubes, &glow, &litSpheres, game: game, bv: bv, time: t)
            appendCharacters(&glow, &opaqueCubes, game: game, bv: bv, time: t, eyeZ: eye[2])
            if !useRackets { appendPaddleModels(&opaqueCubes, game: game, bv: bv, colL: colL, colR: colR, ps: ps, padL: padL, padR: padR, fx: fx) }
        }
        if !activeSections.isEmpty {
            let c2 = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                        vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2)
            sectionCtx = c2
            var sb = SectionBatches(opaqueCubes: opaqueCubes, litSpheres: litSpheres, transCubes: transCubes,
                                    transSpheres: transSpheres, glow: glow)
            for sec in activeSections { sec.append(&sb, c2) }
            opaqueCubes = sb.opaqueCubes; litSpheres = sb.litSpheres; transCubes = sb.transCubes
            transSpheres = sb.transSpheres; glow = sb.glow
        }

        /* Couloir de vue : en mode « derrière la raquette », on dégage le décor
           entre l'œil et la ligne de fond (fondu / masque), sans toucher à la table. */
        if pg_opt_get(game, Int32(PG_OPT_CAMERA)) == Int32(PG_CAM_DERRIERE) {
            let e = SIMD3<Float>(eye[0], eye[1], eye[2])
            let cl = bv.court_len > 0 ? bv.court_len : 20
            CameraCorridor.fadeOpaqueToTrans(&opaqueCubes, &transCubes, eye: e, courtLen: cl)
            CameraCorridor.fadeOpaqueToTrans(&litSpheres, &transSpheres, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&transCubes, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&transSpheres, eye: e, courtLen: cl)
            CameraCorridor.fadeAlpha(&glow, eye: e, courtLen: cl)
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

        /* Écriture des instances et dessin. */
        var all: [GPUInstance] = []
        all.reserveCapacity(min(cap, 24576))
        var ranges: [(Int, Int)] = []
        var truncated = 0
        func pushLot(_ items: [GPUInstance]) -> (Int, Int) {
            let start = all.count
            let room = max(0, cap - start)
            if items.count > room { truncated += items.count - room }
            all.append(contentsOf: items.prefix(room))
            return (start, all.count - start)
        }
        /* Surfaces PBR du match d'abord : si le tampon débordait, ce sont les décors plats qui sauteraient. */
        let rCourt = pushLot(courtItems.filter { $0.color.w >= 0.999 })
        let rMetal = pushLot(metalItems.filter { $0.color.w >= 0.999 })
        let rCourtT = pushLot(courtItems.filter { $0.color.w < 0.999 })
        let rMetalT = pushLot(metalItems.filter { $0.color.w < 0.999 })
        let rGlass = pushLot(glassItems)
        for l in [opaqueCubes, litSpheres, transCubes, transSpheres, glow, qCubes, qSph, qGlow] {
            ranges.append(pushLot(l))
        }
        var waxRanges: [(Int, Int)] = []
        for wb in waxBatches { waxRanges.append(pushLot(wb)) }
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

        let showIntroHdri = introOn && introHdriTex != nil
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
            for sec in activeSections {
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
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: r.1)
        }
        enc.setCullMode(.none)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        drawRange(ranges[0], cube, cubeCount)
        drawPbr(rCourt, courtMat, opaque: true)
        drawPbr(rMetal, metalMat, opaque: true)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        drawRange(ranges[1], sphere, sphereCount)
        if let show = introShow, waxRanges.contains(where: { $0.1 > 0 }) {
            enc.setRenderPipelineState(waxRockPipeline)
            enc.setDepthStencilState(depth)
            for (idx, mesh) in show.rockMeshes.enumerated() where idx < waxRanges.count {
                drawRange(waxRanges[idx], mesh.0, mesh.1)
            }
            enc.setRenderPipelineState(litPipeline)
        }
        if let c = sc0, !activeSections.isEmpty {
            for sec in activeSections {
                enc.setDepthStencilState(depth)
                enc.setCullMode(.none)
                sec.drawOpaque(enc, c)
            }
            enc.setRenderPipelineState(litPipeline)
            enc.setCullMode(.none)
        }
        enc.setDepthStencilState(depthRead)
        drawRange(ranges[2], cube, cubeCount)
        drawRange(ranges[3], sphere, sphereCount)
        drawPbr(rCourtT, courtMat)
        drawPbr(rMetalT, metalMat)
        drawPbr(rGlass, glassMat)
        enc.setRenderPipelineState(glowPipeline)
        drawRange(ranges[4], sphere, sphereCount)
        if let c = sc0 {
            for sec in activeSections {
                enc.setDepthStencilState(depthRead)
                enc.setCullMode(.none)
                sec.drawAdditive(enc, c)
            }
        }
        fireworks.draw(enc, viewProj: mat4(vp), W: W, H: H, time: bv.time_sec)
        planet.draw(enc, W: W, H: H, beat: beat)

        // MARK: interface
        var ui: [UIVert] = []
        let u = H / 900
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
            if bv.phase == PG_PHASE_PLAY && bv.serve_ms > 0 {
                let beatMs = max(1, (Int(PG_SERVE_HOLD_MS) + 2) / 3)
                let n = max(1, (Int(bv.serve_ms) + beatMs - 1) / beatMs)
                textC(&ui, W * 0.5, H * 0.46, 72 * u, "\(cstr(pg_ui(Int32(PG_UI_SERVE))))  \(n)", white, .title)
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
        if let c = sc0, !introOn { for sec in activeSections { sec.drawUI(&ui, c) } }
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
            if let (l1, l2) = planet.label() {
                let a = min(1, (planet.planetAlpha - 0.6) / 0.3)
                frame(&ui, W * 0.5 - 300 * u, H - 150 * u, 600 * u, 96 * u, SIMD4<Float>(0.02, 0.04, 0.10, 0.78 * a), SIMD4<Float>(accent, a), 2.5 * u)
                textC(&ui, W * 0.5, H - 132 * u, 34 * u, l1, SIMD4<Float>(1, 1, 1, a))
                textC(&ui, W * 0.5, H - 88 * u, 22 * u, l2, SIMD4<Float>(0.75, 0.85, 1, a))
            }
        }
        var uiTop: [UIVert] = []
        drawQuitConfirm(&ui, &uiTop, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)

        if !ui.isEmpty {
            let n = min(ui.count, uiCap)
            ui.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    uiVerts.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
                }
            }
            var screen = SIMD2<Float>(W, H)
            enc.setRenderPipelineState(uiPipeline)
            enc.setDepthStencilState(depthOff)
            enc.setVertexBuffer(uiVerts, offset: 0, index: 0)
            enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
            enc.setFragmentTexture(atlas.texture, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
        }
        if quit.open {
            /* Pongiste 3D au-dessus du voile (profondeur effacée pour lui : il est devant tout). */
            enc.setCullMode(.none)
            if let dr = depthResetPipeline, let aw = depthAlwaysWrite {
                enc.setRenderPipelineState(dr)
                enc.setDepthStencilState(aw)
                enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            enc.setRenderPipelineState(litPipeline)
            enc.setDepthStencilState(depth)
            drawRange(ranges[5], cube, cubeCount)
            drawRange(ranges[6], sphere, sphereCount)
            enc.setRenderPipelineState(glowPipeline)
            enc.setDepthStencilState(depthRead)
            drawRange(ranges[7], sphere, sphereCount)
            let off = min(ui.count, uiCap)
            let n2 = min(uiTop.count, uiCap - off)
            if n2 > 0 {
                uiTop.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        (uiVerts.contents() + off * MemoryLayout<UIVert>.stride).copyMemory(from: base, byteCount: n2 * MemoryLayout<UIVert>.stride)
                    }
                }
                var screen = SIMD2<Float>(W, H)
                enc.setRenderPipelineState(uiPipeline)
                enc.setDepthStencilState(depthOff)
                enc.setVertexBuffer(uiVerts, offset: off * MemoryLayout<UIVert>.stride, index: 0)
                enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
                enc.setFragmentTexture(atlas.texture, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n2)
            }
        }

        enc.endEncoding()
        cmd.present(drawable)
        cmd.commit()
    }

    private func drawMenu(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, bv: PgView, W: Float, H: Float, u: Float,
                          accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float, panelFill: SIMD4<Float>) {
        if pg_menu_page(game) == Int32(PG_PAGE_ARENA) {
            drawArenaPick(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
            return
        }
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let soft = SIMD4<Float>(0.88, 0.90, 0.96, 1)
        let dimText = SIMD4<Float>(0.66, 0.70, 0.80, 1)
        glowTitle(&ui, W * 0.5, 46 * u, 118 * u, cstr(pg_ui(Int32(PG_UI_TITLE))).uppercased(), accent, accent2, beat)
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
        } else if page == Int(PG_PAGE_MAIN) {
            navHint(&ui, W: W, H: H, u: u, "↑↓ Choisir · Entrée OK · Échap Quitter")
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

    static func begin(_ cmd: MTLCommandBuffer) {
        semaphore.wait()
        slot = (slot + 1) % count
        cmd.addCompletedHandler { _ in semaphore.signal() }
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
