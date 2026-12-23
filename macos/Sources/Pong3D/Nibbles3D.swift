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

    var isActive: Bool { state.phase != Int32(PG_NIB_OFF.rawValue) }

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
            start()
        }
        /* Absorbe chaque clic sur Ozzy (1..5) pour ne pas sauter l'intro vers le menu */
        return true
    }

    func start() {
        let seed = UInt32(truncatingIfNeeded: Int(CACurrentMediaTime() * 1000)) ^ 0x02270227
        pg_nibbles_start(&state, seed)
    }

    func stop() {
        pg_nibbles_stop(&state)
    }

    func tick(dt: Float) {
        guard isActive else { return }
        pg_nibbles_tick(&state, dt)
    }

    func handleKeyDown(_ event: NSEvent) -> Bool {
        guard isActive else { return false }
        /* Cmd-Q, Cmd-Ctrl-F et les autres raccourcis système restent au client. */
        if event.modifierFlags.contains(.command) { return false }
        switch event.keyCode {
        case 53: // Échap -> retour propre à Pong 3D
            stop()
            return true
        case 126, 13: // Haut / W
            pg_nibbles_set_dir(&state, Int32(PG_NIB_DIR_UP.rawValue))
            return true
        case 125, 1: // Bas / S
            pg_nibbles_set_dir(&state, Int32(PG_NIB_DIR_DOWN.rawValue))
            return true
        case 123, 0: // Gauche / A
            pg_nibbles_set_dir(&state, Int32(PG_NIB_DIR_LEFT.rawValue))
            return true
        case 124, 2: // Droite / D
            pg_nibbles_set_dir(&state, Int32(PG_NIB_DIR_RIGHT.rawValue))
            return true
        case 49, 36: // Espace / Entrée
            pg_nibbles_action(&state)
            return true
        default:
            /* Absorbe le reste pour ne pas piloter Pong 3D pendant Nibbles. */
            return true
        }
    }

    func hudLines() -> (title: String, status: String, hint: String, banner: String?) {
        let s = state
        let title = "NIBBLES 3D"
        let status = "Score \(s.score)   Vies \(s.lives)   Niveau \(s.level)   Chauves-souris \(s.bats_eaten)/\(PG_NIBBLES_BATS_PER_LEVEL)"
        let hint = "Flèches ou WASD    Échap : Pong 3D    Nord en haut, Sud en bas, Ouest à gauche, Est à droite"
        let banner: String?
        switch Int(s.phase) {
        case Int(PG_NIB_INTRO.rawValue):
            banner = "Ozzy devient le serpent — Entrée ou Espace pour jouer"
        case Int(PG_NIB_LEVEL_CLEAR.rawValue):
            banner = "Niveau \(s.level - 1) réussi"
        case Int(PG_NIB_DEAD.rawValue):
            banner = "Mur touché — vies restantes : \(s.lives)"
        case Int(PG_NIB_GAME_OVER.rawValue):
            banner = "Fin de partie — Entrée ou Espace pour rejouer, Échap pour Pong 3D"
        default:
            banner = nil
        }
        return (title, status, hint, banner)
    }

    /// Caméra 3D dédiée : plan rapproché sur Ozzy pendant l'arrachement, puis vue 3D sur le dessus du plexiglas.
    func camera(courtWid: Float, courtLen: Float, courtHt: Float) -> (eye: SIMD3<Float>, target: SIMD3<Float>) {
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
                         snake: inout [GPUInstance],
                         courtWid: Float, courtLen: Float, courtHt: Float) {
        let nib = Nibbles3D.shared
        guard nib.isActive else { return }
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

        /* 2. Vitre de jeu bien visible : dalle, cadre et reflets, sans toucher au plateau Pong. */
        var glassDeck = inst(trs(0, topY - 0.02, 0, cw + 0.18, 0.035, cl + 0.18),
                             SIMD3<Float>(0.62, 0.86, 1.0), 0.46)
        glassDeck.extra.y = 3.0
        opaque.append(glassDeck)
        let rim = SIMD3<Float>(0.78, 0.94, 1.0)
        opaque.append(inst(trs(0, topY + 0.04, -cl * 0.5 - 0.08, cw + 0.42, 0.07, 0.10), rim, 0.72))
        opaque.append(inst(trs(0, topY + 0.04,  cl * 0.5 + 0.08, cw + 0.42, 0.07, 0.10), rim, 0.72))
        opaque.append(inst(trs(-cw * 0.5 - 0.08, topY + 0.04, 0, 0.10, 0.07, cl + 0.42), rim, 0.72))
        opaque.append(inst(trs( cw * 0.5 + 0.08, topY + 0.04, 0, 0.10, 0.07, cl + 0.42), rim, 0.72))
        for ui in 0..<6 {
            let ux = (Float(ui) - 2.5) * (cw * 0.16)
            let uz = sin(Float(ui) * 1.3 + state.time_sec * 0.4) * (cl * 0.22)
            glow.append(inst(trsMatrix(ux, topY + 0.03, uz, 0, 0.38, 0, 1.55, 0.01, 0.07),
                             SIMD3<Float>(0.95, 0.98, 1.0), 0.38))
        }

        /* 3. Repères spatiaux : grille, poteaux cardinaux, dalle de départ. */
        let gridCol = SIMD3<Float>(0.55, 0.78, 0.92)
        for gx in stride(from: 0, through: Int(PG_NIBBLES_W), by: 5) {
            let p = cellPos(min(gx, Int(PG_NIBBLES_W) - 1), Int(PG_NIBBLES_H) / 2, yOff: 0.012)
            let x = (Float(gx) - Float(PG_NIBBLES_W) * 0.5) * cellW
            opaque.append(inst(trs(x, topY + 0.012, 0, 0.018, 0.012, cl * 0.96), gridCol, 0.55))
            _ = p
        }
        for gy in stride(from: 0, through: Int(PG_NIBBLES_H), by: 4) {
            let z = (Float(gy) - Float(PG_NIBBLES_H) * 0.5) * cellL
            opaque.append(inst(trs(0, topY + 0.012, z, cw * 0.96, 0.012, 0.018), gridCol, 0.55))
        }
        let startP = cellPos(8, 3, yOff: 0.02)
        opaque.append(inst(trs(startP.x, startP.y, startP.z, cellW * 1.6, 0.02, cellL * 1.6),
                           SIMD3<Float>(0.95, 0.82, 0.28), 0.70))
        func post(_ gx: Int, _ gy: Int, _ col: SIMD3<Float>) {
            let p = cellPos(gx, gy, yOff: cellS * 1.15)
            opaque.append(inst(trs(p.x, p.y, p.z, cellS * 0.42, cellS * 2.1, cellS * 0.42), col, 1.0))
            glow.append(inst(trs(p.x, p.y + cellS * 1.15, p.z, cellS * 0.55, cellS * 0.22, cellS * 0.55), col * 1.4, 0.85))
        }
        post(1, 1, SIMD3<Float>(0.20, 0.85, 1.00))                         /* nord-ouest */
        post(Int(PG_NIBBLES_W) - 2, 1, SIMD3<Float>(1.00, 0.35, 0.85))     /* nord-est */
        post(1, Int(PG_NIBBLES_H) - 2, SIMD3<Float>(1.00, 0.82, 0.18))     /* sud-ouest */
        post(Int(PG_NIBBLES_W) - 2, Int(PG_NIBBLES_H) - 2, SIMD3<Float>(0.95, 0.95, 0.98)) /* sud-est */

        /* 4. Murs 3D sur le dessus du plexiglas (bordure + obstacles du niveau) */
        let wallCol = SIMD3<Float>(0.82, 0.18, 0.24)
        let wallGlow = SIMD3<Float>(1.25, 0.28, 0.36)
        for y in 0..<Int(PG_NIBBLES_H) {
            for x in 0..<Int(PG_NIBBLES_W) {
                if pg_nibbles_wall_at(state.level, Int32(x), Int32(y)) != 0 {
                    let p = cellPos(x, y, yOff: cellS * 0.42)
                    opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.94, cellS * 0.85, cellL * 0.94), wallCol, 1.0))
                    if (x + y) % 4 == 0 {
                        glow.append(inst(trs(p.x, p.y + cellS * 0.45, p.z, cellW * 0.5, 0.03, cellL * 0.5), wallGlow, 0.65))
                    }
                }
            }
        }

        /* 5. Serpent voxel : chaque segment est un amas de cubes, texture cuir côté rendu. */
        let pulse = 0.5 + 0.5 * sin(state.time_sec * 12.0)
        let sxArr = withUnsafeBytes(of: state.sx) { Array($0.bindMemory(to: Int16.self)) }
        let syArr = withUnsafeBytes(of: state.sy) { Array($0.bindMemory(to: Int16.self)) }
        let nLen = max(0, min(Int(state.len), Int(PG_NIBBLES_MAX_LEN)))
        let voxel = cellS * 0.30
        for i in 0..<nLen {
            let p = cellPos(Int(sxArr[i]), Int(syArr[i]), yOff: cellS * 0.48)
            let t = Float(i) / Float(max(1, nLen))
            let sc = i == 0 ? 1.08 : max(0.62, 1.0 - t * 0.32)
            let bodyCol = i == 0
                ? SIMD3<Float>(0.42, 0.78, 0.28)
                : SIMD3<Float>(0.28 + 0.10 * pulse, 0.62 * (1 - 0.25 * t), 0.18 + 0.06 * t)
            for vx in -1...1 {
                for vz in -1...1 {
                    if i != 0 && abs(vx) + abs(vz) == 2 { continue }
                    let ox = Float(vx) * voxel * 0.92 * sc
                    let oz = Float(vz) * voxel * 0.92 * sc
                    let oy = (vx == 0 && vz == 0) ? voxel * 0.55 : 0
                    snake.append(inst(trs(p.x + ox, p.y + oy, p.z + oz,
                                          voxel * sc, voxel * 0.92 * sc, voxel * sc), bodyCol, 1.0))
                }
            }
            if i == 0 {
                let eyeY = p.y + cellS * 0.42
                let eyeCol = SIMD3<Float>(1.9, 0.12 + 0.2 * pulse, 0.12)
                glow.append(inst(trs(p.x - cellW * 0.22, eyeY, p.z + cellL * 0.18, cellS * 0.22, cellS * 0.20, cellS * 0.22), eyeCol, 1.0))
                glow.append(inst(trs(p.x + cellW * 0.22, eyeY, p.z + cellL * 0.18, cellS * 0.22, cellS * 0.20, cellS * 0.22), eyeCol, 1.0))
            }
        }

        /* 6. Chauve-souris 3D claire, grande, avec halo pour rester lisible sur la vitre. */
        let batP = cellPos(Int(state.bat_x), Int(state.bat_y), yOff: cellS * 1.05)
        let flap = sin(state.bat_wing_phase) * 0.72
        let batCol = SIMD3<Float>(0.42, 0.28, 0.16)
        let bellyCol = SIMD3<Float>(0.86, 0.72, 0.48)
        let wingCol = SIMD3<Float>(0.62, 0.38, 0.22)
        glow.append(inst(trs(batP.x, batP.y - cellS * 0.15, batP.z, cellS * 2.4, cellS * 0.18, cellS * 2.4),
                         SIMD3<Float>(1.6, 1.15, 0.35), 0.55))
        opaque.append(inst(trs(batP.x, batP.y, batP.z, cellS * 0.78, cellS * 0.62, cellS * 0.98), batCol, 1.0))
        opaque.append(inst(trs(batP.x, batP.y - cellS * 0.12, batP.z, cellS * 0.52, cellS * 0.28, cellS * 0.62), bellyCol, 1.0))
        opaque.append(inst(trs(batP.x - cellS * 0.22, batP.y + cellS * 0.42, batP.z + cellS * 0.18,
                               cellS * 0.16, cellS * 0.36, cellS * 0.12), batCol, 1.0))
        opaque.append(inst(trs(batP.x + cellS * 0.22, batP.y + cellS * 0.42, batP.z + cellS * 0.18,
                               cellS * 0.16, cellS * 0.36, cellS * 0.12), batCol, 1.0))
        opaque.append(inst(trsMatrix(batP.x - cellS * 0.95, batP.y + sin(state.bat_wing_phase) * cellS * 0.28, batP.z,
                                     0, 0, flap, cellS * 1.45, cellS * 0.10, cellS * 0.78), wingCol, 1.0))
        opaque.append(inst(trsMatrix(batP.x + cellS * 0.95, batP.y + sin(state.bat_wing_phase) * cellS * 0.28, batP.z,
                                     0, 0, -flap, cellS * 1.45, cellS * 0.10, cellS * 0.78), wingCol, 1.0))
        glow.append(inst(trs(batP.x - cellS * 0.16, batP.y + cellS * 0.16, batP.z + cellS * 0.48,
                             cellS * 0.16, cellS * 0.16, cellS * 0.16), SIMD3<Float>(2.0, 0.35, 1.1), 1.0))
        glow.append(inst(trs(batP.x + cellS * 0.16, batP.y + cellS * 0.16, batP.z + cellS * 0.48,
                             cellS * 0.16, cellS * 0.16, cellS * 0.16), SIMD3<Float>(2.0, 0.35, 1.1), 1.0))
    }
}
