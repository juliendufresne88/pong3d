import CPong3D
import Foundation
import Metal
import QuartzCore
import simd

// Section 1 (menu Échap « Êtes-vous sûr de vouloir quitter ? » + pongiste qui pleure)
// Section 7 (bordure de menu en relief : biseau, ombre portée, reflets)
// + colle du cadre des sections (contexte commun).

/// État du dialogue de sortie (piloté par GameView).
struct QuitDialog {
    var open = false
    var sel = 1            /* 0 = Oui, 1 = Non (Non par défaut : pas de sortie par accident) */
    var openedAt: Double = 0
    var rects: [(Int, SIMD4<Float>)] = []   /* 0 Oui, 1 Non (pixels du drawable) */
}

extension MetalRenderer {
    // MARK: contexte des sections

    func makeSectionContext(game: UnsafeMutablePointer<PgGame>, bv: PgView, dt: Float, beat: Float,
                            eye: [Float], tgt: [Float], vp: float4x4, W: Float, H: Float,
                            accent: SIMD3<Float>, accent2: SIMD3<Float>) -> SectionContext {
        var ai = Int(pg_arena_current(game))
        var ox: Float = 0, alpha: Float = 1
        if let cur = arenaBrowseCursor(game, bv) {
            if let a = arenaId(forCursor: cur, game: game) { ai = a } else { ai = -1 }
            let e = arenaSlide * arenaSlide * (3 - 2 * arenaSlide)
            ox = arenaSlideDir * 36 * (1 - e)
            alpha = 0.35 + 0.65 * e
        }
        let info = SectionContext.arenaInfo(ai)
        return SectionContext(game: game, bv: bv, phase: bv.phase, arena: (ai >= 0 && ai < Int(PG_ARENA_COUNT)) ? ai : -1,
                              arenaName: info.0, region: info.1, country: info.2, flag: info.3, style: info.4,
                              condition: info.5, kit: info.6, seed: info.7, arenaOffsetX: ox, arenaAlpha: alpha,
                              world: Int(bv.world), time: bv.time_sec, dt: dt, beat: beat,
                              eye: SIMD3<Float>(eye[0], eye[1], eye[2]), target: SIMD3<Float>(tgt[0], tgt[1], tgt[2]),
                              viewProj: vp, screen: SIMD2<Float>(W, H), accent: accent, accent2: accent2,
                              uniforms: uniforms)
    }

    // MARK: section 7 — cadre en relief

    func quad4(_ ui: inout [UIVert], _ p0: SIMD2<Float>, _ p1: SIMD2<Float>, _ p2: SIMD2<Float>, _ p3: SIMD2<Float>,
               _ c0: SIMD4<Float>, _ c1: SIMD4<Float>, _ c2: SIMD4<Float>, _ c3: SIMD4<Float>) {
        let u = SIMD2<Float>(-1, -1)
        ui.append(UIVert(pos: p0, uv: u, col: c0)); ui.append(UIVert(pos: p1, uv: u, col: c1)); ui.append(UIVert(pos: p2, uv: u, col: c2))
        ui.append(UIVert(pos: p0, uv: u, col: c0)); ui.append(UIVert(pos: p2, uv: u, col: c2)); ui.append(UIVert(pos: p3, uv: u, col: c3))
    }

    /// Panneau à bord biseauté : ombre portée douce, biseau éclairé en haut à gauche,
    /// ombré en bas à droite, gorge sombre, verre bombé avec reflet et reflet mobile.
    func bevelFrame(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ w: Float, _ h: Float,
                    _ fill: SIMD4<Float>, _ edge: SIMD4<Float>, _ t: Float) {
        let bw = max(t * 3.2, 4)
        let e = SIMD3<Float>(edge.x, edge.y, edge.z)
        let ea = edge.w
        func c(_ v: SIMD3<Float>, _ a: Float) -> SIMD4<Float> { SIMD4<Float>(simd_clamp(v, SIMD3<Float>(repeating: 0), SIMD3<Float>(repeating: 1)), a) }
        let hi = e + (SIMD3<Float>(repeating: 1) - e) * 0.65
        let lo = e * 0.35
        /* Ombre portée (3 couches dégradées, décalée vers le bas-droite). */
        for k in 0..<3 {
            let o = bw * (0.6 + Float(k) * 0.7)
            let a = 0.20 - Float(k) * 0.05
            panel(&ui, x + o * 0.6, y + o, w + o * 0.3, h + o * 0.3, SIMD4<Float>(0, 0, 0, a))
        }
        /* Fond : dégradé vertical (verre teinté), plus clair en haut. */
        let f = SIMD3<Float>(fill.x, fill.y, fill.z)
        let fTop = c(f * 1.35 + e * 0.06, fill.w), fBot = c(f * 0.75, min(1, fill.w + 0.06))
        let P = { (a: Float, b: Float) in SIMD2<Float>(a, b) }
        quad4(&ui, P(x, y), P(x + w, y), P(x + w, y + h), P(x, y + h), fTop, fTop, fBot, fBot)
        /* Biseau extérieur (trapèzes à onglet). */
        let ox0 = x, oy0 = y, ox1 = x + w, oy1 = y + h
        let ix0 = x + bw, iy0 = y + bw, ix1 = x + w - bw, iy1 = y + h - bw
        quad4(&ui, P(ox0, oy0), P(ox1, oy0), P(ix1, iy0), P(ix0, iy0), c(hi, ea), c(hi * 0.9, ea), c(e, ea), c(e * 1.05, ea))        /* haut : lumière */
        quad4(&ui, P(ox0, oy0), P(ix0, iy0), P(ix0, iy1), P(ox0, oy1), c(hi, ea), c(e, ea), c(e * 0.7, ea), c(e * 0.8, ea))        /* gauche */
        quad4(&ui, P(ix1, iy0), P(ox1, oy0), P(ox1, oy1), P(ix1, iy1), c(e * 0.8, ea), c(e * 0.75, ea), c(lo, ea), c(e * 0.55, ea)) /* droite : ombre */
        quad4(&ui, P(ix0, iy1), P(ix1, iy1), P(ox1, oy1), P(ox0, oy1), c(e * 0.6, ea), c(e * 0.5, ea), c(lo, ea), c(lo * 1.2, ea)) /* bas */
        /* Arête vive extérieure + gorge intérieure sombre + filet lumineux. */
        panel(&ui, x, y, w, max(1, t * 0.5), c(SIMD3<Float>(repeating: 1), 0.55 * ea))
        let g = max(1.5, t * 0.6)
        panel(&ui, ix0, iy0, ix1 - ix0, g, SIMD4<Float>(0, 0, 0, 0.45))
        panel(&ui, ix0, iy0, g, iy1 - iy0, SIMD4<Float>(0, 0, 0, 0.35))
        panel(&ui, ix0, iy1 - g, ix1 - ix0, g, c(hi, 0.35 * ea))
        panel(&ui, ix1 - g, iy0, g, iy1 - iy0, c(hi, 0.25 * ea))
        /* Reflet bombé sur le haut du verre. */
        let gh = (iy1 - iy0) * 0.38
        quad4(&ui, P(ix0 + g, iy0 + g), P(ix1 - g, iy0 + g), P(ix1 - g, iy0 + gh), P(ix0 + g, iy0 + gh),
              SIMD4<Float>(1, 1, 1, 0.10), SIMD4<Float>(1, 1, 1, 0.06), SIMD4<Float>(1, 1, 1, 0), SIMD4<Float>(1, 1, 1, 0))
        /* Reflet qui glisse le long du biseau haut (lent). */
        let now = Float(CACurrentMediaTime().truncatingRemainder(dividingBy: 1000))
        let ph = (now * 0.12 + (x + y) * 0.0007).truncatingRemainder(dividingBy: 1)
        let sx = ox0 + (w + 160) * ph - 80
        let sw: Float = 70
        let a0 = max(ox0, sx - sw), a1 = min(ox1, sx + sw)
        if a1 > a0 {
            let m = min(max(sx, a0), a1)
            quad4(&ui, P(a0, oy0), P(m, oy0), P(m, iy0), P(a0, iy0),
                  SIMD4<Float>(1, 1, 1, 0), SIMD4<Float>(1, 1, 1, 0.55 * ea), SIMD4<Float>(1, 1, 1, 0.35 * ea), SIMD4<Float>(1, 1, 1, 0))
            quad4(&ui, P(m, oy0), P(a1, oy0), P(a1, iy0), P(m, iy0),
                  SIMD4<Float>(1, 1, 1, 0.55 * ea), SIMD4<Float>(1, 1, 1, 0), SIMD4<Float>(1, 1, 1, 0), SIMD4<Float>(1, 1, 1, 0.35 * ea))
        }
        /* Rivets aux coins. */
        let r = bw * 0.32
        for (cx, cy) in [(x + bw * 0.5, y + bw * 0.5), (x + w - bw * 0.5, y + bw * 0.5),
                         (x + bw * 0.5, y + h - bw * 0.5), (x + w - bw * 0.5, y + h - bw * 0.5)] {
            panel(&ui, cx - r, cy - r, r * 2, r * 2, c(lo, ea))
            panel(&ui, cx - r * 0.6, cy - r * 0.7, r * 1.1, r * 0.9, c(hi, ea))
        }
    }

    // MARK: section 1 — dialogue de sortie

    func drawQuitConfirm(_ ui: inout [UIVert], _ top: inout [UIVert], W: Float, H: Float, u: Float,
                         accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float) {
        guard quit.open else { return }
        let age = Float(CACurrentMediaTime() - quit.openedAt)
        let k = min(1, age / 0.18)
        /* Voile sur le jeu (le pongiste 3D est dessiné par-dessus, puis la boîte). */
        panel(&ui, 0, 0, W, H, SIMD4<Float>(0.01, 0.01, 0.04, 0.62 * k))
        let bw = 980 * u, bh = 300 * u
        let bx = (W - bw) * 0.5
        let by = H * 0.08 + (1 - k) * 30 * u
        let fill = SIMD4<Float>(0.06, 0.07, 0.13, 0.88)
        bevelFrame(&top, bx, by, bw, bh, fill, SIMD4<Float>(accent, 1), 3 * u)
        textC(&top, W * 0.5, by + 44 * u, 50 * u, "Êtes-vous sûr de vouloir quitter ?", SIMD4<Float>(1, 0.96, 0.88, 1), .title)
        textC(&top, W * 0.5, by + 112 * u, 21 * u, "← → pour choisir · Entrée / A pour valider · Échap encore = quitter",
              SIMD4<Float>(0.72, 0.76, 0.86, 1))
        quit.rects.removeAll()
        let btW = 260 * u, btH = 84 * u, gap = 90 * u
        let y0 = by + bh - btH - 40 * u
        for i in 0..<2 {
            let x0 = W * 0.5 + (i == 0 ? -gap * 0.5 - btW : gap * 0.5)
            let sel = quit.sel == i
            let base = i == 0 ? SIMD3<Float>(0.85, 0.22, 0.20) : SIMD3<Float>(0.20, 0.62, 0.36)
            let pulse: Float = sel ? 1 + 0.06 * sin(Float(CACurrentMediaTime()) * 6) : 1
            let ww = btW * pulse, hh = btH * pulse
            let xx = x0 - (ww - btW) * 0.5, yy = y0 - (hh - btH) * 0.5
            let fillB = SIMD4<Float>(sel ? base * 0.75 : base * 0.25, sel ? 0.95 : 0.7)
            bevelFrame(&top, xx, yy, ww, hh, fillB, SIMD4<Float>(sel ? simd_min(base * 1.4, SIMD3<Float>(repeating: 1)) : base * 0.7, 1), (sel ? 3.2 : 2.2) * u)
            textC(&top, xx + ww * 0.5, yy + hh * 0.22, 38 * u, i == 0 ? "Oui" : "Non",
                  sel ? SIMD4<Float>(1, 1, 1, 1) : SIMD4<Float>(0.8, 0.82, 0.88, 1), .title)
            if sel {
                textC(&top, xx - 26 * u, yy + hh * 0.24, 34 * u, "›", SIMD4<Float>(accent2, 1), .title)
            }
            quit.rects.append((i, SIMD4<Float>(x0, y0, btW, btH)))
        }
    }

    /// Petit pongiste d'équipe nationale (maillot rouge à liseré or, short noir), tête basse,
    /// qui sanglote en tenant sa raquette ; larmes stylisées lumineuses. Aucune caricature :
    /// traits neutres, la tristesse passe par la posture, les sourcils et les larmes.
    func appendCryingPlayer(_ cubes: inout [GPUInstance], _ sph: inout [GPUInstance], _ glow: inout [GPUInstance],
                            eye: SIMD3<Float>, tgt: SIMD3<Float>) {
        guard quit.open else { return }
        let t = Float(CACurrentMediaTime() - quit.openedAt)
        var f = simd_normalize(tgt - eye)
        if !f.x.isFinite { f = SIMD3<Float>(0, 0, -1) }
        var r = simd_cross(f, SIMD3<Float>(0, 1, 0))
        if simd_length(r) < 1e-3 { r = SIMD3<Float>(1, 0, 0) }
        r = simd_normalize(r)
        let up = simd_cross(r, f)
        /* Repère : x = droite écran, y = haut écran, z = vers la caméra. Figure à 4 unités. */
        let base = eye + f * 4.2 - up * 1.05 + r * 0.0
        let B = float4x4(SIMD4<Float>(r, 0), SIMD4<Float>(up, 0), SIMD4<Float>(-f, 0), SIMD4<Float>(base, 1))
        let sob = sin(t * 9) * 0.5 + 0.5
        let breath = sin(t * 2.1)
        func R(_ ax: SIMD3<Float>, _ a: Float) -> float4x4 { float4x4(simd_quatf(angle: a, axis: ax)) }
        func T(_ p: SIMD3<Float>) -> float4x4 { var m = matrix_identity_float4x4; m.columns.3 = SIMD4<Float>(p, 1); return m }
        func S(_ s: SIMD3<Float>) -> float4x4 { float4x4(diagonal: SIMD4<Float>(s, 1)) }
        let X = SIMD3<Float>(1, 0, 0), Y = SIMD3<Float>(0, 1, 0), Z = SIMD3<Float>(0, 0, 1)
        /* Corps légèrement tourné de trois-quarts, qui tremble avec les sanglots. */
        let body = B * R(Y, 0.35 + 0.04 * breath) * T(SIMD3<Float>(0, 0.01 * sob, 0))
        func box(_ m: float4x4, _ c: SIMD3<Float>, _ g: Float = 0.12) { cubes.append(GPUInstance(model: body * m, color: SIMD4<Float>(c, 1), extra: SIMD4<Float>(g, 0, 0, 0))) }
        func ball(_ m: float4x4, _ c: SIMD3<Float>, _ g: Float = 0.12) { sph.append(GPUInstance(model: body * m, color: SIMD4<Float>(c, 1), extra: SIMD4<Float>(g, 0, 0, 0))) }
        let red = SIMD3<Float>(0.82, 0.07, 0.09), gold = SIMD3<Float>(1.0, 0.80, 0.18)
        let black = SIMD3<Float>(0.06, 0.06, 0.08), skin = SIMD3<Float>(0.93, 0.76, 0.60)
        let white = SIMD3<Float>(0.95, 0.95, 0.97), hair = SIMD3<Float>(0.05, 0.04, 0.04)
        /* Jambes + chaussures */
        for s in [-1, 1] as [Float] {
            box(T(SIMD3<Float>(0.11 * s, 0.28, 0)) * S(SIMD3<Float>(0.12, 0.42, 0.13)), skin)
            box(T(SIMD3<Float>(0.11 * s, 0.05, 0.04)) * S(SIMD3<Float>(0.15, 0.09, 0.26)), white)
            box(T(SIMD3<Float>(0.11 * s, 0.12, 0)) * S(SIMD3<Float>(0.13, 0.06, 0.14)), white) /* chaussettes */
        }
        /* Short noir à bandes or */
        box(T(SIMD3<Float>(0, 0.56, 0)) * S(SIMD3<Float>(0.40, 0.22, 0.24)), black)
        for s in [-1, 1] as [Float] { box(T(SIMD3<Float>(0.201 * s, 0.56, 0)) * S(SIMD3<Float>(0.01, 0.22, 0.05)), gold, 0.3) }
        /* Torse affaissé vers l'avant */
        let torso = T(SIMD3<Float>(0, 0.68, 0)) * R(X, 0.22 + 0.05 * sob) 
        box(torso * T(SIMD3<Float>(0, 0.26, 0)) * S(SIMD3<Float>(0.44, 0.52, 0.25)), red)
        box(torso * T(SIMD3<Float>(0, 0.50, 0.0)) * S(SIMD3<Float>(0.20, 0.04, 0.26)), gold, 0.3)       /* col */
        box(torso * T(SIMD3<Float>(0, 0.10, 0.126)) * S(SIMD3<Float>(0.44, 0.03, 0.01)), gold, 0.3)     /* liseré */
        box(torso * T(SIMD3<Float>(-0.11, 0.38, 0.127)) * S(SIMD3<Float>(0.07, 0.07, 0.01)), gold, 0.5) /* écusson étoile */
        box(torso * T(SIMD3<Float>(0.09, 0.30, 0.127)) * S(SIMD3<Float>(0.10, 0.09, 0.01)), white)      /* dossard */
        /* Tête penchée, qui hoche avec les sanglots */
        let head = torso * T(SIMD3<Float>(0, 0.66, 0.04)) * R(X, 0.38 + 0.08 * sob) * R(Z, 0.06 * sin(t * 1.3))
        ball(head * S(SIMD3<Float>(0.30, 0.33, 0.30)), skin)
        ball(head * T(SIMD3<Float>(0, 0.07, -0.02)) * S(SIMD3<Float>(0.32, 0.25, 0.31)), hair, 0.02)  /* cheveux courts */
        box(head * T(SIMD3<Float>(0, 0.10, 0.09)) * S(SIMD3<Float>(0.26, 0.06, 0.12)), hair, 0.02)    /* frange */
        for s in [-1, 1] as [Float] {
            /* Yeux fermés (traits), sourcils tristes inclinés */
            box(head * T(SIMD3<Float>(0.065 * s, -0.005, 0.148)) * R(Z, 0.25 * s) * S(SIMD3<Float>(0.07, 0.012, 0.01)), black, 0)
            box(head * T(SIMD3<Float>(0.07 * s, 0.05, 0.146)) * R(Z, -0.45 * s) * S(SIMD3<Float>(0.07, 0.014, 0.01)), hair, 0)
            ball(head * T(SIMD3<Float>(0.15 * s, -0.01, 0)) * S(SIMD3<Float>(0.05, 0.08, 0.05)), skin) /* oreilles */
            /* Joues rosies */
            ball(head * T(SIMD3<Float>(0.09 * s, -0.06, 0.12)) * S(SIMD3<Float>(0.06, 0.035, 0.02)), SIMD3<Float>(0.98, 0.55, 0.55), 0.2)
        }
        /* Bouche triste (arc inversé) */
        box(head * T(SIMD3<Float>(0, -0.095, 0.142)) * S(SIMD3<Float>(0.07, 0.012, 0.01)), SIMD3<Float>(0.45, 0.12, 0.12), 0)
        for s in [-1, 1] as [Float] {
            box(head * T(SIMD3<Float>(0.042 * s, -0.105, 0.14)) * R(Z, 0.6 * s) * S(SIMD3<Float>(0.03, 0.012, 0.01)), SIMD3<Float>(0.45, 0.12, 0.12), 0)
        }
        /* Larmes : gouttes lumineuses qui coulent + filets sur les joues + flaque. */
        let tearC = SIMD3<Float>(0.45, 0.80, 1.0)
        for s in [-1, 1] as [Float] {
            box(head * T(SIMD3<Float>(0.075 * s, -0.05, 0.15)) * S(SIMD3<Float>(0.014, 0.09, 0.008)), tearC, 0.9)
            for k in 0..<3 {
                let ph = (t * 0.9 + Float(k) * 0.33 + (s > 0 ? 0.17 : 0)).truncatingRemainder(dividingBy: 1)
                let m = head * T(SIMD3<Float>(0.08 * s, -0.09 - ph * 0.5, 0.16 + ph * 0.18))
                let wPos = body * m
                let p = SIMD3<Float>(wPos.columns.3.x, wPos.columns.3.y, wPos.columns.3.z)
                let sz: Float = 0.035 * (1 - ph * 0.4)
                glow.append(GPUInstance(model: float4x4(SIMD4<Float>(r * sz, 0), SIMD4<Float>(up * sz * 1.5, 0), SIMD4<Float>(-f * sz, 0), SIMD4<Float>(p, 1)),
                                        color: SIMD4<Float>(tearC, 1 - ph), extra: SIMD4<Float>(1, 0, 0, 0)))
                sph.append(GPUInstance(model: float4x4(SIMD4<Float>(r * sz * 0.55, 0), SIMD4<Float>(up * sz * 0.8, 0), SIMD4<Float>(-f * sz * 0.55, 0), SIMD4<Float>(p, 1)),
                                       color: SIMD4<Float>(tearC, 1), extra: SIMD4<Float>(0.9, 0, 0, 0)))
            }
        }
        /* Bras gauche (écran) : main sur le visage, essuie les larmes. */
        let shL = torso * T(SIMD3<Float>(-0.27, 0.46, 0))
        let upL = shL * R(X, -1.1 - 0.15 * sob) * R(Z, -0.35)
        box(upL * T(SIMD3<Float>(0, -0.13, 0)) * S(SIMD3<Float>(0.11, 0.26, 0.11)), red)
        let foreL = upL * T(SIMD3<Float>(0, -0.26, 0)) * R(X, -1.5) * R(Z, 0.5)
        box(foreL * T(SIMD3<Float>(0, -0.12, 0)) * S(SIMD3<Float>(0.09, 0.24, 0.09)), skin)
        ball(foreL * T(SIMD3<Float>(0, -0.26, 0)) * S(SIMD3<Float>(0.10, 0.10, 0.10)), skin)
        /* Bras droit pendant, raquette qui traîne vers le sol. */
        let shR = torso * T(SIMD3<Float>(0.27, 0.46, 0))
        let upR = shR * R(Z, 0.18 + 0.03 * breath) * R(X, 0.1)
        box(upR * T(SIMD3<Float>(0, -0.14, 0)) * S(SIMD3<Float>(0.11, 0.28, 0.11)), red)
        let foreR = upR * T(SIMD3<Float>(0, -0.28, 0)) * R(X, -0.25)
        box(foreR * T(SIMD3<Float>(0, -0.13, 0)) * S(SIMD3<Float>(0.09, 0.26, 0.09)), skin)
        let hand = foreR * T(SIMD3<Float>(0, -0.28, 0))
        ball(hand * S(SIMD3<Float>(0.10, 0.10, 0.10)), skin)
        let rk = hand * R(Z, 0.25 + 0.05 * sin(t * 1.7)) * R(Y, 1.2)
        box(rk * T(SIMD3<Float>(0, -0.09, 0)) * S(SIMD3<Float>(0.05, 0.16, 0.035)), SIMD3<Float>(0.72, 0.52, 0.30)) /* manche bois */
        ball(rk * T(SIMD3<Float>(0, -0.30, 0)) * S(SIMD3<Float>(0.30, 0.32, 0.03)), SIMD3<Float>(0.80, 0.08, 0.08), 0.15) /* caoutchouc rouge */
        ball(rk * T(SIMD3<Float>(0, -0.30, -0.012)) * S(SIMD3<Float>(0.29, 0.31, 0.02)), black, 0.02)                   /* revers noir */
        ball(rk * T(SIMD3<Float>(0, -0.30, 0)) * S(SIMD3<Float>(0.32, 0.34, 0.018)), SIMD3<Float>(0.6, 0.42, 0.25))   /* chant bois */
        /* Balle orpheline au sol et flaque de larmes. */
        ball(T(SIMD3<Float>(0.45, 0.04, 0.2)) * S(SIMD3<Float>(0.08, 0.08, 0.08)), SIMD3<Float>(1, 0.97, 0.9), 0.3)
        let pud = body * T(SIMD3<Float>(0.0, 0.005, 0.35)) * S(SIMD3<Float>(0.3 + 0.02 * sin(t * 2), 0.005, 0.16))
        glow.append(GPUInstance(model: pud, color: SIMD4<Float>(tearC, 0.35), extra: SIMD4<Float>(0.6, 0, 0, 0)))
        /* Projecteur doux derrière (halo) pour détacher la silhouette du fond voilé. */
        let halo = B * T(SIMD3<Float>(0, 0.95, -0.6)) * S(SIMD3<Float>(2.2, 2.4, 0.2))
        glow.append(GPUInstance(model: halo, color: SIMD4<Float>(0.35, 0.45, 0.9, 0.22), extra: SIMD4<Float>(0.5, 0, 0, 0)))
    }
}
