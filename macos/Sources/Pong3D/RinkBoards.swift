import CPong3D
import Foundation
import Metal
import simd

// Bandes style aréna LNH autour de la table, et vitre / fibre de verre.
//
// Géométrie (face intérieure sur le plan de rebond x = ±demi-largeur) :
//   plinthe jaune, bandeau blanc cadré, bandeau publicitaire, rebord aluminium,
//   montants, puis panneaux de vitre épais jusqu'au plafond du terrain.
//   Les fonds de but sont derrière la ligne de but : la balle ne les traverse pas.
//
// Usure : une carte R8 1024×1024 tenue par le cœur (glass.c). Le nuanceur
// ne fait qu'une lecture UV. Le GPU n'a aucune passe d'accumulation : on ne
// copie que le rectangle sali, et seulement les frames où la balle a touché
// la vitre. Remise à zéro dans pg_match_start et au retour au menu.

private let rinkGlassSrc = """
#include <metal_stdlib>
using namespace metal;

struct RinkUniforms {
    float4x4 viewProj;
    float4 camera;
    float4 light;
    float4 params;
    float4 lightColor;
    float4 fog;
    float4 bgTop;
    float4 bgBottom;
    float4 accent;
    float4 accent2;
    float4 screen;
    float4x4 invViewProj;
    float4 cc0;
    float4 ballPos;
    float4 ballRgb;
    float4x4 lightViewProj;
};

static float rinkShadow(float3 world, constant RinkUniforms &u,
                        depth2d<float> map, sampler shadowSamp) {
    if (u.cc0.z < 0.5) return 1.0;
    float4 lp = u.lightViewProj * float4(world, 1.0);
    float3 p = lp.xyz / max(lp.w, 1e-5);
    float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z < 0.0 || p.z > 1.0) return 1.0;
    float d = map.sample(shadowSamp, uv);
    return (p.z - 0.0015 > d) ? 0.38 : 1.0;
}
constexpr sampler rinkEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));
static float2 rinkEquirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}
struct RinkIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
};
struct RinkInst {
    float4x4 model;
    float4 color;
    float4 extra; // u0, v0, u1, v1
};
struct RinkOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float2 uv;
    float face;
    float4 color;
};

vertex RinkOut rinkGlassVS(RinkIn in [[stage_in]],
                           constant RinkUniforms &u [[buffer(1)]],
                           const device RinkInst *inst [[buffer(2)]],
                           uint iid [[instance_id]]) {
    RinkInst it = inst[iid];
    RinkOut o;
    float4 w = it.model * float4(in.pos, 1.0);
    o.pos = u.viewProj * w;
    o.world = w.xyz;
    float3 n = (it.model * float4(in.nrm, 0.0)).xyz;
    float n2 = dot(n, n);
    o.nrm = n2 > 1e-8 ? n * rsqrt(n2) : float3(0.0, 1.0, 0.0);
    float sx = length(it.model[0].xyz);
    float sz = length(it.model[2].xyz);
    float along = (sx < sz) ? (in.pos.z + 0.5) : (in.pos.x + 0.5);
    float up = in.pos.y + 0.5;
    o.uv = float2(mix(it.extra.x, it.extra.z, along), mix(it.extra.y, it.extra.w, up));
    o.face = (sx < sz) ? abs(o.nrm.x) : abs(o.nrm.z);
    o.color = it.color;
    return o;
}

fragment float4 rinkGlassPS(RinkOut i [[stage_in]],
                            constant RinkUniforms &u [[buffer(1)]],
                            texture2d<float> wear [[texture(0)]],
                            texture2d<float> envMap [[texture(5)]],
                            depth2d<float> shadowMap [[texture(6)]],
                            sampler shadowSamp [[sampler(1)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float3 n = i.nrm;
    float3 v = u.camera.xyz - i.world;
    float v2 = dot(v, v);
    v = v2 > 1e-8 ? v * rsqrt(v2) : float3(0.0, 0.0, 1.0);
    float ndv = saturate(abs(dot(n, v)));
    float fres = 0.04 + 0.96 * pow(saturate(1.0 - ndv), 5.0);
    float thick = 0.016;
    float path = thick / max(ndv, 0.08);
    float absorb = exp(-2.4 * path);
    float3 glassTint = float3(0.50, 0.78, 0.70);
    float3 wearTint = float3(0.90, 0.94, 0.97);
    float3 edgeTint = float3(0.62, 0.86, 0.78);
    float3 instTint = i.color.rgb;
    /* Hard as Fuck (cc0.z) : ces teintes sont d'affichage. Une seule
       linéarisation avant le mix. Léger et Moyen gardent le sRGB. */
    if (u.cc0.z > 0.5) {
        glassTint = pow(max(glassTint, float3(0.0)), float3(2.2));
        wearTint = pow(max(wearTint, float3(0.0)), float3(2.2));
        edgeTint = pow(max(edgeTint, float3(0.0)), float3(2.2));
        instTint = pow(max(instTint, float3(0.0)), float3(2.2));
    }
    float3 glass = mix(glassTint, instTint, absorb);
    glass *= 0.94 + 0.06 * i.uv.y;
    float w = wear.sample(s, i.uv).r;
    float3 l = u.light.xyz;
    float l2 = dot(l, l);
    l = l2 > 1e-8 ? l * rsqrt(l2) : float3(0.0, 1.0, 0.0);
    float3 h = l + v;
    float h2 = dot(h, h);
    h = h2 > 1e-8 ? h * rsqrt(h2) : v;
    float spec = pow(saturate(dot(n, h)), 48.0);
    /* Fond et accents de reflet : affichage. Hard as Fuck linéarise une fois.
       Le verre et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = u.bgBottom.rgb, top = u.bgTop.rgb, acc = u.accent.rgb, acc2 = u.accent2.rgb;
    if (u.cc0.z > 0.5) {
        bot = pow(max(bot, float3(0.0)), float3(2.2));
        top = pow(max(top, float3(0.0)), float3(2.2));
        acc = pow(max(acc, float3(0.0)), float3(2.2));
        acc2 = pow(max(acc2, float3(0.0)), float3(2.2));
    }
    float3 sky = mix(bot, top, saturate(v.y * 0.35 + 0.55));
    float3 refl = mix(sky, acc, 0.20) + acc2 * 0.05;
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float3 r = reflect(-v, n);
        float lod = mix(0.06, 0.45, w) * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        refl = envMap.sample(rinkEnv, rinkEquirectUV(r), level(lod)).rgb;
    }
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = u.lightColor.rgb;
    if (u.cc0.z > 0.5) lc = pow(max(lc, float3(0.0)), float3(2.2));
    float3 col = glass * 0.10 + refl * fres + lc * spec * (0.55 - w * 0.25);
    col += wearTint * w * (0.28 + 0.72 * fres);
    float alpha = mix(0.05, 0.62, fres);
    alpha = max(alpha, w * 0.48);
    if (i.face < 0.65) {
        col = mix(col, edgeTint, 0.55);
        alpha = max(alpha, 0.58);
    }
    alpha = min(alpha, 0.84);
    if (u.ballRgb.w > 0.5) {
        float3 toL = u.ballPos.xyz - i.world;
        float d2 = max(dot(toL, toL), 0.05);
        float3 L = toL * rsqrt(d2);
        float3 H = L + v;
        float h2 = dot(H, H);
        H = h2 > 1e-8 ? H * rsqrt(h2) : v;
        float sp = pow(saturate(dot(n, H)), 110.0);
        col += u.ballRgb.rgb * sp * u.ballPos.w / (1.0 + d2 * 0.07) * 1.8;
    }
    float dist = length(u.camera.xyz - i.world);
    float fogA = saturate(1.0 - exp(-u.fog.w * max(dist - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    float3 fogC = u.fog.rgb;
    if (u.cc0.z > 0.5) fogC = pow(max(fogC, float3(0.0)), float3(2.2));
    col = mix(col, fogC, fogA * 0.35);
    col *= rinkShadow(i.world, u, shadowMap, shadowSamp);
    return float4(max(col, float3(0.0)), alpha);
}
"""

/// Boîtes de `pg_scene_boxes` remplacées par les bandes (murs latéraux et leurs rails).
enum RinkScene {
    static func hidesBox(_ index: Int) -> Bool {
        switch index {
        case 2, 3, 6, 7, 8, 9: return true
        default: return false
        }
    }
}

final class SectionRinkBoards: PongSection {
    let id = "rink-lnh"
    private var pipeline: MTLRenderPipelineState?
    private var depthRead: MTLDepthStencilState?
    private var wearTex: MTLTexture?
    private var panes: MTLBuffer?
    private var paneCount = 0
    private let paneCap = 48
    private var cube: MTLBuffer?
    private var cubeCount = 0
    private var uniforms: MTLBuffer?

    func setup(_ k: SectionKit) -> Bool {
        cube = k.cube
        cubeCount = k.cubeCount
        uniforms = k.uniforms
        let lib: MTLLibrary
        do {
            lib = try k.device.makeLibrary(source: rinkGlassSrc, options: KrackheadM5Ceiling.compileOptions())
        } catch {
            fputs("Bandes LNH : nuanceur \(error)\n", stderr)
            return false
        }
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24
        let desc = MTLRenderPipelineDescriptor()
        desc.vertexFunction = lib.makeFunction(name: "rinkGlassVS")
        desc.fragmentFunction = lib.makeFunction(name: "rinkGlassPS")
        desc.vertexDescriptor = vd
        desc.colorAttachments[0].pixelFormat = k.colorFormat
        desc.depthAttachmentPixelFormat = k.depthFormat
        desc.rasterSampleCount = k.sampleCount
        desc.colorAttachments[0].isBlendingEnabled = true
        desc.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
        desc.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
        desc.colorAttachments[0].sourceAlphaBlendFactor = .one
        desc.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
        let ds = MTLDepthStencilDescriptor()
        ds.depthCompareFunction = .less
        ds.isDepthWriteEnabled = false
        guard let pipe = try? k.device.makeRenderPipelineState(descriptor: desc),
              let depth = k.device.makeDepthStencilState(descriptor: ds),
              let buf = k.device.makeBuffer(length: paneCap * MemoryLayout<GPUInstance>.stride, options: .storageModeShared)
        else { return false }
        let side = Int(PG_GLASS_MAP)
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: side, height: side, mipmapped: false)
        td.usage = [.shaderRead]
        td.storageMode = .shared
        guard let tex = k.device.makeTexture(descriptor: td) else { return false }
        tex.label = "usure-vitre"
        let zeros = [UInt8](repeating: 0, count: side * side)
        tex.replace(region: MTLRegionMake2D(0, 0, side, side), mipmapLevel: 0, withBytes: zeros, bytesPerRow: side)
        pipeline = pipe
        depthRead = depth
        wearTex = tex
        panes = buf
        return true
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        var built: [GPUInstance] = []
        built.reserveCapacity(paneCap)
        RinkBuild(c).append(&b, panes: &built)
        paneCount = min(built.count, paneCap)
        if paneCount > 0, let buf = panes {
            built.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    buf.contents().copyMemory(from: base, byteCount: paneCount * MemoryLayout<GPUInstance>.stride)
                }
            }
        }
    }

    func castShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer) {
        guard paneCount > 0, let buf = panes, let cube else { return }
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(buf, offset: 0, index: 2)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: paneCount)
    }

    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        pullWear(c.game)
        guard paneCount > 0, let pipe = pipeline, let depth = depthRead, let buf = panes,
              let cube, let uniforms, let wearTex else { return }
        enc.setRenderPipelineState(pipe)
        enc.setDepthStencilState(depth)
        enc.setCullMode(.back)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(buf, offset: 0, index: 2)
        enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
        enc.setFragmentTexture(wearTex, index: 0)
        enc.setFragmentTexture(c.envMap ?? TextureLibrary.neutralEnv, index: 5)
        KrackheadShadowGapsLatest.bind(enc, map: c.shadowMap, sampler: c.shadowSampler)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: paneCount)
    }

    /// Copie le rectangle sali de la carte CPU. Rien à faire les frames sans impact.
    private func pullWear(_ game: UnsafeMutablePointer<PgGame>) {
        guard let tex = wearTex, pg_glass_wear_dirty(game) != 0, let map = pg_glass_wear_map(game) else { return }
        var x: Int32 = 0, y: Int32 = 0, w: Int32 = 0, h: Int32 = 0
        pg_glass_wear_dirty_rect(game, &x, &y, &w, &h)
        if w <= 0 || h <= 0 {
            pg_glass_wear_clear_dirty(game)
            return
        }
        let stride = Int(PG_GLASS_MAP)
        let src = map.advanced(by: Int(y) * stride + Int(x))
        tex.replace(region: MTLRegionMake2D(Int(x), Int(y), Int(w), Int(h)),
                    mipmapLevel: 0, withBytes: src, bytesPerRow: stride)
        pg_glass_wear_clear_dirty(game)
    }
}

/// Construction des pièces. Les cotes viennent de pong3d.h, les mêmes que la carte d'usure.
private struct RinkBuild {
    let c: SectionContext
    let len: Float
    let wid: Float
    let ht: Float
    let halfL: Float
    let halfW: Float
    let yellow = SIMD3<Float>(0.95, 0.74, 0.08)
    let rubber = SIMD3<Float>(0.07, 0.07, 0.08)
    let white = SIMD3<Float>(0.93, 0.94, 0.95)
    let alum = SIMD3<Float>(0.66, 0.68, 0.72)
    let alumHi = SIMD3<Float>(0.88, 0.90, 0.93)
    let frame = SIMD3<Float>(0.15, 0.16, 0.18)

    init(_ c: SectionContext) {
        self.c = c
        len = c.bv.court_len > 1 ? c.bv.court_len : 20
        wid = c.bv.court_wid > 1 ? c.bv.court_wid : 12
        ht = c.bv.court_ht > 1 ? c.bv.court_ht : 6
        halfL = len * 0.5
        halfW = wid * 0.5
    }

    func append(_ b: inout SectionBatches, panes: inout [GPUInstance]) {
        guard ht > Float(PG_RINK_CAP_H) + 0.25 else { return }
        side(&b, panes: &panes, sign: -1)
        side(&b, panes: &panes, sign: 1)
        end(&b, panes: &panes, sign: -1)
        end(&b, panes: &panes, sign: 1)
        for sx in [-1, 1] as [Float] {
            for sz in [-1, 1] as [Float] {
                let px = sx * (halfW + Float(PG_RINK_BOARD_T) + 0.06)
                let pz = sz * (halfL + 0.14)
                box(&b, px, ht * 0.5, pz, 0.12, ht, 0.28, alum, glow: 0.12)
            }
        }
    }

    /// Centre d'une pièce dont la face côté jeu est sur `plane`, poussée de `proud` vers le jeu.
    private func along(_ sign: Float, _ plane: Float, _ thick: Float, _ proud: Float) -> Float {
        let face = sign * plane - sign * proud
        return face + sign * thick * 0.5
    }

    /// Centre d'une pièce posée à l'extérieur du plan (la vitre, puis le montant).
    private func outside(_ sign: Float, _ plane: Float, _ gap: Float, _ thick: Float) -> Float {
        return sign * (plane + gap) + sign * thick * 0.5
    }

    private func box(_ b: inout SectionBatches, _ x: Float, _ y: Float, _ z: Float,
                     _ sx: Float, _ sy: Float, _ sz: Float, _ col: SIMD3<Float>, glow: Float = 0) {
        guard sx > 0.004, sy > 0.004, sz > 0.004 else { return }
        b.opaqueCubes.append(c.inst(c.trs(x, y, z, sx, sy, sz), col, 1, glow: glow))
    }

    private func side(_ b: inout SectionBatches, panes: inout [GPUInstance], sign: Float) {
        let kickH = Float(PG_RINK_KICK_H)
        let boardH = Float(PG_RINK_BOARD_H)
        let capH = Float(PG_RINK_CAP_H)
        let boardT = Float(PG_RINK_BOARD_T)
        let kickT = Float(PG_RINK_KICK_T)
        let capT = Float(PG_RINK_CAP_T)
        let glassT = Float(PG_RINK_GLASS_T)
        let postW = Float(PG_RINK_POST_W)
        let postT = Float(PG_RINK_POST_T)
        let gap = Float(PG_RINK_POST_GAP)

        box(&b, along(sign, halfW, kickT, 0), 0.025, 0, kickT, 0.05, len, rubber)
        box(&b, along(sign, halfW, kickT, 0), kickH * 0.5 + 0.01, 0, kickT, kickH - 0.04, len, yellow, glow: 0.04)
        box(&b, along(sign, halfW, kickT, 0.004), kickH - 0.012, 0, kickT, 0.022, len, white)
        box(&b, along(sign, halfW, boardT, 0), (kickH + boardH) * 0.5, 0, boardT, boardH - kickH, len, frame)
        box(&b, along(sign, halfW, capT, 0), (boardH + capH) * 0.5, 0, capT, capH - boardH, len, alum, glow: 0.18)
        box(&b, along(sign, halfW, capT * 0.72, 0), capH - 0.018, 0, capT * 0.72, 0.028, len, alumHi, glow: 0.28)
        box(&b, outside(sign, halfW, glassT, 0.028), ht - 0.02, 0, 0.028, 0.045, len, alumHi, glow: 0.16)

        var z0 = -halfL
        var bay = 0
        while z0 < halfL - 0.02 {
            let z1 = min(halfL, z0 + gap)
            let faceZ0 = z0 + postW * 0.5 + 0.025
            let faceZ1 = z1 - postW * 0.5 - 0.025
            if faceZ1 - faceZ0 > 0.12 {
                let zc = (faceZ0 + faceZ1) * 0.5
                let zs = faceZ1 - faceZ0
                let faceY0 = kickH + 0.045
                let faceY1 = boardH - 0.035
                let yc = (faceY0 + faceY1) * 0.5
                let ad = bay % 3 == 2
                let faceCol = ad ? (bay % 2 == 0 ? c.accent : c.accent2) : white
                box(&b, along(sign, halfW, boardT, 0.008), yc, zc, boardT, faceY1 - faceY0, zs, faceCol, glow: ad ? 0.12 : 0.02)
                if !ad {
                    let stripe = bay % 2 == 0 ? c.accent : c.accent2
                    box(&b, along(sign, halfW, boardT, 0.012), yc + 0.02, zc, boardT, 0.16, zs * 0.86, stripe, glow: 0.08)
                }
            }
            let gz0 = z0 + postW * 0.5 + 0.01
            let gz1 = z1 - postW * 0.5 - 0.01
            if gz1 - gz0 > 0.08 {
                /* 5 mm au-dessus du rebord : la vitre ne z-fight pas le capot. */
                glassPane(&panes, signX: sign, xPlane: halfW, y0: capH + 0.005, y1: ht, z0: gz0, z1: gz1, glassT: glassT)
            }
            z0 = z1
            bay += 1
        }
        var z = -halfL
        while z <= halfL + 0.001 {
            let px = outside(sign, halfW, glassT, postT)
            box(&b, px, (capH + ht) * 0.5, z, postT, ht - capH, postW, alum, glow: 0.14)
            box(&b, px + sign * 0.008, capH + 0.02, z, postT + 0.012, 0.045, postW + 0.02, alumHi, glow: 0.2)
            z += gap
        }
    }

    private func end(_ b: inout SectionBatches, panes: inout [GPUInstance], sign: Float) {
        let kickH = Float(PG_RINK_KICK_H)
        let boardH = Float(PG_RINK_BOARD_H)
        let capH = Float(PG_RINK_CAP_H)
        let boardT = Float(PG_RINK_BOARD_T)
        let kickT = Float(PG_RINK_KICK_T)
        let capT = Float(PG_RINK_CAP_T)
        let glassT = Float(PG_RINK_GLASS_T)
        let postW = Float(PG_RINK_POST_W)
        let postT = Float(PG_RINK_POST_T)
        let gap = Float(PG_RINK_POST_GAP)
        let plane = halfL + 0.34
        let run = wid

        box(&b, 0, 0.025, along(sign, plane, kickT, 0), run, 0.05, kickT, rubber)
        box(&b, 0, kickH * 0.5 + 0.01, along(sign, plane, kickT, 0), run, kickH - 0.04, kickT, yellow, glow: 0.04)
        box(&b, 0, (kickH + boardH) * 0.5, along(sign, plane, boardT, 0), run, boardH - kickH, boardT, frame)
        box(&b, 0, (boardH + capH) * 0.5, along(sign, plane, capT, 0), run, capH - boardH, capT, alum, glow: 0.18)
        box(&b, 0, capH - 0.018, along(sign, plane, capT * 0.72, 0), run, 0.028, capT * 0.72, alumHi, glow: 0.28)

        var x0 = -halfW
        var bay = 0
        while x0 < halfW - 0.02 {
            let x1 = min(halfW, x0 + gap)
            let a = x0 + postW * 0.5 + 0.025
            let d = x1 - postW * 0.5 - 0.025
            if d - a > 0.12 {
                let xc = (a + d) * 0.5
                let xs = d - a
                let y0 = kickH + 0.045
                let y1 = boardH - 0.035
                let ad = bay % 3 == 2
                let faceCol = ad ? (bay % 2 == 0 ? c.accent : c.accent2) : white
                box(&b, xc, (y0 + y1) * 0.5, along(sign, plane, boardT, 0.008), xs, y1 - y0, boardT, faceCol, glow: ad ? 0.12 : 0.02)
                if !ad {
                    let stripe = bay % 2 == 0 ? c.accent : c.accent2
                    box(&b, xc, (y0 + y1) * 0.5 + 0.02, along(sign, plane, boardT, 0.012), xs * 0.86, 0.16, boardT, stripe, glow: 0.08)
                }
            }
            let gz0 = x0 + postW * 0.5 + 0.01
            let gz1 = x1 - postW * 0.5 - 0.01
            if gz1 - gz0 > 0.08, panes.count < 48 {
                let y0 = capH + 0.005
                let y1 = ht
                let zc = outside(sign, plane, 0, glassT)
                let clean = SIMD4<Float>(0.5 / Float(PG_GLASS_MAP), 0.5 / Float(PG_GLASS_MAP),
                                          0.5 / Float(PG_GLASS_MAP), 0.5 / Float(PG_GLASS_MAP))
                let tint = SIMD3<Float>(0.80, 0.93, 0.90)
                panes.append(GPUInstance(model: c.trs(Float(gz0 + gz1) * 0.5, (y0 + y1) * 0.5, zc, gz1 - gz0, y1 - y0, glassT),
                                         color: SIMD4<Float>(tint, 1), extra: clean))
            }
            x0 = x1
            bay += 1
        }
        var x = -halfW
        while x <= halfW + 0.001 {
            let pz = outside(sign, plane, glassT, postT)
            box(&b, x, (capH + ht) * 0.5, pz, postW, ht - capH, postT, alum, glow: 0.14)
            x += gap
        }
    }

    private func glassPane(_ panes: inout [GPUInstance], signX: Float, xPlane: Float,
                           y0: Float, y1: Float, z0: Float, z1: Float, glassT: Float) {
        guard panes.count < 48, z1 > z0, y1 > y0 else { return }
        var u0: Float = 0, v0: Float = 0, u1: Float = 0, v1: Float = 0
        let x = signX * xPlane
        if pg_glass_uv(c.game, x, y0, z0, &u0, &v0) == 0 { return }
        if pg_glass_uv(c.game, x, y1, z1, &u1, &v1) == 0 { return }
        let tint = SIMD3<Float>(0.80, 0.93, 0.90)
        let model = c.trs(along(signX, xPlane, glassT, 0), (y0 + y1) * 0.5, (z0 + z1) * 0.5, glassT, y1 - y0, z1 - z0)
        panes.append(GPUInstance(model: model, color: SIMD4<Float>(tint, 1), extra: SIMD4<Float>(u0, v0, u1, v1)))
    }
}
