import CPong3D
import Foundation

/// Classement mondial : le réseau reste hors du fil de rendu. Le fichier local
/// (Application Support) est le cache hors ligne, versionné par le cœur.
final class LeaderboardNet: @unchecked Sendable {
    private let session: URLSession
    private var fetchFlight = false
    private var postFlight = false
    private var opened = false
    private var online = false
    private(set) var status = "Hors ligne — classement de cet appareil"

    init() {
        let cfg = URLSessionConfiguration.ephemeral
        cfg.timeoutIntervalForRequest = 4
        cfg.timeoutIntervalForResource = 6
        cfg.waitsForConnectivity = false
        session = URLSession(configuration: cfg)
    }

    static var endpoint: String {
        if let e = ProcessInfo.processInfo.environment["PONG_LEADERBOARD_URL"] { return e.trimmingCharacters(in: .whitespacesAndNewlines) }
        if let s = Bundle.main.object(forInfoDictionaryKey: "PongLeaderboardURL") as? String { return s.trimmingCharacters(in: .whitespacesAndNewlines) }
        return ""
    }

    /// URL http(s) utilisable. Vide, relative ou mal formée : classement local, sans requête ni crash.
    static var remoteBase: URL? {
        let raw = endpoint
        guard !raw.isEmpty, let url = URL(string: raw),
              let scheme = url.scheme?.lowercased(),
              scheme == "http" || scheme == "https",
              let host = url.host, !host.isEmpty else { return nil }
        return url
    }

    static var buildKey: String {
        if let e = ProcessInfo.processInfo.environment["PONG_LEADERBOARD_KEY"], !e.isEmpty { return e }
        if let s = Bundle.main.object(forInfoDictionaryKey: "PongLeaderboardKey") as? String, !s.isEmpty { return s }
        return "dev-pong3d-build-key"
    }

    static var fileURL: URL {
        if let e = ProcessInfo.processInfo.environment["PONG_LEADERBOARD_FILE"], !e.isEmpty {
            return URL(fileURLWithPath: e)
        }
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSTemporaryDirectory())
        return base.appendingPathComponent("Pong3D", isDirectory: true).appendingPathComponent("classement.json")
    }

    func load(_ game: UnsafeMutablePointer<PgGame>) {
        let url = Self.fileURL
        guard let data = try? Data(contentsOf: url), let text = String(data: data, encoding: .utf8) else {
            refreshStatus(game)
            return
        }
        let ok = text.withCString { pg_lb_import(game, $0) }
        if ok != 0 {
            let bak = url.deletingPathExtension().appendingPathExtension("json.bak")
            try? FileManager.default.removeItem(at: bak)
            try? FileManager.default.moveItem(at: url, to: bak)
        }
        refreshStatus(game)
    }

    func save(_ game: UnsafeMutablePointer<PgGame>) {
        guard pg_lb_dirty(game) != 0 else { return }
        var buf = [CChar](repeating: 0, count: 16384)
        let n = buf.withUnsafeMutableBufferPointer { pg_lb_export(game, $0.baseAddress, Int32($0.count)) }
        guard n > 0 else { return }
        let url = Self.fileURL
        try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        let data = Data(bytes: buf, count: Int(n))
        try? data.write(to: url, options: .atomic)
        pg_lb_clear_dirty(game)
    }

    /// À appeler sur le fil principal, une fois par image. Ne bloque jamais.
    func service(_ game: UnsafeMutablePointer<PgGame>) {
        let page = pg_menu_page(game)
        if page == Int32(PG_PAGE_BOARD) {
            if !opened { opened = true; fetch(game) }
        } else {
            opened = false
        }
        submitIfNeeded(game)
        refreshStatus(game)
    }

    private func refreshStatus(_ game: UnsafeMutablePointer<PgGame>) {
        if Self.remoteBase == nil {
            status = pg_lb_view_is_remote(game) != 0
                ? "Hors ligne — dernier classement enregistré"
                : "Hors ligne — classement de cet appareil"
            return
        }
        if fetchFlight {
            status = "Chargement du classement mondial…"
            return
        }
        if online {
            status = "Classement mondial"
        } else if pg_lb_view_is_remote(game) != 0 {
            status = "Hors ligne — dernier classement enregistré"
        } else {
            status = "Hors ligne — classement de cet appareil"
        }
    }

    private func fetch(_ game: UnsafeMutablePointer<PgGame>) {
        guard let base = Self.remoteBase, let url = URL(string: "/v1/leaderboard", relativeTo: base)?.absoluteURL else {
            refreshStatus(game)
            return
        }
        if fetchFlight { return }
        fetchFlight = true
        refreshStatus(game)
        nonisolated(unsafe) let gamePtr = game
        session.dataTask(with: url) { [weak self] data, resp, _ in
            let code = (resp as? HTTPURLResponse)?.statusCode ?? 0
            let payload = data
            DispatchQueue.main.async {
                guard let self else { return }
                self.fetchFlight = false
                if code == 200, let payload, let rows = Self.parseEntries(payload) {
                    pg_lb_remote_begin(gamePtr)
                    for row in rows.prefix(10) {
                        row.name.withCString { n in
                            row.country.withCString { c in
                                _ = pg_lb_remote_add(gamePtr, n, c, Int32(row.score), Int32(row.wins),
                                                     Int32(row.losses), Int32(row.played), Int32(row.sets))
                            }
                        }
                    }
                    pg_lb_remote_end(gamePtr)
                    self.online = true
                    self.save(gamePtr)
                } else {
                    self.online = false
                }
                self.refreshStatus(gamePtr)
            }
        }.resume()
    }

    private func submitIfNeeded(_ game: UnsafeMutablePointer<PgGame>) {
        guard !postFlight, pg_lb_pending(game) != 0 else { return }
        var sub = PgLbSubmit()
        guard pg_lb_take_pending(game, &sub) != 0 else { return }
        save(game)
        guard let base = Self.remoteBase, let url = URL(string: "/v1/matches", relativeTo: base)?.absoluteURL else { return }
        var json = [CChar](repeating: 0, count: 1024)
        var hex = [CChar](repeating: 0, count: 80)
        let n: Int32 = Self.buildKey.withCString { key in
            json.withUnsafeMutableBufferPointer { jbuf in
                hex.withUnsafeMutableBufferPointer { hbuf in
                    pg_lb_pack(&sub, key, jbuf.baseAddress, Int32(jbuf.count), hbuf.baseAddress, Int32(hbuf.count))
                }
            }
        }
        guard n > 0 else { return }
        var req = URLRequest(url: url)
        req.httpMethod = "POST"
        req.setValue("application/json", forHTTPHeaderField: "Content-Type")
        req.setValue(String(cString: hex), forHTTPHeaderField: "X-Pong-Sign")
        req.httpBody = Data(bytes: json, count: Int(n))
        postFlight = true
        session.dataTask(with: req) { [weak self] _, resp, _ in
            let code = (resp as? HTTPURLResponse)?.statusCode ?? 0
            DispatchQueue.main.async {
                guard let self else { return }
                self.postFlight = false
                if code == 200 { self.opened = false }
            }
        }.resume()
    }

    private struct Entry {
        var name: String
        var country: String
        var score: Int
        var wins: Int
        var losses: Int
        var played: Int
        var sets: Int
    }

    private static func parseEntries(_ data: Data) -> [Entry]? {
        guard let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              (obj["ok"] as? Bool) == true,
              let list = obj["entries"] as? [[String: Any]] else { return nil }
        return list.compactMap { item in
            guard let name = item["name"] as? String,
                  let country = item["country"] as? String,
                  let score = item["score"] as? Int else { return nil }
            return Entry(name: name, country: country,
                         score: score,
                         wins: item["wins"] as? Int ?? 0,
                         losses: item["losses"] as? Int ?? 0,
                         played: item["played"] as? Int ?? 0,
                         sets: item["sets_won"] as? Int ?? 0)
        }
    }
}
