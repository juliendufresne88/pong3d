import AVFoundation

/// Souffle très bas sous la poussière des faisceaux.
/// Krackhead Productions. 120 Hz.
/// Hors de KrackheadPointFrame. Ne réécrit pas le lit de foule.

@MainActor
final class KrackheadDustHiss {
    private let engine = AVAudioEngine()
    private var node: AVAudioSourceNode?
    private var started = false
    private let rate: Float = 48_000

    func start() {
        guard !started else { return }
        let fmt = AVAudioFormat(standardFormatWithSampleRate: Double(rate), channels: 2)!
        var state: UInt32 = 0xD057
        var hp: Float = 0
        let src = AVAudioSourceNode(format: fmt) { _, _, frameCount, abl -> OSStatus in
            let buffers = UnsafeMutableAudioBufferListPointer(abl)
            guard let left = buffers[0].mData?.assumingMemoryBound(to: Float.self) else { return noErr }
            let right = buffers.count > 1 ? buffers[1].mData?.assumingMemoryBound(to: Float.self) : left
            for i in 0..<Int(frameCount) {
                state = state &* 1664525 &+ 1013904223
                let n = Float(Int32(bitPattern: state)) / Float(Int32.max)
                hp = hp * 0.86 + n * 0.14
                let air = (n - hp) * 0.035
                left[i] = air
                right?[i] = air * 0.92
            }
            return noErr
        }
        node = src
        engine.attach(src)
        engine.connect(src, to: engine.mainMixerNode, format: fmt)
        engine.mainMixerNode.outputVolume = 1
        try? engine.start()
        started = engine.isRunning
    }

    func stop() {
        engine.stop()
        started = false
    }
}
