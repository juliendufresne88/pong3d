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
    private var lastPhase: Int32 = Int32(PG_NIB_OFF.rawValue)
    private var lastScore: Int32 = 0
    /// 1 juste après une collision, décroît ensuite (feedback visuel).
    private(set) var hitFlash: Float = 0
    /// 1 juste après un niveau terminé, décroît ensuite.
    private(set) var clearFlash: Float = 0

    var isActive: Bool { state.phase != Int32(PG_NIB_OFF.rawValue) }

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
            start()
        }
        /* Absorbe chaque clic sur Ozzy (1..5) pour ne pas sauter l'intro vers le menu */
        return true
    }

    func start() {
        let seed = UInt32(truncatingIfNeeded: Int(CACurrentMediaTime() * 1000)) ^ 0x02270227
        pg_nibbles_start(&state, seed)
        lastPhase = Int32(PG_NIB_OFF.rawValue)
        lastScore = 0
        hitFlash = 0
        clearFlash = 0
    }

    func stop() {
        pg_nibbles_stop(&state)
        lastPhase = Int32(PG_NIB_OFF.rawValue)
        lastScore = 0
        hitFlash = 0
        clearFlash = 0
    }

    func tick(dt: Float) {
        guard isActive else { return }
        pg_nibbles_tick(&state, dt)
        if hitFlash > 0 { hitFlash = max(0, hitFlash - dt * 2.4) }
        if clearFlash > 0 { clearFlash = max(0, clearFlash - dt * 1.6) }
        if state.phase == Int32(PG_NIB_DEAD.rawValue) || state.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
            hitFlash = max(hitFlash, 0.85)
        }
        if state.phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            clearFlash = max(clearFlash, 0.90)
        }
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
        if phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) && lastPhase != Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_LEVEL))
        }
        let dying = phase == Int32(PG_NIB_DEAD.rawValue) || phase == Int32(PG_NIB_GAME_OVER.rawValue)
        let wasDying = lastPhase == Int32(PG_NIB_DEAD.rawValue) || lastPhase == Int32(PG_NIB_GAME_OVER.rawValue)
        if dying && !wasDying {
            director.playNibbles(game: game, kind: Int32(PG_AUD_NIB_DIE))
        }
        lastPhase = phase
        lastScore = state.score
        if phase == Int32(PG_NIB_OFF.rawValue) {
            lastScore = 0
        }
    }

    func handleKeyDown(_ event: NSEvent) -> Bool {
        guard isActive else { return false }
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
            return true
        }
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

        /* 2. Plateau : dalle de plexiglas, damier léger, liseré. */
        let hitK = nib.hitFlash
        let clearK = nib.clearFlash
        let floorTint = SIMD3<Float>(0.10 + 0.35 * hitK, 0.16 + 0.08 * clearK, 0.20 + 0.22 * clearK)
        opaque.append(inst(trs(0, topY - 0.012, 0, cw * 0.98, 0.018, cl * 0.98), floorTint, 1.0))
        for y in 1..<(Int(PG_NIBBLES_H) - 1) {
            for x in 1..<(Int(PG_NIBBLES_W) - 1) {
                if pg_nibbles_wall_at(state.level, Int32(x), Int32(y)) != 0 { continue }
                if ((x + y) & 1) == 0 { continue }
                let p = cellPos(x, y, yOff: 0.004)
                let tile = SIMD3<Float>(0.13 + 0.22 * hitK, 0.20 + 0.10 * clearK, 0.24)
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.92, 0.008, cellL * 0.92), tile, 0.92))
            }
        }
        glow.append(inst(trs(0, topY + 0.01, 0, cw * 0.99, 0.006, cl * 0.99),
                         SIMD3<Float>(0.35 + 0.9 * hitK, 0.55 + 0.4 * clearK, 0.70), 0.18 + 0.35 * clearK))

        /* 3. Murs 3D sur le dessus du plexiglas (bordure + obstacles du niveau) */
        let wallCol = SIMD3<Float>(0.75 + 0.20 * hitK, 0.14, 0.22 + 0.18 * clearK)
        let wallGlow = SIMD3<Float>(1.15 + 0.4 * clearK, 0.20 + 0.5 * hitK, 0.32 + 0.4 * clearK)
        for y in 0..<Int(PG_NIBBLES_H) {
            for x in 0..<Int(PG_NIBBLES_W) {
                if pg_nibbles_wall_at(state.level, Int32(x), Int32(y)) != 0 {
                    let p = cellPos(x, y, yOff: cellS * 0.42)
                    opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.94, cellS * 0.85, cellL * 0.94), wallCol, 1.0))
                    /* Face supérieure plus claire : lecture du relief sous la lumière du haut. */
                    opaque.append(inst(trs(p.x, p.y + cellS * 0.40, p.z, cellW * 0.78, cellS * 0.08, cellL * 0.78),
                                       wallCol * 1.18, 1.0))
                    if (x + y) % 4 == 0 {
                        glow.append(inst(trs(p.x, p.y + cellS * 0.45, p.z, cellW * 0.5, 0.03, cellL * 0.5), wallGlow, 0.65 + 0.25 * clearK))
                    }
                }
            }
        }

        /* 4. Serpent possédé d'Ozzy en 3D */
        let pulse = 0.5 + 0.5 * sin(state.time_sec * 12.0)
        let sxArr = withUnsafeBytes(of: state.sx) { Array($0.bindMemory(to: Int16.self)) }
        let syArr = withUnsafeBytes(of: state.sy) { Array($0.bindMemory(to: Int16.self)) }
        let nLen = max(0, min(Int(state.len), Int(PG_NIBBLES_MAX_LEN)))
        for i in 0..<nLen {
            let p = cellPos(Int(sxArr[i]), Int(syArr[i]), yOff: cellS * 0.48)
            if i == 0 {
                /* Tête de serpent possédé */
                var headCol = SIMD3<Float>(0.10, 0.58, 0.22)
                if hitK > 0.05 { headCol = SIMD3<Float>(0.72, 0.12, 0.10) * hitK + headCol * (1 - hitK) }
                if clearK > 0.05 { headCol = SIMD3<Float>(0.85, 0.72, 0.18) * clearK + headCol * (1 - clearK) }
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 1.12, cellS * 0.95, cellL * 1.12),
                                   headCol, 1.0))
                /* Écailles dorsales + reflet */
                opaque.append(inst(trs(p.x, p.y + cellS * 0.38, p.z, cellW * 0.55, cellS * 0.16, cellL * 0.55),
                                   headCol * 1.25, 1.0))
                glow.append(inst(trs(p.x, p.y + cellS * 0.52, p.z, cellW * 0.28, cellS * 0.08, cellL * 0.28),
                                 SIMD3<Float>(0.55, 1.15, 0.45), 0.35 + 0.25 * pulse))
                /* Yeux rouges possédés */
                let eyeY = p.y + cellS * 0.35
                let eyeCol = SIMD3<Float>(1.9, 0.12 + 0.2 * pulse, 0.12)
                glow.append(inst(trs(p.x - cellW * 0.25, eyeY, p.z, cellS * 0.24, cellS * 0.22, cellS * 0.24), eyeCol, 1.0))
                glow.append(inst(trs(p.x + cellW * 0.25, eyeY, p.z, cellS * 0.24, cellS * 0.22, cellS * 0.24), eyeCol, 1.0))
                if hitK > 0.08 {
                    glow.append(inst(trs(p.x, p.y + cellS * 0.2, p.z, cellW * 1.6, cellS * 0.4, cellL * 1.6),
                                     SIMD3<Float>(1.6, 0.18, 0.12), hitK))
                }
            } else {
                let t = Float(i) / Float(max(1, nLen))
                let sc = max(0.55, 1.0 - t * 0.38)
                var bodyCol = SIMD3<Float>(0.08 + 0.12 * pulse, 0.45 * (1 - 0.35 * t), 0.16 + 0.08 * t)
                if hitK > 0.05 { bodyCol = SIMD3<Float>(0.62, 0.10, 0.10) * hitK + bodyCol * (1 - hitK) }
                if clearK > 0.05 { bodyCol = SIMD3<Float>(0.70, 0.62, 0.16) * (clearK * 0.65) + bodyCol * (1 - clearK * 0.65) }
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.88 * sc, cellS * 0.78 * sc, cellL * 0.88 * sc), bodyCol, 1.0))
                if i % 2 == 0 {
                    opaque.append(inst(trs(p.x, p.y + cellS * 0.32 * sc, p.z, cellW * 0.42 * sc, cellS * 0.12 * sc, cellL * 0.42 * sc),
                                       bodyCol * 1.22, 1.0))
                }
            }
        }

        if clearK > 0.08 {
            for k in 0..<8 {
                let a = Float(k) * 0.785398 + state.time_sec * 2.4
                let rad = min(cw, cl) * (0.18 + 0.22 * (1 - clearK))
                glow.append(inst(trs(cos(a) * rad, topY + cellS * (0.6 + 0.8 * clearK), sin(a) * rad,
                                     cellS * 0.35, cellS * 0.35, cellS * 0.35),
                                 SIMD3<Float>(1.4, 1.15, 0.35), clearK))
            }
        }

        /* 4. Belle chauve-souris 3D fixe sur sa case qui agite ses ailes en continu */
        let batP = cellPos(Int(state.bat_x), Int(state.bat_y), yOff: cellS * 0.85)
        let flap = sin(state.bat_wing_phase) * 0.65
        let batCol = SIMD3<Float>(0.14, 0.10, 0.18)
        let wingCol = SIMD3<Float>(0.24, 0.12, 0.30)
        /* Corps + tête + oreilles pointues */
        opaque.append(inst(trs(batP.x, batP.y, batP.z, cellS * 0.52, cellS * 0.45, cellS * 0.72), batCol, 1.0))
        opaque.append(inst(trs(batP.x - cellS * 0.16, batP.y + cellS * 0.32, batP.z + cellS * 0.15,
                               cellS * 0.12, cellS * 0.26, cellS * 0.10), batCol, 1.0))
        opaque.append(inst(trs(batP.x + cellS * 0.16, batP.y + cellS * 0.32, batP.z + cellS * 0.15,
                               cellS * 0.12, cellS * 0.26, cellS * 0.10), batCol, 1.0))
        /* Ailes gauche et droite qui battent */
        opaque.append(inst(trsMatrix(batP.x - cellS * 0.68, batP.y + sin(state.bat_wing_phase) * cellS * 0.22, batP.z,
                                     0, 0, flap, cellS * 1.05, cellS * 0.08, cellS * 0.58), wingCol, 1.0))
        opaque.append(inst(trsMatrix(batP.x + cellS * 0.68, batP.y + sin(state.bat_wing_phase) * cellS * 0.22, batP.z,
                                     0, 0, -flap, cellS * 1.05, cellS * 0.08, cellS * 0.58), wingCol, 1.0))
        /* Yeux lumineux de la chauve-souris */
        glow.append(inst(trs(batP.x - cellS * 0.12, batP.y + cellS * 0.12, batP.z + cellS * 0.36,
                             cellS * 0.12, cellS * 0.12, cellS * 0.12), SIMD3<Float>(1.8, 0.2, 0.9), 1.0))
        glow.append(inst(trs(batP.x + cellS * 0.12, batP.y + cellS * 0.12, batP.z + cellS * 0.36,
                             cellS * 0.12, cellS * 0.12, cellS * 0.12), SIMD3<Float>(1.8, 0.2, 0.9), 1.0))
    }
}
