import CPong3D
import Darwin
import Foundation

/// Télémétrie de banc, opt-in. Aucune allocation, aucune écriture et aucune lecture
/// mémoire tant que l'environnement `PONG3D_BENCH` n'est pas exactement `1`.
/// Sortie : une ligne JSON (JSONL) par fenêtre d'une seconde, et à chaque changement
/// de scène. S0 Intro (`PG_PHASE_INTRO`) est journalisé comme les autres scènes.
enum BenchTelemetry {
    static let enabled: Bool = ProcessInfo.processInfo.environment["PONG3D_BENCH"] == "1"

    /// Nom de scène stable. L'intro de lancement est toujours « S0 Intro ».
    static func sceneName(_ phase: Int) -> String {
        switch phase {
        case Int(PG_PHASE_INTRO): return "S0 Intro"
        case Int(PG_PHASE_TITLE): return "S1 Titre"
        case Int(PG_PHASE_PLAY): return "S2 Jeu"
        case Int(PG_PHASE_PAUSE): return "S3 Pause"
        case Int(PG_PHASE_OVER): return "S4 Fin"
        case Int(PG_PHASE_SELECT): return "S5 Selection"
        case Int(PG_PHASE_ARENA): return "S6 Arene"
        case Int(PG_PHASE_BRIEFING): return "S7 Briefing"
        case Int(PG_PHASE_TRANSIT): return "S8 Transit"
        default: return "S\(phase)"
        }
    }

    static func graphicsMode(detail: Int, particles: Bool, trail: Bool) -> String {
        let names = ["bas", "normal", "haut"]
        let q = names[max(0, min(names.count - 1, detail))]
        var parts = [q]
        if particles { parts.append("particules") }
        if trail { parts.append("trainee") }
        return parts.joined(separator: "+")
    }

    static func record(frameSeconds: Double, phase: Int, instances: Int, detail: Int,
                       particles: Bool, trail: Bool, gpuBytes: Int, now: Double) {
        guard enabled else { return }
        if sink == nil { sink = Sink() }
        sink?.add(frameSeconds: frameSeconds, scene: sceneName(phase), instances: instances,
                  graphicsMode: graphicsMode(detail: detail, particles: particles, trail: trail),
                  gpuBytes: gpuBytes, now: now)
    }

    /// RSS courant (octets). Appelé seulement quand le banc est allumé.
    static func residentBytes() -> UInt64 {
        var info = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<integer_t>.size)
        let kr = withUnsafeMutablePointer(to: &info) {
            $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }
        if kr != KERN_SUCCESS { return 0 }
        return UInt64(info.resident_size)
    }

    nonisolated(unsafe) private static var sink: Sink?

    private final class Sink {
        private var scene = ""
        private var samples: [Double] = []
        private var instances = 0
        private var mode = ""
        private var gpuBytes = 0
        private var windowStart = 0.0
        private var origin = 0.0
        private var haveOrigin = false
        private let extra: URL? = {
            guard let path = ProcessInfo.processInfo.environment["PONG3D_BENCH_OUT"], !path.isEmpty else { return nil }
            return URL(fileURLWithPath: path)
        }()

        func add(frameSeconds: Double, scene: String, instances: Int, graphicsMode: String,
                 gpuBytes: Int, now: Double) {
            if !haveOrigin {
                origin = now
                haveOrigin = true
            }
            if !samples.isEmpty && scene != self.scene {
                flush(now: now)
            }
            if samples.isEmpty {
                self.scene = scene
                windowStart = now
            }
            samples.append(max(0, frameSeconds))
            self.instances = instances
            mode = graphicsMode
            self.gpuBytes = gpuBytes
            if now - windowStart >= 1 {
                flush(now: now)
            }
        }

        private func flush(now: Double) {
            guard !samples.isEmpty else { return }
            let sorted = samples.sorted()
            let n = sorted.count
            let span = max(now - windowStart, 1e-6)
            let fps = Double(n) / span
            let p50 = Self.percentile(sorted, 0.50)
            let p95 = Self.percentile(sorted, 0.95)
            let p99 = Self.percentile(sorted, 0.99)
            let rss = BenchTelemetry.residentBytes()
            let line = "{"
                + "\"t\":\(Self.num(now - origin, "%.3f"))"
                + ",\"scene\":\(Self.quote(scene))"
                + ",\"fps\":\(Self.num(fps, "%.2f"))"
                + ",\"frametime_ms\":{\"p50\":\(Self.num(p50 * 1000, "%.3f")),\"p95\":\(Self.num(p95 * 1000, "%.3f")),\"p99\":\(Self.num(p99 * 1000, "%.3f"))}"
                + ",\"instances\":\(instances)"
                + ",\"graphics_mode\":\(Self.quote(mode))"
                + ",\"gpu_bytes\":\(gpuBytes)"
                + ",\"gpu_mb\":\(Self.num(Double(gpuBytes) / 1_048_576, "%.2f"))"
                + ",\"rss_bytes\":\(rss)"
                + ",\"rss_mb\":\(Self.num(Double(rss) / 1_048_576, "%.2f"))"
                + ",\"frames\":\(n)"
                + "}"
            emit(line)
            samples.removeAll(keepingCapacity: true)
        }

        /// Rang interpolé. Un seul échantillon : p50 = p95 = p99.
        private static func percentile(_ sorted: [Double], _ p: Double) -> Double {
            let n = sorted.count
            if n == 0 { return 0 }
            if n == 1 { return sorted[0] }
            let rank = p * Double(n - 1)
            let lo = Int(rank)
            let hi = min(lo + 1, n - 1)
            let t = rank - Double(lo)
            return sorted[lo] * (1 - t) + sorted[hi] * t
        }

        private static func num(_ x: Double, _ fmt: String) -> String {
            let v = x.isFinite ? x : 0
            return String(format: fmt, locale: Locale(identifier: "en_US_POSIX"), v)
        }

        private static func quote(_ s: String) -> String {
            var out = "\""
            for u in s.unicodeScalars {
                switch u.value {
                case 0x5C: out += "\\\\"
                case 0x22: out += "\\\""
                case 0x0A: out += "\\n"
                case 0x0D: out += "\\r"
                default: out.unicodeScalars.append(u)
                }
            }
            out += "\""
            return out
        }

        private func emit(_ line: String) {
            line.withCString { _ = fputs($0, stdout) }
            _ = fputs("\n", stdout)
            _ = fflush(stdout)
            guard let extra else { return }
            let data = Data((line + "\n").utf8)
            if FileManager.default.fileExists(atPath: extra.path), let handle = try? FileHandle(forWritingTo: extra) {
                defer { try? handle.close() }
                _ = try? handle.seekToEnd()
                try? handle.write(contentsOf: data)
            } else {
                try? data.write(to: extra)
            }
        }
    }
}
