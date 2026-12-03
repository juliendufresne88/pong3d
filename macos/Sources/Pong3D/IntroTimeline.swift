import Foundation

/// Intro longue Krackhead (114 s) décrite par `assets/text/intro_timeline.json`.
/// Le fichier est optionnel : sans lui, l'intro courte du cœur reste en place.
enum IntroTimeline {
    struct Cue {
        let t: Double
        let id: String
        let text: String
    }

    nonisolated(unsafe) private static var cues: [Cue] = []
    nonisolated(unsafe) private static var loaded = false
    nonisolated(unsafe) private static var duration: Double = 0

    static var length: Double {
        load()
        return duration
    }

    static func cue(at t: Double) -> Cue? {
        load()
        var best: Cue?
        for c in cues where c.t <= t { best = c }
        return best
    }

    private static func load() {
        if loaded { return }
        loaded = true
        var names: [String] = []
        if let bundled = Bundle.main.resourceURL?.appendingPathComponent("text/intro_timeline.json").path {
            names.append(bundled)
        }
        names.append(FileManager.default.currentDirectoryPath + "/assets/text/intro_timeline.json")
        names.append(FileManager.default.currentDirectoryPath + "/../assets/text/intro_timeline.json")
        names.append(NSHomeDirectory() + "/Pong3D/assets/text/intro_timeline.json")
        for path in names {
            guard let data = FileManager.default.contents(atPath: path),
                  let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { continue }
            if let d = obj["duration"] as? Double { duration = d }
            else if let d = obj["duration"] as? Int { duration = Double(d) }
            else if let d = obj["duration_s"] as? Double { duration = d }
            let rows = (obj["cues"] as? [[String: Any]]) ?? (obj["timeline"] as? [[String: Any]]) ?? []
            cues = rows.compactMap { row in
                let t = (row["t"] as? Double) ?? (row["time"] as? Double) ?? Double(row["t"] as? Int ?? -1)
                guard t >= 0 else { return nil }
                let id = (row["id"] as? String) ?? (row["key"] as? String) ?? ""
                let text = (row["text"] as? String) ?? (row["label"] as? String) ?? ""
                return Cue(t: t, id: id, text: text)
            }
            if duration <= 0, let last = cues.last { duration = last.t }
            return
        }
    }
}
