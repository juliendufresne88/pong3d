import Foundation

/// Histoires de la ligue (A1). Interface stable : `StoryBook.pick(category:key:) -> String`.
/// Format de stories.json : { "catégorie": { "clé": ["variante 1", "variante 2", …], "*": [ … repli … ] } }
/// Catégories prévues : "pays" (code CNO), "arene" (0…26), "joueur" (index perso), "situation"
/// (avant-match, balle-de-match, remontee, defaite, victoire, coupe, planete), "news".
/// Ordre de chargement : contrib/alpha-1.0/A1-histoires/stories.json (livraison de Monsieur Bonheur),
/// sinon assets/text/stories.json (provisoire minimal), sinon le bundle. Jamais deux fois de suite la même variante.
enum StoryBook {
    nonisolated(unsafe) private static var db: [String: [String: [String]]] = [:]
    nonisolated(unsafe) private static var loadedFrom = ""
    nonisolated(unsafe) private static var last: [String: Int] = [:]
    nonisolated(unsafe) private static var rng: UInt64 = 0x9E3779B97F4A7C15

    static var source: String { load(); return loadedFrom }

    static func reload() { db = [:]; loadedFrom = ""; load() }

    private static func load() {
        if !loadedFrom.isEmpty { return }
        var paths: [String] = []
        if let r = Bundle.main.resourceURL { paths.append(r.appendingPathComponent("text/stories.json").path) }
        paths.append(NSHomeDirectory() + "/Pong3D/steam-prep-20261130/demo-src/assets/text/stories.json")
        paths.append(NSHomeDirectory() + "/Pong3D/assets/text/stories.json")
        for p in paths {
            guard let d = FileManager.default.contents(atPath: p),
                  let obj = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { continue }
            var out: [String: [String: [String]]] = [:]
            for (cat, v) in obj {
                guard let m = v as? [String: Any] else { continue }
                var cm: [String: [String]] = [:]
                for (k, arr) in m {
                    if let a = arr as? [String] { cm[k] = a }
                    else if let s = arr as? String { cm[k] = [s] }
                }
                out[cat] = cm
            }
            if !out.isEmpty { db = out; loadedFrom = p; return }
        }
        loadedFrom = "(aucun)"
    }

    /// Une variante pour (catégorie, clé) ; repli sur la clé "*" de la catégorie, sinon "".
    static func pick(category: String, key: String) -> String {
        load()
        guard let cat = db[category] else { return "" }
        let k = (cat[key]?.isEmpty == false) ? key : "*"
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
}
