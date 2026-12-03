import AVFoundation
import simd

/// Choc de filet, une fois par traversée, au centre de la table.
/// Krackhead Productions..
/// 120 Hz. Pan fixé à 0. Le PBR n'est pas lu.
/// Une balle qui passe au-dessus du ruban ne sonne pas.
/// Il faut ressortir de la bande morte (±3 cm) pour qu'une autre traversée compte.

@MainActor
final class KrackheadNetHit {
    static let mark = "Krackhead Productions"
    static let center = SIMD3<Float>(0, 0.86, 0)
    static let halfX: Float = 1.15
    static let tapeBottom: Float = 0.74
    static let tapeTop: Float = 1.02

    private let engine = AVAudioEngine()
    private let node = AVAudioPlayerNode()
    private let rate: Double = 48_000
    private var started = false
    private var side: Float = 0

    func sync(ball: SIMD3<Float>) {
        let now: Float = ball.z < -0.03 ? -1 : (ball.z > 0.03 ? 1 : 0)
        if side != 0, now != 0, now != side, clips(ball) {
            strike()
        }
        if now != 0 { side = now }
    }

    private func clips(_ ball: SIMD3<Float>) -> Bool {
        abs(ball.x - Self.center.x) <= Self.halfX
            && ball.y >= Self.tapeBottom
            && ball.y <= Self.tapeTop
    }

    private func strike() {
        wire()
        node.stop()
        node.scheduleBuffer(cord(), at: nil, options: [])
        node.pan = 0
        node.volume = 0.66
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

    /// Corde : grave court, pas le tintement du verre.
    private func cord() -> AVAudioPCMBuffer {
        let n = AVAudioFrameCount(rate * 0.12)
        let fmt = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: n)!
        buf.frameLength = n
        let L = buf.floatChannelData![0]
        let R = buf.floatChannelData![1]
        for i in 0..<Int(n) {
            let t = Float(i) / Float(rate)
            let e = exp(-20 * t)
            let v = (sin(2 * .pi * 96 * t) * 0.7 + sin(2 * .pi * 190 * t) * 0.2) * e
            L[i] = v
            R[i] = v
        }
        return buf
    }
}
