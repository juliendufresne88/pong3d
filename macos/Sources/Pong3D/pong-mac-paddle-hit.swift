import AVFoundation
import simd

/// Impact de raquette, une fois par contact, spatialisé comme la foule.
/// Krackhead Productions..
/// 120 Hz. N'écrit aucune texture : le PBR reste intact.
/// Le cri part du pays assis derrière cette raquette (même indice que CrowdByCountry).
/// Le son n'est pas le stinger Hard as Fuck ni la première balle : bois sec, 140 ms.

@MainActor
final class KrackheadPaddleHit {
    static let mark = "Krackhead Productions"
    private let space: KrackheadCrowdSpace
    private let engine = AVAudioEngine()
    private let node = AVAudioPlayerNode()
    private let rate: Double = 48_000
    private var started = false
    private var touchingA = false
    private var touchingB = false

    init(space: KrackheadCrowdSpace) { self.space = space }

    /// `padA` et `padB` sont les centres des raquettes. Un contact qui dure ne rejoue pas.
    func sync(ball: SIMD3<Float>, padA: SIMD3<Float>, padB: SIMD3<Float>) {
        let hitA = Self.touch(ball, padA)
        let hitB = Self.touch(ball, padB)
        if hitA && !touchingA { strike(ball: ball, pad: padA, bank: Self.bank(forZ: padA.z)) }
        if hitB && !touchingB { strike(ball: ball, pad: padB, bank: Self.bank(forZ: padB.z)) }
        touchingA = hitA
        touchingB = hitB
    }

    private func strike(ball: SIMD3<Float>, pad: SIMD3<Float>, bank: Int) {
        let code = Self.nation(at: pad, bank: bank)
        space.cheer(country: code)
        wire()
        node.stop()
        node.scheduleBuffer(wood(), at: nil, options: [])
        let pan = max(-1, min(1, pad.x / 4.2))
        node.pan = pan
        node.volume = 0.8
        node.play()
        _ = ball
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

    private static func touch(_ ball: SIMD3<Float>, _ pad: SIMD3<Float>) -> Bool {
        abs(ball.z - pad.z) < 0.12 && abs(ball.x - pad.x) < 0.55 && abs(ball.y - pad.y) < 0.28
    }

    private static func bank(forZ z: Float) -> Int { z < 0 ? 0 : 1 }

    /// Colonne la plus proche, même formule que CrowdByCountry.stamp.
    private static func nation(at pad: SIMD3<Float>, bank: Int) -> String {
        let nations = CrowdByCountry.nations
        let u = pad.x / 8.4
        var c = Int((u + 0.5) * Float(CrowdByCountry.seatsX))
        c = min(CrowdByCountry.seatsX - 1, max(0, c))
        let r = 4
        let idx = (c &* 5 &+ r &* 3 &+ bank * 11) % nations.count
        return nations[idx].code
    }

    private func wood() -> AVAudioPCMBuffer {
        let n = AVAudioFrameCount(rate * 0.14)
        let fmt = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        let buf = AVAudioPCMBuffer(pcmFormat: fmt, frameCapacity: n)!
        buf.frameLength = n
        let L = buf.floatChannelData![0]
        let R = buf.floatChannelData![1]
        var s: UInt32 = 0x91A7
        for i in 0..<Int(n) {
            let t = Float(i) / Float(rate)
            s = s &* 1664525 &+ 1013904223
            let noise = Float(Int32(bitPattern: s)) / Float(Int32.max)
            let click: Float = t < 0.0015 ? noise : 0
            let body = sin(2 * .pi * 220 * t) * exp(-22 * t) * 0.45
            L[i] = click * 0.4 + body
            R[i] = L[i]
        }
        return buf
    }
}
