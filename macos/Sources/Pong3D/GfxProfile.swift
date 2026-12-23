import AppKit
import CPong3D
import Metal
import MetalKit
import QuartzCore

/// Paliers du réglage « Graphismes » (`PG_OPT_GFX`).
/// Hard as Fuck vise le plafond d'un MacBook Pro M5 Max (ProMotion 120 Hz, EDR, MSAA 4×, budgets débridés) ;
/// Moyen et Léger réduisent chaque poste dans le même ordre.
/// Le format de cible et le MSAA sont figés dans les pipelines : un changement de palier reconstruit le `MetalRenderer`.
struct GfxProfile: Equatable {
    let level: Int
    /* Cible de rendu */
    let colorFormat: MTLPixelFormat
    let depthFormat: MTLPixelFormat
    let sampleCount: Int
    let edr: Bool
    /// 0 = fréquence maximale de l'écran (ProMotion).
    let fpsCap: Int
    /* Géométrie et effets */
    let instanceCap: Int
    let sphereStacks: Int32
    let sphereSlices: Int32
    let particleCap: Int
    let particleBoost: Float
    let introParticleCap: Int
    let trailSegments: Int
    let fireworksCap: Int
    let fireworksMinLod: Float
    /* Sections */
    let crowdBudget: Int
    let crowdSpacing: Float
    let crowdFullDetail: Bool
    let arenaDetail: Bool
    let villeBudget: Int
    let villeBuildings: Int
    let villeCars: Int
    let villeDetail: Int
    let tablesBudget: Int
    let phareBudget: Int
    let phareSteps: Int
    /* Textures */
    let anisotropy: Int
    let planetHiRes: Bool
    let preloadAllKits: Bool

    static let light = GfxProfile(
        level: Int(PG_GFX_LIGHT), colorFormat: .bgra8Unorm, depthFormat: .depth32Float, sampleCount: 1, edr: false,
        fpsCap: 60, instanceCap: 16384, sphereStacks: 12, sphereSlices: 16,
        particleCap: 200, particleBoost: 0.5, introParticleCap: 120, trailSegments: 18,
        fireworksCap: 5000, fireworksMinLod: 0.3,
        crowdBudget: 900, crowdSpacing: 1.25, crowdFullDetail: false, arenaDetail: false,
        villeBudget: 1200, villeBuildings: 48, villeCars: 16, villeDetail: 0,
        tablesBudget: 64, phareBudget: 30, phareSteps: 12,
        anisotropy: 4, planetHiRes: false, preloadAllKits: false)

    static let medium = GfxProfile(
        level: Int(PG_GFX_MEDIUM), colorFormat: .bgra8Unorm, depthFormat: .depth32Float, sampleCount: 2, edr: false,
        fpsCap: 120, instanceCap: 32768, sphereStacks: 16, sphereSlices: 24,
        particleCap: 800, particleBoost: 1, introParticleCap: 360, trailSegments: 34,
        fireworksCap: 14000, fireworksMinLod: 0.4,
        crowdBudget: 2500, crowdSpacing: 1, crowdFullDetail: false, arenaDetail: true,
        villeBudget: 2500, villeBuildings: 96, villeCars: 48, villeDetail: 1,
        tablesBudget: 128, phareBudget: 50, phareSteps: 22,
        anisotropy: 8, planetHiRes: true, preloadAllKits: false)

    /// Rien n'est bridé : la traînée garde la durée de 34 images à 60 Hz avec deux fois plus de segments à 120 Hz.
    static let hard = GfxProfile(
        level: Int(PG_GFX_HARD), colorFormat: .rgba16Float, depthFormat: .depth32Float, sampleCount: 4, edr: true,
        fpsCap: 0, instanceCap: 163840, sphereStacks: 32, sphereSlices: 48,
        particleCap: 4000, particleBoost: 2.5, introParticleCap: 1200, trailSegments: 68,
        fireworksCap: 32768, fireworksMinLod: 1,
        crowdBudget: 12000, crowdSpacing: 0.8, crowdFullDetail: true, arenaDetail: true,
        villeBudget: 8000, villeBuildings: 128, villeCars: 64, villeDetail: 2,
        tablesBudget: 1024, phareBudget: 400, phareSteps: 48,
        anisotropy: 16, planetHiRes: true, preloadAllKits: true)

    static func forOption(_ v: Int32) -> GfxProfile {
        switch v {
        case Int32(PG_GFX_LIGHT): return .light
        case Int32(PG_GFX_MEDIUM): return .medium
        default: return .hard
        }
    }

    /// Palier actif, lu par les sections et les effets à chaque image (budgets) ou à leur construction (pipelines).
    nonisolated(unsafe) static var current: GfxProfile = .hard

    var name: String {
        switch level {
        case Int(PG_GFX_LIGHT): return "Léger"
        case Int(PG_GFX_MEDIUM): return "Moyen"
        default: return "Hard as Fuck"
        }
    }

    /// MSAA ramené au plus grand nombre d'échantillons que le GPU accepte.
    func resolvedSampleCount(_ device: MTLDevice) -> Int {
        var n = sampleCount
        while n > 1 && !device.supportsTextureSampleCount(n) { n /= 2 }
        return max(1, n)
    }

    /// Images par seconde visées sur cet écran : 120 sur un écran ProMotion en Hard as Fuck / Moyen.
    func framesPerSecond(screen: NSScreen?) -> Int {
        let maxFps = max(60, screen?.maximumFramesPerSecond ?? 60)
        return fpsCap == 0 ? maxFps : min(fpsCap, maxFps)
    }

    /// Règle la vue (format, MSAA, EDR, cadence) ; à appeler avant de construire le renderer qui lui correspond.
    @MainActor
    func apply(to view: MTKView, device: MTLDevice) {
        view.colorPixelFormat = colorFormat
        view.depthStencilPixelFormat = depthFormat
        view.sampleCount = resolvedSampleCount(device)
        view.preferredFramesPerSecond = framesPerSecond(screen: view.window?.screen ?? NSScreen.main)
        if let layer = view.layer as? CAMetalLayer {
            layer.wantsExtendedDynamicRangeContent = edr
            /* sRGB étendu non linéaire : 0…1 identique au SDR, au-delà de 1 les lueurs montent dans la marge EDR. */
            layer.colorspace = CGColorSpace(name: edr ? CGColorSpace.extendedSRGB : CGColorSpace.sRGB)
        }
    }
}

/// Format et MSAA de la passe principale ; toutes les pipelines qui y dessinent les reprennent.
enum RenderTarget {
    nonisolated(unsafe) static var colorFormat: MTLPixelFormat = .bgra8Unorm
    nonisolated(unsafe) static var depthFormat: MTLPixelFormat = .depth32Float
    nonisolated(unsafe) static var sampleCount: Int = 1

    static func configure(_ p: GfxProfile, device: MTLDevice) {
        colorFormat = p.colorFormat
        depthFormat = p.depthFormat
        sampleCount = p.resolvedSampleCount(device)
    }

    static func apply(_ d: MTLRenderPipelineDescriptor) {
        d.colorAttachments[0].pixelFormat = colorFormat
        d.depthAttachmentPixelFormat = depthFormat
        d.rasterSampleCount = sampleCount
    }
}
