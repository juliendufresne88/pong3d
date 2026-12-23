import AppKit
import CPong3D
import Foundation
import Metal
import simd

private func fwrap(_ x: Float, _ m: Float) -> Float {
    let r = x.truncatingRemainder(dividingBy: m)
    return r < 0 ? r + m : r
}

// MARK: - Utilitaires HUD / drapeaux / portraits

extension MetalRenderer {
    func hudRank(_ game: UnsafeMutablePointer<PgGame>, _ side: Int) -> String {
        if Int(pg_opt_get(game, Int32(PG_OPT_PLAYERS))) == 1, side == Int(pg_opt_get(game, Int32(PG_OPT_SIDE))) {
            return "Vous  ·  #" + String(pg_rank_of_player(game)) + "  Elo " + String(pg_rank_player_elo(game))
        }
        let id = Int(pg_char_id(game, Int32(side)))
        return "#\(pg_rank_of_char(game, Int32(id)))  Elo \(pg_rank_char_elo(game, Int32(id)))"
    }

    func flagColor(_ code: String) -> SIMD3<Float> {
        switch code.uppercased() {
        case "US": return SIMD3<Float>(0.10, 0.22, 0.55)
        case "MX": return SIMD3<Float>(0.10, 0.45, 0.22)
        case "RU": return SIMD3<Float>(0.15, 0.25, 0.70)
        case "CA": return SIMD3<Float>(0.75, 0.12, 0.16)
        case "QC", "QUE": return SIMD3<Float>(0.10, 0.28, 0.62)
        default: return SIMD3<Float>(0.5, 0.5, 0.55)
        }
    }

    func rgbHex(_ h: UInt32) -> SIMD3<Float> {
        SIMD3<Float>(Float((h >> 16) & 0xFF) / 255, Float((h >> 8) & 0xFF) / 255, Float(h & 0xFF) / 255)
    }
}

// MARK: - Ciel étoilé, cité fil de fer, arènes, figurants, persos, raquettes

extension MetalRenderer {
    func appendStars(_ glow: inout [GPUInstance], time t: Float, beat: Float) {
        /* Quelques milliers d'étoiles à 5 branches, scintillement + croix, pas cher (instances). */
        let n = 3200
        var i = 0
        while i < n {
            let fi = Float(i)
            let seed = sin(fi * 12.9898) * 43758.5453
            let u = seed - floor(seed)
            let v = sin(fi * 78.233) * 43758.5453
            let w = v - floor(v)
            let th = u * 6.28318
            let ph = w * 1.2 + 0.15
            let r: Float = 80 + Float(i % 40)
            let x = cos(th) * sin(ph) * r
            let y = 8 + cos(ph) * r * 0.45 + 20
            let z = sin(th) * sin(ph) * r
            let tw = 0.55 + 0.45 * sin(t * (1.2 + u * 3.0) + fi)
            let s: Float = 0.18 + 0.22 * tw
            let col = SIMD3<Float>(0.85 + 0.15 * u, 0.9, 1) * (0.45 + 0.7 * tw)
            glow.append(inst(trs(x, y, z, s, s, s * 0.25), col, 0.9, glow: tw))
            if tw > 0.85 {
                let g = 0.35 * (tw - 0.85) * 8
                glow.append(inst(trs(x, y, z, s * 3.2, s * 0.07, s * 0.07), col, 0.8, glow: g + beat * 0.2))
                glow.append(inst(trs(x, y, z, s * 0.07, s * 3.2, s * 0.07), col, 0.8, glow: g))
            }
            i += 1
        }
    }

    func appendWireCity(_ glow: inout [GPUInstance], _ cubes: inout [GPUInstance], time t: Float,
                        accent: SIMD3<Float>, accent2: SIMD3<Float>) {
        /* Cité en fil de fer, défilement très rapide, derrière / sous la salle. */
        let scroll = t * 42
        var i = 0
        while i < 64 {
            let lane: Float = (i % 2 == 0) ? -28 : 28
            let z = fwrap(Float(i) * 7.0 - scroll, 180) - 90
            let h = 6 + Float((i * 13) % 17)
            let w: Float = 1.4 + Float(i % 3) * 0.4
            let col = (i % 3 == 0) ? accent : accent2
            /* Quatre arêtes verticales + couronne : look fil de fer (boîtes minces). */
            let hw = w * 0.5
            for (dx, dz) in [(-hw, -hw), (hw, -hw), (-hw, hw), (hw, hw)] as [(Float, Float)] {
                glow.append(inst(trs(lane + dx, h * 0.5, z + dz, 0.07, h, 0.07), col, 0.7, glow: 0.8))
            }
            glow.append(inst(trs(lane, h, z, w, 0.07, w), col, 0.6, glow: 0.7))
            if i % 5 == 0 {
                /* Panneau holo */
                glow.append(inst(trs(lane + w, h * 0.6, z, 0.08, 1.2, 1.8), accent2, 0.5, glow: 1.0))
            }
            i += 1
        }
        /* Voitures volantes + traînées */
        i = 0
        while i < 18 {
            let z = fwrap(Float(i) * 11 - t * 70, 160) - 80
            let x: Float = (i % 2 == 0) ? -22 : 22
            let y: Float = 5 + Float(i % 4)
            glow.append(inst(trs(x, y, z, 1.2, 0.25, 0.4), accent, 1, glow: 1.2))
            glow.append(inst(trs(x, y, z + 1.4, 0.15, 0.15, 2.4), accent, 0.4, glow: 0.8))
            i += 1
        }
        _ = cubes
    }

    func arenaPalette(_ kit: Int) -> (SIMD3<Float>, SIMD3<Float>, SIMD3<Float>) {
        /* (sol, murs, accent local). La teinte reste celle du kit ; un JPEG CC0 peut la moduler. */
        switch kit {
        case 0: return (SIMD3<Float>(0.15, 0.15, 0.18), SIMD3<Float>(0.3, 0.32, 0.4), SIMD3<Float>(0.9, 0.4, 0.2)) /* rooftop */
        case 1: return (SIMD3<Float>(0.45, 0.32, 0.18), SIMD3<Float>(0.55, 0.38, 0.22), SIMD3<Float>(0.8, 0.4, 0.15)) /* adobe */
        case 8: return (SIMD3<Float>(0.72, 0.68, 0.55), SIMD3<Float>(0.8, 0.75, 0.6), SIMD3<Float>(0.4, 0.7, 0.5)) /* limestone */
        case 13: return (SIMD3<Float>(0.35, 0.38, 0.4), SIMD3<Float>(0.45, 0.5, 0.52), SIMD3<Float>(0.8, 0.2, 0.2)) /* soviet */
        case 18: return (SIMD3<Float>(0.45, 0.28, 0.14), SIMD3<Float>(0.35, 0.12, 0.12), SIMD3<Float>(0.9, 0.85, 0.75)) /* hockey QC */
        case 19: return (SIMD3<Float>(0.35, 0.22, 0.12), SIMD3<Float>(0.28, 0.2, 0.14), SIMD3<Float>(0.4, 0.55, 0.3)) /* timber */
        default:
            let r = Float((kit * 37) % 10) / 10
            return (SIMD3(0.25 + r * 0.2, 0.22, 0.2), SIMD3(0.3, 0.28 + r * 0.15, 0.3), SIMD3<Float>(0.6, 0.5, 0.4))
        }
    }

    func arenaBrowseCursor(_ game: UnsafeMutablePointer<PgGame>, _ bv: PgView) -> Int? {
        if bv.phase == PG_PHASE_ARENA { return Int(pg_arena_cursor(game)) }
        if bv.phase == PG_PHASE_TITLE && pg_menu_page(game) == Int32(PG_PAGE_ARENA) {
            return Int(pg_arena_cursor(game))
        }
        return nil
    }

    /// Curseur 0 = auto → salle de l'adversaire si connue, sinon nil (pas de salle).
    func arenaId(forCursor cur: Int, game: UnsafeMutablePointer<PgGame>) -> Int? {
        if cur <= 0 {
            let resolved = Int(pg_arena_current(game))
            return (resolved >= 0 && resolved < Int(PG_ARENA_COUNT)) ? resolved : nil
        }
        let i = cur - 1
        return (i >= 0 && i < Int(PG_ARENA_COUNT)) ? i : nil
    }

    func tickArenaSlide(cursor cur: Int, time t: Float) {
        if cur != arenaSlideTo {
            arenaSlideFrom = arenaSlideTo
            arenaSlideTo = cur
            arenaSlide = 0
            var d = Float(cur - arenaSlideFrom)
            if abs(Int(d)) > 13 { d = -d } /* wrap : prendre le plus court */
            arenaSlideDir = d >= 0 ? 1 : -1
        }
        if t < arenaSlideClock - 0.1 { arenaSlideClock = t }
        let dt = min(0.05, max(0, t - arenaSlideClock))
        arenaSlideClock = t
        if arenaSlide < 1 { arenaSlide = min(1, arenaSlide + dt / 0.28) }
    }

    func shiftInstances(_ arr: inout [GPUInstance], from: Int, ox: Float, alpha: Float) {
        if from >= arr.count { return }
        for i in from..<arr.count {
            arr[i].model.columns.3.x += ox
            arr[i].color.w *= alpha
        }
    }

    func appendArena(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance], _ trans: inout [GPUInstance],
                     game: UnsafeMutablePointer<PgGame>, bv: PgView, time t: Float,
                     accent: SIMD3<Float>, accent2: SIMD3<Float>, arenaOverride: Int? = nil) {
        var ids: [(Int, Float, Float)] = [] /* (arena, ox, alpha) */
        if let cur = arenaBrowseCursor(game, bv) {
            tickArenaSlide(cursor: cur, time: t)
            let ease = arenaSlide * arenaSlide * (3 - 2 * arenaSlide)
            let span: Float = 36
            let oxA = -arenaSlideDir * span * ease
            let oxB = arenaSlideDir * span * (1 - ease)
            if arenaSlide < 0.999, let a = arenaId(forCursor: arenaSlideFrom, game: game) {
                ids.append((a, oxA, max(0, 1 - ease)))
            }
            if let b = arenaId(forCursor: arenaSlideTo, game: game) {
                ids.append((b, oxB, 0.35 + 0.65 * ease))
            }
        } else if let over = arenaOverride {
            ids.append((over, 0, 1))
        } else {
            ids.append((Int(pg_arena_current(game)), 0, 1))
        }
        for (ai, ox, alpha) in ids {
            appendArenaRoom(&cubes, &glow, &trans, game: game, bv: bv, time: t,
                            accent: accent, accent2: accent2, ai: ai, ox: ox, alpha: alpha)
        }
    }

    func appendArenaRoom(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance], _ trans: inout [GPUInstance],
                         game: UnsafeMutablePointer<PgGame>, bv: PgView, time t: Float,
                         accent: SIMD3<Float>, accent2: SIMD3<Float>, ai: Int, ox: Float, alpha: Float) {
        let c0 = cubes.count, g0 = glow.count, t0 = trans.count
        let kit = Int(pg_arena_kit(Int32(ai)))
        let (floor, wall, acc) = arenaPalette(kit)
        let seed = pg_arena_seed(Int32(ai))
        /* Salle flottante : mur gauche plein, droite ouverte sur le vide. */
        let hardHall = GfxProfile.current.level == Int(PG_GFX_HARD)
        let L: Float = 32, H: Float = hardHall ? 20 : 14, D: Float = 36
        let wallX = hardHall ? hardStandWallX() : pg_stand_wall_x()
        cubes.append(inst(trs(0, -0.4, 0, L, 0.3, D), floor, 1, glow: 0.05, role: 1, env: 0.06))
        var floorX: Float = 0, floorW: Float = 0
        if hardHall {
            let outer = wallX - PG_STAND_WALL_T * 0.5 - 0.20
            let join = -PG_STAND_HALL_HALF_X
            floorX = (join + outer) * 0.5
            floorW = join - outer
        } else {
            pg_stand_floor_extra(&floorX, &floorW)
        }
        if floorW > 0.2 {
            cubes.append(inst(trs(floorX, -0.4, 0, floorW, 0.3, D), floor, 1, glow: 0.05, role: 1, env: 0.06))
        }
        /* Mur du fond des gradins : la baie s'ouvre vers la gauche pour loger
           18 rangs (giron 0,80 m) qui montent en s'éloignant du terrain. */
        cubes.append(inst(trs(wallX, H * 0.4, 0, PG_STAND_WALL_T, H, D * 0.92), wall, 1, glow: 0.05))
        let builtinCrowd = !sectionsReplace.contains("crowd")
        let nBox = Int(pg_stand_box_count())
        var bi = 0
        while bi < nBox {
            var b = PgStandBox()
            if pg_stand_box(Int32(bi), &b) != 0 {
                var col = wall * 0.88
                var g: Float = 0
                switch Int(b.kind) {
                case Int(PG_STAND_BOX_AISLE): col = wall * 0.62
                case Int(PG_STAND_BOX_RISER): col = wall * 0.42
                case Int(PG_STAND_BOX_NOSING): col = simd_min(wall * 1.22 + SIMD3<Float>(repeating: 0.04), SIMD3<Float>(repeating: 1))
                case Int(PG_STAND_BOX_SHADOW): col = wall * 0.25
                case Int(PG_STAND_BOX_LIGHT): col = SIMD3<Float>(1, 0.93, 0.78); g = 0.9
                case Int(PG_STAND_BOX_RAIL): col = SIMD3<Float>(0.72, 0.76, 0.80)
                case Int(PG_STAND_BOX_CONCOURSE): col = wall * 0.78
                case Int(PG_STAND_BOX_PARAPET): col = wall * 0.50
                case Int(PG_STAND_BOX_BAND):
                    col = (b.section % 2 == 0) ? acc : accent
                    g = 0.18
                default: break
                }
                cubes.append(inst(trs(b.x, b.y, b.z, b.sx, b.sy, b.sz), col, 1, glow: g))
            }
            bi += 1
        }
        if hardHall {
            appendHardStandRows(&cubes, wall: wall)
        }
        if builtinCrowd {
            let ns = Int(pg_stand_seat_count())
            let stride = max(1, ns / 280)
            var si = 0
            while si < ns {
                var s = PgStandSeat()
                if pg_stand_seat(Int32(si), &s) != 0 {
                    let up = max(0, sin(t * 1.3 + s.foot_z)) * 0.02
                    cubes.append(inst(trs(s.foot_x, s.foot_y + 0.80 + up, s.foot_z, 0.28, 1.60, 0.22), acc, 1, glow: 0.05))
                }
                si += stride
            }
        }
        /* Toit seulement au-dessus des gradins. Le bord côté terrain reste
           à gauche de la promenade (x ≈ -12,5) : la table (|x| < 6) n'est pas couverte,
           y compris pour la vue du dessus (œil en y ≈ 31). */
        var roofX: Float = 0, roofW: Float = 0, roofD: Float = 0
        if hardHall {
            let right = PG_STAND_FRONT + 0.40
            let left = hardStandInnerX()
            roofX = (left + right) * 0.5
            roofW = right - left
            roofD = hardStandSpan() + 1.4
        } else {
            pg_stand_roof(&roofX, &roofW, &roofD)
        }
        cubes.append(inst(trs(roofX, H, 0, roofW, 0.2, roofD), wall * 0.7, 1, role: 2, env: 0.20))
        cubes.append(inst(trs(pg_stand_front_nosing() + 0.40, H - 0.22, 0, 0.16, 0.46, roofD), wall * 0.55, 1))
        let hx = bv.court_wid * 0.5 + 1.2, hz = bv.court_len * 0.5 + 1.2
        for (x, z) in [(-hx, -hz), (hx, -hz), (-hx, hz), (hx, hz)] as [(Float, Float)] {
            cubes.append(inst(trs(x, 0.5, z, 0.12, 1.0, 0.12), acc, 1, glow: 0.3, role: 2, env: 0.32))
        }
        /* Chaise d'arbitre (côté filet) + tableau */
        cubes.append(inst(trs(hx + 1.4, 1.4, 0, 0.7, 2.8, 0.7), wall * 0.6, 1, role: 2, env: 0.16))
        glow.append(inst(trs(0, bv.court_ht + 1.6, 0, 3.2, 1.0, 0.12), acc, 0.7, glow: 0.8))
        /* Chatoiement du portail sur le bord droit ouvert */
        let pulse = 0.5 + 0.5 * sin(t * 2)
        trans.append(inst(trs(L * 0.45, H * 0.45, 0, 0.2, H * 0.9, D * 0.85),
                          accent * pulse + accent2 * (1 - pulse), 0.22, glow: 0.9, role: 3, env: 0.55))
        /* Sol un peu usé : taches procédurales */
        for k in 0..<6 {
            let fx = Float((Int(seed) &+ k * 19) % 17) - 8
            let fz = Float((Int(seed) &+ k * 31) % 23) - 11
            cubes.append(inst(trs(fx, -0.22, fz, 1.4, 0.06, 1.1), floor * 0.6, 1))
        }
        _ = game
        /* Décors propres à la région, bien visibles en arrière-plan. */
        if !sectionsReplace.contains("scenery") {
            let scn = regionScenery(ai, time: t)
            cubes.append(contentsOf: scn.c)
            glow.append(contentsOf: scn.g)
            trans.append(contentsOf: scn.t)
        }
        shiftInstances(&cubes, from: c0, ox: ox, alpha: alpha)
        shiftInstances(&glow, from: g0, ox: ox, alpha: alpha)
        shiftInstances(&trans, from: t0, ox: ox, alpha: alpha)
    }

    /// Hard as Fuck : 48 rangs. Les gradins du cœur s'arrêtent à 24.
    private func hardStandInnerX() -> Float {
        PG_STAND_FRONT - Float(KrackheadCrowdCeiling.rows) * PG_STAND_ROW_DEPTH - PG_STAND_REAR_GAP
    }

    private func hardStandWallX() -> Float {
        hardStandInnerX() - PG_STAND_WALL_T * 0.5
    }

    private func hardStandSpan() -> Float {
        let secN = [11, 11, 11, 10]
        var span: Float = 0
        for n in secN { span += Float(n) * PG_STAND_SEAT_PITCH + 2 * PG_STAND_SEC_PAD }
        span += Float(secN.count - 1) * PG_STAND_AISLE_W
        return span
    }

    private func appendHardStandRows(_ cubes: inout [GPUInstance], wall: SIMD3<Float>) {
        let rise = pg_stand_riser()
        let segs = hardStandSegs()
        var row = Int(PG_STAND_ROWS)
        while row < KrackheadCrowdCeiling.rows {
            let nose = PG_STAND_FRONT - Float(row) * PG_STAND_ROW_DEPTH
            let back = nose - PG_STAND_ROW_DEPTH
            let top = PG_STAND_FLOOR_TOP + Float(row) * rise
            let bot = top - rise
            let sy = top - bot
            let cy = (top + bot) * 0.5
            for seg in segs {
                let col = seg.aisle ? wall * 0.62 : wall * 0.88
                cubes.append(inst(trs((nose + back) * 0.5, cy, (seg.z0 + seg.z1) * 0.5,
                                      PG_STAND_ROW_DEPTH, sy, seg.z1 - seg.z0), col, 1))
                cubes.append(inst(trs(nose + 0.015, cy, (seg.z0 + seg.z1) * 0.5,
                                      0.03, sy, seg.z1 - seg.z0), wall * 0.42, 1))
            }
            row += 1
        }
        let depth = Float(KrackheadCrowdCeiling.rows) * PG_STAND_ROW_DEPTH
        let xmid = PG_STAND_FRONT - depth * 0.5
        let z0 = -hardStandSpan() * 0.5
        let z1 = hardStandSpan() * 0.5
        let parapetH = PG_STAND_FLOOR_TOP + Float(KrackheadCrowdCeiling.rows) * rise + 0.4
        cubes.append(inst(trs(xmid, parapetH * 0.5, z0, depth, parapetH, 0.10), wall * 0.50, 1))
        cubes.append(inst(trs(xmid, parapetH * 0.5, z1, depth, parapetH, 0.10), wall * 0.50, 1))
    }

    private func hardStandSegs() -> [(z0: Float, z1: Float, aisle: Bool)] {
        let secN = [11, 11, 11, 10]
        var span: Float = 0
        for n in secN { span += Float(n) * PG_STAND_SEAT_PITCH + 2 * PG_STAND_SEC_PAD }
        span += Float(secN.count - 1) * PG_STAND_AISLE_W
        var zpos = -span * 0.5
        var out: [(z0: Float, z1: Float, aisle: Bool)] = []
        for (sec, n) in secN.enumerated() {
            let len = Float(n) * PG_STAND_SEAT_PITCH + 2 * PG_STAND_SEC_PAD
            out.append((zpos, zpos + len, false))
            zpos += len
            if sec < secN.count - 1 {
                out.append((zpos, zpos + PG_STAND_AISLE_W, true))
                zpos += PG_STAND_AISLE_W
            }
        }
        return out
    }

    func appendCameos(_ cubes: inout [GPUInstance], _ glow: inout [GPUInstance], _ sph: inout [GPUInstance],
                      game: UnsafeMutablePointer<PgGame>, bv: PgView, time t: Float,
                      detailed: Bool = false, cast: inout [GPUInstance],
                      forceOzzy: Bool = false, onlyOzzy: Bool = false, tossU: Float? = nil) {
        let y: Float = 1.2
        let z: Float = 0
        /* Hogan holographique, à gauche près du filet. */
        if !onlyOzzy && pg_opt_get(game, Int32(PG_OPT_CAMEO_HOGAN)) != 0 {
            let x: Float = -bv.court_wid * 0.5 - 2.2
            let bob = sin(t * 1.5) * 0.05
            glow.append(inst(trs(x, y + 0.7 + bob, z, 0.7, 0.9, 0.35), SIMD3<Float>(0.95, 0.8, 0.15), 0.45, glow: 0.8)) /* torse */
            glow.append(inst(trs(x, y + 1.35 + bob, z, 0.35, 0.35, 0.35), SIMD3<Float>(0.9, 0.7, 0.4), 0.45, glow: 0.7))
            glow.append(inst(trs(x, y + 1.5 + bob, z, 0.4, 0.08, 0.4), SIMD3<Float>(0.85, 0.1, 0.1), 0.5, glow: 0.9)) /* bandana */
        }
        let servingNow = bv.phase == PG_PHASE_PLAY && bv.serve_ms > 0
        if forceOzzy || servingNow || pg_opt_get(game, Int32(PG_OPT_CAMEO_OZZY)) != 0 {
            let x: Float = bv.court_wid * 0.5 + 2.0
            Nibbles3D.shared.registerOzzy(worldPos: SIMD3<Float>(x, y, z))
            let tossing = tossU != nil || servingNow
            let u = tossU ?? (tossing ? 1 - Float(bv.serve_ms) / Float(max(Int(PG_SERVE_HOLD_MS), 1)) : 0)
            if detailed {
                /* Veste cuir PBR + cheveux 3D + pipe sur le bloc. Nez local +Z vers la table (−X). */
                let body = CharacterDetail.place(CharacterDetail.ozzy(time: t, tossing: tossing, tossU: u),
                                                 at: SIMD3<Float>(x, y, z), yaw: -.pi / 2)
                emitCast(body, into: &cast)
            } else {
                cubes.append(inst(trs(x, y + 0.7, z, 0.6, 0.85, 0.3), SIMD3<Float>(0.08, 0.08, 0.1), 1))
                cubes.append(inst(trs(x, y + 1.4, z, 0.32, 0.35, 0.32), SIMD3<Float>(0.25, 0.2, 0.18), 1))
                /* Pipe simple en mode non détaillé (vers -X). */
                cubes.append(inst(trs(x - 0.25, y + 1.31, z - 0.05, 0.18, 0.03, 0.03), SIMD3<Float>(0.10, 0.07, 0.05), 1))
                cubes.append(inst(trs(x - 0.35, y + 1.34, z - 0.05, 0.07, 0.09, 0.07), SIMD3<Float>(0.28, 0.13, 0.06), 1))
                glow.append(inst(trs(x - 0.35, y + 1.39, z - 0.05, 0.045, 0.02, 0.045), SIMD3<Float>(0.95, 0.35, 0.05), 0.9, glow: 0.9))
                let raise = tossing ? min(1, u / 0.38) : 0
                let shoulder = SIMD3<Float>(x - 0.32, y + 1.05, z)
                let dir = simd_normalize(SIMD3<Float>(-0.2 - 0.45 * raise, -0.62 + 1.45 * raise, 0.06))
                for s in 0..<4 {
                    let p = shoulder + dir * (0.1 + Float(s) * 0.15)
                    cubes.append(inst(trs(p.x, p.y, p.z, 0.08, 0.15, 0.08), SIMD3<Float>(0.22, 0.17, 0.15), 1))
                }
            }
            glow.append(inst(trs(x - 0.18, y + 1.44, z, 0.06, 0.06, 0.24), SIMD3<Float>(0.3, 0.15, 0.05), 0.6, glow: 0.4)) /* lunettes */
            glow.append(inst(trs(x - 0.18, y + 0.95, z, 0.04, 0.28, 0.08), SIMD3<Float>(0.8, 0.8, 0.85), 0.9, glow: 0.6))
            /* Boucane qui sort du fourneau de la pipe (-X). */
            if tossing || pg_opt_get(game, Int32(PG_OPT_OZZY_SMOKE)) != 0 {
                for k in 0..<6 {
                    let phase = (t * 0.85 + Float(k) * 0.167).truncatingRemainder(dividingBy: 1)
                    let sx = x - 0.35 - phase * 0.22 + sin(t * 2.1 + Float(k)) * 0.06
                    let sy = y + 1.42 + phase * 0.85
                    let sz = z - 0.05 + cos(t * 1.7 + Float(k)) * 0.06
                    let r = 0.07 + phase * 0.15
                    sph.append(inst(trs(sx, sy, sz, r, r, r), SIMD3<Float>(0.78, 0.80, 0.84), (1 - phase) * 0.38, glow: 0.15))
                }
            }
            if tossing {
                /* Phase 1 (u: 0.10 -> 0.52) : Ozzy lance la balle de sa main jusqu'au centre du terrain. */
                let raise = min(1, u / 0.28)
                let shoulder = SIMD3<Float>(x - 0.32, y + 1.05, z)
                let dir = simd_normalize(SIMD3<Float>(-0.2 - 0.45 * raise, -0.62 + 1.45 * raise, 0.06))
                let flight = min(1, max(0, (u - 0.12) / 0.40))
                let hand = shoulder + dir * 0.72
                let target = SIMD3<Float>(0, bv.ball.1, 0)
                if flight < 1 {
                    let bp = hand + (target - hand) * flight + SIMD3<Float>(0, sin(flight * .pi) * 1.35, 0)
                    sph.append(inst(trs(bp.x, bp.y, bp.z, 0.16, 0.16, 0.16), SIMD3<Float>(0.85, 0.75, 0.58), 1, glow: 0.0))
                }
                /* Phase 2 (u: 0.40 -> 1.0) : un ventilateur 3D descend du haut de l'arène et souffle la balle vers le receveur. */
                if u >= 0.40 {
                    let dropU = min(1, max(0, (u - 0.40) / 0.28))
                    let ease = 1 - (1 - dropU) * (1 - dropU)
                    let zDir: Float = bv.serve_toward == Int32(PG_SIDE_LEFT) ? -1 : 1
                    let fanY = 9.0 + (bv.ball.1 + 0.38 - 9.0) * ease
                    let fanZ = -zDir * 0.85
                    /* Tige télescopique depuis le plafond jusqu'au ventilateur. */
                    let rodH = max(0.2, 9.6 - fanY)
                    cubes.append(inst(trs(0, fanY + rodH * 0.5, fanZ, 0.10, rodH, 0.10), SIMD3<Float>(0.24, 0.26, 0.30), 1))
                    /* Bloc moteur + anneau protecteur. */
                    cubes.append(inst(trs(0, fanY, fanZ - zDir * 0.16, 0.28, 0.28, 0.34), SIMD3<Float>(0.18, 0.20, 0.24), 1))
                    cubes.append(inst(trs(0, fanY, fanZ + zDir * 0.04, 0.74, 0.74, 0.12), SIMD3<Float>(0.36, 0.39, 0.44), 0.88))
                    /* Pales qui accélèrent jusqu'à la poussée finale. */
                    let blowU = min(1, max(0, (u - 0.65) / 0.35))
                    let spinAngle = t * (8.0 + 28.0 * blowU)
                    for b in 0..<2 {
                        let a = spinAngle + Float(b) * (.pi * 0.5)
                        let ca = cos(a), sa = sin(a)
                        let m = float4x4(
                            SIMD4<Float>(0.62 * ca, 0.62 * sa, 0, 0),
                            SIMD4<Float>(-0.11 * sa, 0.11 * ca, 0, 0),
                            SIMD4<Float>(0, 0, 0.03, 0),
                            SIMD4<Float>(0, fanY, fanZ + zDir * 0.06, 1)
                        )
                        cubes.append(inst(m, SIMD3<Float>(0.85, 0.52, 0.14), 1))
                    }
                    /* Souffle d'air vers le receveur au rythme du service. */
                    if blowU > 0.05 {
                        for w in 0..<6 {
                            let wp = (u * 5.0 + Float(w) * 0.167).truncatingRemainder(dividingBy: 1)
                            let wx = sin(Float(w) * 2.1 + t * 9) * 0.18
                            let wy = fanY - 0.12 + cos(Float(w) * 1.7) * 0.12
                            let wz = fanZ + zDir * (0.25 + wp * 2.4)
                            glow.append(inst(trs(wx, wy, wz, 0.06, 0.06, 0.38), SIMD3<Float>(0.72, 0.90, 1.0), (1 - wp) * 0.55 * blowU, glow: 0.4))
                        }
                    }
                }
            }
        }
        /* 4 figurants originaux, autour de l'arène. */
        if !onlyOzzy && pg_opt_get(game, Int32(PG_OPT_CAMEO_DJ)) != 0 {
            let x: Float = -8, zz: Float = 8
            cubes.append(inst(trs(x, 1.3, zz, 0.7, 1.1, 0.5), SIMD3<Float>(0.2, 0.2, 0.25), 1, glow: 0.3))
            glow.append(inst(trs(x, 0.7, zz + 0.5, 1.2, 0.2, 0.5), SIMD3<Float>(1, 0.2, 0.8), 0.8, glow: 1))
        }
        if !onlyOzzy && pg_opt_get(game, Int32(PG_OPT_CAMEO_ALIEN)) != 0 {
            let x: Float = 8, zz: Float = 8
            sph.append(inst(trs(x, 2.0, zz, 0.7, 0.7, 0.7), SIMD3<Float>(0.3, 1, 0.5), 1, glow: 0.6))
            glow.append(inst(trs(x, 2.5, zz, 0.08, 0.5, 0.08), SIMD3<Float>(0.9, 0.9, 0.2), 0.9, glow: 1))
        }
        if !onlyOzzy && pg_opt_get(game, Int32(PG_OPT_CAMEO_SAMURAI)) != 0 {
            let x: Float = -8, zz: Float = -8
            cubes.append(inst(trs(x, 1.3, zz, 0.55, 1.2, 0.35), SIMD3<Float>(0.15, 0.18, 0.3), 1, glow: 0.2))
            glow.append(inst(trs(x + 0.6, 1.3, zz, 0.08, 0.08, 1.4), SIMD3<Float>(0.7, 0.85, 1), 0.8, glow: 0.7))
        }
        if !onlyOzzy && pg_opt_get(game, Int32(PG_OPT_CAMEO_LUCHADOR)) != 0 {
            let x: Float = 8, zz: Float = -8
            cubes.append(inst(trs(x, 1.2, zz, 0.7, 1.0, 0.4), SIMD3<Float>(0.9, 0.15, 0.2), 1, glow: 0.3))
            glow.append(inst(trs(x, 1.8, zz, 0.4, 0.35, 0.35), SIMD3<Float>(0.95, 0.9, 0.2), 0.9, glow: 0.6))
        }
        _ = bv
    }

    func appendCharFigure(_ glow: inout [GPUInstance], _ cubes: inout [GPUInstance],
                          id: Int, at o: SIMD3<Float>, scale: Float, yaw: Float, time t: Float, hit: Float,
                          detailed: Bool = false, cast: inout [GPUInstance], faceYaw: Float? = nil, moveX: Float = 0) {
        guard let c = pg_char_get(Int32(id)) else { return }
        let neon = rgbHex(UInt32(c.pointee.neon))
        let acc = rgbHex(UInt32(c.pointee.accent))
        let h = c.pointee.body.height * 2.2 * scale
        let gait = String(cString: c.pointee.gait)
        let walk = (gait.contains("bouncy") || gait.contains("springy")) ? abs(sin(t * 6)) * 0.08
            : (gait.contains("march") ? abs(sin(t * 3)) * 0.05 : sin(t * 4) * 0.03)
        let smash = hit > 0 ? hit * 0.4 : 0
        let y = o.y + walk + smash
        if detailed {
            /* Tranche = identifiant. Nez vers le centre en jeu, rotation libre à la sélection (z ≈ 0). */
            let spin: Float = faceYaw ?? (o.z > 0.5 ? .pi : (o.z < -0.5 ? 0 : yaw))
            emitCast(CharacterDetail.place(CharacterDetail.figure(id: id, time: t, scale: scale, bob: walk + smash, hit: hit, moveX: moveX),
                                           at: o, yaw: spin), into: &cast)
        } else {
        /* Corps fil de fer : boîtes minces bicolores (look des aperçus). */
        glow.append(inst(trs(o.x, y + h * 0.55, o.z, 0.45 * scale, 0.55 * h, 0.22 * scale), neon, 0.9, glow: 0.7))
        glow.append(inst(trs(o.x, y + h * 0.95, o.z, 0.28 * scale, 0.28 * scale, 0.28 * scale), acc, 0.9, glow: 0.8))
        /* Bras et jambes, un peu animés */
        let swing = sin(t * 5 + yaw) * 0.25 * scale + smash
        glow.append(inst(trs(o.x - 0.4 * scale, y + h * 0.55, o.z + swing, 0.08 * scale, 0.45 * h, 0.08 * scale), neon, 0.85, glow: 0.6))
        glow.append(inst(trs(o.x + 0.4 * scale, y + h * 0.55, o.z - swing, 0.08 * scale, 0.45 * h, 0.08 * scale), acc, 0.85, glow: 0.6))
        glow.append(inst(trs(o.x - 0.15 * scale, y + h * 0.2, o.z, 0.1 * scale, 0.4 * h, 0.1 * scale), neon, 0.85, glow: 0.5))
        glow.append(inst(trs(o.x + 0.15 * scale, y + h * 0.2, o.z, 0.1 * scale, 0.4 * h, 0.1 * scale), acc, 0.85, glow: 0.5))
        /* Teint varié au sein d'une même région (palette de 8 tons, choisi par identifiant),
           et une bande aux couleurs de la région sur le torse. Aucune caricature. */
        let skinTones: [V3] = [V3(0.98, 0.84, 0.72), V3(0.93, 0.76, 0.6), V3(0.85, 0.66, 0.48), V3(0.74, 0.54, 0.38),
                               V3(0.62, 0.43, 0.3), V3(0.5, 0.34, 0.24), V3(0.38, 0.25, 0.18), V3(0.88, 0.7, 0.55)]
        let skin = skinTones[(id * 3 + (id / 8)) % skinTones.count]
        let face: Float = o.z > 0 ? -1 : 1
        glow.append(inst(trs(o.x, y + h * 0.93, o.z + face * 0.16 * scale, 0.2 * scale, 0.2 * scale, 0.05 * scale), skin, 1, glow: 0.35))
        glow.append(inst(trs(o.x - 0.4 * scale, y + h * 0.3, o.z + swing, 0.11 * scale, 0.11 * scale, 0.11 * scale), skin, 1, glow: 0.3))
        glow.append(inst(trs(o.x + 0.4 * scale, y + h * 0.3, o.z - swing, 0.11 * scale, 0.11 * scale, 0.11 * scale), skin, 1, glow: 0.3))
        let code = String(cString: c.pointee.flag)
        let region = String(cString: c.pointee.region)
        var trimA = SIMD3<Float>(0.9, 0.9, 0.9), trimB = SIMD3<Float>(0.5, 0.5, 0.5)
        switch code {
        case "US": trimA = V3(0.1, 0.25, 0.65); trimB = V3(0.85, 0.15, 0.2)
        case "MX": trimA = V3(0.0, 0.55, 0.28); trimB = V3(0.85, 0.15, 0.2)
        case "RU": trimA = V3(0.15, 0.3, 0.75); trimB = V3(0.85, 0.15, 0.2)
        default:
            if region.contains("Qu") { trimA = V3(0.1, 0.3, 0.75); trimB = V3(0.97, 0.97, 0.97) }
            else { trimA = V3(0.85, 0.15, 0.2); trimB = V3(0.97, 0.97, 0.97) }
        }
        glow.append(inst(trs(o.x, y + h * 0.5, o.z + face * 0.12 * scale, 0.47 * scale, 0.07 * h, 0.04 * scale), trimA, 0.95, glow: 0.6))
        glow.append(inst(trs(o.x, y + h * 0.43, o.z + face * 0.12 * scale, 0.47 * scale, 0.03 * h, 0.04 * scale), trimB, 0.95, glow: 0.6))
        if c.pointee.body.bulk > 1.2 {
            let j = sin(t * 10) * 0.04 * scale
            glow.append(inst(trs(o.x, y + h * 0.48 + j, o.z + 0.12 * scale, 0.35 * scale, 0.2 * scale, 0.12 * scale), neon, 0.7, glow: 0.4))
        }
        let hair = String(cString: c.pointee.hair)
        if hair == "long" || hair == "ponytail" || hair == "bun" {
            for k in 0..<3 {
                let w = sin(t * 8 + Float(k)) * 0.1 * scale
                glow.append(inst(trs(o.x + w, y + h * 0.85 - Float(k) * 0.12 * scale, o.z - 0.18 * scale,
                                     0.07 * scale, 0.14 * scale, 0.07 * scale), acc, 0.85, glow: 0.6))
            }
        }
        }
        /* Accessoires : chapeau et écharpe restent lisibles par-dessus la planche texturée. */
        let hat = String(cString: c.pointee.hat)
        if hat != "none" {
            glow.append(inst(trs(o.x, y + h * 1.12, o.z, 0.36 * scale, 0.08 * scale, 0.36 * scale), acc, 0.95, glow: 0.9))
        }
        if c.pointee.scarf != 0 {
            /* Chaîne de scarf (verlet visuel : ondulation). */
            for k in 0..<4 {
                let w = sin(t * 7 + Float(k)) * 0.08 * scale
                glow.append(inst(trs(o.x + w, y + h * 0.7 - Float(k) * 0.12 * scale, o.z + 0.15 * scale,
                                     0.12 * scale, 0.1 * scale, 0.05 * scale), acc, 0.8, glow: 0.5))
            }
        }
        _ = cubes
    }

    func appendCharacters(_ glow: inout [GPUInstance], _ cubes: inout [GPUInstance],
                          game: UnsafeMutablePointer<PgGame>, bv: PgView, time t: Float,
                          eyeZ: Float = 0, detailed: Bool = false, cast: inout [GPUInstance]) {
        if bv.phase == PG_PHASE_SELECT {
            let cur = Int(pg_char_cursor(game))
            let id = min(max(cur, 0), 29)
            appendCharFigure(&glow, &cubes, id: id, at: SIMD3<Float>(6.5, 0.2, 0), scale: 1.4,
                             yaw: t * 0.8 + (pg_char_get(Int32(id))?.pointee.view_yaw ?? 0),
                             time: t, hit: 0, detailed: detailed, cast: &cast)
            return
        }
        if bv.phase == PG_PHASE_PLAY || bv.phase == PG_PHASE_PAUSE || bv.phase == PG_PHASE_OVER
            || bv.phase == PG_PHASE_TRANSIT || bv.phase == PG_PHASE_BRIEFING || bv.phase == PG_PHASE_ARENA {
            let idL = Int(pg_char_id(game, Int32(PG_SIDE_LEFT)))
            let idR = Int(pg_char_id(game, Int32(PG_SIDE_RIGHT)))
            let zL = bv.court_len * 0.5 + 1.6
            let zR = -bv.court_len * 0.5 - 1.6
            var atL = SIMD3(bv.paddle_l.0, 0.15, zL)
            var atR = SIMD3(bv.paddle_r.0, 0.15, zR)
            /* Replay : chaque avatar reste derrière SA raquette (le z du snapshot),
               pour que l'adversaire ne disparaisse pas au bout opposé. */
            if pg_replay_active(game) != 0 {
                let behind: Float = 1.8
                /* Décalé vers les gradins : dans l'axe de la raquette, l'avatar
                 * masque le cordage quand l'orbite passe derrière la ligne de fond. */
                let clear: Float = 2.8
                let sL: Float = bv.paddle_l.2 >= 0 ? 1 : -1
                let sR: Float = bv.paddle_r.2 >= 0 ? 1 : -1
                atL = SIMD3(bv.paddle_l.0 - clear, 0.15, bv.paddle_l.2 + sL * behind)
                atR = SIMD3(bv.paddle_r.0 - clear, 0.15, bv.paddle_r.2 + sR * behind)
            }
            /* En vue derrière la raquette, on décale légèrement le joueur côté caméra sur le côté de sa raquette
               pour qu'il reste bien visible en 3D sans masquer la balle ni le filet. */
            if pg_replay_active(game) == 0 && pg_opt_get(game, Int32(PG_OPT_CAMERA)) == Int32(PG_CAM_DERRIERE) {
                let sideOffset: Float = 1.25
                if eyeZ > 0 {
                    atL.x += (atL.x >= 0 ? -sideOffset : sideOffset)
                } else {
                    atR.x += (atR.x >= 0 ? -sideOffset : sideOffset)
                }
            }
            let moveL = sin(t * 2.4) * 1.5 + (atL.x * 0.25)
            let moveR = cos(t * 2.4) * 1.5 + (atR.x * 0.25)
            appendCharFigure(&glow, &cubes, id: idL, at: atL, scale: 1.0,
                             yaw: 0, time: t, hit: pg_char_hit(game, Int32(PG_SIDE_LEFT)),
                             detailed: detailed, cast: &cast, moveX: moveL)
            appendCharFigure(&glow, &cubes, id: idR, at: atR, scale: 1.0,
                             yaw: 3.14, time: t, hit: pg_char_hit(game, Int32(PG_SIDE_RIGHT)),
                             detailed: detailed, cast: &cast, moveX: moveR)
        }
    }

    func emitCast(_ parts: [CharacterDetail.Part], into dst: inout [GPUInstance]) {
        for p in parts {
            dst.append(castInst(trs(p.x, p.y, p.z, p.sx, p.sy, p.sz, ry: p.yaw),
                                p.rgb, p.alpha, region: p.region, slice: p.slice, rough: p.rough, glow: p.glow))
        }
    }

    func appendPaddleModels(_ cubes: inout [GPUInstance], game: UnsafeMutablePointer<PgGame>, bv: PgView,
                            colL: SIMD3<Float>, colR: SIMD3<Float>, ps: SIMD3<Float>,
                            padL: SIMD3<Float>, padR: SIMD3<Float>, fx: FeedbackFX) {
        let model = Int(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
        /* Extras par modèle par-dessus la barre de base (déjà dessinée). */
        func extras(_ p: SIMD3<Float>, _ c: SIMD3<Float>) {
            switch model {
            case 0: /* pen-hold : petit manche */
                cubes.append(inst(trs(p.x, p.y - ps.y * 0.7, p.z, 0.12, 0.35, 0.12), c * 0.6, 1, glow: 0.2))
            case 1: /* shakehand */
                cubes.append(inst(trs(p.x, p.y - ps.y * 0.65, p.z, 0.18, 0.45, 0.1), c * 0.7, 1, glow: 0.2))
            case 3: /* lame néon */
                cubes.append(inst(trs(p.x, p.y, p.z, ps.x * 0.3, ps.y * 1.3, 0.08), c, 1, glow: 1.1))
            case 4: /* pic / lourde */
                for k in 0..<5 {
                    let a = Float(k) * 1.256
                    cubes.append(inst(trs(p.x + cos(a) * ps.x * 0.6, p.y + sin(a) * ps.y * 0.5, p.z,
                                          0.1, 0.1, 0.2), c * 0.5, 1, glow: 0.3))
                }
            case 5: /* verre */
                cubes.append(inst(trs(p.x, p.y, p.z, ps.x * 1.05, ps.y * 1.05, ps.z * 1.2),
                                  SIMD3<Float>(0.7, 0.9, 1), 0.35, glow: 0.8))
            default: break /* barre rétro : déjà la forme de base */
            }
        }
        extras(padL, colL)
        extras(padR, colR)
        _ = fx
        _ = bv
    }

    func applyTransitCamera(_ game: UnsafeMutablePointer<PgGame>, phase: Int32,
                            eye: inout [Float], tgt: inout [Float], fov: inout Float) {
        guard phase == PG_PHASE_TRANSIT || phase == PG_PHASE_BRIEFING else { return }
        if phase == PG_PHASE_BRIEFING {
            /* Carte holo : caméra plongeante au-dessus de la cité. */
            eye[0] = 0; eye[1] = 55; eye[2] = 8
            tgt[0] = 0; tgt[1] = 0; tgt[2] = 0
            fov = 42
            return
        }
        let u = min(1, Float(pg_transit_ms(game)) / Float(PG_TRANSIT_DURATION_MS))
        /* Plongée 3–4 s : carte → cité → portail → table. */
        let y = 55 * (1 - u * u) + 6 * u
        let z = 8 * (1 - u) + 16 * u
        eye[0] = 0
        eye[1] = y
        eye[2] = z
        tgt[0] = 0
        tgt[1] = 1.2 * u
        tgt[2] = -2 * u
        fov = 42 + 10 * u
    }
}

// MARK: - Écrans : sélection, arène, briefing, transition

extension MetalRenderer {
    /// Bouton « ‹ Retour » cliquable (id 1003 = Échap).
    func backButton(_ ui: inout [UIVert], x: Float, y: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                    panelFill: SIMD4<Float>) {
        let bw = 150 * u, bh = 38 * u
        let hot = hotRow == 1003
        frame(&ui, x, y, bw, bh, hot ? SIMD4<Float>(accent, 0.35) : panelFill,
              hot ? SIMD4<Float>(accent2, 1) : SIMD4<Float>(accent, 0.7), 1.5 * u)
        textC(&ui, x + bw * 0.5, y + 8 * u, 19 * u, "‹ Retour", hot ? SIMD4<Float>(1, 1, 1, 1) : SIMD4<Float>(0.88, 0.90, 0.96, 1))
        menuRows.append((1003, SIMD4<Float>(x, y, bw, bh)))
    }

    func drawCharacterSelect(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>,
                             W: Float, H: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                             beat: Float, panelFill: SIMD4<Float>, time: Float) {
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let white = SIMD4<Float>(1, 1, 1, 1)
        let dim = SIMD4<Float>(0.7, 0.74, 0.82, 1)
        glowTitle(&ui, W * 0.5, 16 * u, 40 * u, "Sélection du personnage", accent, accent2, beat)
        let pick = Int(pg_char_picking(game))
        textC(&ui, W * 0.5, 60 * u, 18 * u, pick == 0 ? "Joueur 1 — choisissez votre raquette" : "Joueur 2 — à vous", dim)
        let cur = Int(pg_char_cursor(game))
        let cols = 6
        let cw = 200 * u, ch = 118 * u
        let gridW = cw * 6 + 8 * u
        let ox = (W - gridW) * 0.5, oy = 90 * u
        menuRows.removeAll()
        for i in 0..<31 {
            let col = i % cols
            let row = i / cols
            let x = ox + Float(col) * cw
            let y = oy + Float(row) * ch
            let sel = (i == cur)
            let fill = sel ? SIMD4<Float>(accent * 0.35, 0.9) : panelFill
            frame(&ui, x, y, cw - 8 * u, ch - 8 * u, fill, sel ? B4 : SIMD4<Float>(accent, 0.35), sel ? 3 * u : 1 * u)
            if i == 30 {
                textC(&ui, x + (cw - 8 * u) * 0.5, y + 30 * u, 22 * u, "Aléatoire", white, .title)
                textC(&ui, x + (cw - 8 * u) * 0.5, y + 62 * u, 14 * u, "Une surprise du tableau", dim)
            } else if let c = pg_char_get(Int32(i)) {
                let name = String(cString: c.pointee.name)
                let region = String(cString: c.pointee.region)
                let country = String(cString: c.pointee.country)
                let flag = String(cString: c.pointee.flag)
                let move = String(cString: c.pointee.move)
                let caption = "\(name), \(region), \(country)"
                let pc = rgbHex(UInt32(c.pointee.paddle_hex))
                let cardW = cw - 8 * u
                panel(&ui, x + 8 * u, y + 8 * u, 18 * u, 14 * u, SIMD4<Float>(flagColor(flag), 1))
                panel(&ui, x + 30 * u, y + 8 * u, 18 * u, 14 * u, SIMD4<Float>(pc, 1))
                /* Trois lignes qui sortaient de la carte : nom, coup, classement. */
                textFit(&ui, x + 54 * u, y + 6 * u, 13 * u, caption, sel ? white : dim, .body, maxWidth: cardW - 60 * u)
                textFit(&ui, x + 10 * u, y + 28 * u, 12 * u, move.uppercased(), B4, .body, maxWidth: cardW - 18 * u)
                let rk = Int(pg_rank_of_char(game, Int32(i)))
                let el = Int(pg_rank_char_elo(game, Int32(i)))
                textFit(&ui, x + 10 * u, y + 48 * u, 12 * u, "#\(rk)  Elo \(el)  ·  \(pg_rank_char_points(game, Int32(i))) pts", dim, .body, maxWidth: cardW - 18 * u)
                text(&ui, x + 10 * u, y + 68 * u, 11 * u, canonicalFlagLabel(flag), dim)
            }
            menuRows.append((i, SIMD4<Float>(x, y, cw - 8 * u, ch - 8 * u)))
        }
        let vous = "Votre rang mondial : #\(pg_rank_of_player(game))  ·  Elo \(pg_rank_player_elo(game))"
        textC(&ui, W * 0.5, H - 48 * u, 18 * u, vous, A4)
        backButton(&ui, x: 18 * u, y: 14 * u, u: u, accent: accent, accent2: accent2, panelFill: panelFill)
        navHint(&ui, W: W, H: H, u: u, "←→↑↓ Choisir · Entrée Valider · Échap Retour · Souris Survoler/Cliquer")
        _ = time
    }

    func opponentCaption(_ game: UnsafeMutablePointer<PgGame>) -> String {
        let players = pg_opt_get(game, Int32(PG_OPT_PLAYERS))
        let hum = pg_opt_get(game, Int32(PG_OPT_SIDE))
        let oppSide: Int32 = (players == 1 && hum == Int32(PG_SIDE_LEFT)) ? Int32(PG_SIDE_RIGHT)
            : (players == 1 ? Int32(PG_SIDE_LEFT) : Int32(PG_SIDE_RIGHT))
        let id = Int(pg_char_id(game, oppSide))
        guard id >= 0, id < 30, let c = pg_char_get(Int32(id)) else {
            return "Adversaire : à confirmer à l'écran des personnages"
        }
        let name = String(cString: c.pointee.name)
        let region = String(cString: c.pointee.region)
        let country = String(cString: c.pointee.country)
        return "Adversaire : \(name), \(region), \(country)"
    }

    func drawArenaPick(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>,
                       W: Float, H: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                       beat: Float, panelFill: SIMD4<Float>) {
        let B4 = SIMD4<Float>(accent2, 1)
        let white = SIMD4<Float>(1, 1, 1, 1)
        let dim = SIMD4<Float>(0.72, 0.76, 0.84, 1)
        glowTitle(&ui, W * 0.5, 22 * u, 44 * u, "Choisir l'arène", accent, accent2, beat)
        textC(&ui, W * 0.5, 68 * u, 16 * u, "Une salle à la fois  ·  L1 / R1 à la manette", dim)

        let cur = Int(pg_arena_cursor(game))
        /* Même transition que la salle 3D, pour le cartouche du bas. */
        let ease = arenaSlide * arenaSlide * (3 - 2 * arenaSlide)
        let slidePx = arenaSlideDir * (1 - ease) * 80 * u
        let fade = 0.35 + 0.65 * ease

        /* Bandeau bas : arène, adversaire, indicateur n/27. */
        let bw = min(W - 80 * u, 980 * u)
        let bh = 132 * u
        let bx = (W - bw) * 0.5
        let by = H - bh - 60 * u   /* laisse la place à l'aide en bas à droite */
        var fill = panelFill
        fill.w = min(0.92, fill.w + 0.25)
        frame(&ui, bx, by, bw, bh, fill, SIMD4<Float>(accent, 0.9), 2.5 * u)

        func pageLabel(_ cursor: Int) -> (String, String, String) {
            if cursor <= 0 {
                let res = Int(pg_arena_current(game))
                let hint = (res >= 0 && res < Int(PG_ARENA_COUNT))
                    ? ("Salle prévue : " + String(cString: pg_arena_name(Int32(res)))
                       + "  ·  " + String(cString: pg_arena_region(Int32(res))))
                    : "La salle suivra la région de l'adversaire"
                return ("Automatique (région de l'adversaire)", hint, "Auto")
            }
            let a = cursor - 1
            let title = String(cString: pg_arena_name(Int32(a))) + "  ·  " + String(cString: pg_arena_flag(Int32(a)))
            let sub = String(cString: pg_arena_style(Int32(a))) + "  —  " + String(cString: pg_arena_lore(Int32(a)))
            return (title, sub, "\(cursor)/27")
        }
        let (title, sub, page) = pageLabel(cur)
        let pageW = measure(page, 28 * u, .title)
        let slide = max(0, slidePx)
        let titleMax = max(80 * u, bw - 64 * u - pageW - slide)
        textFit(&ui, bx + 28 * u + slidePx, by + 16 * u, 28 * u, title, SIMD4<Float>(white.x, white.y, white.z, fade), .title, maxWidth: titleMax)
        textFit(&ui, bx + 28 * u + slidePx, by + 50 * u, 16 * u, sub, SIMD4<Float>(dim.x, dim.y, dim.z, fade), .body, maxWidth: max(80 * u, bw - 56 * u - slide))
        textFit(&ui, bx + 28 * u, by + 78 * u, 18 * u, opponentCaption(game), B4, .body, maxWidth: bw - 56 * u)
        textR(&ui, bx + bw - 28 * u, by + 16 * u, 28 * u, page, B4, .title)

        /* Boutons page préc. / suiv. (cliquables). */
        menuRows.removeAll()
        let btnW = 200 * u, btnH = 40 * u
        let prevX = bx, prevY = by - btnH - 10 * u
        let nextX = bx + bw - btnW, nextY = prevY
        frame(&ui, prevX, prevY, btnW, btnH, panelFill, SIMD4<Float>(accent, 0.7), 1.5 * u)
        frame(&ui, nextX, nextY, btnW, btnH, panelFill, SIMD4<Float>(accent, 0.7), 1.5 * u)
        textC(&ui, prevX + btnW * 0.5, prevY + 10 * u, 16 * u, "Page préc.", white)
        textC(&ui, nextX + btnW * 0.5, nextY + 10 * u, 16 * u, "Page suiv.", white)
        menuRows.append((1000, SIMD4<Float>(prevX, prevY, btnW, btnH)))
        menuRows.append((1001, SIMD4<Float>(nextX, nextY, btnW, btnH)))
        /* Clic sur le bandeau = confirmer. */
        menuRows.append((1002, SIMD4<Float>(bx, by, bw, bh)))
        backButton(&ui, x: 18 * u, y: 14 * u, u: u, accent: accent, accent2: accent2, panelFill: panelFill)
        _ = white
        navHint(&ui, W: W, H: H, u: u, "←→ Salle · Entrée Choisir · Échap Retour · Souris Cliquer")
    }

    func drawBriefing(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>,
                      W: Float, H: Float, u: Float, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                      beat: Float, panelFill: SIMD4<Float>) {
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let white = SIMD4<Float>(1, 1, 1, 1)
        let dim = SIMD4<Float>(0.75, 0.78, 0.85, 1)
        let page = Int(pg_briefing_page_index(game))
        let title = String(cString: pg_briefing_title(Int32(page)))
        /* Carte holo à gauche, texte à droite. */
        let mx = 40 * u, my = 80 * u, mw = W * 0.42, mh = H * 0.7
        frame(&ui, mx, my, mw, mh, SIMD4<Float>(0.02, 0.05, 0.1, 0.82), A4, 2 * u)
        glowTitle(&ui, mx + mw * 0.5, my + 12 * u, 22 * u, "CARTE  ·  CITÉ 2682", accent, accent2, beat)
        /* Grille de la carte */
        let grid = 8
        for i in 0...grid {
            let fx = mx + 16 * u + Float(i) * (mw - 32 * u) / Float(grid)
            let fy = my + 50 * u + Float(i) * (mh - 80 * u) / Float(grid)
            panel(&ui, fx, my + 50 * u, 1.5 * u, mh - 80 * u, SIMD4<Float>(accent, 0.25))
            panel(&ui, mx + 16 * u, fy, mw - 32 * u, 1.5 * u, SIMD4<Float>(accent2, 0.25))
        }
        /* Portail au centre + marqueur d'arène */
        let cx = mx + mw * 0.5, cy = my + mh * 0.55
        panel(&ui, cx - 18 * u, cy - 18 * u, 36 * u, 36 * u, SIMD4<Float>(accent2, 0.45 + 0.2 * beat))
        textC(&ui, cx, cy - 8 * u, 12 * u, "PORTAIL", white)
        let ai = Int(pg_arena_current(game))
        let ang = Float(ai) / 27 * 6.28
        let ax = cx + cos(ang) * (mw * 0.28)
        let ay = cy + sin(ang) * (mh * 0.22)
        panel(&ui, ax - 6 * u, ay - 6 * u, 12 * u, 12 * u, B4)
        let nameMax = max(24 * u, (mx + mw) - (ax + 12 * u) - 8 * u)
        textFit(&ui, ax + 10 * u, ay - 6 * u, 13 * u, String(cString: pg_arena_name(Int32(ai))), white, .body, maxWidth: nameMax)

        let tx = mx + mw + 30 * u, tw = W - tx - 40 * u
        frame(&ui, tx, my, tw, mh, panelFill, A4, 2 * u)
        var titleSize = 32 * u
        let titleMax = max(80 * u, tw - 28 * u)
        while titleSize > 16 * u && measure(title, titleSize, .title) > titleMax { titleSize *= 0.9 }
        glowTitle(&ui, tx + tw * 0.5, my + 16 * u, titleSize, title, accent, accent2, beat)
        let body: String = {
            if page < 4 { return String(cString: pg_briefing_page(Int32(page))) }
            return String(cString: pg_briefing_match_text(game))
        }()
        /* Corps en Exo 2, découpé à la largeur réelle du panneau. */
        let bodyW = max(80 * u, tw - 44 * u)
        let lines = wrapMeasured(body, maxWidth: bodyW, size: 16 * u, font: .body)
        var ly = my + 70 * u
        for (i, line) in lines.enumerated() {
            if ly > my + mh - 70 * u { break }
            let isTitleLine = i == 0 && measure(line, 18 * u, .title) <= bodyW
            text(&ui, tx + 22 * u, ly, isTitleLine ? 18 * u : 16 * u, line, isTitleLine ? B4 : dim,
                 isTitleLine ? .title : .body)
            ly += isTitleLine ? 28 * u : 22 * u
        }
        textC(&ui, W * 0.5, H - 40 * u, 16 * u, "Page \(page + 1) / 5", dim)
        backButton(&ui, x: 18 * u, y: 14 * u, u: u, accent: accent, accent2: accent2, panelFill: panelFill)
        navHint(&ui, W: W, H: H, u: u, "← → Page · Entrée Suivant · Échap Retour · Clic Suivant")
    }

    func drawTransit(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>,
                     W: Float, H: Float, u: Float, accent: SIMD3<Float>) {
        let ms = Int(pg_transit_ms(game))
        let k = min(1, Float(ms) / Float(PG_TRANSIT_DURATION_MS))
        panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, 0.25 * (1 - k)))
        let ai = Int(pg_arena_current(game))
        let lore = String(cString: pg_arena_lore(Int32(ai)))
        let maxW = W * 0.86
        textCFit(&ui, W * 0.5, 40 * u, 22 * u, String(cString: pg_arena_name(Int32(ai))),
                 SIMD4<Float>(accent, 1), .title, maxWidth: maxW)
        textCFit(&ui, W * 0.5, 74 * u, 16 * u, lore, SIMD4<Float>(0.85, 0.88, 0.95, 1), .body, maxWidth: maxW)
        var extraY = 104 * u
        let story = arenaStoryLine(ai)
        if !story.isEmpty {
            textCFit(&ui, W * 0.5, extraY, 15 * u, story, SIMD4<Float>(0.95, 0.90, 0.72, 1), .body, maxWidth: maxW)
            extraY += 26 * u
        }
        if let fx = CultureBook.arena(ai)?.ballFxName, !fx.isEmpty {
            textCFit(&ui, W * 0.5, extraY, 14 * u, "Balle · \(fx)", SIMD4<Float>(accent, 0.95), .body, maxWidth: maxW)
        }
        textCFit(&ui, W * 0.5, H - 36 * u, 14 * u, "Plongée vers la table  ·  Entrée, X ou clic pour sauter",
                 SIMD4<Float>(0.7, 0.74, 0.82, 1), .body, maxWidth: maxW)
    }

    /// QC et QUE s'affichent pareil : le code canonique de la délégation.
    func canonicalFlagLabel(_ code: String) -> String {
        let u = code.uppercased()
        if u == "QC" || u == "QUE" { return "QUE" }
        return code
    }

    /// Découpe selon la largeur mesurée, et coupe les mots plus larges que la colonne.
    func wrapMeasured(_ s: String, maxWidth: Float, size: Float, font: FontKind) -> [String] {
        guard maxWidth > 8 else { return s.isEmpty ? [] : [s] }
        var lines: [String] = []
        for para in s.components(separatedBy: "\n") {
            if para.isEmpty { lines.append(""); continue }
            var line = ""
            for word in para.split(separator: " ", omittingEmptySubsequences: true) {
                var rest = String(word)
                while !rest.isEmpty {
                    let candidate = line.isEmpty ? rest : line + " " + rest
                    if measure(candidate, size, font) <= maxWidth {
                        line = candidate
                        rest = ""
                        break
                    }
                    if !line.isEmpty {
                        lines.append(line)
                        line = ""
                        continue
                    }
                    var n = rest.count
                    while n > 1 && measure(String(rest.prefix(n)), size, font) > maxWidth { n -= 1 }
                    if n < 1 { n = 1 }
                    lines.append(String(rest.prefix(n)))
                    rest = String(rest.dropFirst(n))
                }
            }
            if !line.isEmpty { lines.append(line) }
        }
        return lines
    }

    func wrapText(_ s: String, maxChars: Int) -> [String] {
        var out: [String] = [], line = ""
        for word in s.split(separator: " ", omittingEmptySubsequences: false) {
            if word == "\n" || word.contains("\n") {
                let parts = word.split(separator: "\n", omittingEmptySubsequences: false)
                for (i, p) in parts.enumerated() {
                    if i == 0 {
                        if line.isEmpty { line = String(p) }
                        else if line.count + 1 + p.count <= maxChars { line += " " + p }
                        else { out.append(line); line = String(p) }
                    } else {
                        out.append(line); line = String(p)
                    }
                }
                continue
            }
            let w = String(word)
            if line.isEmpty { line = w }
            else if line.count + 1 + w.count <= maxChars { line += " " + w }
            else { out.append(line); line = w }
        }
        if !line.isEmpty { out.append(line) }
        /* Respecter aussi les \n déjà dans s. */
        if out.isEmpty { return s.components(separatedBy: "\n") }
        return out
    }
}

// Fix typo in hudRank - rewrite cleanly below via a note: the string had a backslash typo.
