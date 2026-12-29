import Cocoa
import CPong3D
import simd

/// Mini-jeu Nibbles 3D sur le dessus du plexiglas supérieur de l'arène de Pong 3D.
/// Déclenché par 5 clics sur Ozzy Osbourne n'importe où il apparaît (y compris durant l'intro).
@MainActor
final class Nibbles3D {
    static let shared = Nibbles3D()

    private(set) var state = PgNibbles()
    private var ozzyPos: SIMD3<Float> = .zero
    private var ozzyVisible: Bool = false
    private var ozzyCloseUp: Bool = false
    private var ozzyClicks: Int = 0
    private var lastOzzyClick: Double = 0
    let comfort = NibblesComfort()
    let fx = NibblesFx()
    private(set) var poseFrom = NibblesPose.empty
    private var poseLive = NibblesPose.empty
    private var lastCourtWid: Float = 8
    private var lastCourtLen: Float = 14
    private var lastCourtHt: Float = 2.8
    private var lastPhase: Int32 = Int32(PG_NIB_OFF.rawValue)
    private var lastScore: Int32 = 0
    private var lastNibPaused = false
    private var lastNibRecord = -1
    private var lastHeadX: Int16 = 0
    private var lastHeadY: Int16 = 0
    private var haveHead = false
    /// Client LAN : le plateau suit les SNAP NIB1/NIB2 de l'hôte.
    private(set) var followHost = false
    private var haveNib1 = false
    private var snapRng: UInt32 = 0
    private var snapLen = 0
    private var heldNet: UInt32 = 0
    private var heldPadNet: UInt32 = 0
    private var padPrev: UInt32 = 0
    private var actionPulse = false

    var isActive: Bool { state.phase != Int32(PG_NIB_OFF.rawValue) }
    var paused: Bool { comfort.paused }
    var highScore: Int { comfort.highScore }
    var hitFlash: Float { fx.hitFlash }
    var eatFlash: Float { fx.eatFlash }
    var clearFlash: Float { fx.clearFlash }

    /// Toit plexiglas : plateau de Nibbles 3D, donc toujours dessiné pendant ce mini-jeu.
    /// En Pong 3D vue du dessus, le masquer évite d'obstruer et d'éblouir la table.
    static func plexiRoofVisible(camera: Int32, introOn: Bool, replay: Bool, planet: Bool) -> Bool {
        if shared.isActive { return true }
        if introOn || replay || planet { return true }
        return camera != Int32(PG_CAM_DESSUS)
    }

    private init() {
        pg_nibbles_init(&state, 0x02271948)
    }

    func beginFrame() {
        ozzyVisible = false
        ozzyCloseUp = false
    }

    func registerOzzy(worldPos: SIMD3<Float>, closeUp: Bool = false) {
        ozzyPos = worldPos
        ozzyVisible = true
        if closeUp { ozzyCloseUp = true }
    }

    /// Vérifie un clic souris sur Ozzy (5 clics consécutifs -> lancement de Nibbles 3D).
    func handleMouseDown(pix: SIMD2<Float>, viewSize: CGSize, viewProj: float4x4) -> Bool {
        if isActive { return true }
        guard ozzyVisible, viewSize.width > 0, viewSize.height > 0 else { return false }

        let hit: Bool
        if ozzyCloseUp {
            let cx = Float(viewSize.width) * 0.5
            let cy = Float(viewSize.height) * 0.5
            let d = hypot(pix.x - cx, pix.y - cy)
            hit = d < min(Float(viewSize.width), Float(viewSize.height)) * 0.55
        } else {
            let clip = viewProj * SIMD4<Float>(ozzyPos.x, ozzyPos.y + 1.0, ozzyPos.z, 1.0)
            if clip.w > 0.01 {
                let ndcX = clip.x / clip.w
                let ndcY = clip.y / clip.w
                let sx = (ndcX * 0.5 + 0.5) * Float(viewSize.width)
                let syTop = (0.5 - ndcY * 0.5) * Float(viewSize.height)
                let syBot = (0.5 + ndcY * 0.5) * Float(viewSize.height)
                let radius = max(240.0, min(Float(viewSize.width), Float(viewSize.height)) * 0.28)
                hit = hypot(pix.x - sx, pix.y - syTop) <= radius || hypot(pix.x - sx, pix.y - syBot) <= radius
            } else {
                hit = false
            }
        }

        let now = CACurrentMediaTime()
        if !hit {
            if now - lastOzzyClick > 2.5 { ozzyClicks = 0 }
            return false
        }
        if now - lastOzzyClick > 2.5 { ozzyClicks = 0 }
        ozzyClicks += 1
        lastOzzyClick = now
        if ozzyClicks >= 5 {
            ozzyClicks = 0
            pg_succes_note_ozzy()
            start()
        }
        /* Absorbe chaque clic sur Ozzy (1..5) pour ne pas sauter l'intro vers le menu */
        return true
    }

    func start() {
        followHost = false
        haveNib1 = false
        snapRng = 0
        snapLen = 0
        heldNet = 0
        heldPadNet = 0
        padPrev = 0
        actionPulse = false
        let seed = UInt32(truncatingIfNeeded: Int(CACurrentMediaTime() * 1000)) ^ 0x02270227
        pg_nibbles_start(&state, seed)
        comfort.resetRun()
        fx.reset()
        poseLive = NibblesPose.capture(state)
        poseFrom = poseLive
        lastPhase = Int32(PG_NIB_OFF.rawValue)
        lastScore = 0
    }

    func stop() {
        comfort.noteScore(Int(state.score))
        followHost = false
        haveNib1 = false
        snapRng = 0
        snapLen = 0
        heldNet = 0
        heldPadNet = 0
        padPrev = 0
        actionPulse = false
        pg_nibbles_stop(&state)
        comfort.resetRun()
        fx.reset()
        poseFrom = .empty
        poseLive = .empty
        lastPhase = Int32(PG_NIB_OFF.rawValue)
        lastScore = 0
    }

    func restart() {
        start()
    }

    func rememberCourt(wid: Float, len: Float, ht: Float) {
        lastCourtWid = wid
        lastCourtLen = len
        lastCourtHt = ht
    }

    /// Bits INPUT Nibbles (PR #62) : haut, bas, gauche, droite, action.
    func peekNetKeys() -> UInt32 {
        var k = heldNet | heldPadNet
        if actionPulse { k |= UInt32(PG_NIB_NET_ACTION) }
        return k
    }

    func consumeActionPulse() {
        actionPulse = false
    }

    func applyRemoteKeys(_ keys: UInt32) {
        pg_nibbles_apply_net_keys(&state, keys)
    }

    private func notePose(before: NibblesPose) {
        let after = NibblesPose.capture(state)
        let jumped = before.len != after.len && after.len < before.len
        let teleported = before.len > 0 && after.len > 0
            && (abs(Int(after.sx[0]) - Int(before.sx[0])) + abs(Int(after.sy[0]) - Int(before.sy[0]))) > 2
        if jumped || teleported || before.len == 0 {
            poseFrom = after
        } else if after.sx.indices.contains(0), before.sx.indices.contains(0),
                  after.sx[0] != before.sx[0] || after.sy[0] != before.sy[0] || after.len != before.len {
            poseFrom = before
        }
        poseLive = after
    }

    func tick(dt: Float) {
        guard isActive else { return }
        if followHost {
            /* Le SNAP hôte recale phase, score, tête, corps et chauve-souris.
             * On garde l'animation locale (temps, ailes, interpolation, FX). */
            let before = NibblesPose.capture(state)
            state.time_sec += dt
            state.bat_wing_phase += dt * 13.5
            notePose(before: before)
            comfort.noteScore(Int(state.score))
            fx.step(dt: dt, state: state, courtWid: lastCourtWid, courtLen: lastCourtLen,
                    courtHt: lastCourtHt, paused: false)
            return
        }
        if comfort.paused {
            fx.step(dt: dt, state: state, courtWid: lastCourtWid, courtLen: lastCourtLen,
                    courtHt: lastCourtHt, paused: true)
            return
        }
        comfort.applyTurns(to: &state)
        let before = NibblesPose.capture(state)
        pg_nibbles_tick(&state, dt)
        notePose(before: before)
        comfort.noteScore(Int(state.score))
        fx.step(dt: dt, state: state, courtWid: lastCourtWid, courtLen: lastCourtLen,
                courtHt: lastCourtHt, paused: false)
    }

    /// Déclenche les sons Nibbles dans le cœur, via AudioDirector, sans toucher
    /// aux bus Pong 3D. Appelé chaque frame après `tick`.
    func emitAudio(game: UnsafeMutablePointer<PgGame>, director: AudioDirector) {
        let phase = state.phase
        if lastPhase == Int32(PG_NIB_OFF.rawValue) && phase == Int32(PG_NIB_INTRO.rawValue) {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_INTRO))
        }
        if state.score > lastScore {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_EAT))
        }
        if state.phase == Int32(PG_NIB_PLAY.rawValue), haveHead,
           state.sx.0 != lastHeadX || state.sy.0 != lastHeadY {
            director.noteSnakeStep()
        }
        lastHeadX = state.sx.0
        lastHeadY = state.sy.0
        haveHead = state.phase != Int32(PG_NIB_OFF.rawValue)
        if phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) && lastPhase != Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_LEVEL))
        }
        let dying = phase == Int32(PG_NIB_DEAD.rawValue) || phase == Int32(PG_NIB_GAME_OVER.rawValue)
        let wasDying = lastPhase == Int32(PG_NIB_DEAD.rawValue) || lastPhase == Int32(PG_NIB_GAME_OVER.rawValue)
        if dying && !wasDying {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_DIE))
        }
        if phase == Int32(PG_NIB_GAME_OVER.rawValue) && lastPhase != Int32(PG_NIB_GAME_OVER.rawValue) {
            director.noteNibblesOver()
        }
        if comfort.paused && !lastNibPaused {
            director.noteNibblesPause()
        }
        if comfort.highScore > lastNibRecord && lastNibRecord >= 0 {
            director.noteNibblesRecord()
        }
        lastNibPaused = comfort.paused
        lastNibRecord = comfort.highScore
        lastPhase = phase
        lastScore = state.score
        if phase == Int32(PG_NIB_OFF.rawValue) {
            lastScore = 0
        }
    }

    /// Interpolation 0..1 entre la case précédente et la case courante.
    var moveAlpha: Float {
        if comfort.paused { return 1 }
        if state.phase != Int32(PG_NIB_PLAY.rawValue) { return 1 }
        let period = max(state.step_period, 0.001)
        return max(0, min(1, state.step_accum / period))
    }

    func handlePad(_ mask: UInt32) {
        guard isActive else { return }
        /* Bits manette séparés : un pad au neutre ne doit pas effacer le clavier. */
        var padBits: UInt32 = 0
        if mask & (UInt32(PG_KEY_P1_UP) | UInt32(PG_KEY_P2_UP)) != 0 {
            padBits |= UInt32(PG_NIB_NET_UP)
        }
        if mask & (UInt32(PG_KEY_P1_DOWN) | UInt32(PG_KEY_P2_DOWN)) != 0 {
            padBits |= UInt32(PG_NIB_NET_DOWN)
        }
        if mask & (UInt32(PG_KEY_P1_LEFT) | UInt32(PG_KEY_P2_LEFT)) != 0 {
            padBits |= UInt32(PG_NIB_NET_LEFT)
        }
        if mask & (UInt32(PG_KEY_P1_RIGHT) | UInt32(PG_KEY_P2_RIGHT)) != 0 {
            padBits |= UInt32(PG_NIB_NET_RIGHT)
        }
        heldPadNet = padBits
        let rising = mask & ~padPrev
        padPrev = mask
        if rising & UInt32(PG_KEY_OK) != 0 { actionPulse = true }
        if followHost {
            if mask & UInt32(PG_KEY_BACK) != 0 { stop() }
            return
        }
        comfort.consumePad(mask, state: &state, onQuit: { [weak self] in self?.stop() },
                           onRestart: { [weak self] in self?.restart() })
    }

    /// Applique un SNAP NIB1 (format Windows) au plateau Mac. Les octets
    /// supplémentaires après les segments sont acceptés par le lecteur C.
    @discardableResult
    func applySnap(_ packet: UnsafePointer<UInt8>, _ n: Int32) -> Bool {
        var next = state
        guard pg_nibbles_unpack_snap(packet, n, &next) != 0 else { return false }
        let before = NibblesPose.capture(state)
        state = next
        followHost = true
        haveNib1 = true
        snapRng = next.rng
        snapLen = Int(next.len)
        notePose(before: before)
        comfort.noteScore(Int(state.score))
        return true
    }

    /// Suite de segments NIB2. Sans NIB1 associé, le plateau n'est pas modifié.
    @discardableResult
    func applyExt(_ packet: UnsafePointer<UInt8>, _ n: Int32) -> Bool {
        var next = state
        let ok = pg_nibbles_unpack_ext(packet, n, &next, haveNib1 ? 1 : 0, snapRng, Int32(snapLen))
        guard ok != 0 else { return false }
        let before = NibblesPose.capture(state)
        state = next
        followHost = true
        snapLen = Int(next.len)
        notePose(before: before)
        return true
    }

    func leaveRemote() {
        if followHost { stop() }
    }

    func handleKeyDown(_ event: NSEvent) -> Bool {
        guard isActive else { return false }
        if event.isARepeat && event.keyCode != 126 && event.keyCode != 125
            && event.keyCode != 123 && event.keyCode != 124
            && event.keyCode != 13 && event.keyCode != 1
            && event.keyCode != 0 && event.keyCode != 2 {
            return true
        }
        switch event.keyCode {
        case 53: // Échap -> retour propre à Pong 3D
            stop()
            return true
        case 35: // P : pause
            if followHost { return true }
            comfort.togglePause(phase: state.phase)
            return true
        case 15: // R : relancer
            if followHost { return true }
            restart()
            return true
        case 126, 13: // Haut / W
            heldNet |= UInt32(PG_NIB_NET_UP)
            if followHost { return true }
            if comfort.paused { comfort.resume(); return true }
            comfort.enqueueTurn(Int32(PG_NIB_DIR_UP.rawValue), currentDir: state.dir)
            return true
        case 125, 1: // Bas / S
            heldNet |= UInt32(PG_NIB_NET_DOWN)
            if followHost { return true }
            if comfort.paused { comfort.resume(); return true }
            comfort.enqueueTurn(Int32(PG_NIB_DIR_DOWN.rawValue), currentDir: state.dir)
            return true
        case 123, 0: // Gauche / A
            heldNet |= UInt32(PG_NIB_NET_LEFT)
            if followHost { return true }
            if comfort.paused { comfort.resume(); return true }
            comfort.enqueueTurn(Int32(PG_NIB_DIR_LEFT.rawValue), currentDir: state.dir)
            return true
        case 124, 2: // Droite / D
            heldNet |= UInt32(PG_NIB_NET_RIGHT)
            if followHost { return true }
            if comfort.paused { comfort.resume(); return true }
            comfort.enqueueTurn(Int32(PG_NIB_DIR_RIGHT.rawValue), currentDir: state.dir)
            return true
        case 49, 36: // Espace / Entrée
            if !event.isARepeat { actionPulse = true }
            if followHost { return true }
            if comfort.paused {
                comfort.resume()
                return true
            }
            if state.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
                restart()
            } else {
                pg_nibbles_action(&state)
            }
            return true
        default:
            return true
        }
    }

    func handleKeyUp(_ event: NSEvent) -> Bool {
        guard isActive else { return false }
        switch event.keyCode {
        case 126, 13: heldNet &= ~UInt32(PG_NIB_NET_UP)
        case 125, 1: heldNet &= ~UInt32(PG_NIB_NET_DOWN)
        case 123, 0: heldNet &= ~UInt32(PG_NIB_NET_LEFT)
        case 124, 2: heldNet &= ~UInt32(PG_NIB_NET_RIGHT)
        default: break
        }
        return true
    }

    /// Caméra 3D dédiée : plan rapproché sur Ozzy pendant l'arrachement, puis vue 3D sur le dessus du plexiglas.
    func camera(courtWid: Float, courtLen: Float, courtHt: Float) -> (eye: SIMD3<Float>, target: SIMD3<Float>) {
        rememberCourt(wid: courtWid, len: courtLen, ht: courtHt)
        let topY = max(courtHt, 2.8)
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        if state.phase == Int32(PG_NIB_INTRO.rawValue) {
            let u = state.intro_u
            let startPos = SIMD3<Float>(0, topY + 0.55, cl * 0.22)
            let endTarget = SIMD3<Float>(0, topY + 0.06, 0)
            if u < 0.45 {
                let k = u / 0.45
                let shake = sin(state.time_sec * 48) * 0.03 * k
                let eye = startPos + SIMD3<Float>(shake, 0.35 - 0.1 * k, 1.45 - 0.25 * k)
                return (eye, startPos + SIMD3<Float>(0, 0.25, 0))
            } else {
                let k = min(1, (u - 0.45) / 0.55)
                let s = k * k * (3 - 2 * k)
                let eyeA = startPos + SIMD3<Float>(0, 0.25, 1.2)
                let eyeB = SIMD3<Float>(0, topY + max(cw, cl) * 0.88, cl * 0.46)
                let eye = eyeA + (eyeB - eyeA) * s
                let tgt = startPos + (endTarget - startPos) * s
                return (eye, tgt)
            }
        }
        let eye = SIMD3<Float>(0, topY + max(cw, cl) * 0.88, cl * 0.46)
        let target = SIMD3<Float>(0, topY + 0.06, 0)
        return (eye, target)
    }
}

extension MetalRenderer {
    /// Rendu 3D de la cinématique Ozzy (tête arrachée + colonne vertébrale + chair de serpent)
    /// et du plateau Nibbles 3D sur la face supérieure du plexiglas de la table de Pong 3D.
    func appendNibbles3D(opaque: inout [GPUInstance], glow: inout [GPUInstance],
                         courtWid: Float, courtLen: Float, courtHt: Float) {
        let nib = Nibbles3D.shared
        guard nib.isActive else { return }
        nib.rememberCourt(wid: courtWid, len: courtLen, ht: courtHt)
        let state = nib.state
        let cw = max(courtWid, 8.0)
        let cl = max(courtLen, 14.0)
        let topY = max(courtHt, 2.8) + 0.05
        let cellW = cw / Float(PG_NIBBLES_W)
        let cellL = cl / Float(PG_NIBBLES_H)
        let cellS = min(cellW, cellL)

        func cellPos(_ gx: Int, _ gy: Int, yOff: Float = 0) -> SIMD3<Float> {
            let wx = (Float(gx) + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
            let wz = (Float(gy) + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
            return SIMD3<Float>(wx, topY + yOff, wz)
        }

        /* 1. Cinématique d'introduction : tête d'Ozzy s'arrachant avec grande force + colonne vertébrale + chair de serpent */
        if state.phase == Int32(PG_NIB_INTRO.rawValue) {
            let u = state.intro_u
            let ozzyBase = SIMD3<Float>(0, topY + 0.15, cl * 0.22)
            /* Corps d'Ozzy restant en bas pendant l'arrachement */
            opaque.append(inst(trs(ozzyBase.x, ozzyBase.y, ozzyBase.z, 0.55, 0.65, 0.34),
                               SIMD3<Float>(0.08, 0.08, 0.10), 1.0))

            let launchK = max(0, min(1, (u - 0.40) / 0.35))
            let fleshK = max(0, min(1, (u - 0.62) / 0.35))
            let arcY = sin(launchK * Float.pi) * 2.4
            let startHead = ozzyBase + SIMD3<Float>(0, 0.52, 0)
            let landHead = cellPos(Int(state.sx.0), Int(state.sy.0), yOff: cellS * 0.55)
            let headPos = startHead + (landHead - startHead) * launchK + SIMD3<Float>(0, arcY, 0)

            /* Colonne vertébrale arrachée qui se recouvre de chair et d'écailles de serpent */
            let segCount = 7
            for i in 1...segCount {
                let frac = Float(i) / Float(segCount)
                let trailK = max(0, launchK - frac * 0.22)
                let segArc = sin(trailK * Float.pi) * 2.1
                let segPos = startHead + (landHead - startHead) * trailK
                    + SIMD3<Float>(sin(state.time_sec * 18 + frac * 6) * 0.06 * launchK, segArc - frac * 0.32 * (1 - launchK), frac * 0.18 * (1 - launchK))
                let boneCol = SIMD3<Float>(0.92, 0.88, 0.78)
                let fleshCol = SIMD3<Float>(0.10, 0.42, 0.18)
                let col = boneCol * (1 - fleshK) + fleshCol * fleshK
                let sc = cellS * (0.55 + 0.38 * fleshK) * (1.0 - frac * 0.25)
                opaque.append(inst(trs(segPos.x, segPos.y, segPos.z, sc, sc * 0.85, sc), col, 1.0))
                if fleshK < 0.75 {
                    /* Vertèbres visibles */
                    opaque.append(inst(trs(segPos.x, segPos.y + sc * 0.45, segPos.z, sc * 0.35, sc * 0.35, sc * 0.35),
                                       SIMD3<Float>(0.96, 0.94, 0.86), 1.0))
                }
            }

            /* Tête d'Ozzy se transformant en tête de serpent possédé */
            let morphK = min(1, u / 0.45)
            let headCol = SIMD3<Float>(0.85, 0.72, 0.62) * (1 - morphK) + SIMD3<Float>(0.12, 0.52, 0.20) * morphK
            let hScale = 0.34 * (1 - launchK * 0.35)
            opaque.append(inst(trs(headPos.x, headPos.y, headPos.z, hScale * 1.15, hScale * 0.9, hScale * 1.35),
                               headCol, 1.0))
            /* Yeux possédés lumineux */
            let eyeCol = SIMD3<Float>(1.8, 0.15, 0.15)
            glow.append(inst(trs(headPos.x - hScale * 0.32, headPos.y + hScale * 0.2, headPos.z + hScale * 0.5,
                                 hScale * 0.22, hScale * 0.16, hScale * 0.16), eyeCol, 1.0))
            glow.append(inst(trs(headPos.x + hScale * 0.32, headPos.y + hScale * 0.2, headPos.z + hScale * 0.5,
                                 hScale * 0.22, hScale * 0.16, hScale * 0.16), eyeCol, 1.0))
            return
        }

        let theme = NibblesAssets.theme(level: Int(state.level))
        appendNibblesDecor(opaque: &opaque, glow: &glow, state: state, theme: theme,
                           courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        /* Guides partagés : colonne/rangée, direction, cible, par-dessus le décor. */
        var guides = [PgNibGuideBox](repeating: PgNibGuideBox(), count: Int(PG_NIB_GUIDE_MAX))
        let nGuide = guides.withUnsafeMutableBufferPointer { buf -> Int32 in
            var st = state
            return pg_nibbles_guides(&st, cw, cl, courtHt, buf.baseAddress, Int32(PG_NIB_GUIDE_MAX))
        }
        for i in 0..<Int(nGuide) {
            let g = guides[i]
            let col = SIMD3<Float>(g.rgba.0, g.rgba.1, g.rgba.2)
            let a = g.rgba.3
            if g.glow > 0.12 || a < 0.85 {
                glow.append(inst(trs(g.pos.0, g.pos.1, g.pos.2, g.size.0, g.size.1, g.size.2), col, a, glow: g.glow))
            } else {
                opaque.append(inst(trs(g.pos.0, g.pos.1, g.pos.2, g.size.0, g.size.1, g.size.2), col, a))
            }
        }
        appendNibblesSnake(opaque: &opaque, glow: &glow, state: state, from: nib.poseFrom,
                           alpha: nib.moveAlpha, courtWid: courtWid, courtLen: courtLen, courtHt: courtHt,
                           hitFlash: nib.hitFlash, clearFlash: nib.clearFlash)
        if nib.hitFlash > 0.08 {
            let hx = (Float(state.sx.0) + 0.5 - Float(PG_NIBBLES_W) * 0.5) * cellW
            let hz = (Float(state.sy.0) + 0.5 - Float(PG_NIBBLES_H) * 0.5) * cellL
            glow.append(inst(trs(hx, topY + cellS * 0.55, hz, cellW * 1.6, cellS * 0.4, cellL * 1.6),
                             SIMD3<Float>(1.6, 0.18, 0.12), nib.hitFlash))
        }
        if state.phase != Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            appendNibblesBat(opaque: &opaque, glow: &glow, state: state,
                             courtWid: courtWid, courtLen: courtLen, courtHt: courtHt)
        }
        appendNibblesFx(glow: &glow, fx: nib.fx)
        if nib.clearFlash > 0.08 {
            for k in 0..<8 {
                let a = Float(k) * 0.785398 + state.time_sec * 2.4
                let rad = min(cw, cl) * (0.18 + 0.22 * (1 - nib.clearFlash))
                glow.append(inst(trs(cos(a) * rad, topY + cellS * (0.6 + 0.8 * nib.clearFlash), sin(a) * rad,
                                     cellS * 0.35, cellS * 0.35, cellS * 0.35),
                                 SIMD3<Float>(1.4, 1.15, 0.35), nib.clearFlash))
            }
        }
    }
}
