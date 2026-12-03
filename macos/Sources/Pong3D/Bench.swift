import CPong3D
import Foundation
import QuartzCore

/// Journal JSONL optionnel. Aucun fichier, aucune chaîne, si `PONG3D_BENCH` n'est pas `1`.
enum Bench {
    static let enabled = ProcessInfo.processInfo.environment["PONG3D_BENCH"] == "1"
    static let outPath = ProcessInfo.processInfo.environment["PONG3D_BENCH_OUT"]
    static let t0 = CACurrentMediaTime()
    nonisolated(unsafe) static var shadersMs: Double = 0
    nonisolated(unsafe) static var procMs: Double = 0
    nonisolated(unsafe) private static var gpuMs: Double = 0
    nonisolated(unsafe) private static var underruns: Int = 0
    nonisolated(unsafe) private static var startupSent = false
    nonisolated(unsafe) private static var lastAudio: Double = 0
    nonisolated(unsafe) private static var lastArena = Int.min
    nonisolated(unsafe) private static var handle: FileHandle?

    static func noteGPU(_ ms: Double) { if enabled { gpuMs = ms } }
    static func noteUnderrun() { if enabled { underruns += 1 } }

    static func applyQuality(_ game: UnsafeMutablePointer<PgGame>) {
        guard let raw = ProcessInfo.processInfo.environment["PONG3D_QUALITY_MODE"]?.lowercased() else { return }
        let v: Int32
        switch raw {
        case "leger", "léger", "light": v = Int32(PG_GFX_LIGHT)
        case "moyen", "medium": v = Int32(PG_GFX_MEDIUM)
        case "hard_as_fuck", "hard", "hardasfuck": v = Int32(PG_GFX_HARD)
        default: return
        }
        _ = pg_opt_set(game, Int32(PG_OPT_GFX), v)
    }

    static func startupIfNeeded(foreground: Bool) {
        guard enabled, !startupSent else { return }
        startupSent = true
        let ms = (CACurrentMediaTime() - t0) * 1000
        emit("{\"ev\":\"startup\",\"t_first_frame_ms\":\(num(ms)),\"shaders_ms\":\(num(shadersMs)),\"proc_textures_ms\":\(num(procMs)),\"foreground\":\(foreground ? "true" : "false"),\"intro_logo\":\"Krackhead Productions\"}")
    }

    static func frame(phase: Int32, dtMs: Double, cpuMs: Double, drawableW: Int, drawableH: Int, vram: Int) {
        guard enabled else { return }
        let tag = phase == PG_PHASE_INTRO ? "S0_intro" : "S1_rally"
        guard phase == PG_PHASE_INTRO || phase == PG_PHASE_PLAY else { return }
        emit("{\"ev\":\"frame\",\"phase\":\"\(tag)\",\"dt_ms\":\(num(dtMs)),\"cpu_ms\":\(num(cpuMs)),\"gpu_ms\":\(num(gpuMs)),\"vram_bytes\":\(vram),\"drawable_w\":\(drawableW),\"drawable_h\":\(drawableH)}")
    }

    static func arenaSwitch(from: Int, to: Int, stallMs: Double, vram: Int) {
        guard enabled, from != to else { return }
        if lastArena == Int.min { lastArena = to; return }
        emit("{\"ev\":\"arena_switch\",\"from\":\(from),\"to\":\(to),\"stall_ms\":\(num(stallMs)),\"vram_bytes\":\(vram)}")
        lastArena = to
    }

    static func audioIfDue(queuedFrames: Int, rate: Int) {
        guard enabled else { return }
        let now = CACurrentMediaTime()
        if now - lastAudio < 1 { return }
        lastAudio = now
        let latency = rate > 0 ? Double(queuedFrames) / Double(rate) * 1000 : 0
        emit("{\"ev\":\"audio\",\"latency_ms\":\(num(latency)),\"underruns\":\(underruns)}")
    }

    private static func num(_ x: Double) -> String { String(format: "%.3f", x) }

    private static func emit(_ line: String) {
        guard enabled, let outPath, !outPath.isEmpty else { return }
        if handle == nil {
            let url = URL(fileURLWithPath: outPath)
            let dir = url.deletingLastPathComponent()
            try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
            if !FileManager.default.fileExists(atPath: outPath) {
                FileManager.default.createFile(atPath: outPath, contents: nil)
            }
            handle = try? FileHandle(forWritingTo: url)
            handle?.seekToEndOfFile()
        }
        guard let data = (line + "\n").data(using: .utf8) else { return }
        handle?.write(data)
    }
}
