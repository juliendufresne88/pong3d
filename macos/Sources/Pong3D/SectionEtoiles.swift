import CPong3D
import Foundation
import Metal
import simd

// Section 4 — ciel étoilé procédural (Pong 3D, 30 nov. 2026).
// Une passe plein écran, zéro instance. Les nuanceurs sont une chaîne Swift
// compilée dans setup() avec device.makeLibrary(source:), conformément au contrat.

private struct EtoilesFrame {
    var invViewProj: float4x4
    var cam: SIMD4<Float>
    var params: SIMD4<Float>   // x temps, y pulsation, z monde, w intensité
    var screen: SIMD4<Float>
    var accent: SIMD4<Float>
    var accent2: SIMD4<Float>
}

private let etoilesSrc = """
#include <metal_stdlib>
using namespace metal;

const int ETOILES_HARD = 0;

static float3 etoilesLin(float3 c) {
    if (ETOILES_HARD > 0) return pow(max(c, float3(0.0)), float3(2.2));
    return c;
}

struct EtoilesFrame {
    float4x4 invViewProj;
    float4 cam;
    float4 params;
    float4 screen;
    float4 accent;
    float4 accent2;
};
struct EtoilesVOut { float4 pos [[position]]; float2 uv; };

vertex EtoilesVOut etoilesVS(uint id [[vertex_id]]) {
    float2 p = float2(float((id << 1) & 2), float(id & 2));
    EtoilesVOut o;
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 1.0, 1.0);
    o.uv = float2(p.x, 1.0 - p.y);
    return o;
}

static float etoilesHash11(float n) {
    return fract(sin(n) * 43758.5453123);
}
static float3 etoilesHash33(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
static float etoilesValueNoise(float3 x) {
    float3 i = floor(x);
    float3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    float n = i.x + i.y * 157.0 + i.z * 113.0;
    float a = mix(mix(etoilesHash11(n + 0.0), etoilesHash11(n + 1.0), f.x),
                  mix(etoilesHash11(n + 157.0), etoilesHash11(n + 158.0), f.x), f.y);
    float b = mix(mix(etoilesHash11(n + 113.0), etoilesHash11(n + 114.0), f.x),
                  mix(etoilesHash11(n + 270.0), etoilesHash11(n + 271.0), f.x), f.y);
    return mix(a, b, f.z);
}
static float etoilesFbm(float3 p) {
    float a = 0.0;
    float w = 0.5;
    for (int k = 0; k < 5; k++) {
        a += w * etoilesValueNoise(p);
        p *= 2.07;
        w *= 0.52;
    }
    return a;
}

/* Température de couleur : orangé → jaune → blanc → bleu. */
static float3 etoilesTemp(float t) {
    float3 c1 = etoilesLin(float3(1.00, 0.50, 0.22));
    float3 c2 = etoilesLin(float3(1.00, 0.84, 0.52));
    float3 c3 = etoilesLin(float3(0.96, 0.97, 1.00));
    float3 c4 = etoilesLin(float3(0.55, 0.70, 1.00));
    if (t < 0.20) return mix(c1, c2, t / 0.20);
    if (t < 0.52) return mix(c2, c3, (t - 0.20) / 0.32);
    return mix(c3, c4, saturate((t - 0.52) / 0.48));
}

/* Coordonnées cubemap stables (densité uniforme sur la sphère). */
static void etoilesCube(float3 d, thread float2 &st, thread float &face) {
    float3 a = abs(d);
    if (a.z >= a.x && a.z >= a.y) {
        st = d.xy / max(a.z, 1e-6);
        face = d.z >= 0.0 ? 0.0 : 1.0;
    } else if (a.x >= a.y) {
        st = d.yz / max(a.x, 1e-6);
        face = d.x >= 0.0 ? 2.0 : 3.0;
    } else {
        st = d.xz / max(a.y, 1e-6);
        face = d.y >= 0.0 ? 4.0 : 5.0;
    }
}

/* Une couche d'étoiles : disques gaussiens (pas de pixels carrés). */
static float3 etoilesLayer(float3 dir, float cells, float thresh, float t, float beat, int spikes) {
    float2 st;
    float face;
    etoilesCube(dir, st, face);
    float2 uv = st * 0.5 + 0.5;
    float2 g = uv * cells;
    float2 cid = floor(g);
    float2 fp = fract(g) - 0.5;
    float3 acc = float3(0.0);
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            float2 c = cid + float2(i, j);
            float3 h = etoilesHash33(float3(c, face + 19.0));
            if (h.x < thresh) continue;
            float2 off = (h.yz - 0.5) * 0.82;
            float2 gp = cid + fp + 0.5;
            float2 sp = c + 0.5 + off;
            float2 d2 = gp - sp;
            float dist = length(d2);
            float bright = (h.x - thresh) / max(1.0 - thresh, 1e-4);
            float sig = 0.028 + 0.070 * h.y * h.y + 0.045 * bright;
            float core = exp(-dist * dist / (2.0 * sig * sig));
            float halo = exp(-dist * dist / (2.0 * (sig * 3.8) * (sig * 3.8))) * 0.22;
            float tw = 0.62 + 0.38 * sin(t * (0.7 + h.z * 4.8) + h.x * 41.0);
            tw = mix(tw, 1.0, 0.15 * beat);
            float3 col = etoilesTemp(fract(h.z * 1.37 + h.y * 0.21));
            float mag = (0.28 + 0.95 * bright) * tw;
            acc += col * (core + halo) * mag;
            if (spikes != 0 && bright > 0.72) {
                float sx = exp(-abs(d2.x) / (0.012 + 0.01 * sig)) * exp(-d2.y * d2.y / (0.10 * sig + 0.008));
                float sy = exp(-abs(d2.y) / (0.012 + 0.01 * sig)) * exp(-d2.x * d2.x / (0.10 * sig + 0.008));
                acc += col * (sx + sy) * 0.18 * tw * (bright - 0.72);
            }
        }
    }
    return acc;
}

fragment float4 etoilesPS(EtoilesVOut i [[stage_in]], constant EtoilesFrame &u [[buffer(0)]]) {
    float t = u.params.x;
    float beat = u.params.y;
    float strength = u.params.w;
    float2 uv = i.uv;
    float2 ndc = float2(uv.x * 2.0 - 1.0, uv.y * 2.0 - 1.0);
    float4 worldH = u.invViewProj * float4(ndc, 1.0, 1.0);
    float3 world = worldH.xyz / max(worldH.w, 1e-6);
    float3 dir = normalize(world - u.cam.xyz);

    /* Lente rotation sidérale, ciel ancré dans le monde. */
    float ang = t * 0.0035;
    float ca = cos(ang), sa = sin(ang);
    dir = float3(ca * dir.x + sa * dir.z, dir.y, -sa * dir.x + ca * dir.z);

    /* Voie lactée : plan galactique incliné, nuages et poussière. */
    float3 galN = normalize(float3(0.22, 0.56, 0.80));
    float lat = dot(dir, galN);
    float band = exp(-(lat * lat) / (2.0 * 0.13 * 0.13));
    float3 gp = dir * 3.4;
    float n1 = etoilesFbm(gp + float3(8.1, 2.4, 15.7));
    float n2 = etoilesFbm(gp * 2.6 + float3(19.0, 4.2, 7.3));
    float n3 = etoilesFbm(gp * 6.1 + float3(3.3, 21.0, 9.8));
    float clouds = saturate(n1 * 0.55 + n2 * 0.30 + n3 * 0.15);
    float lanes = smoothstep(0.28, 0.78, clouds);
    /* Voie lactée, accents et étoiles : affichage. Hard as Fuck linéarise
       chaque teinte une fois. Léger et Moyen gardent le sRGB. */
    float3 acc1 = etoilesLin(u.accent.rgb);
    float3 acc2 = etoilesLin(u.accent2.rgb);
    float3 milky = mix(etoilesLin(float3(0.40, 0.48, 0.78)), etoilesLin(float3(1.00, 0.86, 0.68)), n2);
    milky = mix(milky, etoilesLin(float3(0.72, 0.42, 0.88)), saturate(n1 - 0.45));
    milky = mix(milky, acc1, 0.12);
    float dust = band * lanes;
    float3 col = milky * dust * 0.22 * (0.90 + 0.10 * beat);

    /* Poussière / nuages diffus hors de la bande, très discrets. */
    col += mix(acc1, acc2, n2) * saturate(n1 - 0.55) * 0.05;

    /* Trois couches : dense et minuscule, moyenne, rares et brillantes. */
    col += etoilesLayer(dir, 110.0, 0.84, t, beat, 0) * 0.55;
    col += etoilesLayer(dir,  48.0, 0.915, t, beat, 0) * 0.95;
    col += etoilesLayer(dir,  18.0, 0.957, t, beat, 1) * 1.35;

    /* Surdensité d'étoiles le long de la voie lactée. */
    col += etoilesLayer(dir, 150.0, 0.80, t, beat, 0) * dust * 0.70;

    /* Fondu sous l'horizon (le décor opaque recouvre déjà le bas). */
    float horiz = smoothstep(-0.08, 0.14, dir.y);
    col *= horiz;

    col *= strength;
    col = col / (1.0 + col * 0.35);
    return float4(col, 0.0);
}
"""

final class SectionEtoiles: PongSection {
    var id: String { "04-etoiles" }
    /// Coupe les 3 200 instances aplaties d'appendStars. Le fond thématique (bgPS) reste.
    var replaces: Set<String> { ["stars"] }

    private var pipeline: MTLRenderPipelineState?
    private var frameRing: RingBuffer?
    private var frameBuf: MTLBuffer? { frameRing?.current }

    func setup(_ k: SectionKit) -> Bool {
        let lib: MTLLibrary
        do {
            let hard = GfxProfile.current.level == Int(PG_GFX_HARD) ? 1 : 0
            let src = etoilesSrc.replacingOccurrences(of: "const int ETOILES_HARD = 0;",
                                                      with: "const int ETOILES_HARD = \(hard);")
            lib = try MetalPack.library(device: k.device, source: src, needs: ["etoilesVS", "etoilesPS"], options: KrackheadM5Ceiling.compileOptions())
        } catch {
            fputs("Section 04-etoiles : nuanceurs : \(error)\n", stderr)
            return false
        }
        guard let vs = lib.makeFunction(name: "etoilesVS"),
              let ps = lib.makeFunction(name: "etoilesPS") else {
            fputs("Section 04-etoiles : fonctions Metal introuvables\n", stderr)
            return false
        }
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = vs
        d.fragmentFunction = ps
        d.colorAttachments[0].pixelFormat = k.colorFormat
        d.depthAttachmentPixelFormat = k.depthFormat
        d.rasterSampleCount = k.sampleCount
        d.colorAttachments[0].isBlendingEnabled = true
        d.colorAttachments[0].sourceRGBBlendFactor = .one
        d.colorAttachments[0].destinationRGBBlendFactor = .one
        d.colorAttachments[0].sourceAlphaBlendFactor = .zero
        d.colorAttachments[0].destinationAlphaBlendFactor = .one
        d.colorAttachments[0].rgbBlendOperation = .add
        d.colorAttachments[0].alphaBlendOperation = .add
        do {
            pipeline = try k.device.makeRenderPipelineState(descriptor: d)
        } catch {
            fputs("Section 04-etoiles : pipeline : \(error)\n", stderr)
            return false
        }
        guard let buf = RingBuffer(device: k.device, length: MemoryLayout<EtoilesFrame>.stride, label: "etoiles") else {
            fputs("Section 04-etoiles : tampon d'image refusé\n", stderr)
            return false
        }
        frameRing = buf
        return true
    }

    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard let pipeline, let frameBuf else { return }
        var f = EtoilesFrame(
            invViewProj: c.viewProj.inverse,
            cam: SIMD4<Float>(c.eye, 1),
            params: SIMD4<Float>(c.time, c.beat, Float(c.world), etoilesForce(c.world)),
            screen: SIMD4<Float>(c.screen.x, c.screen.y, c.screen.x / max(c.screen.y, 1), 0),
            accent: SIMD4<Float>(c.accent, 1),
            accent2: SIMD4<Float>(c.accent2, 1)
        )
        frameBuf.contents().copyMemory(from: &f, byteCount: MemoryLayout<EtoilesFrame>.stride)
        enc.setRenderPipelineState(pipeline)
        enc.setVertexBuffer(frameBuf, offset: 0, index: 0)
        enc.setFragmentBuffer(frameBuf, offset: 0, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    }

    /// L'espace a le ciel le plus riche ; les autres thèmes le gardent en fond, plus doux.
    private func etoilesForce(_ world: Int) -> Float {
        switch world {
        case 1: return 1.00   // PG_WORLD_ESPACE
        case 2: return 0.38   // PG_WORLD_PLAGE
        case 3: return 0.52   // PG_WORLD_RETRO
        case 4: return 0.48   // PG_WORLD_DISCO
        default: return 0.68  // PG_WORLD_NEON
        }
    }
}
