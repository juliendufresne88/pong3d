import Foundation
import Metal

/// Branche `TextureLibrary.material("nom")` sur le phare, sans que SectionPhare.swift
/// ou PhareTextures.swift aient à citer ce type (ils compilent donc seuls).
///
/// Si TextureLibrary.swift n'est pas dans la cible : **ne pas compiler ce fichier**.
/// Le phare s'en tient alors à son repli procédural (voir README).
///
/// Le symbole C est résolu au `configure` par `PhareMats.bindLibrary`.
@_cdecl("phare_bind_texture_library")
func phare_bind_texture_library(_ devPtr: UnsafeMutableRawPointer) {
    let device = Unmanaged<AnyObject>.fromOpaque(devPtr).takeUnretainedValue() as! MTLDevice
    TextureLibrary.configure(device: device)
    PhareMats.provider = { name, _ in
        let m = TextureLibrary.material(name)
        /* Repli plat de la bibliothèque → on laisse le procédural du phare, plus typé. */
        if m.isFallback && m.source == "procédural" { return nil }
        return PhareMatTex(name: m.name, albedo: m.albedo, normal: m.normal,
                           rough: m.rough, ao: m.ao, isFallback: m.isFallback)
    }
    if PhareMats.sampler == nil, let s = TextureLibrary.sampler {
        PhareMats.sampler = s
    }
}
