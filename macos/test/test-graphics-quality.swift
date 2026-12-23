import Foundation

func expect(_ cond: Bool, _ msg: String) {
    if !cond {
        fputs("ÉCHEC : \(msg)\n", stderr)
        exit(1)
    }
}

let m5 = MachineSnapshot(chip: "Apple M5 Max", model: "MacBookPro18,1", cpuCores: 18,
                         memoryBytes: 128 * 1024 * 1024 * 1024, screenWidth: 3456, screenHeight: 2234,
                         maxRefreshHz: 120)
let panel = MachineSnapshot(chip: "", model: "MacBookPro", cpuCores: 18,
                            memoryBytes: 128 * 1024 * 1024 * 1024, screenWidth: 3456, screenHeight: 2234,
                            maxRefreshHz: 120)
let m4pro = MachineSnapshot(chip: "Apple M4 Pro", model: "Mac16,8", cpuCores: 14,
                            memoryBytes: 48 * 1024 * 1024 * 1024, screenWidth: 3024, screenHeight: 1964,
                            maxRefreshHz: 120)
let air = MachineSnapshot(chip: "Apple M1", model: "MacBookAir10,1", cpuCores: 8,
                          memoryBytes: 8 * 1024 * 1024 * 1024, screenWidth: 2560, screenHeight: 1600,
                          maxRefreshHz: 60)

expect(GraphicsTier.light.rawValue == 0, "Léger = 0")
expect(GraphicsTier.medium.rawValue == 1, "Moyen = 1")
expect(GraphicsTier.hardAsFuck.rawValue == 2, "Hard as Fuck = 2")
let mac17 = MachineSnapshot(chip: "Apple M5 Max", model: "Mac17,1", cpuCores: 18,
                           memoryBytes: 128 * 1024 * 1024 * 1024, screenWidth: 3456, screenHeight: 2234,
                           maxRefreshHz: 120)
expect(GraphicsQuality.defaultTier(m5) == .hardAsFuck, "M5 Max → Hard as Fuck")
expect(GraphicsQuality.defaultTier(mac17) == .hardAsFuck, "Mac17 M5 Max → Hard as Fuck")
expect(GraphicsQuality.defaultTier(panel) == .hardAsFuck, "dalle 3456×2234 → Hard as Fuck")
expect(GraphicsQuality.defaultTier(m4pro) == .medium, "M4 Pro → Moyen")
expect(GraphicsQuality.defaultTier(air) == .light, "M1 Air → Léger")
expect(GraphicsTier.resolve(environment: "1", saved: "2", machine: m5) == .medium, "l'environnement gagne")
expect(GraphicsTier.resolve(environment: nil, saved: "léger", machine: m5) == .light, "préférence")
expect(GraphicsTier.resolve(environment: nil, saved: nil, machine: m5) == .hardAsFuck, "défaut machine")
expect(GraphicsTier.parse("hard-as-fuck") == .hardAsFuck, "alias hard")
expect(GraphicsTier.parse("leger") == .light, "alias léger")

expect(GraphicsQuality.ringSlots == 3, "ring ×3")
let hard = GraphicsQuality.preset(.hardAsFuck)
expect(hard.targetFPS == 120, "120 Hz")
expect(hard.inFlightFrames == 3, "inFlight 3")
expect(hard.nativeWidth == 3456 && hard.nativeHeight == 2234, "dalle native")
expect(hard.p99BudgetMs <= 8.33 && hard.p99BudgetMs > 8.0, "budget p99")
expect(abs(hard.frameBudgetMs - (1000.0 / 120.0)) < 0.001, "frame 8,333 ms")
expect(GraphicsCeiling.shadowMap == 4096, "plafond ombre 4096")
expect(GraphicsCeiling.msaaSamples == 4, "plafond MSAA 4")
for tier in [GraphicsTier.light, GraphicsTier.medium] {
    let p = GraphicsQuality.preset(tier)
    expect(!p.heavyPassesEnabled && p.msaaSamples == 1 && p.shadowMapSize == 0 && !p.hdr && !p.bloom,
           "passes lourdes éteintes en \(p.title)")
}
expect(hard.heavyPassesEnabled && hard.msaaSamples == 4 && hard.shadowMapSize == 4096 && hard.hdr && hard.bloom,
       "Hard as Fuck : ombre 4096, MSAA 4, HDR, bloom")
expect(hard.nativeWidth == 3456 && hard.nativeHeight == 2234 && hard.targetFPS == 120, "Hard as Fuck 3456×2234 à 120 Hz")
expect(GraphicsQuality.preset(.light).targetFPS == 60 && GraphicsQuality.preset(.light).inFlightFrames == 2, "Léger 60 Hz")
expect(GraphicsQuality.preset(.medium).inFlightFrames == 2 && GraphicsQuality.preset(.medium).targetFPS == 120, "Moyen")

var budget = FrameBudget(cap: 240)
for _ in 0..<100 { budget.add(1.0) }
expect(abs(budget.p99 - 1.0) < 0.001, "p99 plat")
var gate = FrameGate(frames: 3)
expect(gate.tryAcquire() && gate.tryAcquire() && gate.tryAcquire(), "3 acquisitions")
expect(!gate.tryAcquire(), "la 4e ne bloque pas")
gate.release()
expect(gate.tryAcquire(), "après release")

let root = URL(fileURLWithPath: CommandLine.arguments[1])
let renderer = try String(contentsOf: root.appendingPathComponent("macos/Sources/Pong3D/Renderer.swift"), encoding: .utf8)
let tex = try String(contentsOf: root.appendingPathComponent("macos/Sources/Pong3D/TextureLibrary.swift"), encoding: .utf8)
let ciel = try String(contentsOf: root.appendingPathComponent("macos/Sources/Pong3D/SectionCielEspace.swift"), encoding: .utf8)
expect(renderer.contains("equirectSampler"), "sampler équirect")
expect(renderer.contains("s_address::repeat") && renderer.contains("t_address::clamp_to_edge"), "U repeat V clamp")
expect(!renderer.contains("cc0Clamp"), "plus de clamp équirect")
expect(renderer.contains("glowQuadVS") && renderer.contains("vertexCount: 6"), "quads de lueur")
expect(renderer.contains("espaceOpaqueSky"), "bgPS sauté en Espace")
let qualitySrc = try String(contentsOf: root.appendingPathComponent("macos/Sources/Pong3D/GraphicsQuality.swift"), encoding: .utf8)
expect(qualitySrc.contains("sem.wait(timeout: .now())"), "acquire non bloquant")
let app = try String(contentsOf: root.appendingPathComponent("macos/Sources/Pong3D/App.swift"), encoding: .utf8)
expect(app.contains("allowsNextDrawableTimeout = true"), "drawable non bloquant")
expect(app.contains("preferredFramesPerSecond = preset.targetFPS"), "cadence du mode")
expect(tex.contains("load(key + \"/albedo.jpg\", srgb: true)"), "albédo sRGB")
expect(tex.contains("loadAbsolute(path, srgb: true)"), "HDRI sRGB")
expect(ciel.contains("guard c.world == 1"), "cielPS seulement en Espace")
expect(renderer.contains("ringSlots"), "ring-buffer")

fputs("graphisme : ok\n", stdout)
