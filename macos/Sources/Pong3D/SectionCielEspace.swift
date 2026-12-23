import CPong3D
import Foundation
import Metal
import MetalKit
import simd

// Section A5 — ciel et fond Espace ×2 (Pong 3D alpha 1.0, 30 nov. 2026).
// Remplace 04-etoiles : plus de couches d’étoiles (parallaxe), nébuleuses fBm,
// planète proche au style du globe PlanetTravel (NASA + repli procédural).
// Une passe plein écran, zéro instance. Nuanceurs compilés dans setup().

private struct CielFrame {
    var invViewProj: float4x4
    var cam: SIMD4<Float>
    var params: SIMD4<Float>    // x temps, y pulsation, z monde, w intensité
    var screen: SIMD4<Float>
    var accent: SIMD4<Float>
    var accent2: SIMD4<Float>
    var planet: SIMD4<Float>    // xyz centre monde, w rayon
    var sun: SIMD4<Float>       // xyz, w réservé
}

private let cielSrc = """
#include <metal_stdlib>
using namespace metal;

const int CIEL_HARD = 0;

static float3 cielLin(float3 c) {
    if (CIEL_HARD > 0) return pow(max(c, float3(0.0)), float3(2.2));
    return c;
}

struct CielFrame {
    float4x4 invViewProj;
    float4 cam;
    float4 params;
    float4 screen;
    float4 accent;
    float4 accent2;
    float4 planet;
    float4 sun;
};
struct CielVOut { float4 pos [[position]]; float2 uv; };

vertex CielVOut cielVS(uint id [[vertex_id]]) {
    float2 p = float2(float((id << 1) & 2), float(id & 2));
    CielVOut o;
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 1.0, 1.0);
    o.uv = float2(p.x, 1.0 - p.y);
    return o;
}

static float cielHash11(float n) {
    return fract(sin(n) * 43758.5453123);
}
static float3 cielHash33(float3 p) {
    p = fract(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
static float cielValueNoise(float3 x) {
    float3 i = floor(x);
    float3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    float n = i.x + i.y * 157.0 + i.z * 113.0;
    float a = mix(mix(cielHash11(n + 0.0), cielHash11(n + 1.0), f.x),
                  mix(cielHash11(n + 157.0), cielHash11(n + 158.0), f.x), f.y);
    float b = mix(mix(cielHash11(n + 113.0), cielHash11(n + 114.0), f.x),
                  mix(cielHash11(n + 270.0), cielHash11(n + 271.0), f.x), f.y);
    return mix(a, b, f.z);
}
static float cielFbm(float3 p) {
    float a = 0.0;
    float w = 0.5;
    for (int k = 0; k < 4; k++) {
        a += w * cielValueNoise(p);
        p *= 2.07;
        w *= 0.52;
    }
    return a;
}
static float cielH31(float3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}
static float cielN3(float3 x) {
    float3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(cielH31(i), cielH31(i + float3(1,0,0)), f.x), mix(cielH31(i + float3(0,1,0)), cielH31(i + float3(1,1,0)), f.x), f.y),
               mix(mix(cielH31(i + float3(0,0,1)), cielH31(i + float3(1,0,1)), f.x), mix(cielH31(i + float3(0,1,1)), cielH31(i + float3(1,1,1)), f.x), f.y), f.z);
}

static float3 cielTemp(float t) {
    float3 c1 = cielLin(float3(1.00, 0.50, 0.22));
    float3 c2 = cielLin(float3(1.00, 0.84, 0.52));
    float3 c3 = cielLin(float3(0.96, 0.97, 1.00));
    float3 c4 = cielLin(float3(0.55, 0.70, 1.00));
    if (t < 0.20) return mix(c1, c2, t / 0.20);
    if (t < 0.52) return mix(c2, c3, (t - 0.20) / 0.32);
    return mix(c3, c4, saturate((t - 0.52) / 0.48));
}

static void cielCube(float3 d, thread float2 &st, thread float &face) {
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

/* Disques gaussiens, voisinage 3×3 (pas de pixels carrés). */
static float3 cielLayer(float3 dir, float cells, float thresh, float t, float beat, int spikes) {
    float2 st;
    float face;
    cielCube(dir, st, face);
    float2 uv = st * 0.5 + 0.5;
    float2 g = uv * cells;
    float2 cid = floor(g);
    float2 fp = fract(g) - 0.5;
    float3 acc = float3(0.0);
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            float2 c = cid + float2(i, j);
            float3 h = cielHash33(float3(c, face + 19.0));
            if (h.x < thresh) continue;
            float2 off = (h.yz - 0.5) * 0.82;
            float2 gp = cid + fp + 0.5;
            float2 sp = c + 0.5 + off;
            float2 d2 = gp - sp;
            float dist = length(d2);
            float bright = (h.x - thresh) / max(1.0 - thresh, 1e-4);
            float sig = 0.024 + 0.060 * h.y * h.y + 0.040 * bright;
            float core = exp(-dist * dist / (2.0 * sig * sig));
            float halo = exp(-dist * dist / (2.0 * (sig * 3.6) * (sig * 3.6))) * 0.20;
            float tw = 0.62 + 0.38 * sin(t * (0.7 + h.z * 4.8) + h.x * 41.0);
            tw = mix(tw, 1.0, 0.15 * beat);
            float3 col = cielTemp(fract(h.z * 1.37 + h.y * 0.21));
            float mag = (0.26 + 0.95 * bright) * tw;
            acc += col * (core + halo) * mag;
            if (spikes != 0 && bright > 0.72) {
                float sx = exp(-abs(d2.x) / (0.012 + 0.01 * sig)) * exp(-d2.y * d2.y / (0.10 * sig + 0.008));
                float sy = exp(-abs(d2.y) / (0.012 + 0.01 * sig)) * exp(-d2.x * d2.x / (0.10 * sig + 0.008));
                acc += col * (sx + sy) * 0.16 * tw * (bright - 0.72);
            }
        }
    }
    return acc;
}

static float3 cielSpin(float3 dir, float ang) {
    float ca = cos(ang), sa = sin(ang);
    return float3(ca * dir.x + sa * dir.z, dir.y, -sa * dir.x + ca * dir.z);
}

static float2 cielEqui(float3 n) {
    return float2(atan2(-n.z, n.x) / 6.2831853 + 0.5, 0.5 - asin(clamp(n.y, -1.0, 1.0)) / 3.1415927);
}

fragment float4 cielPS(CielVOut i [[stage_in]], constant CielFrame &u [[buffer(0)]],
                       texture2d<float> terre [[texture(0)]],
                       texture2d<float> nuits [[texture(1)]],
                       sampler sm [[sampler(0)]]) {
    float t = u.params.x;
    float beat = u.params.y;
    int world = int(u.params.z + 0.5);
    float strength = u.params.w;
    bool espace = (world == 1);
    float2 uv = i.uv;
    float2 ndc = float2(uv.x * 2.0 - 1.0, uv.y * 2.0 - 1.0);
    float4 worldH = u.invViewProj * float4(ndc, 1.0, 1.0);
    float3 worldP = worldH.xyz / max(worldH.w, 1e-6);
    float3 dir0 = normalize(worldP - u.cam.xyz);

    /* Trois profondeurs : rotation sidérale différente + léger décalage caméra. */
    float3 dirFar = cielSpin(dir0, t * 0.0020);
    float3 dirMid = cielSpin(dir0, t * 0.0035);
    float3 dirNear = cielSpin(normalize(dir0 + u.cam.xyz * 0.0018), t * 0.0055);

    float3 galN = normalize(float3(0.22, 0.56, 0.80));
    float lat = dot(dirMid, galN);
    float band = exp(-(lat * lat) / (2.0 * 0.13 * 0.13));
    float3 gp = dirMid * 3.4;
    float n1 = cielFbm(gp + float3(8.1, 2.4, 15.7));
    float n2 = cielFbm(gp * 2.6 + float3(19.0, 4.2, 7.3));
    float n3 = cielFbm(gp * 6.1 + float3(3.3, 21.0, 9.8));
    float clouds = saturate(n1 * 0.55 + n2 * 0.30 + n3 * 0.15);
    float lanes = smoothstep(0.28, 0.78, clouds);
    /* Voie lactée, fond, nébuleuses, accents et étoiles : affichage.
       Hard as Fuck linéarise chaque teinte une fois. Léger et Moyen gardent le sRGB. */
    float3 acc1 = cielLin(u.accent.rgb);
    float3 acc2 = cielLin(u.accent2.rgb);
    float3 milky = mix(cielLin(float3(0.40, 0.48, 0.78)), cielLin(float3(1.00, 0.86, 0.68)), n2);
    milky = mix(milky, cielLin(float3(0.72, 0.42, 0.88)), saturate(n1 - 0.45));
    milky = mix(milky, acc1, 0.12);
    float dust = band * lanes;

    float3 col = float3(0.0);
    if (espace) col = cielLin(float3(0.004, 0.008, 0.022));

    /* Nébuleuses colorées (domain warping), monde Espace seulement. */
    if (espace) {
        float3 w1 = float3(cielFbm(dirMid * 2.1 + 3.7), cielFbm(dirMid * 2.1 + 17.2), cielFbm(dirMid * 2.1 + 9.4));
        float nebA = cielFbm(dirMid * 3.2 + w1 * 0.85 + float3(t * 0.008, 0.0, t * 0.005));
        float nebB = cielFbm(dirMid * 4.8 - w1 * 0.55 + float3(11.0, t * 0.006, 4.0));
        float3 cA = mix(acc1, cielLin(float3(0.35, 0.20, 0.85)), saturate(nebA));
        float3 cB = mix(acc2, cielLin(float3(0.90, 0.35, 0.55)), saturate(nebB));
        col += cA * smoothstep(0.42, 0.82, nebA) * 0.22;
        col += cB * smoothstep(0.50, 0.88, nebB) * 0.14;
        col += mix(acc1, acc2, n2) * saturate(n1 - 0.50) * 0.06;
    } else {
        col += mix(acc1, acc2, n2) * saturate(n1 - 0.55) * 0.05;
    }

    col += milky * dust * (espace ? 0.28 : 0.22) * (0.90 + 0.10 * beat);

    /* 6 couches (04 en avait 4) : lointain dense, milieu, proche brillant, surdensité galactique. */
    col += cielLayer(dirFar,  220.0, 0.875, t, beat, 0) * 0.42;
    col += cielLayer(dirFar,   80.0, 0.930, t, beat, 0) * 0.70;
    col += cielLayer(dirMid,  130.0, 0.845, t, beat, 0) * 0.58;
    col += cielLayer(dirMid,   48.0, 0.915, t, beat, 0) * 0.95;
    col += cielLayer(dirNear,  20.0, 0.952, t, beat, 1) * 1.30;
    col += cielLayer(dirMid,  170.0, 0.800, t, beat, 0) * dust * 0.70;

    float horiz = smoothstep(-0.08, 0.14, dir0.y);
    col *= horiz;

    /* Planète proche : même idiom que PlanetTravel (équirect, terminateur, atmosphère). */
    if (espace) {
        float3 ro = u.cam.xyz;
        float3 rd = dir0;
        float3 pc = u.planet.xyz;
        float pr = max(u.planet.w, 0.01);
        float3 oc = ro - pc;
        float b = dot(oc, rd);
        float c = dot(oc, oc) - pr * pr;
        float disc = b * b - c;
        float closest = length(oc - rd * b) / pr;
        float ang = t * 0.035;
        float ca = cos(ang), sa = sin(ang);
        if (disc > 0.0 && -b - sqrt(disc) > 0.0) {
            float th = -b - sqrt(disc);
            float3 p = ro + rd * th;
            float3 n = normalize(p - pc);
            float3 ns = float3(ca * n.x + sa * n.z, n.y, -sa * n.x + ca * n.z);
            float3 alb;
            if (!is_null_texture(terre)) {
                alb = terre.sample(sm, cielEqui(ns)).rgb;
            } else {
                float land = smoothstep(0.52, 0.56, cielFbm(ns * 2.2));
                alb = mix(float3(0.02, 0.10, 0.28), mix(float3(0.18, 0.35, 0.12), float3(0.55, 0.48, 0.32), cielFbm(ns * 9.0)), land);
            }
            /* JPEG terre et constantes planète : affichage. L'océan se lit
               encore sur l'échantillon d'affichage. Hard as Fuck linéarise
               ensuite une fois. Léger et Moyen gardent le sRGB. */
            float ocean = smoothstep(0.02, 0.10, alb.b - max(alb.r, alb.g));
            alb = cielLin(alb);
            float3 sun = normalize(u.sun.xyz);
            float dif = max(dot(n, sun), 0.0);
            float3 h = normalize(sun - rd);
            float spec = pow(max(dot(n, h), 0.0), 60.0) * ocean * 0.6;
            float3 lit = alb * (0.10 + 1.05 * dif) + spec * cielLin(float3(1.0, 0.95, 0.85));
            float night = smoothstep(0.05, -0.15, dot(n, sun));
            if (!is_null_texture(nuits)) {
                float3 city = cielLin(nuits.sample(sm, cielEqui(ns)).rgb);
                lit += city * cielLin(float3(1.0, 0.82, 0.55)) * night * 1.6;
            } else {
                float city = step(0.86, cielN3(ns * 160.0)) * (1.0 - ocean) * night;
                lit += city * cielLin(float3(1.0, 0.75, 0.4)) * 0.6;
            }
            /* Nuages procéduraux (même style que le globe de transition). */
            float cl = smoothstep(0.55, 0.85, cielFbm(ns * 5.0 + float3(t * 0.012, 0.0, t * 0.008)));
            lit = mix(lit, float3(1.0) * (0.15 + 0.95 * dif), cl * 0.75);
            float fr = pow(1.0 - max(dot(n, -rd), 0.0), 3.0);
            lit += cielLin(float3(0.30, 0.55, 1.0)) * fr * (0.35 + 0.9 * max(dot(n, sun) + 0.3, 0.0));
            col = mix(col, lit, horiz);
        }
        if (closest > 1.0 && dot(-oc, rd) > 0.0) {
            float g = exp(-(closest - 1.0) * 22.0);
            col += cielLin(float3(0.25, 0.50, 1.0)) * g * 0.9 * horiz;
        }
    }

    col *= strength;
    col = col / (1.0 + col * 0.35);
    if (espace) return float4(col, 1.0);
    return float4(col, 0.0);
}
"""

final class SectionCielEspace: PongSection {
    var id: String { "A5-ciel-espace" }
    /// Coupe appendStars. Hors Espace, bgPS est le ciel : la passe additive A5 n'est plus dessinée.
    /// En Espace, la passe opaque remplace bgPS (le renderer saute bgPS).
    var replaces: Set<String> { ["stars"] }

    private var pipeOpaque: MTLRenderPipelineState?
    private var pipeAdd: MTLRenderPipelineState?
    private var frameRing: RingBuffer?
    private var frameBuf: MTLBuffer? { frameRing?.current }
    private var sampler: MTLSamplerState?
    private var terre: MTLTexture?
    private var nuits: MTLTexture?

    func setup(_ k: SectionKit) -> Bool {
        let lib: MTLLibrary
        do {
            let hard = GfxProfile.current.level == Int(PG_GFX_HARD) ? 1 : 0
            let src = cielSrc.replacingOccurrences(of: "const int CIEL_HARD = 0;",
                                                   with: "const int CIEL_HARD = \(hard);")
            lib = try MetalPack.library(device: k.device, source: src, needs: ["cielVS", "cielPS"], options: KrackheadM5Ceiling.compileOptions())
        } catch {
            fputs("Section A5-ciel-espace : nuanceurs : \(error)\n", stderr)
            return false
        }
        guard let vs = lib.makeFunction(name: "cielVS"),
              let ps = lib.makeFunction(name: "cielPS") else {
            fputs("Section A5-ciel-espace : fonctions Metal introuvables\n", stderr)
            return false
        }

        func makePipe(opaque: Bool) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = vs
            d.fragmentFunction = ps
            d.colorAttachments[0].pixelFormat = k.colorFormat
            d.depthAttachmentPixelFormat = k.depthFormat
            d.rasterSampleCount = k.sampleCount
            if opaque {
                d.colorAttachments[0].isBlendingEnabled = false
            } else {
                d.colorAttachments[0].isBlendingEnabled = true
                d.colorAttachments[0].sourceRGBBlendFactor = .one
                d.colorAttachments[0].destinationRGBBlendFactor = .one
                d.colorAttachments[0].sourceAlphaBlendFactor = .zero
                d.colorAttachments[0].destinationAlphaBlendFactor = .one
                d.colorAttachments[0].rgbBlendOperation = .add
                d.colorAttachments[0].alphaBlendOperation = .add
            }
            do {
                return try k.device.makeRenderPipelineState(descriptor: d)
            } catch {
                fputs("Section A5-ciel-espace : pipeline : \(error)\n", stderr)
                return nil
            }
        }
        guard let o = makePipe(opaque: true), let a = makePipe(opaque: false) else { return false }
        pipeOpaque = o
        pipeAdd = a

        guard let buf = RingBuffer(device: k.device, length: MemoryLayout<CielFrame>.stride, label: "ciel") else {
            fputs("Section A5-ciel-espace : tampon d'image refusé\n", stderr)
            return false
        }
        frameRing = buf

        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear
        sd.magFilter = .linear
        sd.mipFilter = .linear
        sd.sAddressMode = .repeat
        sd.tAddressMode = .clampToEdge
        sd.maxAnisotropy = GfxProfile.current.anisotropy
        sampler = k.device.makeSamplerState(descriptor: sd)

        loadTextures(device: k.device)
        let tOk = terre != nil ? "oui" : "non (repli procédural)"
        let nOk = nuits != nil ? "oui" : "non (repli procédural)"
        fputs("Section A5-ciel-espace branchée (terre=\(tOk), lumières=\(nOk))\n", stderr)
        return true
    }

    func coversSkyOpaque(_ c: SectionContext) -> Bool {
        c.world == 1 && pipeOpaque != nil && frameBuf != nil && sampler != nil
    }

    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        /* Hors Espace, cielPS additif coûte un plein écran par-dessus bgPS pour un voile d'étoiles. */
        guard c.world == 1, let frameBuf, let sampler, let pipe = pipeOpaque else { return }

        let fdir = simd_normalize(c.target - c.eye)
        var right = simd_cross(fdir, SIMD3<Float>(0, 1, 0))
        if simd_length(right) < 1e-4 { right = SIMD3<Float>(1, 0, 0) }
        right = simd_normalize(right)
        let up = simd_cross(right, fdir)
        let planetC = c.eye + fdir * Float(48) + right * Float(20) + up * Float(9)
        let sun = simd_normalize(right * Float(-0.55) + up * Float(0.35) + fdir * Float(0.25))

        var f = CielFrame(
            invViewProj: c.viewProj.inverse,
            cam: SIMD4<Float>(c.eye, 1),
            params: SIMD4<Float>(c.time, c.beat, Float(c.world), cielForce(c.world)),
            screen: SIMD4<Float>(c.screen.x, c.screen.y, c.screen.x / max(c.screen.y, 1), 0),
            accent: SIMD4<Float>(c.accent, 1),
            accent2: SIMD4<Float>(c.accent2, 1),
            planet: SIMD4<Float>(planetC, 13),
            sun: SIMD4<Float>(sun, 0)
        )
        frameBuf.contents().copyMemory(from: &f, byteCount: MemoryLayout<CielFrame>.stride)
        enc.setRenderPipelineState(pipe)
        enc.setFragmentBuffer(frameBuf, offset: 0, index: 0)
        enc.setFragmentTexture(terre, index: 0)
        enc.setFragmentTexture(nuits, index: 1)
        enc.setFragmentSamplerState(sampler, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    }

    private func cielForce(_ world: Int) -> Float {
        switch world {
        case 1: return 1.00
        case 2: return 0.38
        case 3: return 0.52
        case 4: return 0.48
        default: return 0.68
        }
    }

    /// Cherche les textures du livrable (puis, en lecture seule, celles déjà présentes au projet).
    /// TextureLibrary ne sert que les matériaux PBR de textures-cc0 ; ces cartes équirectangulaires
    /// sont chargées à part, avec le même MTKTextureLoader et un repli procédural.
    private func loadTextures(device: MTLDevice) {
        _ = device
        let fm = FileManager.default
        var roots: [URL] = []
        if let r = Bundle.main.resourceURL {
            roots.append(r.appendingPathComponent("A5-ciel-espace"))
            roots.append(r.appendingPathComponent("planete"))
        }
        for d in AppPaths.assetDirs("planete") { roots.append(URL(fileURLWithPath: d)) }
        #if DEBUG
        roots.append(URL(fileURLWithPath: NSHomeDirectory() + "/Pong3D/contrib/alpha-1.0/A5-ciel-espace-x2/textures"))
        roots.append(URL(fileURLWithPath: fm.currentDirectoryPath + "/contrib/alpha-1.0/A5-ciel-espace-x2/textures"))
        #endif

        func first(_ names: [String]) -> MTLTexture? {
            for root in roots {
                for n in names {
                    let u = root.appendingPathComponent(n)
                    guard fm.fileExists(atPath: u.path) else { continue }
                    if let t = TextureLibrary.file(u.path) { return t }
                }
            }
            return nil
        }
        /* Moyen / Hard as Fuck : Terre 3840 px d'abord ; Léger garde la 2048. */
        terre = first(GfxProfile.current.planetHiRes ? ["terre-3840.jpg", "terre-2048.jpg"] : ["terre-2048.jpg", "terre-3840.jpg"])
        nuits = first(["lumieres-nuit-2048.jpg"])
    }
}
