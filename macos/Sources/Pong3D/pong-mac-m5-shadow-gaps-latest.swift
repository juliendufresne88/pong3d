// Krackhead Productions.
// PR 66, tête 015a19e. Hard as Fuck.
//
// rinkGlassPS et villeTowerPS dessinent encore sans lire la carte 4096.
//
// rinkGlassPS (RinkBoards.swift).
// Le fragment s'arrête au brouillard et rend la couleur sans ombre.
// RinkUniforms s'arrête à ballRgb : lightViewProj n'est pas lisible.
// drawAdditive lie seulement wearTex, index 0.
//
// villeTowerPS (SectionVille.swift).
// Le fragment s'arrête au brouillard et rend la couleur sans ombre.
// Uniforms s'arrête à screen : ni cc0, ni lightViewProj.
// drawOpaque ne lie ni la carte ni le sampler.
// makePipeline compile encore avec MTLCompileOptions().
//
// Les commits depuis f33b66f ne touchent pas ces deux nuanceurs.
// 04636a4 rétablit la lumière HDR de la balle.
// 015a19e lit le HDRI en anisotropie 16.
//
// Correctif collable, repris de pong-mac-m5-shadow-gaps.swift.
// Léger et Moyen gardent cc0.z à 0 : chaque lecture rend 1.0
// dès que cc0.z < 0.5.

// --- RinkBoards.swift : ajouter lightViewProj à RinkUniforms ---
//     float4 ballRgb;
//     float4x4 lightViewProj;
// };
//
// static float rinkShadow(float3 world, constant RinkUniforms &u,
//                         depth2d<float> map, sampler shadowSamp) {
//     if (u.cc0.z < 0.5) return 1.0;
//     float4 lp = u.lightViewProj * float4(world, 1.0);
//     float3 p = lp.xyz / max(lp.w, 1e-5);
//     float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
//     if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z < 0.0 || p.z > 1.0) return 1.0;
//     float d = map.sample(shadowSamp, uv);
//     return (p.z - 0.0015 > d) ? 0.38 : 1.0;
// }
//
// fragment float4 rinkGlassPS(...,
//                             depth2d<float> shadowMap [[texture(6)]],
//                             sampler shadowSamp [[sampler(1)]]) {
//     ...
//     col = mix(col, u.fog.rgb, fogA * 0.35);
//     col *= rinkShadow(i.world, u, shadowMap, shadowSamp);
//     return float4(max(col, float3(0.0)), alpha);
// }
//
// Dans drawAdditive, avant le draw :
//     KrackheadShadowGapsLatest.bind(enc, map: shadowMap, sampler: shadowSampler)
// Passer shadowMap et shadowSampler depuis MetalRenderer.

import Metal

enum KrackheadShadowGapsLatest {
    /// Même test que krackheadShadow. cc0.z < 0.5 rend 1, Léger et Moyen compris.
    static func factor(cc0z: Float, visible: Bool, receiverDepth: Float, mapDepth: Float) -> Float {
        if cc0z < 0.5 { return 1 }
        if !visible { return 1 }
        return (receiverDepth - 0.0015 > mapDepth) ? 0.38 : 1
    }

    static func bind(_ enc: MTLRenderCommandEncoder, map: MTLTexture?, sampler: MTLSamplerState?) {
        guard let map, let sampler else { return }
        enc.setFragmentTexture(map, index: 6)
        enc.setFragmentSamplerState(sampler, index: 1)
    }
}

// --- SectionVille.swift : étendre Uniforms jusqu'à lightViewProj ---
//     struct Uniforms {
//         float4x4 viewProj; float4 camera; float4 light; float4 params; float4 lightColor;
//         float4 fog; float4 bgTop; float4 bgBottom; float4 accent; float4 accent2; float4 screen;
//         float4x4 invViewProj; float4 cc0; float4 ballPos; float4 ballRgb; float4x4 lightViewProj;
//     };
//
// static float villeShadow(float3 world, constant Uniforms &u,
//                          depth2d<float> map, sampler shadowSamp) {
//     if (u.cc0.z < 0.5) return 1.0;
//     float4 lp = u.lightViewProj * float4(world, 1.0);
//     float3 p = lp.xyz / max(lp.w, 1e-5);
//     float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
//     if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || p.z < 0.0 || p.z > 1.0) return 1.0;
//     float d = map.sample(shadowSamp, uv);
//     return (p.z - 0.0015 > d) ? 0.38 : 1.0;
// }
//
// fragment float4 villeTowerPS(...,
//                              depth2d<float> shadowMap [[texture(6)]],
//                              sampler shadowSamp [[sampler(1)]]) {
//     ...
//     col = mix(col, u.fog.rgb, ff * 0.55 * (1.0 - 0.6 * saturate(emis + rimK)));
//     col *= villeShadow(i.world, u, shadowMap, shadowSamp);
//     return float4(col, 1.0);
// }
//
// Dans SectionVille.drawOpaque, avant le draw :
//     KrackheadShadowGapsLatest.bind(enc, map: shadowMap, sampler: shadowSampler)
//
// VilleTowerPass.makePipeline : remplacer MTLCompileOptions()
// par KrackheadM5Ceiling.compileOptions().
