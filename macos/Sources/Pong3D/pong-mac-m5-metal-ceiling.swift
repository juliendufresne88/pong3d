// Krackhead Productions.
// origin/main de pong3d, lu pour ce fichier. Hard as Fuck seulement.
//
// Déjà en place, ce fichier ne le refait pas :
// GfxProfile.hard pose rgba16Float, MSAA 4, EDR, anisotropie 16, fpsCap 0.
// App.applyGfx appelle profile.apply : la cadence suit l'écran, 120 Hz si l'écran l'annonce.
// pbrPS lit albédo, normale, rugosité, AO, métal, et un reflet HDRI.
// HardSpectacle fait le bloom rgba16Float et le tone mapping EDR.
// TextureLibrary charge le latlong JPEG avec mipmaps, anisotropie jusqu'à 16.
//
// Ce qui manque vraiment :
// 1. GraphicsPreset hardAsFuck garde shadowMapSize 0, msaaSamples 1, hdr false,
//    bloom false, heavyPassesEnabled false. GraphicsCeiling dit 4096, mais le preset ne l'applique pas.
// 2. Aucune carte d'ombre n'est allouée. Le seul ombrage est la pastille sous la balle.
// 3. MetalShaderLibrary, MetalPack et HardSpectacle compilent avec MTLCompileOptions()
//    sans demander MSL 4, et rien ne teste MTLGPUFamily.metal4.
// 4. Le drawable suit la vue. nativeWidth 3456 et nativeHeight 2234 ne sont que journalisés.
// 5. Le HDRI reste un JPEG sRGB 8 bits. pbrPS prend un seul échantillon, sans mip tiré de la rugosité.
//
// Coller à côté de GfxProfile. Hard as Fuck seulement. Léger et Moyen ne passent pas ici.

import AppKit
import CoreGraphics
import Metal
import MetalKit

enum KrackheadM5Ceiling {
    static let width = 3456
    static let height = 2234
    static let hz = 120
    static let shadow = 4096
    static let hdriMips = 8

    /// Le GPU et le système peuvent parler Metal 4.
    static func metal4(_ device: MTLDevice) -> Bool {
        if #available(macOS 26.0, *) {
            return device.supportsFamily(.metal4)
        }
        return false
    }

    /// MSL 4.1 sur macOS 27, MSL 4.0 sur macOS 26. Sinon les options restent celles de main.
    static func compileOptions() -> MTLCompileOptions {
        let options = MTLCompileOptions()
        if #available(macOS 27.0, *) {
            options.languageVersion = .version4_1
        } else if #available(macOS 26.0, *) {
            options.languageVersion = .version4_0
        }
        return options
    }

    /// Le preset Hard as Fuck reprend le plafond que GraphicsCeiling annonce déjà.
    static func hardPreset(_ preset: GraphicsPreset) -> GraphicsPreset {
        var p = preset
        guard p.tier == .hardAsFuck else { return p }
        p.heavyPassesEnabled = true
        p.msaaSamples = 4
        p.shadowMapSize = shadow
        p.hdr = true
        p.bloom = true
        p.nativeWidth = width
        p.nativeHeight = height
        p.targetFPS = hz
        return p
    }

    /// Drawable 3456×2234 et 120 Hz quand la dalle est au moins celle-là. Sinon la vue garde sa taille.
    @MainActor
    static func lockPanel(_ view: MTKView, screen: NSScreen?) {
        let scale = screen?.backingScaleFactor ?? 2
        let pxW = Int((screen?.frame.width ?? 0) * scale)
        let pxH = Int((screen?.frame.height ?? 0) * scale)
        let hzNow = screen?.maximumFramesPerSecond ?? 60
        guard pxW >= width, pxH >= height, hzNow >= hz else { return }
        view.autoResizeDrawable = false
        view.drawableSize = CGSize(width: width, height: height)
        view.preferredFramesPerSecond = hz
        view.colorPixelFormat = .rgba16Float
    }

    /// Carte d'ombre 4096, profondeur 32 bits, lue par le nuanceur.
    static func shadowMap(_ device: MTLDevice) -> MTLTexture? {
        let d = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: .depth32Float, width: shadow, height: shadow, mipmapped: false)
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        let tex = device.makeTexture(descriptor: d)
        tex?.label = "krackheadShadow4096"
        return tex
    }

    static func shadowPass(_ map: MTLTexture) -> MTLRenderPassDescriptor {
        let pass = MTLRenderPassDescriptor()
        pass.depthAttachment.texture = map
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.storeAction = .store
        pass.depthAttachment.clearDepth = 1
        return pass
    }

    static func shadowSampler(_ device: MTLDevice) -> MTLSamplerState? {
        let d = MTLSamplerDescriptor()
        d.minFilter = .linear
        d.magFilter = .linear
        d.mipFilter = .notMipmapped
        d.sAddressMode = .clampToEdge
        d.tAddressMode = .clampToEdge
        d.compareFunction = .lessEqual
        return device.makeSamplerState(descriptor: d)
    }

    /// HDRI en rgba16Float, chaîne de mipmaps complète. Le JPEG 8 bits de main n'est pas relu ici :
    /// l'appelant fournit les demi-flottants linéaires, largeur × hauteur × 4.
    static func hdriFloat(_ device: MTLDevice, width: Int, height: Int, halfRGBA: [UInt16]) -> MTLTexture? {
        guard width > 0, height > 0, halfRGBA.count >= width * height * 4 else { return nil }
        let d = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: .rgba16Float, width: width, height: height, mipmapped: true)
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: d) else { return nil }
        halfRGBA.withUnsafeBytes { raw in
            guard let base = raw.baseAddress else { return }
            tex.replace(region: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0,
                        withBytes: base, bytesPerRow: width * 8)
        }
        tex.label = "krackheadHdri16F"
        return tex
    }

    /// Mip du reflet : rugosité 0 lit le niveau 0, rugosité 1 lit le dernier mip utile.
    static func hdriMip(roughness: Float, mipCount: Int) -> Float {
        let last = Float(max(mipCount - 1, 0))
        return min(max(roughness, 0), 1) * last
    }
}

// Dans pbrPS, le reflet actuel est :
//   float3 env = envMap.sample(equirectSampler, equirectUV(refl)).rgb;
// Remplacer par un niveau tiré de la rugosité, texture liée en rgba16Float :
//   float lod = rough * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
//   float3 env = envMap.sample(equirectSampler, equirectUV(refl), level(lod)).rgb;
//
// Au chargement Hard as Fuck, après profile.apply :
//   _ = KrackheadM5Ceiling.metal4(device)
//   KrackheadM5Ceiling.lockPanel(view, screen: view.window?.screen)
//   let shadow = KrackheadM5Ceiling.shadowMap(device)
//   quality = KrackheadM5Ceiling.hardPreset(quality)
// MetalShaderLibrary.load et HardSpectacle : passer KrackheadM5Ceiling.compileOptions()
// à la place de MTLCompileOptions().
