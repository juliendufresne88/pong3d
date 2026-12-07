import Foundation

/// Chemins de données texte : on remonte le répertoire courant, l'exécutable,
/// le bundle, puis `~/Pong3D`, pour lire le dépôt réel et pas seulement un chemin figé.
enum PongTextAssets {
    static func resolve(_ relatives: [String]) -> [String] {
        var roots: [String] = []
        var seen = Set<String>()
        func climb(_ start: String) {
            var p = URL(fileURLWithPath: start).standardizedFileURL
            for _ in 0..<10 {
                let s = p.path
                if !seen.insert(s).inserted { return }
                roots.append(s)
                let parent = p.deletingLastPathComponent()
                if parent.path == p.path { return }
                p = parent
            }
        }
        climb(FileManager.default.currentDirectoryPath)
        let exe = URL(fileURLWithPath: CommandLine.arguments.first ?? ".").deletingLastPathComponent().path
        climb(exe)
        if let r = Bundle.main.resourceURL { climb(r.path) }
        climb(NSHomeDirectory() + "/Pong3D")
        var out: [String] = []
        var got = Set<String>()
        for root in roots {
            for rel in relatives {
                let path = URL(fileURLWithPath: root).appendingPathComponent(rel).path
                if got.insert(path).inserted { out.append(path) }
            }
        }
        return out
    }
}

/// Histoires de la ligue (A1). Interface stable : `StoryBook.pick(category:key:) -> String`.
/// Format de stories.json : { "catégorie": { "clé": ["variante 1", "variante 2", …], "*": [ … repli … ] } }
/// Les clés ou catégories qui commencent par « _ » sont des notes, ignorées au chargement.
///
/// Catégories : "pays" (code CNO : CAN, QUE, USA, … ; « QC » est lu comme « QUE »),
/// "arene" (index 0…26), "joueur" (index, ou "0-bio" / "0-manie" / "0-citation"),
/// "situation", "news".
///
/// Ordre de chargement, au premier fichier qui se parse :
/// `contrib/alpha-1.0/A1-histoires/stories.json`, puis `assets/text/stories.json`,
/// puis `text/stories.json` dans le bundle. La recherche part du répertoire courant
/// et de l'exécutable, pas d'un seul dossier maison. Jamais deux fois de suite la même variante.
enum StoryBook {
    nonisolated(unsafe) private static var db: [String: [String: [String]]] = [:]
    nonisolated(unsafe) private static var loadedFrom = ""
    nonisolated(unsafe) private static var last: [String: Int] = [:]
    nonisolated(unsafe) private static var rng: UInt64 = 0x9E3779B97F4A7C15

    static var source: String { load(); return loadedFrom }

    static func reload() { db = [:]; loadedFrom = ""; load() }

    private static func load() {
        if !loadedFrom.isEmpty { return }
        var paths = PongTextAssets.resolve([
            "contrib/alpha-1.0/A1-histoires/stories.json",
            "assets/text/stories.json",
            "text/stories.json"
        ])
        paths.append(contentsOf: AppPaths.assetDirs("text").map { $0 + "/stories.json" })
        for p in paths {
            guard let d = FileManager.default.contents(atPath: p),
                  let obj = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { continue }
            var out: [String: [String: [String]]] = [:]
            for (cat, v) in obj {
                if cat.hasPrefix("_") { continue }
                guard let m = v as? [String: Any] else { continue }
                var cm: [String: [String]] = [:]
                for (k, arr) in m {
                    if k.hasPrefix("_") { continue }
                    if let a = arr as? [String], !a.isEmpty { cm[k] = a }
                    else if let s = arr as? String, !s.isEmpty { cm[k] = [s] }
                }
                if !cm.isEmpty { out[cat] = cm }
            }
            if !out.isEmpty { db = out; loadedFrom = p; return }
        }
        loadedFrom = "(aucun)"
    }

    /// « QC » et « QUE » désignent la même délégation dans les histoires de pays.
    private static func aliasKey(_ category: String, _ key: String, _ cat: [String: [String]]) -> String {
        if category == "pays" {
            let u = key.uppercased()
            if (u == "QC" || u == "QUE"), cat["QUE"]?.isEmpty == false, cat[key]?.isEmpty != false {
                return "QUE"
            }
        }
        return key
    }

    /// Une variante pour (catégorie, clé) ; repli sur la clé "*" de la catégorie, sinon "".
    static func pick(category: String, key: String) -> String {
        load()
        guard let cat = db[category] else { return "" }
        let asked = aliasKey(category, key, cat)
        let k = (cat[asked]?.isEmpty == false) ? asked : "*"
        guard let arr = cat[k], !arr.isEmpty else { return "" }
        let id = category + "/" + k
        rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17
        var i = Int(rng % UInt64(arr.count))
        if arr.count > 1, let l = last[id], l == i { i = (i + 1 + Int((rng >> 20) % UInt64(arr.count - 1))) % arr.count }
        last[id] = i
        return arr[i]
    }

    /// Toutes les clés d'une catégorie (pour faire défiler les news, etc.).
    static func keys(_ category: String) -> [String] { load(); return Array(db[category]?.keys ?? [:].keys).sorted() }

    static func pays(_ code: String) -> String { pick(category: "pays", key: code) }
    static func arene(_ index: Int) -> String { pick(category: "arene", key: String(index)) }
    static func joueur(_ index: Int) -> String { pick(category: "joueur", key: String(index)) }
    static func bio(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-bio") }
    static func manie(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-manie") }
    static func citation(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-citation") }
    static func situation(_ key: String) -> String { pick(category: "situation", key: key) }
    static func news() -> String { pick(category: "news", key: "*") }
}
