import Foundation

/// Trois crans. `hardAsFuck` est le défaut : M5 Max, 120 Hz, foule et ville au plafond.
/// `PONG3D_QUALITY=light` ou `medium` pour une machine plus modeste.
enum RenderQuality: Int {
    case light = 0
    case medium = 1
    case hardAsFuck = 2

    static let current: RenderQuality = {
        switch ProcessInfo.processInfo.environment["PONG3D_QUALITY"]?.lowercased() {
        case "light", "leger", "léger": return .light
        case "medium", "moyen": return .medium
        default: return .hardAsFuck
        }
    }()

    var crowdBudget: Int {
        switch self {
        case .light: return 800
        case .medium: return 2500
        case .hardAsFuck: return 12_000
        }
    }
    var cityBudget: Int {
        switch self {
        case .light: return 800
        case .medium: return 2500
        case .hardAsFuck: return 8_000
        }
    }
    var glowBudget: Int {
        switch self {
        case .light: return 600
        case .medium: return 1_600
        case .hardAsFuck: return 4_000
        }
    }
    var glassMax: Int { self == .light ? 8 : 32 }
    var preferredFPS: Int { self == .hardAsFuck ? 120 : 60 }
    /// Réserve jouée avant la foule : balle, raquettes, table.
    static let playReserve = 256
}
