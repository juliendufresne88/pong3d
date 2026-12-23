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
    nonisolated(unsafe) private static var hdriDecoding = false
    nonisolated(unsafe) private static var loader: MTKTextureLoader?
    nonisolated(unsafe) private static var cache: [String: PongMaterial] = [:]
    nonisolated(unsafe) private static var hdriCache: [String: MTLTexture] = [:]
    nonisolated(unsafe) private static var fileCache: [String: MTLTexture] = [:]
    nonisolated(unsafe) private static var hdriMiss: Set<String> = []
    nonisolated(unsafe) private static var matPending: Set<String> = []
    nonisolated(unsafe) private static var hdriPending: Set<String> = []
    private static let lock = NSLock()
    private static let loadQueue = DispatchQueue(label: "pong3d.textures", qos: .userInitiated, attributes: .concurrent)
    nonisolated(unsafe) private static var aliases: [String: String] = [:]
    nonisolated(unsafe) private static var flat: (albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture, metal: MTLTexture)?
    nonisolated(unsafe) static private(set) var sampler: MTLSamplerState?
    nonisolated(unsafe) private static var samplerAnisotropy = 0
    nonisolated(unsafe) static private(set) var neutralEnv: MTLTexture?
    nonisolated(unsafe) static private(set) var root: String = ""
    nonisolated(unsafe) static private(set) var hdriRoot: String = ""

    static func configure(device dev: MTLDevice) {
        if device != nil { return }
        device = dev
        loader = MTKTextureLoader(device: dev)
        let roots = AppPaths.assetDirs("textures-cc0")
        root = roots.first { FileManager.default.fileExists(atPath: $0 + "/index.json") } ?? roots.last!
        // Le paquet prime : Contents/Resources/hdri-cc0 avant le dépôt ou le dossier maison.
        var hdriCandidates: [String] = []
        if let bundled = Bundle.main.resourceURL?.appendingPathComponent("hdri-cc0").path {
            hdriCandidates.append(bundled)
        }
        let sibling = URL(fileURLWithPath: root).deletingLastPathComponent().appendingPathComponent("hdri-cc0").path
        for c in [sibling] + AppPaths.assetDirs("hdri-cc0") where !hdriCandidates.contains(c) {
            hdriCandidates.append(c)
        }
        hdriRoot = hdriCandidates.first { FileManager.default.fileExists(atPath: $0 + "/index.json") } ?? sibling
        setAnisotropy(8)
        flat = (solid(dev, 0xFF9A9A9A), solid(dev, 0xFFFF8080), solid(dev, 0xFFB0B0B0), solid(dev, 0xFFFFFFFF), solid(dev, 0xFF000000))
        neutralEnv = solid(dev, 0xFF3A3A3A)
        loadAliases()
        for n in ["hdri-lutte", "hdri-cirque", "hdri-stade", "hdri-orlando"] { _ = hdri(n) }
    }

    /// Échantillonneur répété des matériaux PBR (4× Léger, 8× Moyen, 16× Hard as Fuck).
    static func setAnisotropy(_ n: Int) {
        guard let device else { return }
        let a = max(1, min(16, n))
        if sampler != nil && samplerAnisotropy == a { return }
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
        sd.sAddressMode = .repeat; sd.tAddressMode = .repeat; sd.maxAnisotropy = a
        sampler = device.makeSamplerState(descriptor: sd)
        samplerAnisotropy = a
    }

    /// Décode en arrière-plan les sols, métaux, verres et reflets de toutes les arènes (Hard as Fuck : la mémoire le permet),
    /// pour que le passage d'une arène à l'autre n'attende jamais un JPEG.
    static func preloadArenaKits() {
        var mats = Set<String>(), envs = Set<String>()
        for kit in 0..<32 {
            mats.insert(Cc0Pack.court(kit: kit))
            mats.insert(Cc0Pack.metal(kit: kit))
            envs.insert(Cc0Pack.arenaHdri(kit: kit))
            for w in 0..<5 { mats.insert(Cc0Pack.glass(world: w, kit: kit)) }
        }
        for m in mats.sorted() { _ = material(m) }
        for e in envs.sorted() { _ = hdri(e) }
    }

    /// Carte hors pack (Terre, lumières de nuit) : décodée une fois, gardée pour les renderers suivants (changement de palier).
    static func file(_ path: String, srgb: Bool = false) -> MTLTexture? {
        let key = (srgb ? "s:" : "l:") + path
        lock.lock()
        if let t = fileCache[key] { lock.unlock(); return t }
        lock.unlock()
        guard let t = loadAbsolute(path, srgb: srgb) else { return nil }
        lock.lock(); fileCache[key] = t; lock.unlock()
        return t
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

    /// Équirectangulaire d'intro / de reflet. Chargé hors du fil principal : nil tant que le JPEG n'est pas décodé
    /// (ou s'il manque), l'appelant garde alors le ciel procédural. `wait: true` bloque (captures de contrôle).
    static func hdri(_ name: String, wait: Bool = false) -> MTLTexture? {
        lock.lock()
        if let t = hdriCache[name] { lock.unlock(); return t }
        if hdriMiss.contains(name) || loader == nil || hdriRoot.isEmpty { lock.unlock(); return nil }
        if !wait && hdriPending.contains(name) { lock.unlock(); return nil }
        hdriPending.insert(name)
        lock.unlock()
        let path = hdriRoot + "/" + name + "/latlong.jpg"
        func work() -> MTLTexture? {
            let t: MTLTexture?
            if !hdriDecoding, GfxProfile.current.anisotropy >= 16, let device {
                hdriDecoding = true
                let half = KrackheadHdriDecode.linearHalf(name)
                hdriDecoding = false
                if let half,
                   let made = KrackheadM5Ceiling.hdriFloat(device, width: half.width, height: half.height, halfRGBA: half.rgba) {
                    fillHdriMips(made, width: half.width, height: half.height, halfRGBA: half.rgba)
                    t = made
                } else {
                    t = FileManager.default.fileExists(atPath: path) ? loadAbsolute(path, srgb: true) : nil
                }
            } else {
                t = FileManager.default.fileExists(atPath: path) ? loadAbsolute(path, srgb: true) : nil
            }
            lock.lock()
            if let t { hdriCache[name] = t } else { hdriMiss.insert(name) }
            hdriPending.remove(name)
            lock.unlock()
            return t
        }
        if wait { return work() }
        loadQueue.async { _ = work() }
        return nil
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

    /// Matériau PBR. Le décodage des six JPEG se fait hors du fil principal : tant qu'il n'est pas prêt, renvoie un repli
    /// neutre (`isFallback`), non mis en cache, et le dessin reste sur les lots plats. `wait: true` bloque jusqu'au chargement.
    static func material(_ requested: String, wait: Bool = false) -> PongMaterial {
        guard device != nil, let flat else { fatalError("TextureLibrary.configure(device:) non appelé") }
        lock.lock()
        if let m = cache[requested] { lock.unlock(); return m }
        let busy = matPending.contains(requested)
        if !wait && busy { lock.unlock(); return placeholder(requested, flat) }
        matPending.insert(requested)
        lock.unlock()
        if wait { return buildMaterial(requested, flat) }
        loadQueue.async { _ = buildMaterial(requested, flat) }
        return placeholder(requested, flat)
    }

    private typealias Flat = (albedo: MTLTexture, normal: MTLTexture, rough: MTLTexture, ao: MTLTexture, metal: MTLTexture)

    private static func placeholder(_ requested: String, _ flat: Flat) -> PongMaterial {
        PongMaterial(name: "repli", requested: requested, albedo: flat.albedo, normal: flat.normal, rough: flat.rough,
                     ao: flat.ao, metal: flat.metal, opacity: nil, isFallback: true, source: "procédural")
    }

    private static func buildMaterial(_ requested: String, _ flat: Flat) -> PongMaterial {
        lock.lock(); let key = resolve(requested); lock.unlock()
        let m: PongMaterial
        /* Albedo = couleur encodée sRGB : décodé en linéaire par le GPU. Normale, rugosité, AO, métal restent des données. */
        if let key, let a = load(key + "/albedo.jpg", srgb: true) {
            m = PongMaterial(name: key, requested: requested, albedo: a,
                             normal: load(key + "/normal.jpg", srgb: false) ?? flat.normal,
                             rough: load(key + "/rough.jpg", srgb: false) ?? flat.rough,
                             ao: load(key + "/ao.jpg", srgb: false) ?? flat.ao,
                             metal: load(key + "/metal.jpg", srgb: false) ?? flat.metal,
                             opacity: load(key + "/opacity.jpg", srgb: false),
                             isFallback: key != requested, source: key)
        } else {
            m = placeholder(requested, flat)
        }
        lock.lock()
        cache[requested] = m
        matPending.remove(requested)
        lock.unlock()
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
        #if DEBUG
        let base = NSHomeDirectory() + "/Pong3D/contrib/"
        for p in ["alpha-1.0/A3-arenes-tables-x2/textures-wishlist.txt", "sections-20261130/06-phare/textures-wishlist.txt",
                  "alpha-1.0/06-phare/textures-wishlist.txt", "alpha-1.0/A2-ville-aretes/textures-wishlist.txt", "alpha-1.0/A1-histoires/textures-wishlist.txt"] {
            guard let s = try? String(contentsOfFile: base + p, encoding: .utf8) else { continue }
            ingestAliases(s)
        }
        #endif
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

    /// Chaîne de mipmaps du HDRI rgba16Float. Le niveau 0 est déjà écrit par hdriFloat.
    private static func fillHdriMips(_ tex: MTLTexture, width: Int, height: Int, halfRGBA: [UInt16]) {
        var src = halfRGBA
        var sw = width
        var sh = height
        var level = 1
        while sw > 1 || sh > 1 {
            let dw = max(1, sw / 2)
            let dh = max(1, sh / 2)
            var dst = [UInt16](repeating: 0, count: dw * dh * 4)
            for y in 0..<dh {
                for x in 0..<dw {
                    for c in 0..<4 {
                        var sum: Float = 0
                        var n: Float = 0
                        for oy in 0..<2 {
                            for ox in 0..<2 {
                                let sx = min(sw - 1, x * 2 + ox)
                                let sy = min(sh - 1, y * 2 + oy)
                                sum += Float(Float16(bitPattern: src[(sy * sw + sx) * 4 + c]))
                                n += 1
                            }
                        }
                        dst[(y * dw + x) * 4 + c] = Float16(sum / max(n, 1)).bitPattern
                    }
                }
            }
            dst.withUnsafeBytes { raw in
                guard let base = raw.baseAddress else { return }
                tex.replace(region: MTLRegionMake2D(0, 0, dw, dh), mipmapLevel: level,
                            withBytes: base, bytesPerRow: dw * 8)
            }
            src = dst
            sw = dw
            sh = dh
            level += 1
        }
    }

    private static func loadAbsolute(_ path: String, srgb: Bool) -> MTLTexture? {
        guard FileManager.default.fileExists(atPath: path), let loader else { return nil }
        let opts: [MTKTextureLoader.Option: Any] = [.SRGB: srgb, .generateMipmaps: true, .allocateMipmaps: true,
                                                    .textureStorageMode: MTLStorageMode.private.rawValue]
        return try? loader.newTexture(URL: URL(fileURLWithPath: path), options: opts)
    }

    /// Couleur unie avec toute la chaîne de mipmaps : les samplers PBR filtrent les niveaux.
    private static func solid(_ dev: MTLDevice, _ argb: UInt32) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 4, height: 4, mipmapped: true)
        let t = dev.makeTexture(descriptor: d)!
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
}
