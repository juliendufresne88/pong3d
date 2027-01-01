import AVFoundation
import CPong3D
import Foundation
import Synchronization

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
/// Intro 114 s : une seule nappe (basse sombre + pulsation), sur ce directeur,
/// ajoutée au bus musique pendant que le cœur est muet. Le menu reprend ensuite.
final class AudioDirector: @unchecked Sendable {
    static let musicCap: Float = 0.25
    static let crowdCap: Float = 0.05
    static let localBoost: Float = 1.35
    /// Même cadence que la file AudioQueue et `pg_audio_render`. Un écart
    /// 44,1 / 48 kHz dans le callback crépite ; le matériel, lui, est converti par CoreAudio.
    static let engineRate: Double = 48000

    private let ring = StereoRing(capacity: 8192)
    /// Tampon de travail du fil principal. Le callback audio ne l'alloue pas.
    private var scratch: [Float] = []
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
    private var introWasOn = false
    private var introLastElapsed: Float = 0
    private var introTail: Float = 0
    private var sfxLoaded = false
    private var sfxClips: [String: SfxClip] = [:]
    private var sfxVoices: [SfxVoice] = Array(repeating: SfxVoice(), count: 8)
    private let sfxLock = NSLock()
    private var lastPhase = -1
    private var lastBest = -1
    private var introSfxPlayed = false
    /// Rempli pour les crochets C (fil principal).
    nonisolated(unsafe) static weak var hooked: AudioDirector?
    nonisolated(unsafe) static var hookGame: UnsafeMutablePointer<PgGame>?

    func takeResumeKick() -> Bool {
        let k = resumeKick
        resumeKick = false
        return k
    }

    /// Déclenche un son Nibbles 3D dans le cœur. Le mix Pong (SFX, foule, intro)
    /// reste inchangé : seul `pg_audio_nibbles` enfile les voix dédiées.
    func playNibbles(game: UnsafeMutablePointer<PgGame>, kind: Int32) {
        pg_audio_nibbles(game, kind)
    }

    func bindGame(_ game: UnsafeMutablePointer<PgGame>) {
        AudioDirector.hooked = self
        AudioDirector.hookGame = game
    }

    /// Complète l'anneau Swift jusqu'à `frames` images (appelé sur le fil principal).
    func render(game: UnsafeMutablePointer<PgGame>, rate: Int, frames: Int) {
        if frames <= 0 || rate < 8000 { return }
        /* Avant tout tick : un GAMEOVER ne doit pas voir hookGame encore vide. */
        bindGame(game)
        loadClipsIfNeeded()
        loadSfxIfNeeded()
        tickSfx(game: game)
        let have = ring.queued
        let need = frames > have ? frames - have : 0
        if need == 0 { return }
        if scratch.count < need * 2 {
            scratch = [Float](repeating: 0, count: need * 2)
        }
        scratch.withUnsafeMutableBufferPointer { buf in
            guard let base = buf.baseAddress else { return }
            synthesize(game: game, rate: rate, frames: need, dst: base)
            ring.write(base, frames: need)
        }
    }

    /// Genou linéaire, puis tangente hyperbolique. Pas de palier à ±1.
    static func softClip(_ x: Float, knee: Float, ceiling: Float) -> Float {
        let ax = abs(x)
        let ceil = ceiling > knee ? ceiling : knee + 0.001
        if ax <= knee || ax == 0 { return x }
        let span = ceil - knee
        var y = knee + span * tanh((ax - knee) / span)
        if y > ceil { y = ceil }
        return copysign(y, x)
    }

    /// Dernier garde du callback : le cœur reste sous 0,90, ici on ne
    /// franchit pas 0,94 si le directeur s'y ajoute.
    static func masterLimit(_ x: Float) -> Float {
        softClip(x, knee: 0.90, ceiling: 0.94)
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
        /* Musique et nappe d'intro : le cœur. Le Mac n'ajoute que les fichiers optionnels. */
        let musicOn = false && !muted && pg_audio_music_on(game) != 0 && phase != PG_PHASE_INTRO
        let introOn = false && !muted && phase == PG_PHASE_INTRO
        if musicOn { followWorld(Int(pg_opt_get(game, Int32(PG_OPT_WORLD)))) }
        let bpm = pg_audio_bpm(game)
        let (gl, gr) = crowdPan(game)
        let inv = 1.0 / Double(rate)
        var tail = introTail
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
                ml = AudioDirector.softClip(a + b, knee: AudioDirector.musicCap * 0.72, ceiling: AudioDirector.musicCap)
                mr = ml
            }
            if introOn {
                introWasOn = true
                introLastElapsed = Float(pg_intro_elapsed_ms(game)) / 1000
                tail = 0
            } else if introWasOn {
                introWasOn = false
                /* Fin naturelle (près de 114 s) : fondu qui chevauche le menu.
                   Skip avant ça : coupe immédiate, pas de queue.
                   La rampe est par échantillon : un palier par tampon crépite. */
                tail = introLastElapsed >= 111 ? 1.5 : 0
            }
            var bed: Float = 0
            if introOn {
                bed = introBed(elapsed: introLastElapsed)
                if pg_intro_line(game) == 0 {
                    let u = pg_intro_shot_unit(game)
                    let tS = Double(introLastElapsed) + Double(i) * inv
                    /* Bris de verre (u = 0.34..0.56) quand la balle fracasse la vitre et le logo Krackhead */
                    if u >= 0.34 && u < 0.58 {
                        let k = (u - 0.34) / 0.24
                        let env = (1 - k) * (1 - k)
                        let n1 = sin(Float(tS) * 14200.0) * sin(Float(tS) * 6100.0)
                        let n2 = sin(Float(tS) * 9800.0 + 1.1) * cos(Float(tS) * 4300.0)
                        let crack = (n1 * 0.55 + n2 * 0.45) * 0.38 * env
                        ml += crack
                        mr += crack * 0.95
                    }
                    /* Sifflement de balle (shhh) pané à DROITE quand la balle frôle l'oreille droite (u = 0.38..0.66) */
                    if u >= 0.38 && u < 0.66 {
                        let w = (u - 0.38) / 0.28
                        let bell = sin(w * .pi)
                        let freq = 2600.0 - 1500.0 * Double(w)
                        let whistle = sin(Float(tS * freq * 6.283185)) * 0.22 * bell
                        let air = sin(Float(tS) * 5300.0) * cos(Float(tS) * 2100.0) * 0.28 * bell
                        ml += (whistle + air) * 0.08
                        mr += (whistle + air) * 0.85
                    }
                }
            } else if tail > 0 {
                bed = introBed(elapsed: 114) * (tail / 1.5)
                tail = max(0, tail - Float(inv))
            }
            if bed != 0 {
                let vol = Float(pg_opt_get(game, Int32(PG_OPT_MUSIC_VOL))) / 10
                let k = bed * vol
                ml += k
                mr += k * 0.94
            }
            if let sfx = sfxClip {
                let s = sfx.next() * 0.45
                ml += s
                mr += s
            }
            if !introOn, let bed = crowdClip {
                let s = bed.next()
                let sl = AudioDirector.softClip(s * gl, knee: AudioDirector.crowdCap * 0.75, ceiling: AudioDirector.crowdCap)
                let sr = AudioDirector.softClip(s * gr, knee: AudioDirector.crowdCap * 0.75, ceiling: AudioDirector.crowdCap)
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
        mixSfx(dst: dst, frames: frames, rate: rate, game: game)
        introTail = tail
    }

    /// Conservé pour le mixage : le mix SFX s'ajoute après la boucle principale.
    private func mixSfx(dst: UnsafeMutablePointer<Float>, frames: Int, rate: Int, game: UnsafeMutablePointer<PgGame>) {
        var vol = Float(pg_opt_get(game, Int32(PG_OPT_SFX_VOL))) / 10
        if pg_opt_get(game, Int32(PG_OPT_MUTE)) != 0 { vol = 0 }
        if vol < 0 { vol = 0 }
        if vol > 1 { vol = 1 }
        sfxLock.lock()
        var i = 0
        while i < frames {
            var k = 0
            while k < sfxVoices.count {
                if sfxVoices[k].on, let clip = sfxVoices[k].clip {
                    if sfxVoices[k].pos >= Double(clip.frameCount) {
                        sfxVoices[k].on = false
                    } else {
                        if vol > 0 {
                            let s = clip.sample(at: sfxVoices[k].pos)
                            dst[i * 2] += s.0 * sfxVoices[k].gain * vol
                            dst[i * 2 + 1] += s.1 * sfxVoices[k].gain * vol
                        }
                        sfxVoices[k].pos += clip.step(outputRate: rate)
                    }
                }
                k += 1
            }
            i += 1
        }
        sfxLock.unlock()
    }

    func playSfx(_ id: String, gain: Float) {
        loadSfxIfNeeded()
        guard let clip = sfxClips[id] else { return }
        sfxLock.lock()
        var pick = 0
        var worst = -1.0
        for i in 0..<sfxVoices.count {
            if !sfxVoices[i].on {
                pick = i
                worst = 1e9
                break
            }
            if sfxVoices[i].pos > worst {
                worst = sfxVoices[i].pos
                pick = i
            }
        }
        sfxVoices[pick] = SfxVoice(clip: clip, pos: 0, gain: gain, on: true)
        sfxLock.unlock()
    }

    func handleSfxEvent(game: UnsafeMutablePointer<PgGame>?, type: Int, a: Int, b: Int) {
        if type == Int(PG_EVT_HIT) {
            if a == Int(PG_SIDE_LEFT) || a == Int(PG_SIDE_RIGHT) {
                playSfx("pong3d/frappe_raquette", gain: 0.90)
            } else if b == 1 {
                playSfx("pong3d/rebond_table", gain: 0.72)
            } else {
                playSfx("pong3d/rebond_mur_bande", gain: 0.80)
            }
            return
        }
        if type == Int(PG_EVT_SCORE) {
            playSfx("pong3d/but_point", gain: 0.85)
            playSfx("pong3d/foule_ovation", gain: 0.55)
            return
        }
        if type == Int(PG_EVT_GAMEOVER) {
            let resolved = game ?? AudioDirector.hookGame
            var human = false
            if let resolved {
                var view = PgView()
                pg_view(resolved, &view)
                human = Int(view.winner) == Int(pg_human_side(resolved))
            }
            /* Un seul son de résultat : victoire_match ou game_over.
             * Sans partie, on ne suppose pas une victoire humaine. */
            if human {
                playSfx("pong3d/victoire_match", gain: 0.90)
            } else {
                playSfx("commun/game_over", gain: 0.85)
            }
        }
    }

    func handleSfxUi(_ kind: Int) {
        if kind == Int(PG_AUD_MENU_OK) { playSfx("commun/menu_selection", gain: 0.70) }
        else if kind == Int(PG_AUD_MENU_BACK) { playSfx("commun/menu_clic", gain: 0.65) }
        else if kind == Int(PG_AUD_SERVE_GO) { playSfx("pong3d/service", gain: 0.80) }
        else if kind == Int(PG_AUD_OZZY_WHISTLE) {
            /* Le cœur synthétise déjà le sifflet dans l'anneau. Un fichier
             * optionnel s'ajoute s'il est présent, sans second master. */
            playSfx("pong3d/sifflet_ozzy", gain: 0.55)
        }
    }

    func handleSfxNibbles(_ kind: Int) {
        if kind == Int(PG_AUD_NIB_EAT) { playSfx("nibbles3d/pomme_collecte", gain: 0.80) }
        else if kind == Int(PG_AUD_NIB_DIE) { playSfx("nibbles3d/collision_mort", gain: 0.85) }
        else if kind == Int(PG_AUD_NIB_LEVEL) { playSfx("nibbles3d/niveau_nibbles", gain: 0.85) }
    }

    func noteNibblesPause() {
        playSfx("commun/pause", gain: 0.75)
    }

    func noteNibblesRecord() {
        playSfx("commun/record_nouveau", gain: 0.85)
    }

    func noteNibblesOver() {
        playSfx("commun/game_over", gain: 0.85)
    }

    private func rewindIntroSfx() {
        sfxLock.lock()
        for i in 0..<sfxVoices.count {
            if sfxVoices[i].on, let clip = sfxVoices[i].clip, clip.id == "pong3d/intro_pong" {
                sfxVoices[i].pos = 0
                sfxVoices[i].on = false
            }
        }
        sfxLock.unlock()
    }

    private func tickSfx(game: UnsafeMutablePointer<PgGame>) {
        var view = PgView()
        pg_view(game, &view)
        let phase = Int(view.phase)
        bindGame(game)
        if lastPhase != Int(PG_PHASE_PAUSE) && phase == Int(PG_PHASE_PAUSE) {
            playSfx("commun/pause", gain: 0.75)
        }
        if phase == Int(PG_PHASE_INTRO) && lastPhase != Int(PG_PHASE_INTRO) {
            rewindIntroSfx()
        }
        if phase == Int(PG_PHASE_INTRO) && !introSfxPlayed {
            /* Mac : pas de nappe intro-bed, et introOn reste coupé (#70). */
            playSfx("pong3d/intro_pong", gain: 0.70)
            playSfx("commun/intro_cinematique_impact", gain: 0.55)
            introSfxPlayed = true
        }
        if phase != Int(PG_PHASE_INTRO) { introSfxPlayed = false }
        pg_audio_set_intro_clip_playing(phase == Int(PG_PHASE_INTRO) && introClipPlaying() ? 1 : 0)
        if lastBest >= 0 && Int(view.best) > lastBest && view.best > 0 {
            playSfx("commun/record_nouveau", gain: 0.85)
        }
        lastBest = Int(view.best)
        lastPhase = phase
        bindGame(game)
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
        let dt = Float(d.bassDt)
        let kick = sin(ph * 2 * Float.pi) * d.kick
        let bass = ((ph * 2 - 1) - AudioDirector.polyblep(ph, dt)) * 0.35 * (0.25 + d.kick)
        let lead = sin(leadPh * 2 * Float.pi) * 0.18
        let hat = d.hatNoise * d.hat * 0.22
        return (kick * 0.55 + bass + lead + hat) * eq * AudioDirector.musicCap
    }

    private static func polyblep(_ t: Float, _ dt: Float) -> Float {
        if !(dt > 0) { return 0 }
        var u = t
        if u < dt {
            u /= dt
            return u + u - u * u - 1
        }
        if u > 1 - dt {
            u = (u - 1) / dt
            return u * u + u + u + 1
        }
        return 0
    }

    /// Une seule piste, 114 s, calée sur `pg_intro_elapsed_ms` (p01–p20).
    /// Nappe : fondamentale ré grave, quinte, octave. Pulsation lente qui
    /// se resserre après 70 s. Pic brut ≤ 0,09, puis × volume musique.
    private func introBed(elapsed t: Float) -> Float {
        let tau: Float = 6.2831853
        let fadeIn = min(1, max(0, t / 0.8))
        var rise = t / 90
        if rise > 1 { rise = 1 }
        let body = 0.040 + 0.028 * rise
        let pad = sin(t * 36.71 * tau) * 0.62
            + sin(t * 55.00 * tau + 0.35) * 0.28
            + sin(t * 73.42 * tau + 1.1) * 0.12
        let breathe = 0.82 + 0.18 * sin(t * 0.11 * tau)
        /* Pas de pulsation : le bip d'accent est coupé. La nappe seule reste. */
        var s = pad * breathe * body
        if t > 111.5 {
            let u = max(0, (114 - t) / 2.5)
            s *= 0.35 + 0.65 * u
        }
        s = AudioDirector.softClip(s, knee: 0.07, ceiling: 0.09)
        return s * fadeIn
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
        let out = AudioDirector.engineRate
        musicA = Clip.load(named: "music-a", outputRate: out)
        musicB = Clip.load(named: "music-b", outputRate: out)
        sfxClip = Clip.load(named: "sfx-hit", outputRate: out)
        crowdClip = Clip.load(named: "crowd-bed", outputRate: out)
        vocalClip = Clip.load(named: "vocal-bus", outputRate: out)
    }

    private func loadSfxIfNeeded() {
        if sfxLoaded { return }
        sfxLoaded = true
        let ids = [
            "pong3d/frappe_raquette", "pong3d/rebond_mur_bande", "pong3d/rebond_table",
            "pong3d/filet", "pong3d/but_point", "pong3d/service", "pong3d/foule_ovation",
            "pong3d/victoire_match", "pong3d/intro_pong",
            "nibbles3d/pomme_collecte", "nibbles3d/collision_mort", "nibbles3d/niveau_nibbles",
            "nibbles3d/bonus_apparition", "nibbles3d/deplacement_serpent",
            "commun/menu_clic", "commun/menu_selection", "commun/pause", "commun/game_over",
            "commun/record_nouveau", "commun/victoire", "commun/intro_cinematique_impact"
        ]
        for id in ids {
            if let clip = SfxClip.load(id: id) { sfxClips[id] = clip }
        }
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_HIT_PAD), sfxClips["pong3d/frappe_raquette"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_HIT_WALL), sfxClips["pong3d/rebond_mur_bande"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_HIT_TABLE), sfxClips["pong3d/rebond_table"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_SCORE), sfxClips["pong3d/but_point"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_GAMEOVER),
                                 (sfxClips["pong3d/victoire_match"] != nil || sfxClips["commun/game_over"] != nil) ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_MENU_OK), sfxClips["commun/menu_selection"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_MENU_BACK), sfxClips["commun/menu_clic"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_SERVE_GO), sfxClips["pong3d/service"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_NIB_EAT), sfxClips["nibbles3d/pomme_collecte"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_NIB_DIE), sfxClips["nibbles3d/collision_mort"] != nil ? 1 : 0)
        pg_audio_set_sfx_replace(Int32(PG_SFX_REP_NIB_LEVEL), sfxClips["nibbles3d/niveau_nibbles"] != nil ? 1 : 0)
        AudioDirector.hooked = self
        pg_audio_set_sfx_hooks(pgMacSfxEvent, pgMacSfxUi, pgMacSfxNibbles)
    }

    private struct SfxVoice {
        var clip: SfxClip?
        var pos = 0.0
        var gain: Float = 1
        var on = false
    }

    private var snakeGate = 0

    func noteSnakeStep() {
        if snakeGate > 0 {
            snakeGate -= 1
            return
        }
        snakeGate = 2
        playSfx("nibbles3d/deplacement_serpent", gain: 0.22)
    }

    private func introClipPlaying() -> Bool {
        sfxLock.lock()
        defer { sfxLock.unlock() }
        for voice in sfxVoices {
            if voice.on, let clip = voice.clip, clip.id == "pong3d/intro_pong",
               voice.pos < Double(clip.frameCount) {
                return true
            }
        }
        return false
    }

    private final class SfxClip {
        let id: String
        let left: [Float]
        let right: [Float]
        let sourceRate: Double
        var frameCount: Int { left.count }
        init(id: String, left: [Float], right: [Float], sourceRate: Double) {
            self.id = id
            self.left = left
            self.right = right
            self.sourceRate = sourceRate
        }
        func step(outputRate: Int) -> Double {
            let src = sourceRate > 1000 ? sourceRate : Double(outputRate)
            let out = outputRate > 1000 ? Double(outputRate) : AudioDirector.engineRate
            return src / out
        }
        func sample(at pos: Double) -> (Float, Float) {
            let n = left.count
            if n == 0 { return (0, 0) }
            let i0 = min(max(Int(pos), 0), n - 1)
            let i1 = i0 + 1 < n ? i0 + 1 : i0
            let f = Float(pos - Double(i0))
            let l = left[i0] * (1 - f) + left[i1] * f
            let r = right[i0] * (1 - f) + right[i1] * f
            return (l, r)
        }
        static func load(id: String) -> SfxClip? {
            guard let url = locate(id) else { return nil }
            guard let file = try? AVAudioFile(forReading: url) else { return nil }
            let n = AVAudioFrameCount(file.length)
            guard n > 0, n < 8_000_000 else { return nil }
            guard let buf = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: n) else { return nil }
            do { try file.read(into: buf) } catch { return nil }
            let frames = Int(buf.frameLength)
            guard frames > 0 else { return nil }
            var left = [Float](repeating: 0, count: frames)
            var right = [Float](repeating: 0, count: frames)
            let ch = Int(file.processingFormat.channelCount)
            if let src = buf.floatChannelData {
                for i in 0..<frames {
                    left[i] = src[0][i]
                    right[i] = ch > 1 ? src[1][i] : src[0][i]
                }
            } else if let i16 = buf.int16ChannelData {
                for i in 0..<frames {
                    left[i] = Float(Double(i16[0][i]) / 32768.0)
                    right[i] = ch > 1 ? Float(Double(i16[1][i]) / 32768.0) : left[i]
                }
            } else {
                return nil
            }
            return SfxClip(id: id, left: left, right: right, sourceRate: file.processingFormat.sampleRate)
        }
        static func locate(_ id: String) -> URL? {
            let fm = FileManager.default
            var dirs: [URL] = []
            if let res = Bundle.main.resourceURL {
                dirs.append(res.appendingPathComponent("audio/sfx", isDirectory: true))
                dirs.append(res.appendingPathComponent("sfx", isDirectory: true))
            }
            dirs.append(URL(fileURLWithPath: "assets/audio/sfx", isDirectory: true))
            for dir in dirs {
                let url = dir.appendingPathComponent(id).appendingPathExtension("wav")
                if fm.fileExists(atPath: url.path) { return url }
            }
            return nil
        }
    }

    private final class Clip {
        var frames: [Float]
        var pos = 0.0
        let step: Double
        let fade: Int
        init(frames: [Float], sourceRate: Double, outputRate: Double) {
            self.frames = frames
            let src = sourceRate > 1000 ? sourceRate : outputRate
            let out = outputRate > 1000 ? outputRate : AudioDirector.engineRate
            step = src / out
            let n = frames.count
            fade = min(512, n / 2)
        }

        /// Boucle avec fondu de raccord. Un splice brut (dernier → premier) clique.
        func next() -> Float {
            let n = frames.count
            if n == 0 { return 0 }
            if fade < 8 {
                let s = samplePlain(pos, n: n)
                pos += step
                if pos >= Double(n) { pos -= Double(n) }
                return s
            }
            if pos >= Double(n) { pos -= Double(n - fade) }
            if pos < 0 { pos = 0 }
            let s = sampleFaded(pos, n: n)
            pos += step
            if pos >= Double(n) { pos -= Double(n - fade) }
            return s
        }

        private func samplePlain(_ p: Double, n: Int) -> Float {
            let i0 = min(max(Int(p), 0), n - 1)
            let i1 = i0 + 1 < n ? i0 + 1 : 0
            let f = Float(p - Double(i0))
            return frames[i0] * (1 - f) + frames[i1] * f
        }

        private func at(_ idx: Int, n: Int) -> Float {
            var i = idx
            if i >= n { i -= (n - fade) }
            if i < 0 { i = 0 }
            if i >= n { i = n - 1 }
            if i >= n - fade {
                let k = i - (n - fade)
                var t = Float(k) / Float(fade)
                if t < 0 { t = 0 }
                if t > 1 { t = 1 }
                let b = frames[min(max(k, 0), n - 1)]
                return frames[i] * (1 - t) + b * t
            }
            return frames[i]
        }

        private func sampleFaded(_ p: Double, n: Int) -> Float {
            let i0 = Int(p)
            let f = Float(p - Double(i0))
            let a = at(i0, n: n)
            let b = at(i0 + 1, n: n)
            return a * (1 - f) + b * f
        }

        static func load(named name: String, outputRate: Double) -> Clip? {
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
            let srcRate = file.processingFormat.sampleRate
            return Clip(frames: mono, sourceRate: srcRate, outputRate: outputRate)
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

private let pgMacSfxEvent: @convention(c) (Int32, Int32, Int32) -> Void = { type, a, b in
    AudioDirector.hooked?.handleSfxEvent(game: AudioDirector.hookGame, type: Int(type), a: Int(a), b: Int(b))
}
private let pgMacSfxUi: @convention(c) (Int32) -> Void = { kind in
    AudioDirector.hooked?.handleSfxUi(Int(kind))
}
private let pgMacSfxNibbles: @convention(c) (Int32) -> Void = { kind in
    AudioDirector.hooked?.handleSfxNibbles(Int(kind))
}

/// Platine rock procédurale. Les pas sont des motifs originaux, pas une reprise.
private struct RockDeck {
    var world = -1
    var step = 0
    var next = 0.0
    var bassPhase = 0.0
    var leadPhase = 0.0
    var bassDt = 0.0
    var kick: Float = 0
    var hat: Float = 0
    var hatNoise: Float = 0
    var hatLp: Float = 0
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
        let white = Float(Double(Int32(bitPattern: ns)) / 2147483648.0)
        hatLp += 0.08 * (white - hatLp)
        hatNoise = hatLp
        let root = 40.0 + Double((world < 0 ? 0 : world) * 3)
        let sr = rate > 8000 ? rate : 48000
        bassDt = (root * 2) / Double(sr)
    }
}

/// Anneau stéréo entrelacé, un producteur (fil principal) et un consommateur
/// (callback audio). Indices atomiques : le callback ne prend pas de verrou.
private final class StereoRing: @unchecked Sendable {
    let cap: Int
    let mask: Int
    let data: UnsafeMutablePointer<Float>
    let wr = Atomic<Int>(0)
    let rd = Atomic<Int>(0)

    init(capacity: Int) {
        var c = 1
        while c < capacity { c <<= 1 }
        cap = c
        mask = c - 1
        let p = UnsafeMutablePointer<Float>.allocate(capacity: c * 2)
        p.initialize(repeating: 0, count: c * 2)
        data = p
    }

    deinit {
        data.deinitialize(count: cap * 2)
        data.deallocate()
    }

    var queued: Int {
        let w = wr.load(ordering: .acquiring)
        let r = rd.load(ordering: .acquiring)
        return (w - r) & mask
    }

    func write(_ src: UnsafePointer<Float>, frames: Int) {
        let r = rd.load(ordering: .acquiring)
        let w = wr.load(ordering: .relaxed)
        let used = (w - r) & mask
        var n = frames
        let room = (cap - 1) - used
        if n > room { n = room }
        if n <= 0 { return }
        var i = 0
        while i < n {
            let idx = ((w + i) & mask) * 2
            data[idx] = src[i * 2]
            data[idx + 1] = src[i * 2 + 1]
            i += 1
        }
        wr.store((w + n) & mask, ordering: .releasing)
    }

    func add(into dst: UnsafeMutablePointer<Float>, frames: Int) {
        let w = wr.load(ordering: .acquiring)
        let r = rd.load(ordering: .relaxed)
        let have = (w - r) & mask
        let n = frames < have ? frames : have
        if n <= 0 { return }
        var i = 0
        while i < n {
            let idx = ((r + i) & mask) * 2
            dst[i * 2] += data[idx]
            dst[i * 2 + 1] += data[idx + 1]
            i += 1
        }
        rd.store((r + n) & mask, ordering: .releasing)
    }
}