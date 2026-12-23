import Dispatch
import Foundation

/// Trois modes graphiques. Léger = 0, Moyen = 1, Hard as Fuck = 2.
/// Hard as Fuck est le défaut sur MacBook Pro M5 Max (3456×2234 @ 120 Hz).
/// Les passes lourdes (HDR 16 bits, MSAA 4×, shadow map, bloom) restent éteintes :
/// on retire d'abord les gaspillages P0, on ne les empile pas par-dessus.
enum GraphicsTier: Int, CaseIterable, Sendable {
    case light = 0
    case medium = 1
    case hardAsFuck = 2

    var title: String {
        switch self {
        case .light: return "Léger"
        case .medium: return "Moyen"
        case .hardAsFuck: return "Hard as Fuck"
        }
    }

    static func parse(_ raw: String?) -> GraphicsTier? {
        guard let raw else { return nil }
        let s = raw.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
            .folding(options: .diacriticInsensitive, locale: nil)
        switch s {
        case "0", "leger", "light", "low": return .light
        case "1", "moyen", "medium", "med": return .medium
        case "2", "hard", "hardasfuck", "hard-as-fuck", "haf": return .hardAsFuck
        default: return nil
        }
    }

    /// L'environnement gagne, puis la préférence, puis la machine.
    static func resolve(environment: String?, saved: String?, machine: MachineSnapshot) -> GraphicsTier {
        if let t = parse(environment) { return t }
        if let t = parse(saved) { return t }
        return GraphicsQuality.defaultTier(machine)
    }
}

struct MachineSnapshot: Sendable, Equatable {
    var chip: String
    var model: String
    var cpuCores: Int
    var memoryBytes: UInt64
    var screenWidth: Int
    var screenHeight: Int
    var maxRefreshHz: Int

    static let unknown = MachineSnapshot(chip: "", model: "", cpuCores: 0, memoryBytes: 0,
                                         screenWidth: 0, screenHeight: 0, maxRefreshHz: 60)
}

/// Plafond calibré M5 Max. `heavyPassesEnabled` reste faux tant que les P0 ne sont pas le socle.
struct GraphicsCeiling: Sendable {
    static let shadowMap = 4096
    static let msaaSamples = 4
    static let hdr = true
    static let bloomMips = 4
    static let nativeWidth = 3456
    static let nativeHeight = 2234
    static let refreshHz = 120
    static let p99Ms = 8.33
    static let inFlightFrames = 3
    static let heavyPassesEnabled = false
}

struct GraphicsPreset: Sendable, Equatable {
    var tier: GraphicsTier
    var title: String
    var targetFPS: Int
    var inFlightFrames: Int
    var nativeWidth: Int
    var nativeHeight: Int
    var frameBudgetMs: Double
    var p99BudgetMs: Double
    /// HDR `.rgba16Float`, MSAA, shadow map et bloom : pas encore empilés.
    var heavyPassesEnabled: Bool
    var msaaSamples: Int
    var shadowMapSize: Int
    var hdr: Bool
    var bloom: Bool
}

enum GraphicsQuality {
    /// Toujours 3 slots, quel que soit le nombre d'images en vol (2 ou 3).
    static let ringSlots = 3

    static func preset(_ tier: GraphicsTier) -> GraphicsPreset {
        switch tier {
        case .light:
            return GraphicsPreset(tier: .light, title: tier.title, targetFPS: 60, inFlightFrames: 2,
                                  nativeWidth: 0, nativeHeight: 0, frameBudgetMs: 1000.0 / 60.0, p99BudgetMs: 16.67,
                                  heavyPassesEnabled: false, msaaSamples: 1, shadowMapSize: 0, hdr: false, bloom: false)
        case .medium:
            return GraphicsPreset(tier: .medium, title: tier.title, targetFPS: 120, inFlightFrames: 2,
                                  nativeWidth: 0, nativeHeight: 0, frameBudgetMs: 1000.0 / 120.0, p99BudgetMs: 8.33,
                                  heavyPassesEnabled: false, msaaSamples: 1, shadowMapSize: 0, hdr: false, bloom: false)
        case .hardAsFuck:
            return KrackheadM5Ceiling.hardPreset(
                GraphicsPreset(tier: .hardAsFuck, title: tier.title, targetFPS: GraphicsCeiling.refreshHz,
                               inFlightFrames: GraphicsCeiling.inFlightFrames,
                               nativeWidth: GraphicsCeiling.nativeWidth, nativeHeight: GraphicsCeiling.nativeHeight,
                               frameBudgetMs: 1000.0 / Double(GraphicsCeiling.refreshHz),
                               p99BudgetMs: GraphicsCeiling.p99Ms,
                               heavyPassesEnabled: GraphicsCeiling.heavyPassesEnabled,
                               msaaSamples: 1, shadowMapSize: 0, hdr: false, bloom: false))
        }
    }

    /// MacBook Pro M5 Max, ou la dalle calibrée 3456×2234 avec la mémoire et les cœurs de cette machine.
    static func defaultTier(_ m: MachineSnapshot) -> GraphicsTier {
        let chip = m.chip.lowercased()
        let model = m.model.lowercased()
        let isM5Max = chip.contains("m5") && chip.contains("max")
        let isMBP = model.contains("macbookpro") || model.contains("macbook pro") || model.contains("mac17")
        let panel = m.screenWidth == GraphicsCeiling.nativeWidth && m.screenHeight == GraphicsCeiling.nativeHeight
            && m.maxRefreshHz >= GraphicsCeiling.refreshHz
            && m.cpuCores >= 16
            && m.memoryBytes >= 96 * 1024 * 1024 * 1024
        if isM5Max && (isMBP || panel || m.memoryBytes >= 64 * 1024 * 1024 * 1024 || m.model.isEmpty) {
            return .hardAsFuck
        }
        if panel { return .hardAsFuck }
        if chip.contains("max") || chip.contains("ultra") || chip.contains("pro") || m.maxRefreshHz >= 120 {
            return .medium
        }
        return .light
    }
}

/// Sémaphore d'images en vol. `tryAcquire` ne bloque jamais le fil principal.
final class FrameGate: @unchecked Sendable {
    private let sem: DispatchSemaphore
    let frames: Int
    init(frames: Int) {
        let n = max(1, frames)
        self.frames = n
        sem = DispatchSemaphore(value: n)
    }
    func tryAcquire() -> Bool { sem.wait(timeout: .now()) == .success }
    func release() { sem.signal() }
}

struct FrameBudget {
    private(set) var samples: [Double] = []
    let cap: Int
    init(cap: Int = 240) { self.cap = max(1, cap) }
    var count: Int { samples.count }
    mutating func add(_ ms: Double) {
        samples.append(ms)
        if samples.count > cap { samples.removeFirst(samples.count - cap) }
    }
    var p99: Double {
        guard !samples.isEmpty else { return 0 }
        let s = samples.sorted()
        let i = min(s.count - 1, Int((Double(s.count - 1) * 0.99).rounded(.toNearestOrAwayFromZero)))
        return s[i]
    }
}
