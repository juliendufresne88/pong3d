import CPong3D
import Cocoa
import Foundation

/// HUD créatif : commentateur, trophées, textes Nibbles 3D, easter egg joual.
enum HudCreatif {
    static let succesKey = "pong3d.succes"

    static func loadSucces() {
        if let saved = UserDefaults.standard.string(forKey: succesKey) {
            _ = saved.withCString { pg_succes_load($0) }
        }
    }

    static func saveSuccesIfNeeded() {
        guard pg_succes_dirty() != 0 else { return }
        var buf = [CChar](repeating: 0, count: 256)
        let n = buf.withUnsafeMutableBufferPointer { pg_succes_save($0.baseAddress, Int32($0.count)) }
        if n > 0 {
            let s = buf.withUnsafeBufferPointer { String(cString: $0.baseAddress!) }
            UserDefaults.standard.set(s, forKey: succesKey)
            pg_succes_clear_dirty()
        }
    }

    static func feedLetter(_ event: NSEvent) {
        guard !event.isARepeat,
              let s = event.charactersIgnoringModifiers,
              s.unicodeScalars.count == 1,
              let ch = s.unicodeScalars.first,
              ch.isASCII else { return }
        _ = pg_joual_feed(Int32(ch.value))
        saveSuccesIfNeeded()
    }
}

extension MetalRenderer {
    func drawHudCreatif(_ ui: inout [UIVert], W: Float, H: Float, u: Float,
                        accent: SIMD4<Float>, accent2: SIMD4<Float>) {
        HudCreatif.saveSuccesIfNeeded()
        let bandeau = cstr(pg_commentateur_bandeau())
        if !bandeau.isEmpty && !Nibbles3D.shared.isActive {
            let bw = min(W - 48 * u, 920 * u)
            let bh = 46 * u
            let bx = (W - bw) * 0.5
            let by = H - 118 * u
            panel(&ui, bx, by, bw, bh, SIMD4<Float>(0.04, 0.03, 0.08, 0.78))
            textCFit(&ui, W * 0.5, by + 12 * u, 20 * u, bandeau, accent2, maxWidth: bw - 24 * u)
        }
        let joual = cstr(pg_joual_bandeau())
        let toast = cstr(pg_succes_toast())
        var hud = PgPlayHudLayout()
        toast.withCString { pg_play_hud_layout(W, H, joual.isEmpty ? 0 : 1, $0, &hud) }
        if !joual.isEmpty {
            textC(&ui, W * 0.5, hud.joual_text_y, hud.joual_text_size, joual, SIMD4<Float>(1.0, 0.72, 0.28, 1))
        }
        if !toast.isEmpty {
            panel(&ui, hud.toast.x, hud.toast.y, hud.toast.w, hud.toast.h, SIMD4<Float>(0.10, 0.08, 0.02, 0.86))
            textCFit(&ui, W * 0.5, hud.toast_text_y, hud.toast_text_size, toast, SIMD4<Float>(1.0, 0.90, 0.45, 1),
                     maxWidth: hud.toast.w - 20 * u)
        }
        /* Le HUD Nibbles est dessiné une seule fois par appendNibblesHud. */
    }

    func drawNibblesHud(_ ui: inout [UIVert], W: Float, H: Float, u: Float,
                        accent: SIMD4<Float>, accent2: SIMD4<Float>) {
        var state = Nibbles3D.shared.state
        pg_nibbles_hud_rafraichir(&state)
        let l1 = cstr(pg_nibbles_hud_l1())
        let l2 = cstr(pg_nibbles_hud_l2())
        let l3 = cstr(pg_nibbles_hud_l3())
        let hint = cstr(pg_nibbles_controles())
        panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, 0.18))
        let pw = min(W - 36 * u, 980 * u)
        let px = (W - pw) * 0.5
        frame(&ui, px, 18 * u, pw, 118 * u, SIMD4<Float>(0.03, 0.05, 0.08, 0.82), accent, 2.5 * u)
        textCFit(&ui, W * 0.5, 28 * u, 26 * u, l1, accent, maxWidth: pw - 24 * u)
        textCFit(&ui, W * 0.5, 62 * u, 18 * u, l2, SIMD4<Float>(1, 1, 1, 1), maxWidth: pw - 24 * u)
        textCFit(&ui, W * 0.5, 90 * u, 18 * u, l3, accent2, maxWidth: pw - 24 * u)
        textCFit(&ui, W * 0.5, H - 42 * u, 16 * u, hint, SIMD4<Float>(0.82, 0.86, 0.94, 1), maxWidth: W - 40 * u)
        if state.phase == Int32(PG_NIB_GAME_OVER.rawValue) {
            let gw = min(W - 80 * u, 760 * u)
            frame(&ui, (W - gw) * 0.5, H * 0.38, gw, 120 * u,
                  SIMD4<Float>(0.05, 0.02, 0.04, 0.90), SIMD4<Float>(1, 0.35, 0.28, 1), 3 * u)
            textCFit(&ui, W * 0.5, H * 0.38 + 28 * u, 28 * u, l3, SIMD4<Float>(1, 0.85, 0.55, 1), maxWidth: gw - 28 * u)
            textC(&ui, W * 0.5, H * 0.38 + 74 * u, 18 * u, "Entrée : rejouer    Échap : Pong 3D",
                  SIMD4<Float>(0.9, 0.92, 0.98, 1))
        }
    }
}
