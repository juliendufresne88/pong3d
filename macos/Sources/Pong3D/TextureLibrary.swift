import Foundation
import Metal
import MetalKit

/// Matériau PBR chargé depuis assets/textures-cc0 (Poly Haven / ambientCG, CC0).
/// `albedo` n'est jamais nil (repli procédural) ; normal / rough / ao / metal / opacity
/// manquants deviennent un repli neutre (normale plate, rugosité moyenne, métal 0, AO 1).
final class PongMaterial {
    let name: String
    let requested: String
    let albedo: MTLTexture
    let normal: MTLTexture
    let rough: MTLTexture
    let ao: MTLTexture
    let metal: MTLTexture
    let opacity: MTLTexture?
    let isFallback: Bool
    let source: String
    init(name: String, requested: String, albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture,
         metal: MTLTexture, opacity: MTLTexture?, isFallback: Bool, source: String) {
        self.name = name; self.requested = requested; self.albedo = albedo; self.normal = normal; self.rough = rough
        self.ao = ao; self.metal = metal; self.opacity = opacity; self.isFallback = isFallback; self.source = source
    }
    /// Lie les textures aux index standard : 0 albedo, 1 normal, 2 rough, 3 ao (fragment).
    /// Le métal n'est pas lié ici : les appelleurs historiques n'occupent que 0…3.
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
///   TextureLibrary.hdri("hdri-stade")             → équirectangulaire, ou nil si le JPEG manque
/// Repli, dans l'ordre : nom exact → alias (aliases.txt + listes de souhaits) →
/// mot-clé (bois, beton, metal, tissu, brique, cuir, sable…) → texture procédurale neutre.
enum TextureLibrary {
    nonisolated(unsafe) private static var device: MTLDevice?
    nonisolated(unsafe) private static var loader: MTKTextureLoader?
    nonisolated(unsafe) private static var cache: [String: PongMaterial] = [:]
    nonisolated(unsafe) private static var hdriCache: [String: MTLTexture] = [:]
    nonisolated(unsafe) private static var hdriMiss: Set<String> = []
    nonisolated(unsafe) private static var aliases: [String: String] = [:]
    nonisolated(unsafe) private static var flat: (albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture, metal: MTLTexture)?
    nonisolated(unsafe) static private(set) var sampler: MTLSamplerState?
    nonisolated(unsafe) static private(set) var neutralEnv: MTLTexture?
    nonisolated(unsafe) static private(set) var wear: MTLTexture?
    nonisolated(unsafe) static private(set) var characters: MTLTexture?
    nonisolated(unsafe) static private(set) var root: String = ""
    nonisolated(unsafe) static private(set) var hdriRoot: String = ""

    static func configure(device dev: MTLDevice) {
        if device != nil { return }
        device = dev
        loader = MTKTextureLoader(device: dev)
        var roots: [String] = []
        if let r = Bundle.main.resourceURL { roots.append(r.appendingPathComponent("textures-cc0").path) }
        roots.append(NSHomeDirectory() + "/Pong3D/assets/textures-cc0")
        let cwd = FileManager.default.currentDirectoryPath
        roots.append(cwd + "/assets/textures-cc0")
        roots.append(cwd + "/../assets/textures-cc0")
        root = roots.first { FileManager.default.fileExists(atPath: $0 + "/index.json") } ?? roots.last!
        let sibling = URL(fileURLWithPath: root).deletingLastPathComponent().appendingPathComponent("hdri-cc0").path
        var hdriCandidates: [String] = []
        if let r = Bundle.main.resourceURL {
            hdriCandidates.append(r.appendingPathComponent("hdri-cc0").path)
        }
        hdriCandidates.append(contentsOf: [sibling, NSHomeDirectory() + "/Pong3D/assets/hdri-cc0", cwd + "/assets/hdri-cc0"])
        hdriRoot = hdriCandidates.first { FileManager.default.fileExists(atPath: $0 + "/index.json") } ?? sibling
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
        sd.sAddressMode = .repeat; sd.tAddressMode = .repeat; sd.maxAnisotropy = 8
        sampler = dev.makeSamplerState(descriptor: sd)
        flat = (solid(dev, 0xFF9A9A9A), solid(dev, 0xFFFF8080), solid(dev, 0xFFB0B0B0), solid(dev, 0xFFFFFFFF), solid(dev, 0xFF000000))
        neutralEnv = solid(dev, 0xFF3A3A3A)
        wear = makeWear(dev)
        loadAliases()
        let devForChars = dev
        DispatchQueue.global(qos: .utility).async {
            if let atlas = makeCharacters(devForChars) {
                characters = atlas
            }
        }
    }

    /// Matériaux présents sur le disque (dossiers avec albedo.jpg).
    static var names: [String] {
        let fm = FileManager.default
        return ((try? fm.contentsOfDirectory(atPath: root)) ?? []).filter { fm.fileExists(atPath: root + "/" + $0 + "/albedo.jpg") }.sorted()
    }

    /// Lignes de crédit pour l'écran CREDITS (index des matériaux, puis des HDRI).
    static var credits: [String] {
        creditLines(root + "/index.json") + creditLines(hdriRoot + "/index.json")
    }

    /// Noms d'HDRI présents (dossier avec latlong.jpg). Vide si le pack n'est pas là.
    static var hdriNames: [String] {
        let fm = FileManager.default
        guard !hdriRoot.isEmpty else { return [] }
        return ((try? fm.contentsOfDirectory(atPath: hdriRoot)) ?? [])
            .filter { fm.fileExists(atPath: hdriRoot + "/" + $0 + "/latlong.jpg") }.sorted()
    }

    /// Équirectangulaire d'intro / de reflet. nil si le fichier manque : l'appelant garde le ciel procédural.
    static func hdri(_ name: String) -> MTLTexture? {
        if let t = hdriCache[name] { return t }
        if hdriMiss.contains(name) || loader == nil || hdriRoot.isEmpty { return nil }
        let path = hdriRoot + "/" + name + "/latlong.jpg"
        guard FileManager.default.fileExists(atPath: path), let t = loadAbsolute(path, srgb: false) else {
            hdriMiss.insert(name)
            return nil
        }
        hdriCache[name] = t
        return t
    }

    private static func creditLines(_ path: String) -> [String] {
        guard let d = FileManager.default.contents(atPath: path),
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
                             metal: load(key + "/metal.jpg", srgb: false) ?? flat.metal,
                             opacity: load(key + "/opacity.jpg", srgb: false),
                             isFallback: key != requested, source: key)
        } else {
            _ = dev
            m = PongMaterial(name: "repli", requested: requested, albedo: flat.albedo, normal: flat.normal, rough: flat.rough,
                             ao: flat.ao, metal: flat.metal, opacity: nil, isFallback: true, source: "procédural")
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
        let kw: [(String, String)] = [("herringbone", "parquet-gymnase"), ("gymnase", "parquet-gymnase"),
                                      ("piste-bleue", "piste-bleue"), ("running", "piste-bleue"),
                                      ("asphalte-piste", "asphalte-piste"), ("caoutchouc-gym", "caoutchouc-gym"),
                                      ("onyx", "onyx"), ("verre-nuit", "verre-nuit"), ("aluminium", "alu-brosse"),
                                      ("acier-brosse-argent", "acier-brosse-argent"),
                                      ("alu-brosse", "alu-brosse"), ("acier-brosse", "acier-brosse"),
                                      ("gratte", "facade-verre"), ("facade", "facade-verre"), ("parquet", "bois-parquet"), ("bois", "bois-vieux"), ("wood", "bois-vieux"), ("gradin", "beton-brosse"),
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

    /// aliases.txt du pack, puis listes de souhaits : « souhait -> matériau ».
    private static func loadAliases() {
        if let s = try? String(contentsOfFile: root + "/aliases.txt", encoding: .utf8) {
            ingestAliases(s)
        }
        let base = NSHomeDirectory() + "/Pong3D/contrib/"
        for p in ["alpha-1.0/A3-arenes-tables-x2/textures-wishlist.txt", "sections-20261130/06-phare/textures-wishlist.txt",
                  "alpha-1.0/06-phare/textures-wishlist.txt", "alpha-1.0/A2-ville-aretes/textures-wishlist.txt", "alpha-1.0/A1-histoires/textures-wishlist.txt"] {
            guard let s = try? String(contentsOfFile: base + p, encoding: .utf8) else { continue }
            ingestAliases(s)
        }
    }

    private static func ingestAliases(_ s: String) {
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

    private static func load(_ rel: String, srgb: Bool) -> MTLTexture? {
        loadAbsolute(root + "/" + rel, srgb: srgb)
    }

    private static func loadAbsolute(_ path: String, srgb: Bool) -> MTLTexture? {
        guard FileManager.default.fileExists(atPath: path), let loader else { return nil }
        let opts: [MTKTextureLoader.Option: Any] = [.SRGB: srgb, .generateMipmaps: true, .allocateMipmaps: true,
                                                    .textureStorageMode: MTLStorageMode.private.rawValue]
        guard let tex = try? loader.newTexture(URL: URL(fileURLWithPath: path), options: opts) else { return nil }
        return tex
    }

    /// Couleur unie avec toute la chaîne de mipmaps : les samplers PBR filtrent les niveaux.
    private static func solid(_ dev: MTLDevice, _ argb: UInt32) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 4, height: 4, mipmapped: true)
        guard let t = dev.makeTexture(descriptor: d) else {
            let one = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 1, height: 1, mipmapped: false)
            guard let tiny = dev.makeTexture(descriptor: one) else {
                preconditionFailure("Metal a refusé une texture 1×1")
            }
            var px = argb
            tiny.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: &px, bytesPerRow: 4)
            return tiny
        }
        var size = 4
        var level = 0
        while size >= 1 {
            var px = [UInt32](repeating: argb, count: size * size)
            t.replace(region: MTLRegionMake2D(0, 0, size, size), mipmapLevel: level, withBytes: &px, bytesPerRow: size * 4)
            if size == 1 { break }
            size /= 2
            level += 1
        }
        return t
    }

    /// Carte d'usure 1024² partagée (impacts + rayures). 0 = propre, 1 = marqué.
    private static func makeWear(_ dev: MTLDevice) -> MTLTexture? {
        let n = 1024
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: n, height: n, mipmapped: false)
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let t = dev.makeTexture(descriptor: d) else { return nil }
        var px = [UInt8](repeating: 0, count: n * n)
        for k in 0..<48 {
            let cx = (k * 97 + 13) % n
            let cy = (k * 57 + 29) % n
            let rad = 6 + (k % 5) * 4
            for y in (cy - rad)..<(cy + rad) {
                for x in (cx - rad)..<(cx + rad) where x >= 0 && y >= 0 && x < n && y < n {
                    let dx = x - cx, dy = y - cy
                    if dx * dx + dy * dy < rad * rad { px[y * n + x] = 220 }
                }
            }
        }
        for y in stride(from: 40, to: n, by: 70) {
            for x in 0..<n {
                let j = (x / 17 + y) % 11
                if j < 2 { px[y * n + x] = 140 }
            }
        }
        px.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                t.replace(region: MTLRegionMake2D(0, 0, n, n), mipmapLevel: 0, withBytes: base, bytesPerRow: n)
            }
        }
        t.label = "verre-usure"
        return t
    }

    /// 30 personnages : tranches 0…29 albédo, 30…59 ORM. Un seul texture2d_array.
    private static func makeCharacters(_ dev: MTLDevice) -> MTLTexture? {
        let s = 128, slices = 60
        let d = MTLTextureDescriptor()
        d.textureType = .type2DArray
        d.pixelFormat = .rgba8Unorm
        d.width = s
        d.height = s
        d.arrayLength = slices
        d.mipmapLevelCount = 1
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let t = dev.makeTexture(descriptor: d) else { return nil }
        var px = [UInt8](repeating: 255, count: s * s * 4)
        let pals: [(UInt8, UInt8, UInt8)] = [
            (20, 50, 160), (200, 30, 40), (0, 120, 60), (240, 200, 40), (120, 40, 160),
            (10, 10, 20), (180, 90, 40), (230, 230, 230), (40, 80, 40), (160, 20, 20)
        ]
        for slice in 0..<slices {
            let orm = slice >= 30
            let id = slice % 30
            let pal = pals[id % pals.count]
            for y in 0..<s {
                for x in 0..<s {
                    let i = (y * s + x) * 4
                    if orm {
                        let rough: UInt8 = (id % 3 == 0) ? 70 : 170
                        px[i] = 230
                        px[i + 1] = rough
                        px[i + 2] = (id % 5 == 0) ? 200 : 20
                        px[i + 3] = 255
                    } else {
                        let stripe = ((x + y) / (4 + id % 5)) % 2 == 0
                        px[i] = stripe ? pal.0 : 230
                        px[i + 1] = stripe ? pal.1 : 220
                        px[i + 2] = stripe ? pal.2 : 210
                        px[i + 3] = 255
                    }
                }
            }
            px.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    t.replace(region: MTLRegionMake2D(0, 0, s, s), mipmapLevel: 0, slice: slice,
                              withBytes: base, bytesPerRow: s * 4, bytesPerImage: s * s * 4)
                }
            }
        }
        t.label = "persos-30"
        return t
    }
}
