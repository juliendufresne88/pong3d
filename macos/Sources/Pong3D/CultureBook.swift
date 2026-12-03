import Foundation

/// Fiche culturelle d'un pays ou d'une arène (`assets/text/countries_culture.json`).
struct CultureCard {
    var name: String
    var sports: [String]
    var garments: [String]
    var materials: [String]
    var motifs: [String]
    var skin: [String]
    var hair: [String]
    var textures: [String]
    var crowdSound: String
    var ballFxId: String
    var ballFxName: String
    var ballFxDetail: String
    var nods: [String]
}

/// Lecture réelle de la recherche culturelle. « QC » et « QUE » ouvrent la même fiche.
enum CultureBook {
    nonisolated(unsafe) private static var countries: [String: CultureCard] = [:]
    nonisolated(unsafe) private static var arenas: [String: CultureCard] = [:]
    nonisolated(unsafe) private static var aliases: [String: String] = [:]
    nonisolated(unsafe) private static var loadedFrom = ""

    static var source: String { load(); return loadedFrom }
    static var countryCount: Int { load(); return countries.count }
    static var arenaCount: Int { load(); return arenas.count }

    static func reload() {
        countries = [:]; arenas = [:]; aliases = [:]; loadedFrom = ""
        load()
    }

    private static func load() {
        if !loadedFrom.isEmpty { return }
        let paths = PongTextAssets.resolve([
            "assets/text/countries_culture.json",
            "text/countries_culture.json"
        ])
        for p in paths {
            guard let d = FileManager.default.contents(atPath: p),
                  let obj = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { continue }
            var pays: [String: CultureCard] = [:]
            var salles: [String: CultureCard] = [:]
            if let raw = obj["pays"] as? [String: Any] {
                for (k, v) in raw {
                    if k.hasPrefix("_") { continue }
                    if let card = parse(v, fallback: k) { pays[k] = card }
                }
            }
            if let raw = obj["arenes"] as? [String: Any] {
                for (k, v) in raw {
                    if k.hasPrefix("_") { continue }
                    if let card = parse(v, fallback: k) { salles[k] = card }
                }
            }
            var alias: [String: String] = ["QC": "QUE", "QUE": "QUE"]
            if let raw = obj["alias_drapeaux"] as? [String: String] {
                for (k, v) in raw { alias[k.uppercased()] = v.uppercased() }
            }
            if !pays.isEmpty {
                countries = pays
                arenas = salles
                aliases = alias
                loadedFrom = p
                return
            }
        }
        loadedFrom = "(aucun)"
    }

    private static func strings(_ any: Any?, _ key: String) -> [String] {
        guard let m = any as? [String: Any] else { return [] }
        if let a = m[key] as? [String] { return a }
        if let s = m[key] as? String, !s.isEmpty { return [s] }
        return []
    }

    private static func parse(_ any: Any, fallback: String) -> CultureCard? {
        guard let m = any as? [String: Any] else { return nil }
        let foule = m["foule"]
        let teint = m["teint"]
        let fx = m["effet_balle"] as? [String: Any]
        let textures: [String] = {
            if let a = m["textures"] as? [String] { return a }
            if let a = m["textures"] as? [[String: Any]] {
                return a.compactMap { row in
                    let id = row["id"] as? String ?? ""
                    let usage = row["usage"] as? String ?? ""
                    if id.isEmpty { return usage.isEmpty ? nil : usage }
                    return usage.isEmpty ? id : "\(id) (\(usage))"
                }
            }
            return []
        }()
        return CultureCard(
            name: (m["nom"] as? String) ?? fallback,
            sports: strings(m, "sports"),
            garments: strings(foule, "vetements"),
            materials: strings(foule, "matieres"),
            motifs: strings(foule, "motifs"),
            skin: strings(teint, "peau"),
            hair: strings(teint, "cheveux"),
            textures: textures,
            crowdSound: (m["son_foule"] as? String) ?? "",
            ballFxId: (fx?["id"] as? String) ?? "",
            ballFxName: (fx?["nom"] as? String) ?? "",
            ballFxDetail: (fx?["detail"] as? String) ?? "",
            nods: strings(m, "clins_doeil")
        )
    }

    /// Code drapeau normalisé. « QC » et « QUE » donnent « QUE ».
    static func canonicalCode(_ code: String) -> String {
        load()
        let u = code.uppercased()
        if let a = aliases[u] { return a }
        if u == "QC" { return "QUE" }
        return u
    }

    static func card(code: String) -> CultureCard? {
        load()
        let key = canonicalCode(code)
        return countries[key] ?? countries[code.uppercased()]
    }

    /// Index d'arène 0…26, le même que `pg_arena_name`.
    static func arena(_ index: Int) -> CultureCard? {
        load()
        return arenas[String(index)]
    }
}
