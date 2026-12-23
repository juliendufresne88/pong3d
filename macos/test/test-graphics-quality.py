#!/usr/bin/env python3
"""Contrat des modes graphiques et des correctifs P0. Tourne sans Swift."""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parents[2]
src = {
    "renderer": (root / "macos/Sources/Pong3D/Renderer.swift").read_text(),
    "tex": (root / "macos/Sources/Pong3D/TextureLibrary.swift").read_text(),
    "ciel": (root / "macos/Sources/Pong3D/SectionCielEspace.swift").read_text(),
    "app": (root / "macos/Sources/Pong3D/App.swift").read_text(),
    "quality": (root / "macos/Sources/Pong3D/GraphicsQuality.swift").read_text(),
    "phare": (root / "macos/Sources/Pong3D/SectionPhare.swift").read_text(),
    "lib": (root / "macos/Sources/Pong3D/MetalShaderLibrary.swift").read_text(),
}

fails = []

def expect(cond, msg):
    if not cond:
        fails.append(msg)

r, q = src["renderer"], src["quality"]
expect("equirectSampler" in r and "s_address::repeat" in r and "t_address::clamp_to_edge" in r, "sampler équirect")
expect("cc0Clamp" not in r, "cc0Clamp retiré")
expect("glowQuadVS" in r and "vertexCount: 6" in r, "quads")
expect("espaceOpaqueSky" in r, "bgPS sauté en Espace")
expect("sem.wait(timeout: .now())" in q, "sémaphore non bloquant")
expect("inFlightSemaphore" in r, "inFlightSemaphore")
expect("ringSlots = 3" in q, "ring ×3")
expect('load(key + "/albedo.jpg", srgb: true)' in src["tex"], "albédo sRGB")
expect("loadAbsolute(path, srgb: true)" in src["tex"], "HDRI sRGB")
expect('"/normal.jpg", srgb: false' in src["tex"], "normales linéaires")
expect("guard c.world == 1" in src["ciel"], "ciel seulement en Espace")
expect("frameBufs" in src["ciel"] and "ubufs" in src["phare"], "ring ciel et phare")
expect("allowsNextDrawableTimeout = true" in src["app"], "drawable non bloquant")
expect("preferredFramesPerSecond = preset.targetFPS" in src["app"], "cadence")
expect("makeLibrary(URL:" in src["lib"] and "makeLibrary(source:" in src["lib"], "metallib puis source")
expect("heavyPassesEnabled = false" in q, "passes lourdes éteintes")
expect("KrackheadM5Ceiling.hardPreset" in q, "preset Hard as Fuck passe par le plafond M5")
expect("shadowMap = 4096" in q and "nativeWidth = 3456" in q and "nativeHeight = 2234" in q, "plafond calibré")
expect("p99Ms = 8.33" in q and "inFlightFrames = 3" in q, "budget 120 Hz")
expect("case light = 0" in q and "case medium = 1" in q and "case hardAsFuck = 2" in q, "indices des modes")
expect(".memoryless" in r and "storeAction = .dontCare" in r, "profondeur memoryless")

GiB = 1024 ** 3

def default_tier(chip, model, cores, mem, w, h, hz):
    chip, model = chip.lower(), model.lower()
    is_m5_max = "m5" in chip and "max" in chip
    is_mbp = "macbookpro" in model or "macbook pro" in model or "mac17" in model
    panel = w == 3456 and h == 2234 and hz >= 120 and cores >= 16 and mem >= 96 * GiB
    if is_m5_max and (is_mbp or panel or mem >= 64 * GiB or model == ""):
        return 2
    if panel:
        return 2
    if "max" in chip or "ultra" in chip or "pro" in chip or hz >= 120:
        return 1
    return 0

expect(default_tier("Apple M5 Max", "MacBookPro18,1", 18, 128 * GiB, 3456, 2234, 120) == 2, "M5 Max")
expect(default_tier("Apple M5 Max", "Mac17,1", 18, 128 * GiB, 3456, 2234, 120) == 2, "Mac17")
expect(default_tier("", "MacBookPro", 18, 128 * GiB, 3456, 2234, 120) == 2, "dalle")
expect(default_tier("Apple M4 Pro", "Mac16,8", 14, 48 * GiB, 3024, 1964, 120) == 1, "M4 Pro")
expect(default_tier("Apple M1", "MacBookAir10,1", 8, 8 * GiB, 2560, 1600, 60) == 0, "Air")

if fails:
    print("\n".join(fails), file=sys.stderr)
    sys.exit(1)
print("graphisme : ok")
