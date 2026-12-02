import Foundation

/// Histoires de la ligue (A1). Interface stable : `StoryBook.pick(category:key:) -> String`.
/// Format de stories.json : { "catégorie": { "clé": ["variante 1", "variante 2", …], "*": [ … repli … ] } }
/// Les clés ou catégories qui commencent par « _ » sont des notes, ignorées au chargement.
///
/// Catégories prévues :
/// - "pays" (code CNO : CAN, QUE, USA, …)
/// - "arene" (index 0…26, celui de `pg_arena_name`)
/// - "joueur" (index 0…29 ; aussi "0-bio", "0-manie", "0-citation")
/// - "situation" (avant-match, balle-de-match, remontee, defaite, victoire, coupe, planete)
/// - "news"
///
/// Ordre de chargement : contrib/alpha-1.0/A1-histoires/stories.json (livraison de Monsieur Bonheur),
/// sinon assets/text/stories.json (provisoire minimal), sinon le bundle.
/// Une variante ne revient jamais deux fois de suite (à nombre de variantes ≥ 2).
enum StoryBook {
    nonisolated(unsafe) private static var db: [String: [String: [String]]] = [:]
    nonisolated(unsafe) private static var loadedFrom = ""
    nonisolated(unsafe) private static var last: [String: Int] = [:]
    nonisolated(unsafe) private static var rng: UInt64 = 0x9E3779B97F4A7C15

    static var source: String { load(); return loadedFrom }

    static func reload() { db = [:]; loadedFrom = ""; load() }

    private static func load() {
        if !loadedFrom.isEmpty { return }
        var paths = [NSHomeDirectory() + "/Pong3D/contrib/alpha-1.0/A1-histoires/stories.json",
                     NSHomeDirectory() + "/Pong3D/assets/text/stories.json"]
        if let r = Bundle.main.resourceURL { paths.append(r.appendingPathComponent("text/stories.json").path) }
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
                    if let a = arr as? [String] { cm[k] = a }
                    else if let s = arr as? String { cm[k] = [s] }
                }
                if !cm.isEmpty { out[cat] = cm }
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

    // MARK: - Raccourcis A1 (bio / manie / citation d'un joueur)

    static func pays(_ code: String) -> String { pick(category: "pays", key: code) }
    static func arene(_ index: Int) -> String { pick(category: "arene", key: String(index)) }
    static func joueur(_ index: Int) -> String { pick(category: "joueur", key: String(index)) }
    static func bio(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-bio") }
    static func manie(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-manie") }
    static func citation(_ index: Int) -> String { pick(category: "joueur", key: "\(index)-citation") }
    static func situation(_ key: String) -> String { pick(category: "situation", key: key) }
    static func news() -> String { pick(category: "news", key: "*") }
}
