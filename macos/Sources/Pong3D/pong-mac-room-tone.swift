import AVFoundation

/// Ton de salle, encore plus bas que le souffle des faisceaux.
/// Krackhead Productions. 120 Hz.
/// Hors de KrackheadPointFrame. start() à part.

@MainActor
final class KrackheadRoomTone {
    private let engine = AVAudioEngine()
    private var node: AVAudioSourceNode?
    private var started = false
    private let rate: Float = 48_000

    func start() {
        guard !started else { return }
        let fmt = AVAudioFormat(standardFormatWithSampleRate: Double(rate), channels: 2)!
        var state: UInt32 = 0x5001
        var low: Float = 0
        let src = AVAudioSourceNode(format: fmt) { _, _, frameCount, abl -> OSStatus in
            let buffers = UnsafeMutableAudioBufferListPointer(abl)
            guard let left = buffers[0].mData?.assumingMemoryBound(to: Float.self) else { return noErr }
            let right = buffers.count > 1 ? buffers[1].mData?.assumingMemoryBound(to: Float.self) : left
            for i in 0..<Int(frameCount) {
                state = state &* 1664525 &+ 1013904223
                let n = Float(Int32(bitPattern: state)) / Float(Int32.max)
                low = low * 0.992 + n * 0.008
                let v = low * 0.012
                left[i] = v
                right?[i] = v * 0.97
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
