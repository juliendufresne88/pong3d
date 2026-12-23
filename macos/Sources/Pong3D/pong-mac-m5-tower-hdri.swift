// Krackhead Productions.
// PR 66, tête ded205c. Hard as Fuck seulement.
//
// villeTowerPS ne lit pas le HDRI rgba16Float.
// Le fragment n'a pas de texture envMap. Il n'échantillonne aucun reflet.
// Les faces restent les teintes plates SIDE et LIT, plus le liseré rimC.
// drawOpaque lie la carte d'ombre, pas c.envMap.
// SectionContext porte déjà envMap depuis 9a423ff.
//
// castIntroRackets, sur cette même tête, projette les raquettes d'intro
// dans la carte 4096. La passe depth-only l'appelle après castTexturedRackets.
// Chaque pose passe par RacketKit.drawShadow, même model que drawIntroRackets.
// racketShadowVS projette par lightViewProj. Hard as Fuck alloue la carte 4096.
//
// Correctif collable. Léger et Moyen gardent cc0.z à 0 : le reflet ne s'ouvre pas.

// --- SectionVille.swift, dans shaderSrc, après villeShadow ---
// constexpr sampler villeEnv(filter::linear, mip_filter::linear, s_address::repeat, t_address::clamp_to_edge, max_anisotropy(16));
// static float2 villeEquirectUV(float3 d) {
//     float2 e;
//     e.x = atan2(d.z, d.x) * 0.15915494 + 0.5;
//     e.y = asin(clamp(d.y, -1.0, 1.0)) * 0.31830989 + 0.5;
//     return e;
// }
//
// fragment float4 villeTowerPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]],
//                              texture2d<float> envMap [[texture(5)]],
//                              depth2d<float> shadowMap [[texture(6)]],
//                              sampler shadowSamp [[sampler(1)]]) {
//     ...
//     col = mix(col, rimC, saturate(rimK));
//     if (u.cc0.z > 0.5 && u.cc0.x > 0.5) {
//         float3 r = reflect(-v, n);
//         float lod = 0.42 * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
//         float3 env = envMap.sample(villeEnv, villeEquirectUV(r), level(lod)).rgb;
//         col += env * fres * 0.18;
//     }
//     // brouillard, puis villeShadow, inchangés.
// }
//
// Dans SectionVille.drawOpaque, avant le bind d'ombre :
//     enc.setFragmentTexture(c.envMap ?? TextureLibrary.neutralEnv, index: 5)
// c.envMap est déjà frameEnv, TextureLibrary.hdri, rgba16Float en Hard as Fuck.

import Metal

enum KrackheadTowerHdri {
    /// Lie le HDRI de l'image, texture 5. Hard as Fuck seulement côté nuanceur : cc0.z.
    static func bind(_ enc: MTLRenderCommandEncoder, envMap: MTLTexture?) {
        guard let envMap else { return }
        enc.setFragmentTexture(envMap, index: 5)
    }
}
