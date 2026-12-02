import Foundation
import Metal
import MetalKit

/// Matériau PBR chargé depuis assets/textures-cc0 (Poly Haven / ambientCG, CC0).
/// `albedo` n'est jamais nil (repli procédural) ; normal / rough / ao / opacity peuvent manquer → repli neutre.
final class PongMaterial {
    let name: String
    let requested: String
    let albedo: MTLTexture
    let normal: MTLTexture
    let rough: MTLTexture
    let ao: MTLTexture
    let opacity: MTLTexture?
    let isFallback: Bool
    let source: String
    init(name: String, requested: String, albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture,
         opacity: MTLTexture?, isFallback: Bool, source: String) {
        self.name = name; self.requested = requested; self.albedo = albedo; self.normal = normal; self.rough = rough
        self.ao = ao; self.opacity = opacity; self.isFallback = isFallback; self.source = source
    }
    /// Lie les textures aux index standard : 0 albedo, 1 normal, 2 rough, 3 ao (fragment).
    func bind(_ enc: MTLRenderCommandEncoder, base: Int = 0) {
        enc.setFragmentTexture(albedo, index: base)
        enc.setFragmentTexture(normal, index: base + 1)
        enc.setFragmentTexture(rough, index: base + 2)
        enc.setFragmentTexture(ao, index: base + 3)
    }
}

/// Bibliothèque de textures partagée par toutes les sections.
///   TextureLibrary.configure(device:)            (fait par le Renderer)
///   TextureLibrary.material("bois-parquet")      → PongMaterial (jamais nil, repli si absent)
///   TextureLibrary.names                          → matériaux disponibles
///   TextureLibrary.sampler                        → échantillonneur répété, mipmaps, anisotrope ×8
/// Repli, dans l'ordre : nom exact → alias des listes de souhaits (« souhait -> matériau ») →
/// mot-clé (bois, beton, metal, tissu, brique, cuir, sable…) → texture procédurale neutre.
enum TextureLibrary {
    nonisolated(unsafe) private static var device: MTLDevice?
    nonisolated(unsafe) private static var loader: MTKTextureLoader?
    nonisolated(unsafe) private static var cache: [String: PongMaterial] = [:]
    nonisolated(unsafe) private static var aliases: [String: String] = [:]
    nonisolated(unsafe) private static var flat: (albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture)?
    nonisolated(unsafe) static private(set) var sampler: MTLSamplerState?
    nonisolated(unsafe) static private(set) var root: String = ""

    static func configure(device dev: MTLDevice) {
        if device != nil { return }
        device = dev
        loader = MTKTextureLoader(device: dev)
        var roots: [String] = []
        if let r = Bundle.main.resourceURL { roots.append(r.appendingPathComponent("textures-cc0").path) }
        roots.append(NSHomeDirectory() + "/Pong3D/assets/textures-cc0")
        root = roots.first { FileManager.default.fileExists(atPath: $0 + "/index.json") } ?? roots.last!
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
        sd.sAddressMode = .repeat; sd.tAddressMode = .repeat; sd.maxAnisotropy = 8
        sampler = dev.makeSamplerState(descriptor: sd)
        flat = (solid(dev, 0xFF9A9A9A), solid(dev, 0xFFFF8080), solid(dev, 0xFFB0B0B0), solid(dev, 0xFFFFFFFF))
        loadAliases()
    }

    /// Matériaux présents sur le disque (dossiers avec albedo.jpg).
    static var names: [String] {
        let fm = FileManager.default
        return ((try? fm.contentsOfDirectory(atPath: root)) ?? []).filter { fm.fileExists(atPath: root + "/" + $0 + "/albedo.jpg") }.sorted()
    }

    /// Lignes de crédit pour l'écran CREDITS (lu dans index.json).
    static var credits: [String] {
        guard let d = FileManager.default.contents(atPath: root + "/index.json"),
              let j = try? JSONSerialization.jsonObject(with: d) as? [String: [String: Any]] else { return [] }
        return j.keys.sorted().map { k in
            let v = j[k]!
            let a = (v["authors"] as? [String])?.joined(separator: ", ") ?? ""
            return "\(v["title"] ?? k) — \(v["source"] ?? "") (\(v["license"] ?? "CC0")) \(a)"
        }
    }

    static func material(_ requested: String) -> PongMaterial {
        if let m = cache[requested] { return m }
        guard let dev = device, let flat else { fatalError("TextureLibrary.configure(device:) non appelé") }
        let key = resolve(requested)
        var m: PongMaterial
        if let key, let a = load(key + "/albedo.jpg", srgb: false) {
            m = PongMaterial(name: key, requested: requested, albedo: a,
                             normal: load(key + "/normal.jpg", srgb: false) ?? flat.normal,
                             rough: load(key + "/rough.jpg", srgb: false) ?? flat.rough,
                             ao: load(key + "/ao.jpg", srgb: false) ?? flat.ao,
                             opacity: load(key + "/opacity.jpg", srgb: false),
                             isFallback: key != requested, source: key)
        } else {
            _ = dev
            m = PongMaterial(name: "repli", requested: requested, albedo: flat.albedo, normal: flat.normal, rough: flat.rough,
                             ao: flat.ao, opacity: nil, isFallback: true, source: "procédural")
        }
        cache[requested] = m
        return m
    }

    private static func resolve(_ n: String) -> String? {
        let fm = FileManager.default
        func has(_ k: String) -> Bool { fm.fileExists(atPath: root + "/" + k + "/albedo.jpg") }
        if has(n) { return n }
        if let a = aliases[n], has(a) { return a }
        let l = n.lowercased().folding(options: .diacriticInsensitive, locale: nil)
        let kw: [(String, String)] = [("gratte", "facade-verre"), ("facade", "facade-verre"), ("parquet", "bois-parquet"), ("bois", "bois-vieux"), ("wood", "bois-vieux"), ("gradin", "beton-brosse"),
                                      ("beton", "beton"), ("concrete", "beton"), ("metal", "metal-plaque"), ("acier", "metal-plaque"),
                                      ("rouille", "metal-rouille"), ("tole", "tole-ondulee"), ("brique", "brique"), ("brick", "brique"),
                                      ("platre", "platre"), ("mur", "platre"), ("tissu", "tissu-jersey"), ("maillot", "tissu-jersey"),
                                      ("fabric", "tissu-jersey"), ("cuir", "cuir-brun"), ("sable", "sable"), ("plage", "sable"),
                                      ("herbe", "herbe"), ("neige", "neige"), ("marbre", "marbre"), ("pierre", "pierre"),
                                      ("asphalte", "asphalte"), ("rue", "asphalte"), ("filet", "filet"), ("liege", "liege"),
                                      ("plastique", "plastique"), ("carbone", "tissu-carbone"), ("gratte", "facade-verre"),
                                      ("facade", "facade-verre"), ("verre", "facade-verre"), ("table", "bois-raquette"),
                                      ("raquette", "liege"), ("sol", "beton-sol-peint"), ("toit", "toit-tuiles")]
        for (k, v) in kw where l.contains(k) && has(v) { return v }
        return nil
    }

    /// Listes de souhaits des sections : « souhait -> matériau » (ou « souhait source:id » : servi par fetch.py).
    private static func loadAliases() {
        let base = NSHomeDirectory() + "/Pong3D/contrib/"
        for p in ["alpha-1.0/A3-arenes-tables-x2/textures-wishlist.txt", "sections-20261130/06-phare/textures-wishlist.txt",
                  "alpha-1.0/06-phare/textures-wishlist.txt", "alpha-1.0/A2-ville-aretes/textures-wishlist.txt", "alpha-1.0/A1-histoires/textures-wishlist.txt"] {
            guard let s = try? String(contentsOfFile: base + p, encoding: .utf8) else { continue }
            for raw in s.split(separator: "\n") {
                let l = raw.split(separator: "#").first.map(String.init)?.trimmingCharacters(in: .whitespaces) ?? ""
                if let r = l.range(of: "->") {
                    let a = l[..<r.lowerBound].trimmingCharacters(in: .whitespaces), b = l[r.upperBound...].trimmingCharacters(in: .whitespaces)
                    if !a.isEmpty && !b.isEmpty { aliases[a] = b }
                } else {
                    let parts = l.split(whereSeparator: { $0 == " " || $0 == "\t" })
                    if parts.count >= 2, parts[1].contains(":") { aliases[String(parts[0])] = String(parts[0]) }
                }
            }
        }
    }

    private static func load(_ rel: String, srgb: Bool) -> MTLTexture? {
        let p = root + "/" + rel
        guard FileManager.default.fileExists(atPath: p), let loader else { return nil }
        let opts: [MTKTextureLoader.Option: Any] = [.SRGB: srgb, .generateMipmaps: true, .allocateMipmaps: true,
                                                    .textureStorageMode: MTLStorageMode.private.rawValue]
        return try? loader.newTexture(URL: URL(fileURLWithPath: p), options: opts)
    }

    private static func solid(_ dev: MTLDevice, _ argb: UInt32) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 4, height: 4, mipmapped: false)
        let t = dev.makeTexture(descriptor: d)!
        var px = [UInt32](repeating: argb, count: 16)
        t.replace(region: MTLRegionMake2D(0, 0, 4, 4), mipmapLevel: 0, withBytes: &px, bytesPerRow: 16)
        return t
    }
}
