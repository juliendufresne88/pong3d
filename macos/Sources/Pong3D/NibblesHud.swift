import CPong3D
import simd

extension MetalRenderer {
    /// HUD propre à Nibbles 3D : score, niveau, vies, record, pause, aides.
    func appendNibblesHud(_ ui: inout [UIVert], W: Float, H: Float, u: Float) {
        let nib = Nibbles3D.shared
        guard nib.isActive else { return }
        var st = nib.state
        pg_nibbles_hud_rafraichir(&st)
        let replique = String(cString: pg_nibbles_hud_l3())
        let theme = NibblesAssets.theme(level: Int(st.level))
        let white = SIMD4<Float>(1, 1, 1, 1)
        let dim = SIMD4<Float>(0.74, 0.78, 0.86, 1)
        let accent = SIMD4<Float>(theme.accent, 1)
        let fill = SIMD4<Float>(0.04, 0.05, 0.08, 0.78)

        let bw = 760 * u, bh = 118 * u
        let bx = (W - bw) * 0.5, by = 16 * u
        frame(&ui, bx, by, bw, bh, fill, SIMD4<Float>(theme.glow, 0.85), 3 * u)
        text(&ui, bx + 22 * u, by + 12 * u, 18 * u, "NIBBLES 3D", accent, .title)
        textR(&ui, bx + bw - 22 * u, by + 14 * u, 16 * u, theme.name, dim)
        text(&ui, bx + 22 * u, by + 44 * u, 28 * u, "Score \(st.score)", white, .title)
        textC(&ui, W * 0.5, by + 46 * u, 26 * u, "Niveau \(st.level)", white, .title)
        textR(&ui, bx + bw - 22 * u, by + 44 * u, 26 * u, "Record \(nib.highScore)", accent, .title)

        text(&ui, bx + 22 * u, by + 84 * u, 18 * u, "Vies \(max(0, Int(st.lives)))", SIMD4<Float>(0.95, 0.42, 0.42, 1))
        textC(&ui, W * 0.5, by + 84 * u, 16 * u,
              "Colonne \(Int(st.sx.0) + 1)   Rangée \(Int(st.sy.0) + 1)   Cible \(Int(st.bat_x) + 1)/\(Int(st.bat_y) + 1)",
              SIMD4<Float>(0.55, 0.95, 1.0, 1))
        textR(&ui, bx + bw - 22 * u, by + 84 * u, 16 * u,
              "Chauves-souris \(st.bats_eaten)/\(PG_NIBBLES_BATS_PER_LEVEL)", dim)

        let hint: String
        if nib.paused {
            hint = "Pause  ·  P ou Espace : reprendre  ·  R : relancer  ·  Échap : quitter"
        } else if st.phase == Int32(PG_NIB_INTRO.rawValue) {
            hint = "Espace / Entrée : passer  ·  P : pause  ·  Échap : quitter"
        } else if st.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
            hint = "Espace / Entrée ou R : rejouer  ·  Échap : quitter"
        } else if st.phase == Int32(PG_NIB_DEAD.rawValue) {
            hint = "Touché  ·  vies restantes \(max(0, Int(st.lives)))"
        } else if st.phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            hint = "Palier terminé"
        } else {
            hint = "Flèches / WASD / DualSense  ·  P : pause  ·  R : relancer  ·  Échap : quitter"
        }
        textC(&ui, W * 0.5, H - 46 * u, 18 * u, hint, dim)
        if !replique.isEmpty {
            textC(&ui, W * 0.5, H - 72 * u, 16 * u, replique, accent)
        }

        if nib.paused {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0.02, 0.03, 0.05, 0.38))
            glowTitle(&ui, W * 0.5, H * 0.42, 64 * u, "PAUSE",
                      SIMD3<Float>(theme.accent.x, theme.accent.y, theme.accent.z),
                      SIMD3<Float>(1, 1, 1), 0)
        } else if st.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
            glowTitle(&ui, W * 0.5, H * 0.40, 58 * u, "PARTIE TERMINÉE",
                      SIMD3<Float>(1.0, 0.35, 0.28), SIMD3<Float>(1, 0.85, 0.55), 0)
            textC(&ui, W * 0.5, H * 0.40 + 70 * u, 26 * u, "Score \(st.score)   ·   Record \(nib.highScore)", white)
        } else if st.phase == Int32(PG_NIB_LEVEL_CLEAR.rawValue) {
            glowTitle(&ui, W * 0.5, H * 0.38, 52 * u, "PALIER \(st.level)",
                      SIMD3<Float>(theme.accent.x, theme.accent.y, theme.accent.z),
                      SIMD3<Float>(1, 1, 1), 0)
        }

        if nib.eatFlash > 0.04 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0.85, 0.25, 0.75, min(0.16, nib.eatFlash * 0.16)))
        }
        if nib.hitFlash > 0.04 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0.85, 0.08, 0.08, min(0.22, nib.hitFlash * 0.22)))
        }
    }
}
