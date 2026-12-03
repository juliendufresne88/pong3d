import AVFoundation
import AudioToolbox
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
final class SpeakerAudio: @unchecked Sendable {
    let game: UnsafeMutablePointer<PgGame>
    var queue: AudioQueueRef?
    let rate = 48000
    let frames = 2048

    init(game: UnsafeMutablePointer<PgGame>) {
        self.game = game
        var fmt = AudioStreamBasicDescription(
            mSampleRate: 48000,
            mFormatID: kAudioFormatLinearPCM,
            mFormatFlags: kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked,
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
        pg_audio_render(game, 48000, Int32(frames * 3))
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
        _ = pg_audio_read(game, ptr, Int32(n))
        buf.pointee.mAudioDataByteSize = UInt32(n * 8)
        AudioQueueEnqueueBuffer(queue, buf, 0, nil)
    }

    func pump() {
        let target = rate / 6
        let have = Int(pg_audio_queued(game))
        if have < target {
            pg_audio_render(game, Int32(rate), Int32(target - have))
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
    var fpsFrames = 0
    var fpsT0: Double = 0
    var lastSave = CACurrentMediaTime()
    var fx = FeedbackFX()
    /* Souris / trackpad */
    var mousePix = SIMD2<Float>(-1, -1)
    var mouseMovedAt: Double = 0
    var mouseFresh = false
    var mouseInside = false
    var pendingClick = false
    /* Captures / tests : actions injectées une par une (une image sur deux, pour de vrais fronts). */
    var debugQueue: [UInt32] = []
    var debugGap = false
    var trackingArea: NSTrackingArea?
    var padObservers: [NSObjectProtocol] = []
    /* Plein écran : seulement l'option utilisateur. Curseur caché seulement en jeu, fenêtre clé. */
    var cursorHidden = false
    var fsBusy = false
    var fsUserExit = false
    var focus = FocusGate()
    var padGuard = NeutralGuard()
    var resumeGuard = NeutralGuard()
    var padOrder: [ObjectIdentifier] = []
    var padNeutral = true
    var inputFocused = false
    weak var hostWindow: NSWindow?
    var net: NetPlay?

    func boot() {
        var seed = UInt32(Date().timeIntervalSince1970) & 0x7FFFFFFF
        if seed == 0 { seed = 1 }
        game = pg_game_create(seed)
        /* Préférences (options, touches, statistiques) gardées entre les lancements. */
        if let saved = UserDefaults.standard.string(forKey: GameView.prefsKey) {
            _ = saved.withCString { pg_prefs_load(game, $0) }
        }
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
            return PadDeviceSample(
                vendorName: vendor,
                productCategory: c.productCategory,
                stick: stick,
                buttons: buttons,
                playerIndex: index,
                slotHint: slot
            )
        }
    }

    /// Une image, un échantillon. Zone morte radiale, P1/P2 séparés, aucun état figé hors focus.
    func pollPads() -> UInt32 {
        guard game != nil, renderer != nil else { padNeutral = true; return 0 }
        var bv = PgView()
        pg_view(game, &bv)
        let pages = bv.phase == PG_PHASE_ARENA || (bv.phase == PG_PHASE_TITLE && pg_menu_page(game) == Int32(PG_PAGE_ARENA))
        let action = MacPad.actions(
            devices: readControllers(),
            twoPlayers: pg_players(game) == 2,
            inPlay: bv.phase == PG_PHASE_PLAY,
            shouldersTurnPages: pages
        )
        renderer.padName = action.label
        padNeutral = action.neutral
        if !inputFocused || pg_bind_capturing(game) >= 0 { return 0 }
        if resumeGuard.blocks(neutral: action.neutral) { return 0 }
        let face = pg_pad_mask(game, 0, 0, action.face)
        var m = action.directions | face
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
            if !capturing, mouseFresh, let row = menuRow(at: mousePix), row < 1000 { _ = pg_menu_set_cursor(game, Int32(row)) }
            if pendingClick && !capturing, let row = menuRow(at: mousePix) {
                if row == 1003 { m |= UInt32(PG_KEY_BACK) | UInt32(PG_KEY_ANY) }   /* bouton ‹ Retour */
                else {
                    _ = pg_menu_set_cursor(game, Int32(row))
                    m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY)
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
        } else if bv.phase != PG_PHASE_PLAY && pendingClick {
            if menuRow(at: mousePix) == 1003 { m |= UInt32(PG_KEY_BACK) | UInt32(PG_KEY_ANY) }   /* briefing : ‹ Retour */
            else { m |= UInt32(PG_KEY_OK) | UInt32(PG_KEY_ANY) } /* intro, briefing, plongée, fin de manche */
        }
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
        guard game != nil, pg_prefs_dirty(game) != 0 else { return }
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
        let fixed: [UInt16: UInt32] = [
            123: UInt32(PG_KEY_P1_LEFT), 124: UInt32(PG_KEY_P1_RIGHT),
            125: UInt32(PG_KEY_P1_DOWN), 126: UInt32(PG_KEY_P1_UP),
            36: UInt32(PG_KEY_OK), 76: UInt32(PG_KEY_OK), 53: UInt32(PG_KEY_BACK),
        ]
        let other = keys.filter { fixed[$0] == nil }
        var m = other.withUnsafeBufferPointer { pg_bind_mask(game, $0.baseAddress, Int32($0.count)) }
        for k in keys { if let f = fixed[k] { m |= f | UInt32(PG_KEY_ANY) } }
        return m
    }

    override var acceptsFirstResponder: Bool { true }
    /* Commandes de test par fichier (captures reproductibles sans injecter de touches) :
     * ~/Pong3D/captures/debug-cmd.txt, une commande par ligne : play | model N | phase N | arena N | point | over.
     * Le fichier est vidé une fois lu. */
    var debugPollT: Double = 0
    func pollDebugCommands(now: Double) {
        if now - debugPollT < 0.3 { return }
        debugPollT = now
        let path = "/Users/juliendufresne/Pong3D/captures/debug-cmd.txt"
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
            case "phase": pg_debug_set_phase(game, n)
            case "arena": pg_menu_open_arena(game); pg_arena_goto(game, n)
            case "point": pg_debug_force_score(game, pg_opt_get(game, Int32(PG_OPT_SIDE)))
            case "over": pg_debug_force_over(game)
            case "quitask": openQuit()
            case "quitnoc":   /* quitnoc QUE : force le pays du pongiste (captures) */
                if w.count > 1 { let code = String(w[1]); for i in 0..<Int(pg_noc_count()) where String(cString: pg_noc_code(Int32(i))) == code { renderer.quit.noc = i } }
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
                    let m = TextureLibrary.material(nm)
                    out += "\(nm) -> \(m.source) \(m.albedo.width)x\(m.albedo.height) mips=\(m.albedo.mipmapLevelCount) repli=\(m.isFallback)\n"
                }
                for nm in TextureLibrary.hdriNames + ["hdri-stade", "hdri-absent"] {
                    if let h = TextureLibrary.hdri(nm) {
                        out += "hdri \(nm) -> \(h.width)x\(h.height)\n"
                    } else {
                        out += "hdri \(nm) -> ABSENT (repli ciel procédural)\n"
                    }
                }
                out += "histoires=\(StoryBook.source) exemple=\(StoryBook.pick(category: "situation", key: "balle-de-match"))\n"
                try? out.write(toFile: NSHomeDirectory() + "/Pong3D/captures/textures-check.txt", atomically: true, encoding: .utf8)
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
                try? "\(num)\n".write(toFile: NSHomeDirectory() + "/Pong3D/captures/winid.txt", atomically: true, encoding: .utf8)
            default: break
            }
        }
    }

    override func keyDown(with event: NSEvent) {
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
                if let s = try? String(contentsOfFile: "/Users/juliendufresne/Pong3D/captures/arena-goto.txt", encoding: .utf8),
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
        /* X, pendant le briefing ou la plongée, saute comme Entrée. */
        if game != nil, event.keyCode == 7 {
            var bv = PgView()
            pg_view(game, &bv)
            if bv.phase == PG_PHASE_BRIEFING || bv.phase == PG_PHASE_TRANSIT || bv.phase == PG_PHASE_ARENA {
                held.insert(UInt16(PG_KEY_OK == 0 ? 36 : 36)) /* Entrée déjà liée ; on pose aussi ANY via held Return */
                held.insert(36)
                return
            }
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
        guard focus.acceptsKeys else { return }
        held.insert(event.keyCode)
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
        if event.isARepeat { return }
        let tc = tourCtl
        switch tc.screen {
        case .setup:
            switch event.keyCode {
            case 123, 0: tc.pick = (tc.pick + tc.size - 1) % tc.size
            case 124, 2: tc.pick = (tc.pick + 1) % tc.size
            case 126, 13: tc.winsNeeded = min(4, tc.winsNeeded + 1)
            case 125, 1: tc.winsNeeded = max(1, tc.winsNeeded - 1)
            case 48: tc.size = tc.size == 8 ? 16 : 8; tc.pick = min(tc.pick, tc.size - 1)
            case 36, 76, 49: tc.begin()
            case 53: tc.screen = .closed
            default: break
            }
        case .bracket:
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
    override func keyUp(with event: NSEvent) { held.remove(event.keyCode) }

    func frame() {
        guard game != nil, renderer != nil, audio != nil else { return }
        let now = CACurrentMediaTime()
        var dt = Float(now - lastTime)
        lastTime = now
        if dt < 0 { dt = 0 }
        if dt > 0.05 { dt = 0.05 }
        renderer.tournament = tourCtl
        let host = window ?? hostWindow
        inputFocused = focus.acceptsKeys && NSApp.isActive && (host?.isKeyWindow ?? false)
        if !NSApp.isActive, !held.isEmpty { held.removeAll() }
        let pad = pollPads()
        let quitOwns = pumpQuit(pad: pad) || pumpTour(pad: pad) || renderer.planet.active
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
        pg_game_tick(game, quitOwns ? 0 : (kp | inject | mouseMask(keyboardOrPad: kp)), Int32(dt * 1000))
        /* « Quitter » (menu initial) ou « Quitter le jeu » (pause) : confirmation existante, Échap = Non. */
        if pg_pause_take_quit_request(game) != 0 { openQuit(escBack: true) }
        /* « Tournoi des nations » (menu principal) : même écran que la touche T. */
        if pg_menu_take_tournament_request(game) != 0, tourCtl.screen == .closed, !renderer.quit.open {
            tourCtl.screen = tourCtl.started ? .bracket : .setup
            held.removeAll()
        }
        renderer.particlesOn = pg_opt_get(game, Int32(PG_OPT_PARTICLES)) != 0
        renderer.trailOn = pg_opt_get(game, Int32(PG_OPT_TRAIL)) != 0
        var pal = PgPalette()
        pg_world_palette(pg_opt_get(game, Int32(PG_OPT_WORLD)), &pal)
        let cL = SIMD3<Float>(pal.paddle_l.0, pal.paddle_l.1, pal.paddle_l.2)
        let cR = SIMD3<Float>(pal.paddle_r.0, pal.paddle_r.1, pal.paddle_r.2)
        let cBall = SIMD3<Float>(pal.ball.0, pal.ball.1, pal.ball.2)
        var bv = PgView()
        pg_view(game, &bv)
        let ballPos = SIMD3<Float>(bv.ball.0, bv.ball.1, bv.ball.2)
        while pg_poll_event(game) != 0 {
            /* Le son est déclenché par le cœur (audio.c) ; ici, les effets visuels. */
            let type = Int(pg_event_type(game))
            let a = Int(pg_event_a(game))
            if type == PG_EVT_HIT {
                if a == PG_SIDE_LEFT {
                    fx.padL = 1; fx.ball = 1
                    renderer.impact(at: ballPos, color: cL, power: 1.05)
                    renderer.noteStringHit(side: 0, ball: ballPos,
                                           paddle: SIMD3<Float>(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2),
                                           ownPositiveZ: false)
                } else if a == PG_SIDE_RIGHT {
                    fx.padR = 1; fx.ball = 1
                    renderer.impact(at: ballPos, color: cR, power: 1.05)
                    renderer.noteStringHit(side: 1, ball: ballPos,
                                           paddle: SIMD3<Float>(bv.paddle_r.0, bv.paddle_r.1, bv.paddle_r.2),
                                           ownPositiveZ: true)
                } else {
                    fx.ball = 0.6
                    renderer.impact(at: ballPos, color: cBall, power: 0.4)
                    if ballPos.y >= bv.court_ht - bv.ball_radius - 0.12 {
                        renderer.noteCeilingHit(at: ballPos)
                    }
                }
            } else if type == PG_EVT_SCORE {
                fx.flash = 1
                let c = a == PG_SIDE_LEFT ? cL : cR
                fx.color = c
                let z = a == PG_SIDE_LEFT ? bv.court_len * 0.5 : -bv.court_len * 0.5
                renderer.impact(at: SIMD3<Float>(ballPos.x, max(ballPos.y, 1), z), color: c, power: 2.1)
            } else if type == PG_EVT_GAMEOVER {
                fx.flash = 1.6
                fx.color = SIMD3<Float>(1.0, 0.85, 0.3)
                for k in 0..<5 {
                    let x = Float(k - 2) * 2.5
                    renderer.impact(at: SIMD3<Float>(x, 2.5, 0), color: k % 2 == 0 ? cL : cR, power: 1.5)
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
        var crowd = PongCrowdSupport.compute(game: game, bv: bv, host: Int(pg_arena_current(game)))
        pg_audio_set_crowd(game, &crowd)
        audio.pump()
        fx.beat = pg_audio_beat(game)
        net?.tick(game: game, dt: dt)
        fpsFrames += 1
        if now - fpsT0 >= 2.0 {
            let fps = Double(fpsFrames) / (now - fpsT0)
            fpsFrames = 0
            fpsT0 = now
            let cs = PongCrowdSupport.last
            let line = String(format: "fps=%.1f dt_ms=%.1f foule_g=%.3f base_g=%.3f ferveur=%.2f pop=%.2f\n", fps, Double(dt) * 1000,
                              cs.share_l, cs.base_l, cs.intensity, cs.popularity)
            try? line.data(using: .utf8)?.write(to: URL(fileURLWithPath: "/Users/juliendufresne/Pong3D/captures/fps.txt"))
        }
        pollDebugCommands(now: now)
        renderer.draw(view: self, game: game, fx: fx)
        syncPlayPresentation()
        if now - lastSave > 1.0 {
            lastSave = now
            savePrefs()
        }
    }

    /// Plein écran = option utilisateur uniquement (tous les états).
    /// Curseur capturé seulement en jeu, fenêtre clé, app au premier plan (C1).
    func syncPlayPresentation() {
        guard game != nil, let w = window ?? hostWindow else { return }
        var bv = PgView()
        pg_view(game, &bv)
        let playing = bv.phase == PG_PHASE_PLAY
        let wantFS = pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)) != 0
        let isFS = w.styleMask.contains(.fullScreen)
        if !fsBusy, wantFS != isFS {
            fsBusy = true
            fsUserExit = !wantFS
            w.toggleFullScreen(nil)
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
        guard let w = window ?? hostWindow else { return }
        var bv = PgView()
        pg_view(game, &bv)
        let isFS = w.styleMask.contains(.fullScreen)
        let line = "\(tag) isFS=\(isFS ? 1 : 0) phase=\(bv.phase) opt=\(pg_opt_get(game, Int32(PG_OPT_FULLSCREEN)))\n"
        let url = URL(fileURLWithPath: "/Users/juliendufresne/Pong3D/captures/fs-check.txt")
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
        if wantFS, !isFS, !fsBusy, !fsUserExit {
            fsBusy = true
            w.toggleFullScreen(nil)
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
        guard let device = MTLCreateSystemDefaultDevice(), let renderer = MetalRenderer(device: device) else {
            fputs("Metal indisponible.\n", stderr)
            NSApp.terminate(nil)
            return
        }
        let view = GameView(frame: NSRect(x: 0, y: 0, width: 1280, height: 800), device: device)
        view.colorPixelFormat = .bgra8Unorm
        view.depthStencilPixelFormat = .depth32Float
        view.clearColor = MTLClearColor(red: 0.02, green: 0.03, blue: 0.06, alpha: 1)
        view.preferredFramesPerSecond = 60
        view.renderer = renderer
        view.delegate = self
        view.boot()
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
        window.center()
        window.makeKeyAndOrderFront(nil)
        view.window?.makeFirstResponder(view)
        if #available(macOS 14.0, *) {
            NSApplication.shared.activate()
        } else {
            NSApplication.shared.activate(ignoringOtherApps: true)
        }
    }

    func applicationWillTerminate(_ notification: Notification) {
        view?.revealCursor()
        NSApp.presentationOptions = []
        view?.savePrefs()
    }

    func window(_ window: NSWindow, willUseFullScreenPresentationOptions proposedOptions: NSApplication.PresentationOptions) -> NSApplication.PresentationOptions {
        /* Pendant le plein écran, le Dock et la barre de menus sont vraiment cachés (pas seulement auto-hide). */
        return [.fullScreen, .hideDock, .hideMenuBar]
    }
    func windowWillEnterFullScreen(_ notification: Notification) { view?.fsBusy = true }
    func windowDidEnterFullScreen(_ notification: Notification) { view?.fsBusy = false; view?.fsUserExit = false }
    func windowWillExitFullScreen(_ notification: Notification) {
        view?.fsBusy = true
        view?.revealCursor()
    }
    func windowDidExitFullScreen(_ notification: Notification) {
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

    func applicationDidResignActive(_ notification: Notification) {
        /* C1/C2 : curseur libre et touches lâchées immédiatement. On ne quitte pas le plein écran. */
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
    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}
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
