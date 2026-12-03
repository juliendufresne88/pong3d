import AVFoundation
import CPong3D
import Foundation

/// Quatre bus sur macOS. Aucun .wav / .caf / .mp3 n'est livré : chaque bus
/// retombe sur une synthèse procédurale qui compile et sonne tout de suite.
///
/// 1. SFX — impacts verre / cire. Le cœur C les écrit déjà dans l'anneau
///    (gain ~0,45). Un fichier optionnel `sfx-hit` s'ajoute s'il existe.
/// 2. Musique — le cœur (`audio.c`) : curseur, pause ×0,35, plafond 0,42.
///    Ce directeur ne la rejoue pas. L'ancien `music_ext` la coupait et la
///    remplaçait par une esquisse déjà multipliée par 0,25.
/// 3. Foule — CrowdBed + réaction. Fichier optionnel `crowd-bed`, spatialisé
///    par pays (local ×1,35) et plafonné à 0,16. Sans fichier, le lit du cœur
///    (mêmes `PgCrowdOut` et `pg_crowd_discipline_for_model`) est le repli.
/// 4. Voix — fichier optionnel `vocal-bus`. Sans fichier, les cris des 30
///    personnages et les répliques d'Ozzy viennent du cœur.
///
/// L'ident d'intro « Krackhead Productions » n'existe que ici : le cœur reste
/// silencieux en `PG_PHASE_INTRO`.
final class AudioDirector: @unchecked Sendable {
    static let musicCap: Float = 0.25
    static let crowdCap: Float = 0.16
    static let localBoost: Float = 1.35

    private let ring = StereoRing(capacity: 8192)
    private var deck = [RockDeck(), RockDeck()]
    private var deckTgt = 0
    private var deckXf: Float = 0
    private var clock = 0.0
    private var paused = false
    private var resumeKick = false
    private var clipsLoaded = false
    private var musicA: Clip?
    private var musicB: Clip?
    private var sfxClip: Clip?
    private var crowdClip: Clip?
    private var vocalClip: Clip?
    private var introPhase = 0.0
    private var introNoise: UInt32 = 0xA3C5_19E1

    func takeResumeKick() -> Bool {
        let k = resumeKick
        resumeKick = false
        return k
    }

    /// Complète l'anneau Swift jusqu'à `frames` images (appelé sur le fil principal).
    func render(game: UnsafeMutablePointer<PgGame>, rate: Int, frames: Int) {
        if frames <= 0 || rate < 8000 { return }
        loadClipsIfNeeded()
        let have = ring.queued
        let need = frames > have ? frames - have : 0
        if need == 0 { return }
        var scratch = [Float](repeating: 0, count: need * 2)
        scratch.withUnsafeMutableBufferPointer { buf in
            guard let base = buf.baseAddress else { return }
            synthesize(game: game, rate: rate, frames: need, dst: base)
        }
        scratch.withUnsafeBufferPointer { buf in
            if let base = buf.baseAddress { ring.write(base, frames: need) }
        }
    }

    /// Ajoute les bus Swift au tampon déjà rempli par `pg_audio_read` (fil audio).
    func mix(into dst: UnsafeMutablePointer<Float>, frames: Int) {
        ring.add(into: dst, frames: frames)
    }

    // MARK: - Synthèse

    private func synthesize(game: UnsafeMutablePointer<PgGame>, rate: Int, frames: Int, dst: UnsafeMutablePointer<Float>) {
        var view = PgView()
        pg_view(game, &view)
        let phase = view.phase
        let muted = pg_opt_get(game, Int32(PG_OPT_MUTE)) != 0
        let nowPaused = phase == PG_PHASE_PAUSE
        if paused && !nowPaused {
            if clock > deck[0].next { deck[0].next = clock }
            if clock > deck[1].next { deck[1].next = clock }
            resumeKick = true
        }
        paused = nowPaused
        /* Musique : le cœur. Ici, seulement l'intro (le cœur y est muet). */
        let musicOn = false && !muted && pg_audio_music_on(game) != 0 && phase != PG_PHASE_INTRO
        let introOn = !muted && phase == PG_PHASE_INTRO
        if musicOn { followWorld(Int(pg_opt_get(game, Int32(PG_OPT_WORLD)))) }
        let bpm = pg_audio_bpm(game)
        let (gl, gr) = crowdPan(game)
        let inv = 1.0 / Double(rate)
        var i = 0
        while i < frames {
            if musicOn && !nowPaused {
                let target = Float(deckTgt)
                let step = Float(inv / 0.60)
                if deckXf < target {
                    deckXf += step
                    if deckXf > target { deckXf = target }
                } else if deckXf > target {
                    deckXf -= step
                    if deckXf < target { deckXf = target }
                }
                deck[0].advance(clock: clock, bpm: bpm, rate: rate, trigger: true)
                deck[1].advance(clock: clock, bpm: bpm, rate: rate, trigger: true)
                clock += 1
            } else if musicOn {
                deck[0].advance(clock: clock, bpm: bpm, rate: rate, trigger: false)
                deck[1].advance(clock: clock, bpm: bpm, rate: rate, trigger: false)
            }
            let eq = AudioDirector.equalPower(deckXf)
            var ml = Float(0), mr = Float(0)
            if musicOn {
                let duck: Float = nowPaused ? 0.35 : 1
                let a = sampleDeck(0, eq: eq.0) * duck
                let b = sampleDeck(1, eq: eq.1) * duck
                ml = a + b
                mr = a + b
                if ml > AudioDirector.musicCap { ml = AudioDirector.musicCap }
                if ml < -AudioDirector.musicCap { ml = -AudioDirector.musicCap }
                mr = ml
            }
            if introOn {
                let shot = Int(pg_intro_line(game))
                let unit = pg_intro_shot_unit(game)
                let elapsed = Float(pg_intro_elapsed_ms(game)) / 1000
                let k = introCue(shot: shot, unit: unit, elapsed: elapsed, inv: inv)
                ml += k
                mr += k * 0.92
            }
            if let sfx = sfxClip {
                let s = sfx.next() * 0.45
                ml += s
                mr += s
            }
            if let bed = crowdClip {
                let s = bed.next()
                var sl = s * gl
                var sr = s * gr
                if sl > AudioDirector.crowdCap { sl = AudioDirector.crowdCap }
                if sl < -AudioDirector.crowdCap { sl = -AudioDirector.crowdCap }
                if sr > AudioDirector.crowdCap { sr = AudioDirector.crowdCap }
                if sr < -AudioDirector.crowdCap { sr = -AudioDirector.crowdCap }
                ml += sl
                mr += sr
            }
            if let voc = vocalClip {
                let s = voc.next() * 0.20
                ml += s
                mr += s
            }
            dst[i * 2] = ml
            dst[i * 2 + 1] = mr
            i += 1
        }
    }

    /// cos/sin sur un quart de tour : a² + b² = 1.
    static func equalPower(_ xf: Float) -> (Float, Float) {
        var t = xf
        if t < 0 { t = 0 }
        if t > 1 { t = 1 }
        let a = t * Float.pi / 2
        return (cos(a), sin(a))
    }

    private func followWorld(_ world: Int) {
        let cur = deckTgt & 1
        deckTgt = cur
        if deck[cur].world < 0 {
            deck[cur].world = world
            deck[cur].step = 0
            deck[cur].next = clock
            deckXf = Float(cur)
            return
        }
        if deck[cur].world == world { return }
        let other = 1 - cur
        deck[other].world = world
        deck[other].step = 0
        deck[other].next = clock
        deck[other].kick = 0
        deck[other].hat = 0
        deckTgt = other
    }

    private func sampleDeck(_ index: Int, eq: Float) -> Float {
        if index == 0, var clip = musicA {
            let s = clip.next()
            musicA = clip
            return s * eq * AudioDirector.musicCap
        }
        if index == 1, var clip = musicB {
            let s = clip.next()
            musicB = clip
            return s * eq * AudioDirector.musicCap
        }
        let d = deck[index]
        let ph = Float(d.bassPhase - floor(d.bassPhase))
        let leadPh = Float(d.leadPhase - floor(d.leadPhase))
        let kick = sin(ph * 2 * Float.pi) * d.kick
        let bass = (ph * 2 - 1) * 0.35 * (0.25 + d.kick)
        let lead = sin(leadPh * 2 * Float.pi) * 0.18
        let hat = d.hatNoise * d.hat * 0.22
        return (kick * 0.55 + bass + lead + hat) * eq * AudioDirector.musicCap
    }

    /// Bande originale de l'intro (p01–p20). Le cœur C reste silencieux.
    private func introCue(shot: Int, unit: Float, elapsed: Float, inv: Double) -> Float {
        introPhase += inv
        if introPhase > 64 { introPhase -= 64 }
        let t = Float(introPhase)
        let tau: Float = 6.2831853
        func shaped(_ s: Float) -> Float {
            let v = s * 4
            if v > 0.32 { return 0.32 }
            if v < -0.32 { return -0.32 }
            return v
        }
        func noise() -> Float {
            introNoise ^= introNoise << 13
            introNoise ^= introNoise >> 17
            introNoise ^= introNoise << 5
            return Float(introNoise & 0xFFFF) / 32768.0 - 1
        }
        switch shot {
        case 0:
            var s = noise() * (elapsed > 2 && elapsed < 8.2 ? 0.012 : 0)
            let frac = t.truncatingRemainder(dividingBy: 0.37)
            let click = sin(t * 90) * exp(-frac * 28)
            if elapsed > 2.1 && elapsed < 8 { s += click * 0.05 }
            if elapsed > 8.05 && elapsed < 8.20 { s += sin(t * 420) * 0.12 }
            if elapsed > 8.55 && elapsed < 8.75 { s += sin(t * 360) * 0.10 }
            return shaped(s)
        case 1...3:
            return shaped(sin(t * 55 * tau) * 0.028 + noise() * 0.008)
        case 4...10:
            return shaped(noise() * (0.018 + 0.01 * sin(t * 1.7)) + sin(t * 98 * tau) * 0.012)
        case 11...14:
            return shaped((sin(t * 110 * tau) * 0.03 + sin(t * 165 * tau) * 0.016) * (0.7 + 0.3 * unit))
        case 15:
            let riff = sin(t * 82 * tau)
            return shaped(riff * riff * riff * 0.045 + noise() * 0.01)
        case 16, 17:
            let beat = t.truncatingRemainder(dividingBy: 0.48)
            return shaped(sin(beat * 40) * exp(-beat * 10) * 0.07 + noise() * 0.012)
        case 18:
            return shaped(sin(t * 70 * tau) * exp(-unit * 3.2) * 0.08 + noise() * 0.02 * (1 - unit))
        default:
            return shaped(sin(t * 48 * tau) * (1 - unit) * 0.03)
        }
    }

    /// Part gauche / droite. Le camp dont le pays est celui de la salle est à ×1,35.
    private func crowdPan(_ game: UnsafeMutablePointer<PgGame>) -> (Float, Float) {
        let host = String(cString: pg_arena_country_code(pg_arena_current(game)))
        let cl = pg_char_id(game, Int32(PG_SIDE_LEFT))
        let cr = pg_char_id(game, Int32(PG_SIDE_RIGHT))
        let n = pg_char_count()
        let al: Int32 = (cl >= 0 && cl < n) ? pg_arena_for_char(cl) : -1
        let ar: Int32 = (cr >= 0 && cr < n) ? pg_arena_for_char(cr) : -1
        let sl = String(cString: pg_arena_country_code(al))
        let sr = String(cString: pg_arena_country_code(ar))
        let disc = pg_crowd_discipline_for_model(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
        let trim: Float = (disc == PG_DISC_PADEL || disc == PG_DISC_TENNIS) ? 1.0 : 0.96
        var gl: Float = trim
        var gr: Float = trim
        if !host.isEmpty && host == sl { gl *= AudioDirector.localBoost }
        if !host.isEmpty && host == sr { gr *= AudioDirector.localBoost }
        return (gl, gr)
    }

    // MARK: - Fichiers optionnels

    private func loadClipsIfNeeded() {
        if clipsLoaded { return }
        clipsLoaded = true
        musicA = Clip.load(named: "music-a")
        musicB = Clip.load(named: "music-b")
        sfxClip = Clip.load(named: "sfx-hit")
        crowdClip = Clip.load(named: "crowd-bed")
        vocalClip = Clip.load(named: "vocal-bus")
    }

    private final class Clip {
        var frames: [Float]
        var cursor = 0
        init(frames: [Float]) { self.frames = frames }
        func next() -> Float {
            if frames.isEmpty { return 0 }
            let s = frames[cursor]
            cursor += 1
            if cursor >= frames.count { cursor = 0 }
            return s
        }

        static func load(named name: String) -> Clip? {
            guard let url = locate(name) else { return nil }
            guard let file = try? AVAudioFile(forReading: url) else { return nil }
            let n = AVAudioFrameCount(file.length)
            guard n > 0, n < 8_000_000 else { return nil }
            guard let buf = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: n) else { return nil }
            do { try file.read(into: buf) } catch { return nil }
            let frames = Int(buf.frameLength)
            guard frames > 0 else { return nil }
            var mono = [Float](repeating: 0, count: frames)
            let ch = Int(file.processingFormat.channelCount)
            if let src = buf.floatChannelData {
                for i in 0..<frames {
                    var s = Float(0)
                    let cmax = ch > 0 ? ch : 1
                    for c in 0..<cmax { s += src[c][i] }
                    mono[i] = s / Float(cmax)
                }
            } else if let i16 = buf.int16ChannelData {
                for i in 0..<frames {
                    var s = Float(0)
                    let cmax = ch > 0 ? ch : 1
                    for c in 0..<cmax { s += Float(Double(i16[c][i]) / 32768.0) }
                    mono[i] = s / Float(cmax)
                }
            } else {
                return nil
            }
            return Clip(frames: mono)
        }

        static func locate(_ name: String) -> URL? {
            let fm = FileManager.default
            var dirs: [URL] = []
            if let res = Bundle.main.resourceURL {
                dirs.append(res.appendingPathComponent("audio", isDirectory: true))
                dirs.append(res)
            }
            dirs.append(URL(fileURLWithPath: "assets/audio", isDirectory: true))
            for dir in dirs {
                for ext in ["wav", "caf", "mp3"] {
                    let url = dir.appendingPathComponent(name).appendingPathExtension(ext)
                    if fm.fileExists(atPath: url.path) { return url }
                }
            }
            return nil
        }
    }
}

/// Platine rock procédurale. Les pas sont des motifs originaux, pas une reprise.
private struct RockDeck {
    var world = -1
    var step = 0
    var next = 0.0
    var bassPhase = 0.0
    var leadPhase = 0.0
    var kick: Float = 0
    var hat: Float = 0
    var hatNoise: Float = 0
    var ns: UInt32 = 0xA11CE

    mutating func advance(clock: Double, bpm: Float, rate: Int, trigger: Bool) {
        let b = bpm >= 30 ? bpm : 120
        let len = Double(rate) * 60.0 / Double(b) / 4.0
        var guardN = 0
        if trigger {
            while clock >= next && guardN < 2 {
                let bit = step & 15
                if bit % 4 == 0 { kick = 1 }
                if bit % 2 == 1 { hat = 1 }
                step = (step + 1) & 0xFFFF
                next += len
                guardN += 1
            }
            if guardN == 2 && clock > next { next = clock }
            let root = 40.0 + Double((world < 0 ? 0 : world) * 3)
            bassPhase += (root * 2) / Double(rate)
            if bassPhase >= 1 { bassPhase -= floor(bassPhase) }
            leadPhase += (root * 3) / Double(rate)
            if leadPhase >= 1 { leadPhase -= floor(leadPhase) }
        }
        if kick > 0 { kick *= 0.992 }
        if kick < 1e-4 { kick = 0 }
        if hat > 0 { hat *= 0.90 }
        if hat < 1e-4 { hat = 0 }
        ns ^= ns << 13
        ns ^= ns >> 17
        ns ^= ns << 5
        hatNoise = Float(Double(ns & 0xFFFF) / 32767.5 - 1.0)
    }
}

/// Anneau stéréo entrelacé. `write` sur le fil principal, `add` sur le fil audio.
private final class StereoRing: @unchecked Sendable {
    let cap: Int
    let mask: Int
    var data: [Float]
    var wr = 0
    var rd = 0
    let lock = NSLock()

    init(capacity: Int) {
        var c = 1
        while c < capacity { c <<= 1 }
        cap = c
        mask = c - 1
        data = [Float](repeating: 0, count: c * 2)
    }

    var queued: Int {
        lock.lock()
        defer { lock.unlock() }
        return (wr - rd) & mask
    }

    func write(_ src: UnsafePointer<Float>, frames: Int) {
        lock.lock()
        defer { lock.unlock() }
        let used = (wr - rd) & mask
        var n = frames
        let room = (cap - 1) - used
        if n > room { n = room }
        if n <= 0 { return }
        var i = 0
        while i < n {
            let idx = ((wr + i) & mask) * 2
            data[idx] = src[i * 2]
            data[idx + 1] = src[i * 2 + 1]
            i += 1
        }
        wr = (wr + n) & mask
    }

    func add(into dst: UnsafeMutablePointer<Float>, frames: Int) {
        lock.lock()
        defer { lock.unlock() }
        let have = (wr - rd) & mask
        let n = frames < have ? frames : have
        var i = 0
        while i < n {
            let idx = ((rd + i) & mask) * 2
            dst[i * 2] += data[idx]
            dst[i * 2 + 1] += data[idx + 1]
            i += 1
        }
        rd = (rd + n) & mask
    }
}