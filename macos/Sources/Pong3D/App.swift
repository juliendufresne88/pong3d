import AVFoundation
import AudioToolbox
import BundleMigration
import CPong3D
import Cocoa
import GameController
import MacInput
import MetalKit
import QuartzCore

private func aqCallback(_ user: UnsafeMutableRawPointer?, _ queue: AudioQueueRef, _ buf: AudioQueueBufferRef) {
    let audio = Unmanaged<SpeakerAudio>.fromOpaque(user!).takeUnretainedValue()
    audio.fill(queue, buf)
}

/// Fil audio : `fill` tourne sur le fil AudioQueue, `pump` sur le fil principal.
/// Le tampon PCM est protégé par l'anneau C (un producteur, un consommateur).
/// Latence : 512 trames (10,7 ms) × 3 tampons = 32 ms, anneau tenu à rate/20 = 50 ms.
/// Les deux budgets sont sous 60 ms (l'ancien couple 2048 / rate/6 dépassait 160 ms).
final class SpeakerAudio: @unchecked Sendable {
    let game: UnsafeMutablePointer<PgGame>
    var queue: AudioQueueRef?
    let rate = Int(AudioDirector.engineRate)
    /* 3 × 512 trames = 32 ms dans la file CoreAudio ; remplissage cible rate/20 (~50 ms). */
    let frames = 512
    let director = AudioDirector()
    /// Après un underrun, le tampon suivant entre en fondu (pas de marche à zéro).
    private var recover = 0

    init(game: UnsafeMutablePointer<PgGame>) {
        self.game = game
        var fmt = AudioStreamBasicDescription(
            mSampleRate: AudioDirector.engineRate,
            mFormatID: kAudioFormatLinearPCM,
            /* Entrelacé, pas planaire : pg_audio_read écrit LRLR. */
            mFormatFlags: kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagsNativeEndian,
            mBytesPerPacket: 8,
            mFramesPerPacket: 1,
            mBytesPerFrame: 8,
            mChannelsPerFrame: 2,
            mBitsPerChannel: 32,
            mReserved: 0
        )
        let selfPtr = Unmanaged.passUnretained(self).toOpaque()
        AudioQueueNewOutput(&fmt, aqCallback, selfPtr, nil, nil, 0, &queue)
        guard let queue else { return }
        /* Le cœur garde son bus musique. Le directeur Swift n'ajoute que l'intro. */
        let prime = frames * 3
        director.bindGame(game)
        pg_audio_render(game, Int32(rate), Int32(prime))
        director.render(game: game, rate: rate, frames: prime)
        for _ in 0..<3 {
            var buf: AudioQueueBufferRef?
            AudioQueueAllocateBuffer(queue, UInt32(frames * 8), &buf)
            if let buf { fill(queue, buf) }
        }
        AudioQueueStart(queue, nil)
    }

    func fill(_ queue: AudioQueueRef, _ buf: AudioQueueBufferRef) {
        let n = frames
        let ptr = buf.pointee.mAudioData.assumingMemoryBound(to: Float.self)
        if Bench.enabled, Int(pg_audio_queued(game)) < n { Bench.noteUnderrun() }
        let got = Int(pg_audio_read(game, ptr, Int32(n)))
        if got > 0 { director.mix(into: ptr, frames: got) }
        pg_dust_hiss_mix(game, ptr, Int32(n), Int32(rate))
        if recover > 0 && got > 0 {
            let m = min(recover, got)
            var k = 0
            while k < m {
                let t = Float(k + 1) / Float(m)
                ptr[k * 2] *= t
                ptr[k * 2 + 1] *= t
                k += 1
            }
            recover = 0
        }
        if got < n {
            if got > 0 {
                let fade = min(64, got)
                var k = 0
                while k < fade {
                    let t = Float(fade - k) / Float(fade)
                    let i = (got - fade + k) * 2
                    ptr[i] *= t
                    ptr[i + 1] *= t
                    k += 1
                }
            }
            recover = 64
        }
        var i = 0
        while i < n * 2 {
            ptr[i] = AudioDirector.masterLimit(ptr[i])
            i += 1
        }
        buf.pointee.mAudioDataByteSize = UInt32(n * 8)
        AudioQueueEnqueueBuffer(queue, buf, 0, nil)
    }

    func pump() {
        let target = rate / 20
        let have = Int(pg_audio_queued(game))
        if have < target {
            pg_audio_render(game, Int32(rate), Int32(target - have))
        }
        director.render(game: game, rate: rate, frames: target)
        if director.takeResumeKick(), let queue {
            /* A1 : si la file s'était tue, on la relance. Déjà en marche : on ignore l'erreur. */
            AudioQueueStart(queue, nil)
        }
    }

    func shutdown() {
        if let queue {
            AudioQueueStop(queue, true)
            AudioQueueDispose(queue, true)
            self.queue = nil
        }
    }
}

@MainActor
final class GameView: MTKView {
    static let prefsKey = "pong3d.prefs"
    var held = Set<UInt16>()
    var game: UnsafeMutablePointer<PgGame>!
    var renderer: MetalRenderer!
    var audio: SpeakerAudio!
    var lastTime = CACurrentMediaTime()
    var launchT0: Double = 0
    /* Reste fractionnaire des millisecondes du tick : à 120 Hz, 8,33 ms ne doit pas devenir 8. */
    var msCarry: Double = 0
    /* Palier Graphismes appliqué, et valeur demandée en attente (on laisse le choix se poser avant de reconstruire). */
    var gfxLevel: Int32 = -1
    var gfxWanted: Int32 = -1
    var gfxWantedAt: Double = 0
    var gfxPendingRebuild = false
    var fpsFrames = 0
    var fpsT0: Double = 0
    var lastSave = CACurrentMediaTime()
    var msAccum = 0.0
    var benchArena = Int.min
    var fx = FeedbackFX()
    /* Souris / trackpad */
    var mousePix = SIMD2<Float>(-1, -1)
    var mouseMovedAt: Double = 0
    var mouseFresh = false
    var mouseInside = false
    var pendingClick = false
    var smashPadBits: UInt32 = 0
    var hudFpsFrames = 0
    var hudFpsStamp = CACurrentMediaTime()
    /* Captures / tests : actions injectées une par une (une image sur deux, pour de vrais fronts). */
    var debugQueue: [UInt32] = []
    var replaySparkSeen = 0
    var debugGap = false
    var trackingArea: NSTrackingArea?
    var padObservers: [NSObjectProtocol] = []
    /* Plein écran : seulement l'option utilisateur. Curseur caché seulement en jeu, fenêtre clé. */
    var cursorHidden = false
    var fsBusy = false
    var fsUserExit = false
    /* true quand c'est le jeu (option / Cmd-Ctrl-F) qui demande la bascule ; false = bouton vert macOS ou menu Fenêtre. */
    var fsAppToggle = false
    /// Le plein écran sauvé attend que la fenêtre soit devant. Sinon macOS 14 l'envoie dans un Space caché.
    var fsLaunchReadyAt: Double = 0
    func fullscreenLaunchReady() -> Bool {
        fsLaunchReadyAt <= 0 || CACurrentMediaTime() >= fsLaunchReadyAt
    }
    var focus = FocusGate()
    var padGuard = NeutralGuard()
    var resumeGuard = NeutralGuard()
    var padOrder: [ObjectIdentifier] = []
    var padNeutral = true
    var inputFocused = false
    weak var hostWindow: NSWindow?
    var net: NetPlay?
    let board = LeaderboardNet()
    var logoKeysPrev: UInt32 = 0

    func boot() {
        var seed = UInt32(Date().timeIntervalSince1970) & 0x7FFFFFFF
        if seed == 0 { seed = 1 }
        game = pg_game_create(seed)
        /* Préférences (options, touches, statistiques) gardées entre les lancements. */
        if let saved = UserDefaults.standard.string(forKey: GameView.prefsKey) {
            _ = saved.withCString { pg_prefs_load(game, $0) }
        }
        HudCreatif.loadSucces()
        if !Bench.enabled { pg_intro_start(game) }
        board.load(game)
        tourCtl.restore()
        /* Benchmark : écrase le préréglage sauvé. Défaut C = Hard as Fuck (2). */
        Bench.applyQuality(game)
        audio = SpeakerAudio(game: game)
        lastTime = CACurrentMediaTime()
        /* Manettes : Bluetooth ou USB, branchées avant ou pendant la partie. */
        let nc = NotificationCenter.default
        padObservers.append(nc.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { n in
            let name = (n.object as? GCController)?.vendorName ?? "manette"
            fputs("Manette connectée : \(name)\n", stderr)
        })
        padObservers.append(nc.addObserver(forName: .GCControllerDidDisconnect, object: nil, queue: .main) { n in
            let name = (n.object as? GCController)?.vendorName ?? "manette"
            fputs("Manette déconnectée : \(name)\n", stderr)
        })
        GCController.shouldMonitorBackgroundEvents = false
        assertKeyLayout()
    }

    /// Les bits Swift doivent rester ceux du cœur (pong3d.h).
    private func assertKeyLayout() {
        precondition(GameKey.p1Left == UInt32(PG_KEY_P1_LEFT))
        precondition(GameKey.p1Right == UInt32(PG_KEY_P1_RIGHT))
        precondition(GameKey.p1Up == UInt32(PG_KEY_P1_UP))
        precondition(GameKey.p1Down == UInt32(PG_KEY_P1_DOWN))
        precondition(GameKey.p2Left == UInt32(PG_KEY_P2_LEFT))
        precondition(GameKey.p2Right == UInt32(PG_KEY_P2_RIGHT))
        precondition(GameKey.p2Up == UInt32(PG_KEY_P2_UP))
        precondition(GameKey.p2Down == UInt32(PG_KEY_P2_DOWN))
        precondition(GameKey.any == UInt32(PG_KEY_ANY))
        precondition(PadButtons.a.rawValue == UInt32(PG_PAD_A))
        precondition(PadButtons.b.rawValue == UInt32(PG_PAD_B))
        precondition(PadButtons.menu.rawValue == UInt32(PG_PAD_MENU))
    }

    /// Manettes étendues, dans l'ordre de branchement. Deux DualSense Edge ne se mélangent pas.
    func readControllers() -> [PadDeviceSample] {
        let list = GCController.controllers().filter { $0.extendedGamepad != nil }
        let live = Set(list.map { ObjectIdentifier($0) })
        padOrder.removeAll { !live.contains($0) }
        for c in list {
            let id = ObjectIdentifier(c)
            if !padOrder.contains(id) { padOrder.append(id) }
        }
        return list.compactMap { c -> PadDeviceSample? in
            guard let gp = c.extendedGamepad else { return nil }
            var buttons: PadButtons = []
            if gp.dpad.up.isPressed { buttons.insert(.up) }
            if gp.dpad.down.isPressed { buttons.insert(.down) }
            if gp.dpad.left.isPressed { buttons.insert(.left) }
            if gp.dpad.right.isPressed { buttons.insert(.right) }
            if gp.buttonA.isPressed { buttons.insert(.a) }
            if gp.buttonB.isPressed { buttons.insert(.b) }
            if gp.buttonMenu.isPressed { buttons.insert(.menu) }
            if gp.leftShoulder.isPressed { buttons.insert(.shoulderL) }
            if gp.rightShoulder.isPressed { buttons.insert(.shoulderR) }
            let slot = padOrder.firstIndex(of: ObjectIdentifier(c)) ?? 0
            let index: Int?
            switch c.playerIndex {
            case .index1: index = 1
            case .index2: index = 2
            case .indexUnset, .index3, .index4: index = nil
            @unknown default: index = nil
            }
            var vendor = c.vendorName ?? ""
            if gp is GCDualSenseGamepad, !vendor.lowercased().contains("dualsense"), !vendor.lowercased().contains("edge") {
                vendor = c.productCategory.lowercased().contains("edge") ? "DualSense Edge" : "DualSense"
            }
            let profile = StickProfile.resolve(vendorName: vendor, productCategory: c.productCategory)
            let stick = MacPad.pickStick(
                left: RadialStick(x: gp.leftThumbstick.xAxis.value, y: gp.leftThumbstick.yAxis.value),
                right: RadialStick(x: gp.rightThumbstick.xAxis.value, y: gp.rightThumbstick.yAxis.value),
                profile: profile
            )
            var sample = PadDeviceSample(
                vendorName: vendor,
                productCategory: c.productCategory,
                stick: stick,
                buttons: buttons,
                playerIndex: index,
                slotHint: slot
            )
            sample.smash = gp.rightTrigger.value > 0.35 || gp.buttonX.isPressed
            return sample
        }
    }

    /// Une image, un échantillon. Zone morte radiale, P1/P2 séparés, aucun état figé hors focus.
    func pollPads() -> UInt32 {
        guard game != nil, renderer != nil else { padNeutral = true; return 0 }
        var bv = PgView()
        pg_view(game, &bv)
        let pages = bv.phase == PG_PHASE_ARENA || (bv.phase == PG_PHASE_TITLE && pg_menu_page(game) == Int32(PG_PAGE_ARENA))
        let devices = readControllers()
        smashPadBits = MacPad.smashBits(devices: devices)
        let networked = pg_net_role(game) != Int32(PG_NET_OFF)
        let localTwo = MacPad.separatesPlayers(players: Int(pg_players(game)), networked: networked)
        let action = MacPad.actions(
            devices: devices,
            twoPlayers: localTwo,
            inPlay: bv.phase == PG_PHASE_PLAY,
            shouldersTurnPages: pages,
            networked: networked
        )
        renderer.padName = action.label
        padNeutral = action.neutral
        if !inputFocused || pg_bind_capturing(game) >= 0 { return 0 }
        if resumeGuard.blocks(neutral: action.neutral) { return 0 }
        let faces = MacPad.separatedFaces(devices: devices, localTwo: localTwo, inPlay: bv.phase == PG_PHASE_PLAY)
        let face = pg_pad_mask(game, 0, 0, faces.face)
        var m = action.directions | face
        if faces.p2A {
            m |= UInt32(PG_KEY_ANY)
            if pg_opt_get(game, Int32(PG_OPT_SMASH)) != 0 { m |= UInt32(PG_KEY_P2_SMASH) }
        }
        if action.directions != 0 { m |= UInt32(PG_KEY_ANY) }
        return m
    }


    private func isArenaBrowse() -> Bool {
        guard game != nil else { return false }
        var bv = PgView()
        pg_view(game, &bv)
        if bv.phase == PG_PHASE_ARENA { return true }
        return bv.phase == PG_PHASE_TITLE && pg_menu_page(game) == Int32(PG_PAGE_ARENA)
    }

    // MARK: souris

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let t = trackingArea { removeTrackingArea(t) }
        let t = NSTrackingArea(rect: bounds, options: [.mouseMoved, .mouseEnteredAndExited, .activeInKeyWindow, .inVisibleRect],
                               owner: self, userInfo: nil)
        addTrackingArea(t)
        trackingArea = t
    }

    private func trackMouse(_ event: NSEvent) {
        let p = convert(event.locationInWindow, from: nil)
        mousePix = retinaPixel(viewPoint: p)
        mouseMovedAt = CACurrentMediaTime()
        mouseFresh = true
        mouseInside = true
    }

    /// Pixel du drawable. `backingScaleFactor` (2 sur le 3456×2234) aligne le clic
    /// sans le décalage d'origine de `convertToBacking`.
    func retinaPixel(viewPoint p: NSPoint) -> SIMD2<Float> {
        let scale = Double(window?.backingScaleFactor ?? NSScreen.main?.backingScaleFactor ?? 2)
        let pix = RetinaPointer.drawablePixel(
            viewX: Double(p.x), viewY: Double(p.y),
            boundsX: Double(bounds.minX), boundsY: Double(bounds.minY),
            boundsW: Double(bounds.width), boundsH: Double(bounds.height),
            drawableW: Double(drawableSize.width), drawableH: Double(drawableSize.height),
            backingScaleFactor: scale
        )
        return SIMD2<Float>(pix.x, pix.y)
    }
    override func mouseMoved(with event: NSEvent) { trackMouse(event) }
    override func mouseDragged(with event: NSEvent) { trackMouse(event) }
    override func mouseEntered(with event: NSEvent) { trackMouse(event) }
    override func mouseExited(with event: NSEvent) { mouseInside = false }
    override func mouseDown(with event: NSEvent) {
        trackMouse(event)
        if Nibbles3D.shared.handleMouseDown(pix: mousePix, viewSize: drawableSize, viewProj: renderer.lastViewProj) {
            return
        }
        pendingClick = true
    }

    private func menuRow(at p: SIMD2<Float>) -> Int? {
        for (i, r) in renderer.menuRows where p.x >= r.x && p.x <= r.x + r.z && p.y >= r.y && p.y <= r.y + r.w {
            return i
        }
        return nil
    }

    /// Projette le pointeur sur le plan de la raquette du joueur 1 (caméra de la dernière image).
    private func pointerTarget(_ bv: PgView) -> SIMD2<Float>? {
        let W = Float(drawableSize.width), H = Float(drawableSize.height)
        guard W > 0, H > 0 else { return nil }
        let nx = mousePix.x / W * 2 - 1, ny = 1 - mousePix.y / H * 2
        let inv = renderer.lastViewProj.inverse
        var a = inv * SIMD4<Float>(nx, ny, 0, 1)
        var b = inv * SIMD4<Float>(nx, ny, 1, 1)
        guard abs(a.w) > 1e-6, abs(b.w) > 1e-6 else { return nil }
        a /= a.w
        b /= b.w
        let zp = pg_human_side(game) == Int32(PG_SIDE_LEFT) ? bv.paddle_l.2 : bv.paddle_r.2
        let dz = b.z - a.z
        guard abs(dz) > 1e-4 else { return nil }
        let t = (zp - a.z) / dz
        guard t > 0, t.isFinite else { return nil }
        let x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t
        return SIMD2<Float>(x, y)
    }

    /// Souris : survol / clic au menu, raquette en jeu. Renvoie les actions à ajouter.
    private func mouseMask(keyboardOrPad: UInt32) -> UInt32 {
        if !inputFocused {
            if game != nil { pg_pointer_set(game, 0, 0, 0) }
            pendingClick = false
            mouseFresh = false
            return 0
        }
        var bv = PgView()
        pg_view(game, &bv)
        var m: UInt32 = 0
        let capturing = pg_bind_capturing(game) >= 0
        let dirs = UInt32(PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT | PG_KEY_P1_UP | PG_KEY_P1_DOWN |
                          PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_UP | PG_KEY_P2_DOWN)
        if keyboardOrPad & dirs != 0 { mouseMovedAt = 0 } /* le clavier / la manette reprend la main */
        if isArenaBrowse() {
            /* Boutons de page (1000 préc., 1001 suiv.) ou confirmation (1002). */
            if pendingClick, !capturing, let row = menuRow(at: mousePix) {
                if row == 1000 { m |= UInt32(PG_KEY_P1_LEFT | PG_KEY_P2_LEFT) }
                else if row == 1001 { m |= UInt32(PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT) }
                else if row == 1002 { m |= UInt32(PG_KEY_OK) }
                else if row == 1003 { m |= UInt32(PG_KEY_BACK) }
            }
        } else if bv.phase == PG_PHASE_TITLE {
            let wasCursor = Int(pg_menu_cursor(game))
            if !capturing, mouseFresh, let row = menuRow(at: mousePix), row < 1000 { _ = pg_menu_set_cursor(game, Int32(row)) }
            if pendingClick && !capturing, let row = menuRow(at: mousePix) {
                if row == 1003 { m |= UInt32(PG_KEY_BACK) | UInt32(PG_KEY_ANY) }   /* bouton ‹ Retour */
                else {
                    _ = pg_menu_set_cursor(game, Int32(row))
                    /* Premier clic sur le champ code : focus. Entrée (ou second clic) rejoint. */
                    let focusOnly = wasCursor != row
                        && pg_menu_kind(game, Int32(row)) == Int32(PG_ITEM_NET)
                        && pg_menu_arg(game, Int32(row)) == Int32(PG_NET_ACT_CODE)
                    if !focusOnly { m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY) }
                }
            }
        } else if bv.phase == PG_PHASE_SELECT || bv.phase == PG_PHASE_PAUSE {
            /* Survol = sélection, clic = valider (sur un bouton seulement), ‹ Retour = Échap. */
            let row = menuRow(at: mousePix)
            if mouseFresh, let r = row, r < 1000 {
                if bv.phase == PG_PHASE_SELECT { _ = pg_char_set_cursor(game, Int32(r)) } else { _ = pg_pause_set_cursor(game, Int32(r)) }
            }
            if pendingClick, let r = row {
                if r == 1003 { m |= UInt32(PG_KEY_BACK) | UInt32(PG_KEY_ANY) }
                else if r < 1000 {
                    if bv.phase == PG_PHASE_SELECT { _ = pg_char_set_cursor(game, Int32(r)) } else { _ = pg_pause_set_cursor(game, Int32(r)) }
                    m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY)
                }
            }
        } else if bv.phase == PG_PHASE_PLAY && pendingClick {
            m |= UInt32(PG_KEY_SMASH)
        } else if bv.phase != PG_PHASE_PLAY && pendingClick {
            if menuRow(at: mousePix) == 1003 { m |= UInt32(PG_KEY_BACK) | UInt32(PG_KEY_ANY) }   /* briefing : ‹ Retour */
            else { m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY) } /* intro, briefing, plongée, fin de manche */
        }
        if bv.phase == PG_PHASE_PLAY {
            let localTwo = pg_players(game) == 2 && pg_net_role(game) == Int32(PG_NET_OFF)
            let players = MacPad.smashPlayers(bits: smashPadBits, localTwo: localTwo)
            if players & 1 != 0 { m |= UInt32(PG_KEY_SMASH) }
            if players & 2 != 0 { m |= UInt32(PG_KEY_P2_SMASH) }
        }
        smashPadBits = 0
        renderer.hotRow = (mouseInside && bv.phase != PG_PHASE_PLAY) ? (menuRow(at: mousePix) ?? -1) : -1
        let recent = CACurrentMediaTime() - mouseMovedAt < 3.0
        if bv.phase == PG_PHASE_PLAY && mouseInside && recent, let p = pointerTarget(bv) {
            pg_pointer_set(game, 1, p.x, p.y)
        } else {
            pg_pointer_set(game, 0, 0, 0)
        }
        pendingClick = false /* un clic pendant une capture est simplement ignoré */
        mouseFresh = false
        return m
    }

    func savePrefs() {
        guard game != nil else { return }
        board.save(game)
        guard pg_prefs_dirty(game) != 0 else { return }
        var buf = [CChar](repeating: 0, count: 8192)
        let n = buf.withUnsafeMutableBufferPointer { pg_prefs_save(game, $0.baseAddress, Int32($0.count)) }
        if n > 0 {
            let s = buf.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
            UserDefaults.standard.set(s, forKey: GameView.prefsKey)
            pg_prefs_clear_dirty(game)
        }
    }

    /// Masque d'actions à partir des touches tenues et des liaisons (écran Contrôles).
    func mask() -> UInt32 {
        guard inputFocused else { return 0 }
        let keys = Array(held)
        var bv = PgView()
        pg_view(game, &bv)
        guard bv.phase != PG_PHASE_PLAY else {
            return keys.withUnsafeBufferPointer { pg_bind_mask(game, $0.baseAddress, Int32($0.count)) }
        }
        /* Hors partie, navigation fixe et identique partout, quelles que soient les liaisons :
         * flèches = directions, Entrée = valider, Échap = retour. Ainsi une flèche assignée
         * à un contrôle (écran Contrôles) n'empêche jamais de naviguer dans les menus. */
        let fixed: [UInt16: UInt32] = MacKeyboard.fixed
        let xSkip = skipsWithX()
        let other = keys.filter { fixed[$0] == nil && !(xSkip && $0 == 7) }
        var m = other.withUnsafeBufferPointer { pg_bind_mask(game, $0.baseAddress, Int32($0.count)) }
        for k in keys { if let f = fixed[k] { m |= f | UInt32(PG_KEY_ANY) } }
        if xSkip, keys.contains(7) { m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY) }
        return m
    }

    private func skipsWithX() -> Bool {
        var bv = PgView()
        pg_view(game, &bv)
        return bv.phase == PG_PHASE_BRIEFING || bv.phase == PG_PHASE_TRANSIT || bv.phase == PG_PHASE_ARENA
    }

    override var acceptsFirstResponder: Bool { true }
    /* Commandes de test par fichier (captures reproductibles sans injecter de touches) :
     * ~/Pong3D/captures/debug-cmd.txt, une commande par ligne : play | model N | phase N | arena N | point | over.
     * Le fichier est vidé une fois lu. */
    var debugPollT: Double = 0
    func pollDebugCommands(now: Double) {
        guard let path = AppPaths.capturePath("debug-cmd.txt") else { return }
        if now - debugPollT < 0.3 { return }
        debugPollT = now
        guard let s = try? String(contentsOfFile: path, encoding: .utf8),
              !s.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return }
        try? "".write(toFile: path, atomically: true, encoding: .utf8)
        for line in s.split(separator: "\n") {
            let w = line.split(separator: " ")
            guard let c = w.first else { continue }
            let n = w.count > 1 ? Int32(w[1]) ?? 0 : 0
            switch c {
            case "play": pg_debug_begin_play(game)
            case "model": _ = pg_opt_set(game, Int32(PG_OPT_PADDLE_MODEL), n)
            case "gfx": _ = pg_opt_set(game, Int32(PG_OPT_GFX), n)
            case "mute": if w.count > 1 { renderer.debugMuted.formSymmetricDifference([String(w[1])]) }
            case "fps": preferredFramesPerSecond = n > 0 ? Int(n) : renderer.profile.framesPerSecond(screen: window?.screen)
            case "phase": pg_debug_set_phase(game, n)
            case "arena": pg_menu_open_arena(game); pg_arena_goto(game, n)
            case "point": pg_debug_force_score(game, pg_opt_get(game, Int32(PG_OPT_SIDE)))
            case "replay": pg_replay_seed(game)
            case "over": pg_debug_force_over(game)
            case "quitask": openQuit()
            case "quitnoc":   /* quitnoc QUE (ou QC, même délégation) : force le pays du pongiste */
                if w.count > 1 {
                    var code = String(w[1]).uppercased()
                    if code == "QC" { code = "QUE" }
                    for i in 0..<Int(pg_noc_count()) where String(cString: pg_noc_code(Int32(i))) == code { renderer.quit.noc = i }
                }
            case "tour": tourCtl.screen = tourCtl.started ? .bracket : .setup
            case "tourpick": tourCtl.pick = max(0, min(tourCtl.size - 1, Int(n)))
            case "tourstart": tourCtl.begin()
            case "tourclose": tourCtl.screen = .closed
            case "tourwin", "tourlose":
                if tourCtl.pending == nil, tourCtl.started {
                    let k = Int(pg_tour_player_series(&tourCtl.tour))
                    if k >= 0 { tourCtl.pending = (Int(tourCtl.tour.round), k) }
                }
                celebrate(tourCtl.record(humanWon: c == "tourwin"))
                tourCtl.screen = .bracket
            case "tourcup": if tourCtl.forceCup() { celebrate(.cup) }; tourCtl.screen = .closed
            case "fw": startFireworks(grand: n != 0)
            case "toplanet": renderer.planet.toPlanet(from: Int(pg_arena_current(game)))
            case "toroom":   /* toroom N (1..27) : planète → salle N */
                let to = Int(n) - 1, from = Int(pg_arena_current(game)), g = game
                if to >= 0 && to < Int(PG_ARENA_COUNT) { renderer.planet.toRoom(to, from: from, onSwitch: { a in pg_arena_set_choice(g, Int32(a)) }) }
            case "travel":   /* travel N : salle courante → planète → arc → salle N */
                let to = Int(n) - 1, from = Int(pg_arena_current(game)), g = game
                if to >= 0 && to < Int(PG_ARENA_COUNT) { renderer.planet.travel(from: from, to: to, onSwitch: { a in pg_arena_set_choice(g, Int32(a)) }) }
            case "planetstop": renderer.planet.cancel()
            case "texcheck":   /* charge chaque matériau et écrit captures/textures-check.txt */
                var out = "racine=\(TextureLibrary.root)\n"
                for nm in TextureLibrary.names + ["gradins-test", "mur-gratte-ciel", "inexistant-zzz",
                                                  "parquet-gymnase", "acier-brosse-argent", "verre-nuit", "onyx"] {
                    let m = TextureLibrary.material(nm, wait: true)
                    out += "\(nm) -> \(m.source) \(m.albedo.width)x\(m.albedo.height) mips=\(m.albedo.mipmapLevelCount) repli=\(m.isFallback)\n"
                }
                for nm in TextureLibrary.hdriNames + ["hdri-stade", "hdri-absent"] {
                    if let h = TextureLibrary.hdri(nm, wait: true) {
                        out += "hdri \(nm) -> \(h.width)x\(h.height)\n"
                    } else {
                        out += "hdri \(nm) -> ABSENT (repli ciel procédural)\n"
                    }
                }
                out += "histoires=\(StoryBook.source) exemple=\(StoryBook.pick(category: "situation", key: "balle-de-match")) qc=\(StoryBook.pays("QC").isEmpty ? "non" : "oui")\n"
                out += "culture=\(CultureBook.source) pays=\(CultureBook.countryCount) arenes=\(CultureBook.arenaCount) qc=\(CultureBook.card(code: "QC")?.ballFxName ?? "")\n"
                if let p = AppPaths.capturePath("textures-check.txt") { try? out.write(toFile: p, atomically: true, encoding: .utf8) }
            case "arenasel": pg_arena_set_choice(game, n - 1) /* 1..27, 0 = auto */
            case "quitsel": renderer.quit.sel = n == 0 ? 0 : 1
            case "quitno": closeQuit()
            case "bevel": renderer.bevelFrames = n != 0
            /* Menus 30 nov. : navigation injectée (une action par front), page, capture de touche, fenêtre. */
            case "nav":
                let keyMap: [Substring: UInt32] = ["ok": UInt32(PG_KEY_OK), "back": UInt32(PG_KEY_BACK),
                    "up": UInt32(PG_KEY_P1_UP), "down": UInt32(PG_KEY_P1_DOWN),
                    "left": UInt32(PG_KEY_P1_LEFT), "right": UInt32(PG_KEY_P1_RIGHT)]
                for k in w.dropFirst() { if let b = keyMap[k] { debugQueue.append(b) } }
            case "menucursor": _ = pg_menu_set_cursor(game, n)
            case "pausecursor": _ = pg_pause_set_cursor(game, n)
            case "capbind": pg_bind_capture_start(game, n)
            case "bindkey": _ = pg_bind_capture_key(game, n)
            case "transhold": renderer.navHold = w.count > 1 ? Double(w[1]) ?? -1 : -1
            case "wincenter":
                if let win = window ?? hostWindow, !win.styleMask.contains(.fullScreen) {
                    win.setContentSize(NSSize(width: 1280, height: 800))
                    win.center()
                    win.orderFrontRegardless()
                }
            case "winid":
                let num = (window ?? hostWindow)?.windowNumber ?? -1
                if let p = AppPaths.capturePath("winid.txt") { try? "\(num)\n".write(toFile: p, atomically: true, encoding: .utf8) }
            default: break
            }
        }
    }

    override func keyDown(with event: NSEvent) {
        HudCreatif.feedLetter(event)
        if Nibbles3D.shared.handleKeyDown(event) { return }
        if event.modifierFlags.contains(.command), event.charactersIgnoringModifiers == "q" {
            NSApp.terminate(nil)
            return
        }
        /* Cmd-Ctrl-F : bascule plein écran (option), pas un changement de phase. */
        if event.modifierFlags.contains(.command), event.modifierFlags.contains(.control),
           event.charactersIgnoringModifiers?.lowercased() == "f" {
            if game != nil {
                let on = pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != 0
                _ = pg_opt_set(game, Int32(PG_OPT_FULLSCREEN), on ? 0 : 1)
                syncPlayPresentation()
            }
            return
        }
        /* Contrôle-Maj-9 / 0 : point forcé / fin de match (test plein écran). */
        if event.modifierFlags.contains(.control), event.modifierFlags.contains(.shift), !event.isARepeat {
            if event.keyCode == 25 { /* 9 */
                pg_debug_force_score(game, pg_opt_get(game, Int32(PG_OPT_SIDE)))
                writeFsCheck(tag: "after_point")
                return
            }
            if event.keyCode == 28 { /* 8 : ouvre le menu des arènes au numéro du fichier arena-goto.txt */
                pg_menu_open_arena(game)
                if let p = AppPaths.capturePath("arena-goto.txt"),
                   let s = try? String(contentsOfFile: p, encoding: .utf8),
                   let n = Int(s.trimmingCharacters(in: .whitespacesAndNewlines)) {
                    pg_arena_goto(game, Int32(n))
                }
                return
            }
            if event.keyCode == 26 { /* 7 : page suivante (même fonction que flèche droite) */
                pg_arena_step(game, 1)
                return
            }
            if event.keyCode == 29 { /* 0 */
                pg_debug_force_over(game)
                writeFsCheck(tag: "after_match")
                return
            }
        }
        /* X, pendant le briefing ou la plongée, saute comme Entrée (mask() le traduit tant que X est tenue). */
        if game != nil, event.keyCode == 7, skipsWithX() {
            held.insert(7)
            return
        }
        if game != nil, pg_bind_capturing(game) >= 0 {
            /* Écran Contrôles : la prochaine touche devient la nouvelle liaison (Échap annule). */
            if !event.isARepeat {
                if event.keyCode == 53 {
                    pg_bind_capture_cancel(game)
                } else {
                    _ = pg_bind_capture_key(game, Int32(event.keyCode))
                }
            }
            return
        }
        if game != nil, renderer != nil {
            if renderer.quit.open { handleQuitKey(event); return }
            if tourCtl.screen != .closed { handleTourKey(event); return }
            if event.keyCode == 17, !event.isARepeat, quitAllowed() {   /* T : Tournoi des nations */
                var bv = PgView(); pg_view(game, &bv)
                if bv.phase == PG_PHASE_TITLE { tourCtl.screen = tourCtl.started ? .bracket : .setup; held.removeAll(); return }
            }
            if event.keyCode == 53, !event.isARepeat, quitAllowed() { openQuit(); return }
        }
        if handleNetCodeKey(event) { return }
        if handlePlayerNameKey(event) { return }
        if event.keyCode == 11, !event.isARepeat, renderer != nil { /* B : couleur des lignes de rotation de la balle */
            renderer.cycleBallStripe()
        }
        guard focus.acceptsKeys else { return }
        held.insert(event.keyCode)
    }

    /// Ligne « Rejoindre par code ou IP » : les caractères remplissent le champ.
    /// Entrée et Entrée du pavé lancent la connexion (PG_KEY_OK). Pas de NSTextField :
    /// le menu est dessiné par le jeu, donc le clavier ne doit pas être avalé ailleurs.
    private func handleNetCodeKey(_ event: NSEvent) -> Bool {
        guard game != nil, pg_net_code_row(game) != 0 else { return false }
        if event.modifierFlags.contains(.command) { return false }
        let code = event.keyCode
        if code == 36 || code == 76 {
            if !event.isARepeat { held.insert(code) }
            return true
        }
        if code == 51 || code == 117 {
            _ = pg_net_join_edit(game, 8)
            return true
        }
        if code == 53 || code == 123 || code == 124 || code == 125 || code == 126 {
            return false
        }
        guard let s = event.charactersIgnoringModifiers, s.unicodeScalars.count == 1,
              let u = s.unicodeScalars.first, u.value >= 32, u.value < 127 else { return true }
        _ = pg_net_join_edit(game, Int32(u.value))
        return true
    }

    private func handlePlayerNameKey(_ event: NSEvent) -> Bool {
        guard game != nil else { return false }
        let onIdent = pg_menu_page(game) == Int32(PG_PAGE_IDENTITY) &&
            (pg_menu_cursor(game) == 0 || pg_menu_cursor(game) == 1)
        guard pg_lb_name_row(game) != 0 || onIdent else { return false }
        if event.modifierFlags.contains(.command) { return false }
        let code = event.keyCode
        if code == 51 || code == 117 {
            _ = pg_lb_name_edit(game, 8)
            return true
        }
        if code == 36 || code == 76 || code == 53 || code == 123 || code == 124 || code == 125 || code == 126 {
            return false
        }
        guard let s = event.characters, s.unicodeScalars.count == 1,
              let u = s.unicodeScalars.first, u.value >= 32, u.value < 127 else { return false }
        _ = pg_lb_name_edit(game, Int32(u.value))
        return true
    }

    // MARK: section 1 — « Êtes-vous sûr de vouloir quitter ? »

    var prevPadQuit: UInt32 = 0
    let tourCtl = TournamentController()
    var prevPadTour: UInt32 = 0
    var lastPhaseTour: Int32 = -1

    func startFireworks(grand: Bool) {
        var bv = PgView()
        pg_view(game, &bv)
        var eye: [Float] = [0, 0, 0], tgt: [Float] = [0, 0, 0], upv: [Float] = [0, 1, 0]
        var fov: Float = 50
        eye.withUnsafeMutableBufferPointer { e in tgt.withUnsafeMutableBufferPointer { t in upv.withUnsafeMutableBufferPointer { u in
            pg_scene_camera(game, e.baseAddress, t.baseAddress, u.baseAddress, &fov) } } }
        renderer.fireworks.start(arena: Int(pg_arena_current(game)), grand: grand,
                                 eye: SIMD3<Float>(eye[0], eye[1], eye[2]), target: SIMD3<Float>(tgt[0], tgt[1], tgt[2]),
                                 seed: UInt32(truncatingIfNeeded: Int(CACurrentMediaTime() * 1000)))
    }
    func celebrate(_ o: TournamentController.Outcome) {
        switch o {
        case .cup: startFireworks(grand: true)
        case .seriesWon: startFireworks(grand: false)   /* petit effet intermédiaire */
        default: break                                   /* match gagné : stroboscope du phare (06) */
        }
    }
    /// Écrans du tournoi : clavier.
    func handleTourKey(_ event: NSEvent) {
        let tc = tourCtl
        switch tc.screen {
        case .setup:
            switch event.keyCode {
            case 123, 0: tc.pick = (tc.pick + tc.size - 1) % tc.size
            case 124, 2: tc.pick = (tc.pick + 1) % tc.size
            case 126, 13: tc.winsNeeded = min(4, tc.winsNeeded + 1)
            case 125, 1: tc.winsNeeded = max(1, tc.winsNeeded - 1)
            case 48: if !event.isARepeat { tc.size = tc.size == 8 ? 16 : 8; tc.pick = min(tc.pick, tc.size - 1) }
            case 36, 76, 49: if !event.isARepeat { tc.begin() }
            case 53: if !event.isARepeat { tc.screen = .closed }
            default: break
            }
        case .bracket:
            if event.isARepeat { return }
            switch event.keyCode {
            case 36, 76, 49:
                if !tc.playNext(game) { if tc.tour.champion < 0 { tc.simulateRest() } else { tc.screen = .closed } }
            case 53: tc.screen = .closed
            default: break
            }
        case .closed: break
        }
    }
    /// Manette sur les écrans du tournoi + suivi des résultats. true = l'écran a la main.
    func pumpTour(pad pm: UInt32) -> Bool {
        var bv = PgView()
        pg_view(game, &bv)
        if bv.phase != lastPhaseTour {
            if bv.phase == PG_PHASE_OVER, tourCtl.pending != nil {
                celebrate(tourCtl.record(humanWon: Int(bv.winner) == Int(pg_human_side(game))))
            }
            if bv.phase == PG_PHASE_TITLE, lastPhaseTour == PG_PHASE_PLAY || lastPhaseTour == PG_PHASE_PAUSE, tourCtl.pending != nil {
                tourCtl.abandon()                                   /* pause → menu : match de tournoi abandonné */
                tourCtl.screen = .bracket
            }
            if bv.phase == PG_PHASE_TITLE, lastPhaseTour == PG_PHASE_OVER, tourCtl.started { tourCtl.screen = .bracket }
            if bv.phase == PG_PHASE_TITLE { tourCtl.restoreOptions(game) }
            lastPhaseTour = bv.phase
        }
        guard tourCtl.screen != .closed else { return false }
        let e = pm & ~prevPadTour
        prevPadTour = pm
        func has(_ b: Int32) -> Bool { e & UInt32(b) != 0 }
        if tourCtl.screen == .setup {
            if has(Int32(PG_KEY_P1_LEFT)) || has(Int32(PG_KEY_P2_LEFT)) { tourCtl.pick = (tourCtl.pick + tourCtl.size - 1) % tourCtl.size }
            if has(Int32(PG_KEY_P1_RIGHT)) || has(Int32(PG_KEY_P2_RIGHT)) { tourCtl.pick = (tourCtl.pick + 1) % tourCtl.size }
            if has(Int32(PG_KEY_P1_UP)) || has(Int32(PG_KEY_P2_UP)) { tourCtl.winsNeeded = min(4, tourCtl.winsNeeded + 1) }
            if has(Int32(PG_KEY_P1_DOWN)) || has(Int32(PG_KEY_P2_DOWN)) { tourCtl.winsNeeded = max(1, tourCtl.winsNeeded - 1) }
            if has(Int32(PG_KEY_OK)) { tourCtl.begin() }
        } else if has(Int32(PG_KEY_OK)) {
            if !tourCtl.playNext(game) { if tourCtl.tour.champion < 0 { tourCtl.simulateRest() } else { tourCtl.screen = .closed } }
        }
        if has(Int32(PG_KEY_BACK)) { tourCtl.screen = .closed }
        pendingClick = false
        return tourCtl.screen != .closed
    }
    /// Échap ouvre le dialogue depuis le menu principal ou la pause (ailleurs, Échap garde son rôle de retour).
    func quitAllowed() -> Bool {
        guard game != nil, pg_bind_capturing(game) < 0 else { return false }
        var bv = PgView()
        pg_view(game, &bv)
        /* En pause, Échap = reprendre (retour) ; la sortie passe par « Quitter le jeu » du menu de pause. */
        return bv.phase == PG_PHASE_TITLE && pg_menu_page(game) == Int32(PG_PAGE_MAIN)
    }
    func openQuit(escBack: Bool = false) {
        renderer.quit.escBack = escBack
        renderer.quit.open = true
        renderer.quit.reroll()
        renderer.quit.sel = 1
        renderer.quit.openedAt = CACurrentMediaTime()
        held.removeAll()
        padGuard.arm()
        revealCursor()
    }
    func closeQuit() {
        renderer.quit.open = false
        padGuard.disarm()
    }
    func confirmQuit() {
        savePrefs()
        NSApp.terminate(nil)
    }
    func chooseQuit() {
        if renderer.quit.sel == 0 { confirmQuit() } else { closeQuit() }
    }
    func handleQuitKey(_ event: NSEvent) {
        if event.isARepeat { return }
        switch event.keyCode {
        case 53:                                                 /* second Échap = quitter (menu principal) */
            if renderer.quit.escBack { closeQuit() } else { confirmQuit() }
        case 123, 0, 124, 2, 48: renderer.quit.sel = 1 - renderer.quit.sel /* ← → (ou A/D, Tab) */
        case 36, 76, 49: chooseQuit()                            /* Entrée, Entrée pavé, Espace */
        case 31, 16: renderer.quit.sel = 0; chooseQuit()         /* O / Y = Oui */
        case 45: renderer.quit.sel = 1; chooseQuit()             /* N = Non */
        default: break
        }
    }
    /// Manette + souris pendant le dialogue. Renvoie true si le dialogue a la main cette image.
    func pumpQuit(pad pmIn: UInt32) -> Bool {
        var pm = pmIn
        /* padGuard : stick ou bouton encore tenu à l'ouverture ne change pas Oui/Non. */
        if renderer.quit.open, inputFocused, padGuard.blocks(neutral: padNeutral) {
            pm = 0
        }
        let edges = pm & ~prevPadQuit
        prevPadQuit = pm
        if !renderer.quit.open {
            if edges & UInt32(PG_KEY_BACK) != 0, quitAllowed() { openQuit(); return true }
            return false
        }
        let lr = UInt32(PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT | PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT)
        if edges & lr != 0 { renderer.quit.sel = 1 - renderer.quit.sel }
        if edges & UInt32(PG_KEY_OK) != 0 { chooseQuit() }
        if edges & UInt32(PG_KEY_BACK) != 0 { if renderer.quit.escBack { closeQuit() } else { confirmQuit() } }
        for (i, r) in renderer.quit.rects where mousePix.x >= r.x && mousePix.x <= r.x + r.z && mousePix.y >= r.y && mousePix.y <= r.y + r.w {
            if mouseFresh { renderer.quit.sel = i }
            if pendingClick { renderer.quit.sel = i; chooseQuit() }
        }
        pendingClick = false
        mouseFresh = false
        return true
    }
    override func keyUp(with event: NSEvent) {
        /* Toujours retirer la touche Pong, même si Nibbles consomme le keyUp. */
        held.remove(event.keyCode)
        if Nibbles3D.shared.handleKeyUp(event) { return }
    }
    override func resignFirstResponder() -> Bool {
        held.removeAll()
        return super.resignFirstResponder()
    }

    func frame() {
        guard game != nil, renderer != nil, audio != nil else { return }
        let now = CACurrentMediaTime()
        if launchT0 == 0 { launchT0 = now }
        let frameSeconds = max(0, now - lastTime)
        var dt = Float(frameSeconds)
        lastTime = now
        if dt > 0.05 { dt = 0.05 }
        msAccum += Double(dt) * 1000
        if msAccum > 50 { msAccum = 50 }
        let stepMs = Int(msAccum)
        msAccum -= Double(stepMs)
        let cpu0 = Bench.enabled ? CACurrentMediaTime() : 0
        renderer.tournament = tourCtl
        let host = window ?? hostWindow
        inputFocused = focus.acceptsKeys && NSApp.isActive && (host?.isKeyWindow ?? false)
        if !NSApp.isActive, !held.isEmpty { held.removeAll() }
        let pad = pollPads()
        Nibbles3D.shared.handlePad(pad)
        Nibbles3D.shared.tick(dt: dt)
        Nibbles3D.shared.emitAudio(game: game, director: audio.director)
        let quitOwns = pumpQuit(pad: pad) || pumpTour(pad: pad) || renderer.planet.active || Nibbles3D.shared.isActive
        var kp = quitOwns ? 0 : (mask() | pad)
        /* Page précédente (116) / Page suivante (121) : une arène à la fois. */
        if !quitOwns && inputFocused && isArenaBrowse() {
            if held.contains(116) { kp |= UInt32(PG_KEY_P1_LEFT | PG_KEY_P2_LEFT) }
            if held.contains(121) { kp |= UInt32(PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT) }
        }
        var inject: UInt32 = 0
        if !quitOwns, !debugQueue.isEmpty {
            if debugGap { debugGap = false } else { inject = debugQueue.removeFirst() | UInt32(PG_KEY_ANY); debugGap = true }
        }
        let msExact = Double(dt) * 1000 + msCarry
        let ms = msExact.rounded(.down)
        msCarry = msExact - ms
        var tickKeys: UInt32 = quitOwns ? 0 : (kp | inject | mouseMask(keyboardOrPad: kp))
        var latchLogoKeys = false
        var before = PgView()
        pg_view(game, &before)
        let introMs = Int(pg_intro_elapsed_ms(game))
        if before.phase == PG_PHASE_INTRO && introMs < 4000 {
            /* Avant 0:04 : touche, clic et manette sont ignorés pour le skip. */
            if tickKeys != 0 || pendingClick || pad != 0 {
                var why: [String] = []
                if mask() != 0 { why.append("clavier") }
                if pad != 0 { why.append("manette") }
                if pendingClick { why.append("souris") }
                if inject != 0 { why.append("file-debug") }
                renderer.introSkipNote = "ignore <4s: " + (why.isEmpty ? "front" : why.joined(separator: "+"))
            }
            pendingClick = false
            tickKeys = 0
            latchLogoKeys = true
        }
        if renderer.krackhead.presenting && !quitOwns {
            var probe = PgView()
            pg_view(game, &probe)
            if probe.phase != PG_PHASE_INTRO {
                renderer.krackhead.dismiss()
            } else {
                let raw = mask() | pad
                let edges = raw & ~logoKeysPrev
                logoKeysPrev = raw
                if edges != 0 || pendingClick {
                    renderer.krackhead.dismiss()
                    pendingClick = false
                }
                tickKeys = 0
                latchLogoKeys = true
            }
        }
        audio.director.bindGame(game)
        pg_game_tick(game, tickKeys, Int32(ms))
        if latchLogoKeys { pg_keys_latch(game, mask() | pad) }
        var after = PgView()
        pg_view(game, &after)
        if before.phase == PG_PHASE_INTRO && after.phase != PG_PHASE_INTRO {
            var why: [String] = []
            if mask() != 0 { why.append("clavier") }
            if pad != 0 { why.append("manette") }
            if pendingClick { why.append("souris") }
            if inject != 0 { why.append("file-debug") }
            if introMs >= 114000 { why = ["fin-naturelle"] }
            renderer.introSkipNote = "SKIP " + (why.isEmpty ? "touche" : why.joined(separator: "+"))
            fputs("Intro SKIPPEE t=\(introMs) ms raison=\(renderer.introSkipNote)\n", stderr)
        }
        if CACurrentMediaTime() - launchT0 < 10 {
            let sid = String(cString: pg_intro_shot_id(game))
            let plan = sid.isEmpty ? "—" : sid
            let state = (after.phase == PG_PHASE_INTRO) ? "CHARGEE" : "SKIPPEE"
            let note = renderer.introSkipNote.isEmpty ? "" : "  \(renderer.introSkipNote)"
            renderer.introDebugLine = "INTRO: \(state)  \(plan)  t=\(String(format: "%.2f", Double(introMs) / 1000))s\(note)"
        } else if !renderer.introDebugLine.isEmpty {
            renderer.introDebugLine = ""
        }
        /* « Quitter » (menu initial) ou « Quitter le jeu » (pause) : confirmation existante, Échap = Non. */
        if pg_pause_take_quit_request(game) != 0 { openQuit(escBack: true) }
        /* « Tournoi des nations » (menu principal) : même écran que la touche T. */
        if pg_menu_take_tournament_request(game) != 0, tourCtl.screen == .closed, !renderer.quit.open {
            tourCtl.screen = tourCtl.started ? .bracket : .setup
            held.removeAll()
        }
        let hard = pg_opt_get(game, Int32(PG_OPT_GFX)) >= Int32(PG_GFX_HARD)
        renderer.particlesOn = hard || pg_opt_get(game, Int32(PG_OPT_PARTICLES)) != 0
        renderer.trailOn = hard || pg_opt_get(game, Int32(PG_OPT_TRAIL)) != 0
        var pal = PgPalette()
        pg_world_palette(pg_opt_get(game, Int32(PG_OPT_WORLD)), &pal)
        let cL = SIMD3<Float>(pal.paddle_l.0, pal.paddle_l.1, pal.paddle_l.2)
        let cR = SIMD3<Float>(pal.paddle_r.0, pal.paddle_r.1, pal.paddle_r.2)
        let cBall = SIMD3<Float>(pal.ball.0, pal.ball.1, pal.ball.2)
        var bv = PgView()
        pg_view(game, &bv)
        let ballPos = SIMD3<Float>(bv.ball.0, bv.ball.1, bv.ball.2)
        let arenaNow = Int(pg_arena_current(game))
        if pg_replay_active(game) != 0 {
            let mark = Int(pg_replay_spark(game))
            if mark != 0 && mark != replaySparkSeen {
                replaySparkSeen = mark
                renderer.impact(at: ballPos, color: cBall, power: 0.9, arena: arenaNow)
            }
        } else {
            replaySparkSeen = 0
        }
        while pg_poll_event(game) != 0 {
            /* Le son est déclenché par le cœur (audio.c) ; ici, les effets visuels. */
            let type = Int(pg_event_type(game))
            let a = Int(pg_event_a(game))
            let b = Int(pg_event_b(game))
            if type == PG_EVT_HIT {
                if a == PG_SIDE_LEFT {
                    fx.padL = b > 0 ? 1.5 : 1; fx.ball = b > 0 ? 1.6 : 1
                    renderer.impact(at: ballPos, color: cL, power: b > 0 ? 1.85 : 1.05, arena: arenaNow)
                    renderer.noteStringHit(side: 0, ball: ballPos,
                                           paddle: SIMD3<Float>(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2),
                                           ownPositiveZ: false)
                } else if a == PG_SIDE_RIGHT {
                    fx.padR = b > 0 ? 1.5 : 1; fx.ball = b > 0 ? 1.6 : 1
                    renderer.impact(at: ballPos, color: cR, power: b > 0 ? 1.85 : 1.05, arena: arenaNow)
                    renderer.noteStringHit(side: 1, ball: ballPos,
                                           paddle: SIMD3<Float>(bv.paddle_r.0, bv.paddle_r.1, bv.paddle_r.2),
                                           ownPositiveZ: true)
                } else {
                    fx.ball = 0.6
                    renderer.impact(at: ballPos, color: cBall, power: 0.4, arena: arenaNow)
                    if ballPos.y >= bv.court_ht - bv.ball_radius - 0.12 {
                        renderer.noteCeilingHit(at: ballPos)
                    }
                }
            } else if type == PG_EVT_SCORE {
                fx.flash = 1
                let c = a == PG_SIDE_LEFT ? cL : cR
                fx.color = c
                let z = a == PG_SIDE_LEFT ? bv.court_len * 0.5 : -bv.court_len * 0.5
                renderer.impact(at: SIMD3<Float>(ballPos.x, max(ballPos.y, 1), z), color: c, power: 2.1, arena: arenaNow)
            } else if type == PG_EVT_GAMEOVER {
                fx.flash = 1.6
                fx.color = SIMD3<Float>(1.0, 0.85, 0.3)
                for k in 0..<5 {
                    let x = Float(k - 2) * 2.5
                    renderer.impact(at: SIMD3<Float>(x, 2.5, 0), color: k % 2 == 0 ? cL : cR, power: 1.5, arena: arenaNow)
                }
            }
        }
        fx.flash = max(0, fx.flash - dt * 2.2)
        fx.padL = max(0, fx.padL - dt * 5)
        fx.padR = max(0, fx.padR - dt * 5)
        fx.ball = max(0, fx.ball - dt * 6)
        fx.dt = dt
        /* Foule : le visuel a déjà son PgCrowdOut (tournoi compris). On le pousse
         * au cœur avant la pompe, pour que le lit audio suive la même intensité. */
        let hostNow = Int(pg_arena_current(game))
        var crowd = PongCrowdSupport.compute(game: game, bv: bv, host: hostNow)
        let sides = PongCrowdSupport.input(game: game, bv: bv, host: hostNow)
        pg_audio_set_crowd_sides(game, sides.host_arena, sides.arena_l, sides.arena_r)
        pg_audio_set_crowd(game, &crowd)
        audio.pump()
        fx.beat = pg_audio_beat(game)
        let netKeys = Nibbles3D.shared.isActive ? Nibbles3D.shared.peekNetKeys() : (quitOwns ? 0 : kp)
        net?.tick(game: game, dt: dt, keys: netKeys)
        fpsFrames += 1
        if now - fpsT0 >= 2.0 {
            let fps = Double(fpsFrames) / (now - fpsT0)
            fpsFrames = 0
            fpsT0 = now
            let cs = PongCrowdSupport.last
            let gpu = FrameRing.takeGpuStats()
            let line = String(format: "fps=%.1f dt_ms=%.2f foule_g=%.3f base_g=%.3f ferveur=%.2f pop=%.2f gfx=%d cible=%d msaa=%d edr=%d gpu_ms=%.2f gpu_max_ms=%.2f taille=%dx%d\n",
                              fps, Double(dt) * 1000, cs.share_l, cs.base_l, cs.intensity, cs.popularity,
                              renderer.profile.level, preferredFramesPerSecond, sampleCount, renderer.profile.edr ? 1 : 0,
                              gpu.avg, gpu.max, Int(drawableSize.width), Int(drawableSize.height))
            if let p = AppPaths.capturePath("fps.txt") { try? line.data(using: .utf8)?.write(to: URL(fileURLWithPath: p)) }
        }
        pollDebugCommands(now: now)
        syncGfx(now: now)
        board.service(game)
        renderer.lbStatus = board.status
        hudFpsFrames += 1
        let fpsNow = CACurrentMediaTime()
        if fpsNow - hudFpsStamp >= 0.5 {
            renderer.liveFPS = Double(hudFpsFrames) / max(0.001, fpsNow - hudFpsStamp)
            hudFpsFrames = 0
            hudFpsStamp = fpsNow
        }
        renderer.ballColorOpt = Int(pg_opt_get(game, Int32(PG_OPT_BALL_COLOR)))
        var bRgb: [Float] = [1, 1, 1]
        bRgb.withUnsafeMutableBufferPointer { pg_ball_color_rgb(game, $0.baseAddress) }
        renderer.ballCustomRGB = SIMD3<Float>(bRgb[0], bRgb[1], bRgb[2])
        renderer.draw(view: self, game: game, fx: fx)
        if BenchTelemetry.enabled {
            var detail = 2
            for section in renderer.sections {
                if let ville = section as? SectionVille { detail = ville.detail }
            }
            BenchTelemetry.record(
                frameSeconds: frameSeconds,
                phase: Int(bv.phase),
                instances: renderer.lastInstanceCount,
                detail: detail,
                particles: renderer.particlesOn,
                trail: renderer.trailOn,
                gpuBytes: renderer.device.currentAllocatedSize,
                now: now)
        }
        syncPlayPresentation()
        if now - lastSave > 1.0 {
            lastSave = now
            savePrefs()
        }
    }

    /// Palier Graphismes : la vue (format, MSAA, EDR, cadence) et le renderer suivent l'option.
    /// La reconstruction part après l'image en cours, une fois le choix stable 0,35 s (flèches tenues dans Options).
    func syncGfx(now: Double) {
        let want = pg_opt_get(game, Int32(PG_OPT_GFX))
        if want == gfxLevel { gfxWanted = want; return }
        if want != gfxWanted { gfxWanted = want; gfxWantedAt = now; return }
        guard now - gfxWantedAt >= 0.35, !gfxPendingRebuild else { return }
        gfxPendingRebuild = true
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            self.gfxPendingRebuild = false
            self.applyGfx(want)
        }
    }

    @discardableResult
    func applyGfx(_ level: Int32) -> Bool {
        guard let device else { return false }
        let p = GfxProfile.forOption(level)
        gfxLevel = level
        gfxWanted = level
        if let r = renderer, r.profile == p { return true }
        let old = renderer
        p.apply(to: self, device: device)
        guard let r = MetalRenderer(device: device, profile: p, queue: old?.queue) else {
            fputs("Graphismes : impossible de construire le palier \(p.name).\n", stderr)
            if let old { old.profile.apply(to: self, device: device); GfxProfile.current = old.profile; RenderTarget.configure(old.profile, device: device) }
            return false
        }
        if let old {
            r.quit = old.quit
            r.padName = old.padName
            r.hotRow = old.hotRow
            r.bevelFrames = old.bevelFrames
            r.navHold = old.navHold
            r.tournament = old.tournament
            r.particlesOn = old.particlesOn
            r.trailOn = old.trailOn
        }
        renderer = r
        fputs("Graphismes : \(p.name) (\(colorPixelFormat == .rgba16Float ? "RGBA16F EDR" : "BGRA8"), MSAA \(sampleCount)×, \(preferredFramesPerSecond) i/s)\n", stderr)
        return true
    }

    /// Changement d'écran (externe 60 Hz ↔ ProMotion 120 Hz) : la cadence suit.
    func screenChanged() {
        guard let r = renderer else { return }
        preferredFramesPerSecond = r.profile.framesPerSecond(screen: window?.screen ?? NSScreen.main)
    }

    /// Plein écran = option utilisateur uniquement (tous les états).
    /// Curseur capturé seulement en jeu, fenêtre clé, app au premier plan.
    func syncPlayPresentation() {
        guard game != nil, let w = window ?? hostWindow else { return }
        var bv = PgView()
        pg_view(game, &bv)
        let playing = bv.phase == PG_PHASE_PLAY
        let wantFS = pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != 0
        let isFS = w.styleMask.contains(.fullScreen)
        if !fsBusy, wantFS != isFS, fullscreenLaunchReady() {
            fsBusy = true
            fsUserExit = !wantFS
            fsAppToggle = true
            requestFullScreenToggle(w)
        }
        let capture = CursorPolicy.capture(
            appActive: NSApp.isActive && focus.appActive,
            windowKey: w.isKeyWindow && focus.windowKey,
            playing: playing,
            fullscreenBusy: fsBusy
        )
        if capture {
            if !cursorHidden {
                NSCursor.hide()
                cursorHidden = true
            }
            confineCursor(in: w)
        } else {
            revealCursor()
        }
    }

    /// La bascule part après la fin de `draw(in:)` : jamais de changement de fenêtre au milieu d'une image.
    private func requestFullScreenToggle(_ w: NSWindow) {
        DispatchQueue.main.async { [weak self, weak w] in
            guard let self, let w else { return }
            let wantFS = self.game != nil && pg_opt_get(self.game, Int32(PG_OPT_FULLSCREEN)) != 0
            if w.styleMask.contains(.fullScreen) == wantFS {
                self.fsBusy = false
                self.fsAppToggle = false
                return
            }
            w.toggleFullScreen(nil)
        }
    }

    /// Sortie / entrée demandée par l'utilisateur via macOS : l'option suit, le jeu ne force rien.
    func fullScreenChanged(entered: Bool) {
        let appRequested = fsAppToggle
        fsAppToggle = false
        fsBusy = false
        fsUserExit = false
        guard game != nil, !appRequested else { return }
        let want: Int32 = entered ? 1 : 0
        if pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != want {
            _ = pg_opt_set(game, Int32(PG_OPT_FULLSCREEN), want)
            savePrefs()
        }
    }

    /// C2 : tout lâcher tout de suite. C3 : à la reprise, seulement le clavier réel.
    func noteFocusLost(app: Bool) {
        if app { focus.appActive = false } else { focus.windowKey = false }
        held = StuckKeys.onResign()
        pendingClick = false
        mouseFresh = false
        mouseInside = false
        mouseMovedAt = 0
        if game != nil { pg_pointer_set(game, 0, 0, 0) }
        revealCursor()
        if app { resumeGuard.arm() }
    }

    func noteFocusGained(app: Bool) {
        if app { focus.appActive = true } else { focus.windowKey = true }
        guard focus.acceptsKeys, NSApp.isActive else {
            held = StuckKeys.onResign()
            return
        }
        held = StuckKeys.onResume(physicalDown: physicalKeys())
        if app { resumeGuard.arm() }
    }

    func physicalKeys() -> Set<UInt16> {
        var down = Set<UInt16>()
        for code in 0..<256 {
            let key = UInt16(code)
            if CGEventSource.keyState(.combinedSessionState, key: CGKeyCode(key)) {
                down.insert(key)
            }
        }
        return down
    }

    /// Sortie réelle (bouton vert, geste, option). L'option suit la fenêtre : pas de ré-entrée différée.
    func completeFullscreenExit() {
        let wasOn = game != nil && pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != 0
        let decision = FullscreenExit.windowDidExitFullScreen(optionOn: wasOn, busy: fsBusy, userExit: fsUserExit)
        if wasOn, game != nil, !decision.optionOn {
            _ = pg_opt_set(game, Int32(PG_OPT_FULLSCREEN), 0)
        }
        fsBusy = decision.busy
        fsUserExit = decision.userExit
        revealCursor()
    }

    func writeFsCheck(tag: String) {
        guard let path = AppPaths.capturePath("fs-check.txt"), let w = window ?? hostWindow else { return }
        var bv = PgView()
        pg_view(game, &bv)
        let isFS = w.styleMask.contains(.fullScreen)
        let line = "\(tag) isFS=\(isFS ? 1 : 0) phase=\(bv.phase) opt=\(pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)))\n"
        let url = URL(fileURLWithPath: path)
        if let data = line.data(using: .utf8) {
            if FileManager.default.fileExists(atPath: url.path),
               let old = try? Data(contentsOf: url) {
                try? (old + data).write(to: url)
            } else {
                try? data.write(to: url)
            }
        }
    }

    func reapplyFullscreenIfNeeded() {
        guard game != nil, let w = window ?? hostWindow else { return }
        let wantFS = pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != 0
        let isFS = w.styleMask.contains(.fullScreen)
        if wantFS, !isFS, !fsBusy, !fsUserExit, fullscreenLaunchReady() {
            fsBusy = true
            fsAppToggle = true
            requestFullScreenToggle(w)
        }
        syncPlayPresentation()
    }

    func revealCursor() {
        if cursorHidden {
            NSCursor.unhide()
            cursorHidden = false
            CGAssociateMouseAndMouseCursorPosition(boolean_t(1))
        }
    }

    /// Garde le pointeur dans le contenu de la fenêtre (le Dock ne peut pas s'ouvrir par accident).
    private func confineCursor(in w: NSWindow) {
        guard let scr = w.screen else { return }
        let content = w.contentView?.bounds ?? w.frame
        var rect = w.convertToScreen(content)
        /* En coordonnées écran Cocoa, y part du bas ; une petite marge évite la barre et le Dock. */
        let m: CGFloat = 8
        rect = rect.insetBy(dx: m, dy: m)
        if rect.width < 16 || rect.height < 16 { return }
        var p = NSEvent.mouseLocation
        let inside = p.x >= rect.minX && p.x <= rect.maxX && p.y >= rect.minY && p.y <= rect.maxY
        if inside { return }
        p.x = min(max(p.x, rect.minX), rect.maxX)
        p.y = min(max(p.y, rect.minY), rect.maxY)
        /* CGWarp : origine en haut à gauche. */
        let gy = scr.frame.maxY - p.y
        CGWarpMouseCursorPosition(CGPoint(x: p.x, y: gy))
        CGAssociateMouseAndMouseCursorPosition(boolean_t(1))
        /* Même projection que le trackpad : drawable, pas l'origine du backing. */
        let loc = convert(w.convertPoint(fromScreen: p), from: nil)
        mousePix = retinaPixel(viewPoint: loc)
        mouseInside = true
    }
}

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, MTKViewDelegate, NSWindowDelegate {
    var window: NSWindow!
    var view: GameView!

    func applicationDidFinishLaunching(_ notification: Notification) {
        guard let device = MTLCreateSystemDefaultDevice() else {
            fputs("Metal indisponible.\n", stderr)
            NSApp.terminate(nil)
            return
        }
        let view = GameView(frame: NSRect(x: 0, y: 0, width: 1280, height: 800), device: device)
        view.clearColor = MTLClearColor(red: 0.02, green: 0.03, blue: 0.06, alpha: 1)
        view.framebufferOnly = true
        /* Les préférences (dont le palier Graphismes) sont lues avant de construire le renderer qui en dépend. */
        view.boot()
        if let env = ProcessInfo.processInfo.environment["PONG3D_GFX"] {
            let v: Int32? = ["leger": PG_GFX_LIGHT, "léger": PG_GFX_LIGHT, "light": PG_GFX_LIGHT, "0": PG_GFX_LIGHT,
                             "moyen": PG_GFX_MEDIUM, "medium": PG_GFX_MEDIUM, "1": PG_GFX_MEDIUM,
                             "hard": PG_GFX_HARD, "2": PG_GFX_HARD][env.lowercased()].map { Int32($0) }
            if let v { _ = pg_opt_set(view.game, Int32(PG_OPT_GFX), v) }
        }
        guard view.applyGfx(pg_opt_get(view.game, Int32(PG_OPT_GFX))) else {
            fputs("Metal indisponible.\n", stderr)
            NSApp.terminate(nil)
            return
        }
        view.delegate = self
        view.net = NetPlay()
        self.view = view
        window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: 1280, height: 800),
            styleMask: [.titled, .closable, .miniaturizable, .resizable],
            backing: .buffered,
            defer: false
        )
        window.title = "Pong 3D"
        window.contentView = view
        window.minSize = NSSize(width: 960, height: 600)
        window.collectionBehavior.insert(.fullScreenPrimary)
        window.delegate = self
        view.hostWindow = window
        if let layer = view.layer as? CAMetalLayer {
            layer.maximumDrawableCount = 3
            layer.allowsNextDrawableTimeout = true
        }
        NotificationCenter.default.addObserver(forName: NSWindow.didChangeScreenNotification, object: window, queue: .main) { [weak view] _ in
            MainActor.assumeIsolated { view?.screenChanged() }
        }
        window.center()
        /* D'abord au premier plan, puis seulement le plein écran. `open` sur macOS 14
           pousse l'app dans un Space caché si le plein écran part avant l'activation. */
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)
        view.fsLaunchReadyAt = CACurrentMediaTime() + 0.45
        view.window?.makeFirstResponder(view)
        view.screenChanged()
    }

    func applicationWillTerminate(_ notification: Notification) {
        guard let view else { return }
        view.revealCursor()
        NSApp.presentationOptions = []
        view.savePrefs()
        if let game = view.game {
            if pg_net_role(game) != Int32(PG_NET_OFF) {
                view.net?.disconnect(game, reason: nil)
                RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.08))   /* laisse partir le paquet BYE */
            }
            view.audio?.shutdown()
            view.game = nil
            pg_game_destroy(game)
        }
    }

    func window(_ window: NSWindow, willUseFullScreenPresentationOptions proposedOptions: NSApplication.PresentationOptions) -> NSApplication.PresentationOptions {
        /* Pendant le plein écran, le Dock et la barre de menus sont vraiment cachés (pas seulement auto-hide). */
        return [.fullScreen, .hideDock, .hideMenuBar]
    }
    func windowWillEnterFullScreen(_ notification: Notification) { view?.fsBusy = true }
    func windowDidEnterFullScreen(_ notification: Notification) { view?.fullScreenChanged(entered: true) }
    func windowWillExitFullScreen(_ notification: Notification) {
        view?.fsBusy = true
        view?.revealCursor()
    }
    func windowDidExitFullScreen(_ notification: Notification) {
        view?.fullScreenChanged(entered: false)
        view?.completeFullscreenExit()
    }
    func windowDidResignKey(_ notification: Notification) {
        if view?.fsBusy == true { return }
        view?.noteFocusLost(app: false)
    }
    func windowDidBecomeKey(_ notification: Notification) {
        view?.noteFocusGained(app: false)
    }
    func windowWillClose(_ notification: Notification) { view?.revealCursor() }
    func windowDidMiniaturize(_ notification: Notification) { view?.noteFocusLost(app: false) }

    func applicationDidResignActive(_ notification: Notification) {
        view?.noteFocusLost(app: true)
    }
    func applicationDidBecomeActive(_ notification: Notification) {
        view?.noteFocusGained(app: true)
        view?.reapplyFullscreenIfNeeded()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    func draw(in view: MTKView) {
        (view as? GameView)?.frame()
    }
    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        (view as? GameView)?.renderer.resizeTargets(width: Int(size.width), height: Int(size.height))
    }
}

@main
enum Pong3DMain {
    static func main() {
        MainActor.assumeIsolated {
            Pong3DMain.start()
        }
    }

    @MainActor
    static func start() {
        /* Avant toute lecture de préférences : recopier l'ancien domaine, sans rien effacer. */
        BundleMigration.migrateOnLaunch()
        let app = NSApplication.shared
        let delegate = AppDelegate()
        app.delegate = delegate
        let menu = NSMenu()
        let appItem = NSMenuItem()
        menu.addItem(appItem)
        let appMenu = NSMenu()
        appMenu.addItem(withTitle: "Quitter Pong 3D", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = appMenu
        app.mainMenu = menu
        app.setActivationPolicy(.regular)
        withExtendedLifetime(delegate) {
            app.run()
        }
    }
}
