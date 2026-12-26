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

        /* Guides partagés : damier contrasté, colonne/rangée, direction, cible. */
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

        /* 2. Murs 3D sur le dessus du plexiglas (bordure + obstacles du niveau) */
        let wallCol = SIMD3<Float>(0.75, 0.14, 0.22)
        let wallGlow = SIMD3<Float>(1.15, 0.20, 0.32)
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

        /* 3. Serpent possédé d'Ozzy en 3D */
        let pulse = 0.5 + 0.5 * sin(state.time_sec * 12.0)
        let sxArr = withUnsafeBytes(of: state.sx) { Array($0.bindMemory(to: Int16.self)) }
        let syArr = withUnsafeBytes(of: state.sy) { Array($0.bindMemory(to: Int16.self)) }
        let nLen = max(0, min(Int(state.len), Int(PG_NIBBLES_MAX_LEN)))
        for i in 0..<nLen {
            let p = cellPos(Int(sxArr[i]), Int(syArr[i]), yOff: cellS * 0.48)
            if i == 0 {
                /* Tête de serpent possédé */
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 1.22, cellS * 1.08, cellL * 1.22),
                                   SIMD3<Float>(0.35, 1.0, 0.48), 1.0))
                glow.append(inst(trs(p.x, p.y + cellS * 0.55, p.z, cellW * 1.35, cellS * 0.12, cellL * 1.35),
                                 SIMD3<Float>(0.95, 1.0, 0.45), 0.85, glow: 0.9))
                /* Yeux rouges possédés */
                let eyeY = p.y + cellS * 0.35
                let eyeCol = SIMD3<Float>(1.9, 0.12 + 0.2 * pulse, 0.12)
                glow.append(inst(trs(p.x - cellW * 0.25, eyeY, p.z, cellS * 0.24, cellS * 0.22, cellS * 0.24), eyeCol, 1.0))
                glow.append(inst(trs(p.x + cellW * 0.25, eyeY, p.z, cellS * 0.24, cellS * 0.22, cellS * 0.24), eyeCol, 1.0))
            } else {
                let t = Float(i) / Float(max(1, nLen))
                let sc = max(0.55, 1.0 - t * 0.38)
                let bodyCol = SIMD3<Float>(0.04 + 0.06 * pulse, 0.28 * (1 - 0.35 * t), 0.12 + 0.06 * t)
                opaque.append(inst(trs(p.x, p.y, p.z, cellW * 0.82 * sc, cellS * 0.70 * sc, cellL * 0.82 * sc), bodyCol, 1.0))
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
