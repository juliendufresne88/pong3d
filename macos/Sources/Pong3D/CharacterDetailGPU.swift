import Foundation
import Metal
import simd

/// Une `texture2DArray` de 30 tranches (personnages) et une de 27 (balles d'arène).
/// Un seul passage de dessin par maillage : la tranche est l'indice d'instance, pas une texture à part.
private let castShaderSrc = """
#include <metal_stdlib>
using namespace metal;

struct Uniforms {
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
struct Instance {
    float4x4 model;
    float4 color;
    float4 extra; // x lueur, y région, z tranche, w rugosité (0 = alpha de la tranche)
};
struct VIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
};
struct VOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float3 local;
    float3 localN;
    float4 color;
    float4 extra;
};

vertex VOut castVS(VIn in [[stage_in]],
                   constant Uniforms &u [[buffer(1)]],
                   const device Instance *inst [[buffer(2)]],
                   uint iid [[instance_id]]) {
    Instance it = inst[iid];
    VOut o;
    float4 w = it.model * float4(in.pos, 1.0);
    o.pos = u.viewProj * w;
    o.world = w.xyz;
    o.nrm = (it.model * float4(in.nrm, 0.0)).xyz;
    o.local = in.pos;
    o.localN = in.nrm;
    o.color = it.color;
    o.extra = it.extra;
    return o;
}

constexpr sampler castSmp(address::clamp_to_edge, filter::linear, mip_filter::linear);
constexpr sampler castSmp16(address::clamp_to_edge, filter::linear, mip_filter::linear, max_anisotropy(16));
constexpr sampler castEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));

static float2 castEquirectUV(float3 d) {
    float2 e;
    e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
    e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
    return e;
}

static float3 safeN(float3 n) {
    float l2 = dot(n, n);
    return l2 > 1e-8 ? n * rsqrt(l2) : float3(0.0, 1.0, 0.0);
}

static uint sliceOf(float s, float hi) {
    return uint(clamp(s + 0.5, 0.0, hi));
}

static float castShadow(float3 world, constant Uniforms &u,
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

static float3 castBallPoint(float3 n, float3 world, float3 v, float3 base, float rough, float metal, constant Uniforms &u) {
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

fragment float4 castPS(VOut i [[stage_in]],
                       constant Uniforms &u [[buffer(1)]],
                       texture2d_array<float> chars [[texture(0)]],
                       texture2d_array<float> balls [[texture(1)]],
                       texture2d<float> envMap [[texture(5)]],
                       depth2d<float> shadowMap [[texture(6)]],
                       sampler shadowSamp [[sampler(1)]]) {
    float region = i.extra.y;
    float3 n = safeN(i.nrm);
    float3 ln = safeN(i.localN);
    float3 base = i.color.rgb;
    float rough = i.extra.w > 0.001 ? i.extra.w : 0.5;
    float metalness = 0.0;
    float3 f0 = float3(0.04);
    bool leather = region > 3.5 && region < 4.5;
    bool hair = region > 4.5 && region < 5.5;
    bool ball = region > 5.5 && region < 6.5;

    if (leather) {
        float uu = i.local.x + 0.5;
        float vv = i.local.y + 0.5;
        float pore = fract(sin(dot(i.local.xy, float2(127.1, 311.7))) * 43758.5);
        float placket = 1.0 - smoothstep(0.0, 0.06, abs(uu - 0.5));
        float belt = (1.0 - smoothstep(0.0, 0.045, abs(vv - 0.35))) * 0.65;
        float rough0 = \(CharacterDetail.Leather.roughness);
        float roughCrease = \(CharacterDetail.Leather.creaseRoughness);
        rough = clamp(max(i.extra.w, rough0) + (roughCrease - rough0) * max(placket, belt) + (pore - 0.5) * 0.05, 0.22, 0.75);
        base = i.color.rgb * (0.86 + 0.22 * pore);
        f0 = float3(\(CharacterDetail.Leather.specularF0));
        metalness = \(CharacterDetail.Leather.metalness);
    } else if (hair) {
        base = i.color.rgb;
        rough = clamp(i.extra.w > 0.001 ? i.extra.w : 0.34, 0.18, 0.55);
        f0 = float3(0.08);
    } else if (ball) {
        float3 d = safeN(i.local);
        float2 uv = float2(atan2(d.z, d.x) * 0.15915494 + 0.5, d.y * 0.5 + 0.5);
        float4 t = u.cc0.z > 0.5
            ? balls.sample(castSmp16, uv, sliceOf(i.extra.z, \(Float(CharacterDetail.ballSliceCount - 1))))
            : balls.sample(castSmp, uv, sliceOf(i.extra.z, \(Float(CharacterDetail.ballSliceCount - 1))));
        base = t.rgb;
        rough = clamp(t.a, 0.12, 0.92);
    } else if (i.extra.z < 0.0) {
        base = i.color.rgb;
        rough = clamp(i.extra.w > 0.001 ? i.extra.w : 0.5, 0.2, 0.8);
        if (region > 2.5 && region < 3.5 && ln.z > 0.45) {
            float2 f = i.local.xy + 0.5;
            float e1 = length((f - float2(0.36, 0.62)) * float2(1.0, 1.7));
            float e2 = length((f - float2(0.64, 0.62)) * float2(1.0, 1.7));
            base = mix(base, float3(0.93, 0.90, 0.86), smoothstep(0.10, 0.07, e1) + smoothstep(0.10, 0.07, e2));
            base = mix(base, float3(0.06, 0.05, 0.045), smoothstep(0.045, 0.028, min(e1, e2)));
            float brow = smoothstep(0.012, 0.004, abs(f.y - 0.74)) * (smoothstep(0.12, 0.04, abs(f.x - 0.36)) + smoothstep(0.12, 0.04, abs(f.x - 0.64)));
            base = mix(base, float3(0.04, 0.035, 0.03), saturate(brow));
            float mouth = smoothstep(0.014, 0.005, abs(f.y - 0.32)) * smoothstep(0.14, 0.08, abs(f.x - 0.5));
            base = mix(base, base * float3(0.45, 0.28, 0.28), mouth);
        }
    } else {
        float2 uv;
        if (region < 1.5) {
            uv = float2(fract(i.local.x + i.local.z + 1.0), i.local.y * 0.10 + 0.48);
        } else if (region < 2.5) {
            uv = float2(i.local.x + 0.5, (i.local.y + 0.5) * 0.38 + 0.02);
        } else if (ln.z > 0.45) {
            uv = float2(i.local.x + 0.5, (i.local.y + 0.5) * 0.38 + 0.60);
        } else {
            uv = float2(fract(i.local.x + 0.5), i.local.y * 0.10 + 0.48);
        }
        float4 t = u.cc0.z > 0.5
            ? chars.sample(castSmp16, uv, sliceOf(i.extra.z, \(Float(CharacterDetail.sliceCount - 1))))
            : chars.sample(castSmp, uv, sliceOf(i.extra.z, \(Float(CharacterDetail.sliceCount - 1))));
        base = t.rgb * i.color.rgb;
        rough = clamp(i.extra.w > 0.001 ? i.extra.w : t.a, 0.08, 0.95);
    }

    /* Atlas rgba8Unorm et teintes d'instance : affichage. Hard as Fuck
       linéarise l'albédo une fois. La rugosité (alpha) reste. Léger et Moyen
       gardent le sRGB. */
    if (u.cc0.z > 0.5) {
        base = pow(max(base, float3(0.0)), float3(2.2));
    }

    float3 v = safeN(u.camera.xyz - i.world);
    float3 l = safeN(u.light.xyz);
    float ndl = dot(n, l);
    float wrap = saturate(ndl * 0.62 + 0.38);
    float ndv = saturate(abs(dot(n, v)));
    float3 h = safeN(l + v);
    float ndh = saturate(dot(n, h));
    float a2 = rough * rough;
    float den = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / max(3.14159265 * den * den, 1e-4);
    float kk = rough + 1.0;
    kk = (kk * kk) * 0.125;
    float Gv = ndv / max(ndv * (1.0 - kk) + kk, 1e-4);
    float Gl = saturate(ndl) / max(saturate(ndl) * (1.0 - kk) + kk, 1e-4);
    /* Couleur de lumière (pal.light ou teinte d'intro) : affichage.
       Hard as Fuck linéarise une fois. lightColor.w reste. Léger et Moyen gardent le sRGB. */
    float3 lc = u.lightColor.rgb;
    if (u.cc0.z > 0.5) lc = pow(max(lc, float3(0.0)), float3(2.2));
    float3 spec = (f0 + (1.0 - f0) * pow(saturate(1.0 - ndv), 5.0)) * (D * Gv * Gl) * lc;
    float rim = pow(saturate(1.0 - ndv), hair ? 1.6 : 2.4);
    float amb = max(u.params.x, 0.34);
    /* Fond et accent d'éclairage : affichage. Hard as Fuck linéarise une fois.
       L'albédo et le brouillard sont déjà linéaires. Léger et Moyen gardent le sRGB. */
    float3 bot = u.bgBottom.rgb, top = u.bgTop.rgb, acc = u.accent.rgb;
    if (u.cc0.z > 0.5) {
        bot = pow(max(bot, float3(0.0)), float3(2.2));
        top = pow(max(top, float3(0.0)), float3(2.2));
        acc = pow(max(acc, float3(0.0)), float3(2.2));
    }
    float3 hemi = mix(bot, top, n.y * 0.5 + 0.5);
    float3 diff = base * (1.0 - metalness);
    float3 col = diff * (amb * (0.72 + 1.02 * hemi) + lc * wrap * (1.0 - amb * 0.45)) + spec * (leather ? 1.35 : (hair ? 0.85 : 0.55));
    /* Liseré du cuir : teinte d'affichage. Hard as Fuck linéarise une fois.
       base est déjà linéaire. Léger et Moyen gardent le sRGB. */
    float3 leatherRim = float3(0.22, 0.16, 0.12);
    if (u.cc0.z > 0.5) leatherRim = pow(max(leatherRim, float3(0.0)), float3(2.2));
    if (leather) col += pow(saturate(1.0 - ndv), 4.0) * leatherRim;
    col += rim * 0.18 * (hair ? base : mix(base, acc, 0.35));
    if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
        float3 refl = reflect(-v, n);
        float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
        float3 env = envMap.sample(castEnv, castEquirectUV(refl), level(lod)).rgb;
        float fres = pow(saturate(1.0 - ndv), 5.0);
        col += env * f0 * (1.0 - rough) * (0.35 + 0.65 * metalness + fres * 0.25);
    }
    float glow = saturate(i.extra.x);
    col += base * glow * 0.45;
    if (ball && u.ballRgb.w > 0.5) {
        float y = dot(col, float3(0.2126, 0.7152, 0.0722));
        col = mix(float3(y), col, 1.4);
        col += u.ballRgb.rgb * 2.4;
    }
    col *= castShadow(i.world, u, shadowMap, shadowSamp);
    float dist = length(u.camera.xyz - i.world);
    float fogA = saturate(1.0 - exp(-u.fog.w * max(dist - 6.0, 0.0)));
    /* Brouillard : teinte d'affichage. Hard as Fuck linéarise une fois.
       La densité u.fog.w reste. Léger et Moyen gardent le sRGB. */
    float3 fogC = u.fog.rgb;
    if (u.cc0.z > 0.5) fogC = pow(max(fogC, float3(0.0)), float3(2.2));
    col = mix(col, fogC, fogA * (1.0 - glow));
    if (!ball && u.ballRgb.w > 0.5) {
        col += castBallPoint(n, i.world, v, base, rough, metalness, u);
    }
    return float4(max(col, float3(0.0)), i.color.a);
}
"""

final class CharacterKit {
    let pipeline: MTLRenderPipelineState
    let characters: MTLTexture
    let balls: MTLTexture
    let texMs: Double

    init?(device: MTLDevice, queue: MTLCommandQueue) {
        let t0 = Date()
        guard let chars = CharacterKit.array(device: device, queue: queue,
                                             name: "persos-hard",
                                             slices: CharacterDetail.sliceCount,
                                             side: CharacterDetail.sliceSize,
                                             bytes: { CharacterDetail.sliceBytes(id: $0) }),
              let balls = CharacterKit.array(device: device, queue: queue,
                                             name: "balle-arenes",
                                             slices: CharacterDetail.ballSliceCount,
                                             side: CharacterDetail.ballSliceSize,
                                             bytes: { CharacterDetail.ballBytes(arena: $0) })
        else { return nil }
        self.characters = chars
        self.balls = balls
        texMs = Date().timeIntervalSince(t0) * 1000

        let lib: MTLLibrary
        do { lib = try device.makeLibrary(source: castShaderSrc, options: KrackheadM5Ceiling.compileOptions()) }
        catch {
            fputs("Nuanceur personnages : \(error)\n", stderr)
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
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = lib.makeFunction(name: "castVS")
        d.fragmentFunction = lib.makeFunction(name: "castPS")
        d.vertexDescriptor = vd
        RenderTarget.apply(d)
        if let ca = d.colorAttachments[0] {
            ca.isBlendingEnabled = true
            ca.sourceRGBBlendFactor = .sourceAlpha
            ca.destinationRGBBlendFactor = .oneMinusSourceAlpha
            ca.sourceAlphaBlendFactor = .one
            ca.destinationAlphaBlendFactor = .oneMinusSourceAlpha
        }
        do { pipeline = try device.makeRenderPipelineState(descriptor: d) }
        catch {
            fputs("Pipeline personnages : \(error)\n", stderr)
            return nil
        }
    }

    private static func array(device: MTLDevice, queue: MTLCommandQueue, name: String,
                              slices: Int, side: Int, bytes: (Int) -> [UInt8]) -> MTLTexture? {
        let d = MTLTextureDescriptor()
        d.textureType = .type2DArray
        d.pixelFormat = .rgba8Unorm
        d.width = side
        d.height = side
        d.arrayLength = slices
        d.mipmapLevelCount = Int(log2(Float(side))) + 1
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: d) else { return nil }
        tex.label = name
        let region = MTLRegionMake2D(0, 0, side, side)
        for k in 0..<slices {
            let raw = bytes(k)
            raw.withUnsafeBytes { buf in
                guard let base = buf.baseAddress else { return }
                tex.replace(region: region, mipmapLevel: 0, slice: k, withBytes: base,
                            bytesPerRow: side * 4, bytesPerImage: side * side * 4)
            }
        }
        if let cb = queue.makeCommandBuffer(), let blit = cb.makeBlitCommandEncoder() {
            blit.generateMipmaps(for: tex)
            blit.endEncoding()
            cb.commit()
            cb.waitUntilCompleted()
        }
        return tex
    }

    func draw(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer, instances: MTLBuffer,
              byteOffset: Int, count: Int, mesh: MTLBuffer, meshVerts: Int,
              shadowMap: MTLTexture? = nil, shadowSampler: MTLSamplerState? = nil,
              envMap: MTLTexture? = nil) {
        guard count > 0 else { return }
        enc.setRenderPipelineState(pipeline)
        enc.setCullMode(.none)
        enc.setVertexBuffer(mesh, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(instances, offset: byteOffset, index: 2)
        enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
        enc.setFragmentTexture(characters, index: 0)
        enc.setFragmentTexture(balls, index: 1)
        enc.setFragmentTexture(envMap ?? TextureLibrary.neutralEnv, index: 5)
        if let shadowMap, let shadowSampler {
            enc.setFragmentTexture(shadowMap, index: 6)
            enc.setFragmentSamplerState(shadowSampler, index: 1)
        }
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: meshVerts, instanceCount: count)
    }
}
