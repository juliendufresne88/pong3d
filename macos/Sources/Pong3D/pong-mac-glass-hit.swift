import AVFoundation
import simd

/// Impact verre sur un des 10 panneaux de GlassBoards, une fois par contact.
/// Krackhead Productions..
/// 120 Hz. Spatialisé comme la foule (pan = x / 4.2). Le PBR n'est pas modifié.
/// Tintement aigu, 90 ms. Pas le bois de la raquette, pas le stinger Hard as Fuck.

@MainActor
final class KrackheadGlassHit {
    static let mark = "Krackhead Productions"

    struct Pane {
        var center: SIMD3<Float>
        var half: SIMD3<Float>
    }

    /// Même ordre et mêmes centres que GlassBoards.stamp. Demi-taille = échelle × 0,5.
    static let panes: [Pane] = [
        Pane(center: SIMD3(0, 0.92, -1.62), half: SIMD3(0.91, 0.31, 0.04)),
        Pane(center: SIMD3(0, 0.92, -1.605), half: SIMD3(0.89, 0.29, 0.04)),
        Pane(center: SIMD3(0, 0.92, 1.62), half: SIMD3(0.91, 0.31, 0.04)),
        Pane(center: SIMD3(0, 0.92, 1.605), half: SIMD3(0.89, 0.29, 0.04)),
        Pane(center: SIMD3(-1.84, 0.92, 0), half: SIMD3(0.04, 0.31, 0.775)),
        Pane(center: SIMD3(1.84, 0.92, 0), half: SIMD3(0.04, 0.31, 0.775)),
        Pane(center: SIMD3(0, 0.30, -1.64), half: SIMD3(0.93, 0.03, 0.04)),
        Pane(center: SIMD3(0, 1.52, -1.64), half: SIMD3(0.93, 0.02, 0.04)),
        Pane(center: SIMD3(0, 0.30, 1.64), half: SIMD3(0.93, 0.03, 0.04)),
        Pane(center: SIMD3(0, 1.52, 1.64), half: SIMD3(0.93, 0.02, 0.04))
    ]

    private let engine = AVAudioEngine()
    private let node = AVAudioPlayerNode()
    private let rate: Double = 48_000
    private var started = false
    private var held = [Bool](repeating: false, count: 10)
    private let radius: Float = 0.055

    func sync(ball: SIMD3<Float>) {
        for i in Self.panes.indices {
            let hit = Self.overlaps(ball, Self.panes[i], radius: radius)
            if hit && !held[i] { ring(Self.panes[i].center) }
            held[i] = hit
        }
    }

    private func ring(_ at: SIMD3<Float>) {
        wire()
        node.stop()
        node.scheduleBuffer(glass(), at: nil, options: [])
        node.pan = max(-1, min(1, at.x / 4.2))
        node.volume = 0.72
        node.play()
    }

    private func wire() {
        guard !started else { return }
        engine.attach(node)
        let fmt = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        engine.connect(node, to: engine.mainMixerNode, format: fmt)
        engine.mainMixerNode.outputVolume = 1
        try? engine.start()
        started = engine.isRunning
    }

    private static func overlaps(_ ball: SIMD3<Float>, _ pane: Pane, radius: Float) -> Bool {
        let d = abs(ball - pane.center)
        return d.x <= pane.half.x + radius && d.y <= pane.half.y + radius && d.z <= pane.half.z + radius
    }

    private func glass() -> AVAudioPCMBuffer {
        let n = AVAudioFrameCount(rate * 0.09)
        let fmt = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: n)!
        buf.frameLength = n
        let L = buf.floatChannelData![0]
        let R = buf.floatChannelData![1]
        for i in 0..<Int(n) {
            let t = Float(i) / Float(rate)
            let e = exp(-36 * t)
            let tone = sin(2 * .pi * 2480 * t) * 0.55 + sin(2 * .pi * 3720 * t) * 0.28
            let v = tone * e
            L[i] = v
            R[i] = v * 0.94
        }
        return buf
    }
}
