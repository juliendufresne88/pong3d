import Foundation
import CPong3D

/// Bande-son de l'intro, uniquement côté client.
/// Le cœur C reste silencieux pendant PG_PHASE_INTRO (tests audio).
final class AudioDirector: @unchecked Sendable {
    static let shared = AudioDirector()

    private let lock = NSLock()
    private var active = false
    private var shot = 0
    private var unit: Float = 0
    private var elapsed: Float = 0
    private var phase = 0.0
    private var noise: UInt32 = 0xA3C5_19E1

    func sync(_ game: UnsafeMutablePointer<PgGame>) {
        var v = PgView()
        pg_view(game, &v)
        lock.lock()
        active = v.phase == PG_PHASE_INTRO
        if active {
            shot = Int(pg_intro_line(game))
            unit = pg_intro_shot_unit(game)
            elapsed = Float(pg_intro_elapsed_ms(game)) / 1000
        }
        lock.unlock()
    }

    func mix(into ptr: UnsafeMutablePointer<Float>, frames: Int, rate: Int) {
        guard frames > 0, rate > 0 else { return }
        lock.lock()
        let on = active
        let shot = self.shot
        let unit = self.unit
        let elapsed = self.elapsed
        lock.unlock()
        guard on else { return }

        let dt = 1.0 / Double(rate)
        for i in 0..<frames {
            let s = sample(shot: shot, unit: unit, elapsed: elapsed)
            ptr[i * 2] += s
            ptr[i * 2 + 1] += s * 0.92
            phase += dt
            if phase > 64 { phase -= 64 }
        }
    }

    private func nextNoise() -> Float {
        noise ^= noise << 13
        noise ^= noise >> 17
        noise ^= noise << 5
        return Float(noise & 0xFFFF) / 32768.0 - 1
    }

    private func sample(shot: Int, unit: Float, elapsed: Float) -> Float {
        let t = Float(phase)
        let tau: Float = 6.2831853
        switch shot {
        case 0:
            var s = nextNoise() * (elapsed > 2 && elapsed < 8.2 ? 0.012 : 0)
            let frac = t.truncatingRemainder(dividingBy: 0.37)
            let click = sin(t * 90) * exp(-frac * 28)
            if elapsed > 2.1 && elapsed < 8 { s += click * 0.05 }
            if elapsed > 8.05 && elapsed < 8.20 { s += sin(t * 420) * 0.12 }
            if elapsed > 8.55 && elapsed < 8.75 { s += sin(t * 360) * 0.10 }
            return s
        case 1...3:
            return sin(t * 55 * tau) * 0.028 + nextNoise() * 0.008
        case 4...10:
            let murmur = nextNoise() * (0.018 + 0.01 * sin(t * 1.7))
            return murmur + sin(t * 98 * tau) * 0.012
        case 11...14:
            let a = sin(t * 110 * tau)
            let b = sin(t * 165 * tau)
            return (a * 0.03 + b * 0.016) * (0.7 + 0.3 * unit)
        case 15:
            let riff = sin(t * 82 * tau)
            let grit = riff * riff * riff
            return grit * 0.045 + nextNoise() * 0.01
        case 16, 17:
            let beat = t.truncatingRemainder(dividingBy: 0.48)
            let heart = sin(beat * 40) * exp(-beat * 10)
            return heart * 0.07 + nextNoise() * 0.012
        case 18:
            let hit = sin(t * 70 * tau) * exp(-unit * 3.2)
            return hit * 0.08 + nextNoise() * 0.02 * (1 - unit)
        default:
            let tail = sin(t * 48 * tau) * (1 - unit)
            return tail * 0.03
        }
    }
}
