import Foundation

/// Limites et textes de la démo Steam (copie steam-prep seulement).
enum DemoMode {
    static let enabled = true
    static var unlocked: Bool { ProcessInfo.processInfo.environment["PONG3D_DEMO_UNLOCK"] == "1" }
    static var restrictContent: Bool { enabled && !unlocked }
    static let debugPath = NSHomeDirectory() + "/Pong3D/steam-prep-20261130/tmp/debug-cmd.txt"
    static let prefsKey = "pong3d.demo.20261130.prefs"
    nonisolated(unsafe) static var lockedNotice = false
    static let wishlistFR = "Démo terminée — Ajoutez Pong 3D à votre liste de souhaits"
    static let wishlistEN = "Demo over — Add Pong 3D to your Steam wishlist"
    static let lockedFR = "Le tournoi complet est dans le jeu principal. Ajoutez Pong 3D à votre liste de souhaits."
    static let lockedEN = "The full tournament is in the main game. Add Pong 3D to your Steam wishlist."
}
