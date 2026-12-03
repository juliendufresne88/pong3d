import AudioToolbox
import AVFoundation
import simd

/// Foule spatiale alignée sur CrowdByCountry (160 × 64 × 2 gradins).
/// Krackhead Productions..
/// M5 Max, 120 Hz. L'audio ne touche pas au PBR : pas de LOD, pas de texture.
/// Un point sonore par pays et par gradin, au centroïde des sièges de ce pays.
/// La position reprend x / y / z de CrowdByCountry.stamp.

final class KrackheadCrowdSpace {
    static let mark = "Krackhead Productions"

    struct Source {
        var code: String
        var place: SIMD3<Float>
        var gain: Float
        var excite: Float
        var hz: Float
    }

    private let engine = AVAudioEngine()
    private var node: AVAudioSourceNode?
    private var sources: [Source] = []
    private let lock = NSLock()
    private var listener = SIMD3<Float>(0, 1.15, 2.4)
    private var started = false

    func start() {
        guard !started else { return }
        sources = Self.layout()
        let rate = 48_000.0
        let fmt = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        let src = AVAudioSourceNode(format: fmt) { [weak self] _, _, frameCount, abl -> OSStatus in
            self?.render(frameCount: frameCount, list: abl, rate: Float(rate))
            return noErr
        }
        node = src
        engine.attach(src)
        engine.connect(src, to: engine.mainMixerNode, format: fmt)
        engine.mainMixerNode.outputVolume = 1
        try? engine.start()
        started = engine.isRunning
    }

    /// Caméra ou tête du joueur. Une fois par image, sans attendre le GPU.
    func setListener(_ p: SIMD3<Float>) {
        lock.lock()
        listener = p
        lock.unlock()
    }

    /// Cri du pays. Les autres nations restent au murmure.
    func cheer(country: String) {
        let code = country.uppercased()
        lock.lock()
        for i in sources.indices where sources[i].code == code {
            sources[i].excite = 1
        }
        lock.unlock()
    }

    func stop() {
        engine.stop()
        started = false
    }

    private func render(frameCount: AUAudioFrameCount, list: UnsafeMutablePointer<AudioBufferList>, rate: Float) {
        let buffers = UnsafeMutableAudioBufferListPointer(list)
        guard let left = buffers[0].mData?.assumingMemoryBound(to: Float.self) else { return }
        let right = buffers.count > 1 ? buffers[1].mData?.assumingMemoryBound(to: Float.self) : left
        lock.lock()
        let ear = listener
        var src = sources
        lock.unlock()
        for i in 0..<Int(frameCount) {
            var L: Float = 0
            var R: Float = 0
            let t = Float(i) / rate
            for s in src.indices {
                let d = src[s].place - ear
                let dist = max(0.35, simd_length(d))
                let att = 1 / dist
                let pan = max(-1, min(1, d.x / 4.2))
                let murmur = sin(t * src[s].hz * 0.15 + Float(s)) * src[s].gain * att
                let shout = sin(t * src[s].hz + Float(s)) * src[s].excite * 0.35 * att
                let v = murmur + shout
                L += v * (0.5 - pan * 0.5)
                R += v * (0.5 + pan * 0.5)
                src[s].excite *= 0.9996
            }
            left[i] = L
            right?[i] = R
        }
        lock.lock()
        sources = src
        lock.unlock()
    }

    /// Même grille que CrowdByCountry : 160 colonnes, 64 rangs, 2 gradins.
    private static func layout() -> [Source] {
        let nx = CrowdByCountry.seatsX
        let ny = CrowdByCountry.seatsY
        let nations = CrowdByCountry.nations
        var sum = [SIMD3<Float>](repeating: .zero, count: nations.count * CrowdByCountry.banks)
        var cnt = [Int](repeating: 0, count: sum.count)
        let spanX: Float = 8.4
        for bank in 0..<CrowdByCountry.banks {
            let side: Float = bank == 0 ? -1 : 1
            for r in 0..<ny {
                for c in 0..<nx {
                    let idx = (c &* 5 &+ r &* 3 &+ bank * 11) % nations.count
                    let slot = bank * nations.count + idx
                    let u = (Float(c) + 0.5) / Float(nx) - 0.5
                    let x = u * spanX
                    let z = side * (2.05 + Float(r) * 0.115)
                    let y = 0.42 + Float(r) * 0.155
                    let w: Float = r < 18 ? 1.4 : 1
                    sum[slot] += SIMD3<Float>(x, y, z) * w
                    cnt[slot] += 1
                }
            }
        }
        var out: [Source] = []
        for bank in 0..<CrowdByCountry.banks {
            for (i, n) in nations.enumerated() {
                let slot = bank * nations.count + i
                let place = cnt[slot] > 0 ? sum[slot] / Float(cnt[slot]) : SIMD3<Float>(0, 1, 2)
                var h: UInt32 = 2166136261
                for b in n.code.utf8 { h = (h ^ UInt32(b)) &* 16777619 }
                out.append(Source(code: n.code, place: place, gain: 0.015, excite: 0, hz: 160 + Float(h % 280)))
            }
        }
        return out
    }
}
