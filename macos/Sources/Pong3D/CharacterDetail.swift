import Foundation

private func len3(_ v: SIMD3<Float>) -> Float {
    (v.x * v.x + v.y * v.y + v.z * v.z).squareRoot()
}

private func len2(_ v: SIMD2<Float>) -> Float {
    (v.x * v.x + v.y * v.y).squareRoot()
}

/// Personnages et balle en qualité « Hard as Fuck » (MacBook Pro, 120 Hz).
///
/// Les 30 personnages partagent **une** `texture2DArray` (une tranche par
/// personnage) au lieu de 30 textures ou 30 passages. Chaque tranche est une
/// planche : vêtement (haut), peau (milieu), visage (bas). L'alpha porte la
/// rugosité. Ozzy, l'arbitre, n'est pas une tranche : sa veste est un cuir PBR
/// (diélectrique, F0 et rugosité de pli) et ses cheveux sont une géométrie.
///
/// La balle lit l'arène courante : couleur, texture de surface, traînée et
/// éclats suivent le lieu (matériaux et climat de la salle, pas une caricature).
enum CharacterDetail {
    static let hardAsFuck = true
    /// Une seule texture tableau, liée une fois. Pas un passage par personnage.
    static let texturePasses = 1
    static let sliceCount = 30
    static let sliceSize = 128
    static let ballSliceCount = 27
    static let ballSliceSize = 64

    static let regSkin: Float = 1
    static let regCloth: Float = 2
    static let regFace: Float = 3
    static let regLeather: Float = 4
    static let regHair: Float = 5
    static let regBall: Float = 6

    /// Bande verticale de la planche (0 = haut de l'image).
    static let clothBand: Float = 0.42
    static let skinBand: Float = 0.58

    enum Leather {
        /// Cuir noir légèrement chaud. Diélectrique : pas de métal.
        static let albedo = SIMD3<Float>(0.085, 0.072, 0.068)
        static let roughness: Float = 0.40
        static let creaseRoughness: Float = 0.58
        static let specularF0: Float = 0.062
        static let metalness: Float = 0
        /// Le plastron (u ≈ 0,5) et le pli de ceinture (v ≈ 0,35) sont plus rugueux.
        static func roughnessAt(u: Float, v: Float) -> Float {
            let placket: Float = abs(u - 0.5) < 0.06 ? 1 : 0
            let belt: Float = abs(v - 0.35) < 0.045 ? 0.65 : 0
            return roughness + (creaseRoughness - roughness) * max(placket, belt)
        }
    }

    struct Traits {
        var outfit: String
        var expression: String
        var hair: String
        var glasses: String
        var beard: String
        var hat: String
        var neon: UInt32
        var accent: UInt32
        var height: Float
        var bulk: Float
    }

    /// Miroir visuel de `design/characters/characters.json` (ordre de `characters.c`).
    static let traits: [Traits] = [
        Traits(outfit: "cardigan & scarf", expression: "gritted strain", hair: "long", glasses: "round", beard: "full", hat: "fedora", neon: 0x9D7BFF, accent: 0x00F0FF, height: 1.010, bulk: 1.33),
        Traits(outfit: "cardigan & scarf", expression: "worried wince", hair: "long", glasses: "shades", beard: "none", hat: "bowler", neon: 0xFF5E5E, accent: 0x00F0FF, height: 0.970, bulk: 0.85),
        Traits(outfit: "tuxedo & bow tie", expression: "serene calm", hair: "bun", glasses: "square", beard: "goatee", hat: "none", neon: 0xB6FF00, accent: 0x00F0FF, height: 0.900, bulk: 1.18),
        Traits(outfit: "track jacket", expression: "proud chin-up", hair: "short", glasses: "none", beard: "full", hat: "flat cap", neon: 0x00F0FF, accent: 0xFF2BD6, height: 1.030, bulk: 1.09),
        Traits(outfit: "tuxedo & bow tie", expression: "suspicious squint", hair: "bald", glasses: "none", beard: "goatee", hat: "none", neon: 0xFFB000, accent: 0xB388FF, height: 0.980, bulk: 1.32),
        Traits(outfit: "vest & suspenders", expression: "serene calm", hair: "short", glasses: "square", beard: "mustache", hat: "fedora", neon: 0xB6FF00, accent: 0x00F0FF, height: 1.010, bulk: 1.16),
        Traits(outfit: "bomber jacket", expression: "shocked O", hair: "bald", glasses: "round", beard: "full", hat: "headband", neon: 0xB6FF00, accent: 0xFFE600, height: 1.010, bulk: 1.01),
        Traits(outfit: "suit with vest", expression: "goofy laugh", hair: "short", glasses: "none", beard: "full", hat: "bowler", neon: 0xFF5E5E, accent: 0xFF6B9A, height: 0.980, bulk: 0.85),
        Traits(outfit: "double-breasted suit", expression: "goofy laugh", hair: "bun", glasses: "shades", beard: "none", hat: "none", neon: 0x7DF9FF, accent: 0xFF2BD6, height: 0.930, bulk: 1.19),
        Traits(outfit: "suit with vest", expression: "gritted strain", hair: "short", glasses: "round", beard: "goatee", hat: "cap", neon: 0x7DF9FF, accent: 0xFF2BD6, height: 1.050, bulk: 0.90),
        Traits(outfit: "long coat", expression: "beaming grin", hair: "spiky", glasses: "none", beard: "none", hat: "none", neon: 0x2BFFA0, accent: 0x6DFFB0, height: 0.900, bulk: 0.83),
        Traits(outfit: "business suit", expression: "playful wink", hair: "short", glasses: "shades", beard: "mustache", hat: "cap", neon: 0xFF5E5E, accent: 0xFF2BD6, height: 1.000, bulk: 1.13),
        Traits(outfit: "tuxedo & bow tie", expression: "cheeky pout", hair: "ponytail", glasses: "round", beard: "goatee", hat: "visor", neon: 0x00F0FF, accent: 0xB388FF, height: 1.020, bulk: 1.33),
        Traits(outfit: "business suit", expression: "stoic determination", hair: "short", glasses: "square", beard: "goatee", hat: "visor", neon: 0x9D7BFF, accent: 0xB388FF, height: 1.060, bulk: 1.13),
        Traits(outfit: "long coat", expression: "cocked brow", hair: "bald", glasses: "none", beard: "none", hat: "visor", neon: 0xFF5E5E, accent: 0x00F0FF, height: 0.940, bulk: 1.18),
        Traits(outfit: "vest & suspenders", expression: "sly smirk", hair: "short", glasses: "shades", beard: "mustache", hat: "visor", neon: 0xFFB000, accent: 0xFF8A00, height: 1.050, bulk: 1.33),
        Traits(outfit: "hoodie", expression: "icy sneer", hair: "short", glasses: "shades", beard: "none", hat: "headband", neon: 0x2BFFA0, accent: 0x6DFFB0, height: 0.910, bulk: 1.28),
        Traits(outfit: "track jacket", expression: "beaming grin", hair: "short", glasses: "shades", beard: "mustache", hat: "none", neon: 0xFF5E5E, accent: 0x6DFFB0, height: 1.030, bulk: 1.03),
        Traits(outfit: "hoodie", expression: "deadpan", hair: "spiky", glasses: "shades", beard: "none", hat: "none", neon: 0xFF2BD6, accent: 0xFFE600, height: 1.020, bulk: 0.92),
        Traits(outfit: "bomber jacket", expression: "stoic determination", hair: "short", glasses: "round", beard: "goatee", hat: "beanie", neon: 0x00F0FF, accent: 0xFF6B9A, height: 0.920, bulk: 1.16),
        Traits(outfit: "hoodie", expression: "fierce glare", hair: "short", glasses: "none", beard: "none", hat: "beanie", neon: 0x00F0FF, accent: 0xFF6B9A, height: 1.000, bulk: 1.34),
        Traits(outfit: "double-breasted suit", expression: "deadpan", hair: "long", glasses: "none", beard: "full", hat: "fedora", neon: 0x2BFFA0, accent: 0xFF2BD6, height: 0.960, bulk: 0.87),
        Traits(outfit: "suit with vest", expression: "wide-eyed delight", hair: "long", glasses: "round", beard: "none", hat: "cap", neon: 0xFF5E5E, accent: 0xFFE600, height: 0.990, bulk: 0.99),
        Traits(outfit: "long coat", expression: "sly smirk", hair: "short", glasses: "square", beard: "goatee", hat: "headband", neon: 0xFF5E5E, accent: 0xFF6B9A, height: 1.050, bulk: 1.24),
        Traits(outfit: "vest & suspenders", expression: "wide-eyed delight", hair: "long", glasses: "round", beard: "none", hat: "beanie", neon: 0xFF5E5E, accent: 0xB388FF, height: 0.920, bulk: 0.95),
        Traits(outfit: "double-breasted suit", expression: "cheeky pout", hair: "bun", glasses: "square", beard: "none", hat: "none", neon: 0x00F0FF, accent: 0xFFE600, height: 0.970, bulk: 1.15),
        Traits(outfit: "business suit", expression: "tongue-out focus", hair: "short", glasses: "none", beard: "none", hat: "fedora", neon: 0xFFB000, accent: 0xFF6B9A, height: 0.990, bulk: 1.23),
        Traits(outfit: "track jacket", expression: "dreamy half-smile", hair: "bald", glasses: "round", beard: "none", hat: "cap", neon: 0xFF2BD6, accent: 0x6DFFB0, height: 0.970, bulk: 1.10),
        Traits(outfit: "bomber jacket", expression: "dreamy half-smile", hair: "short", glasses: "square", beard: "mustache", hat: "beanie", neon: 0x7DF9FF, accent: 0xFF8A00, height: 0.970, bulk: 1.32),
        Traits(outfit: "cardigan & scarf", expression: "battle yell", hair: "short", glasses: "round", beard: "none", hat: "fedora", neon: 0x00F0FF, accent: 0xFF6B9A, height: 1.040, bulk: 1.24),
    ]

    static let skinTones: [SIMD3<Float>] = [
        SIMD3(0.98, 0.84, 0.72), SIMD3(0.93, 0.76, 0.60), SIMD3(0.85, 0.66, 0.48), SIMD3(0.74, 0.54, 0.38),
        SIMD3(0.62, 0.43, 0.30), SIMD3(0.50, 0.34, 0.24), SIMD3(0.38, 0.25, 0.18), SIMD3(0.88, 0.70, 0.55),
    ]

    struct RGBA {
        var r, g, b, rough: UInt8
    }

    struct Part {
        var x, y, z: Float
        var sx, sy, sz: Float
        var yaw: Float
        var rgb: SIMD3<Float>
        var alpha: Float
        var glow: Float
        var region: Float
        var slice: Float
        var rough: Float
    }

    struct BallStyle {
        var place: String
        var core: SIMD3<Float>
        var band: SIMD3<Float>
        var fleck: SIMD3<Float>
        var trail: SIMD3<Float>
        var burst: SIMD3<Float>
        var surface: Int
        var trailKind: Int
        var impact: Int
    }

    struct TrailStamp {
        var color: SIMD3<Float>
        var alpha: Float
        var thick: Float
        var gap: Bool
    }

    struct Burst {
        var sparkN, smokeN, fireN, energyN: Int
        var spark, smoke, fire, energy: SIMD3<Float>
        var up: Float
        var speed: Float
    }

    // MARK: couleurs

    static func rgbHex(_ h: UInt32) -> SIMD3<Float> {
        SIMD3(Float((h >> 16) & 0xFF) / 255, Float((h >> 8) & 0xFF) / 255, Float(h & 0xFF) / 255)
    }

    static func skinTone(_ id: Int) -> SIMD3<Float> {
        skinTones[(id * 3 + id / 8) % skinTones.count]
    }

    static func hairColor(_ id: Int) -> SIMD3<Float> {
        let pal: [SIMD3<Float>] = [
            SIMD3(0.08, 0.06, 0.05), SIMD3(0.28, 0.17, 0.09), SIMD3(0.45, 0.30, 0.16),
            SIMD3(0.12, 0.09, 0.08), SIMD3(0.62, 0.48, 0.30), SIMD3(0.05, 0.05, 0.06),
        ]
        return pal[id % pal.count]
    }

    static func hash01(_ x: Int, _ y: Int, _ s: Int) -> Float {
        let mixed = (x &* 374761393) &+ (y &* 668265263) &+ (s &* 1442695041)
        var n = UInt32(truncatingIfNeeded: mixed)
        n = (n ^ (n >> 13)) &* 1274126177
        return Float(n & 0xFFFFFF) / Float(0xFFFFFF)
    }

    static func fract(_ x: Float) -> Float { x - floor(x) }

    static func mix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> {
        a + (b - a) * t
    }

    static func clamp01(_ c: SIMD3<Float>) -> SIMD3<Float> {
        SIMD3(min(1, max(0, c.x)), min(1, max(0, c.y)), min(1, max(0, c.z)))
    }

    static func pack(_ c: SIMD3<Float>, _ rough: Float) -> RGBA {
        func q(_ x: Float) -> UInt8 { UInt8(min(255, max(0, Int(x * 255 + 0.5)))) }
        return RGBA(r: q(c.x), g: q(c.y), b: q(c.z), rough: q(rough))
    }

    // MARK: planche personnage

    static func pixel(id: Int, x: Int, y: Int) -> RGBA {
        let i = min(max(id, 0), sliceCount - 1)
        let n = sliceSize
        let xx = min(max(x, 0), n - 1)
        let yy = min(max(y, 0), n - 1)
        let v = Float(yy) / Float(n)
        if v < clothBand { return clothPixel(i, xx, yy) }
        if v < skinBand { return skinPixel(i, xx, yy) }
        return facePixel(i, xx, yy)
    }

    static func sliceBytes(id: Int) -> [UInt8] {
        let n = sliceSize
        var b = [UInt8](repeating: 0, count: n * n * 4)
        for y in 0..<n {
            for x in 0..<n {
                let p = pixel(id: id, x: x, y: y)
                let o = (y * n + x) * 4
                b[o] = p.r
                b[o + 1] = p.g
                b[o + 2] = p.b
                b[o + 3] = p.rough
            }
        }
        return b
    }

    private static func skinRGB(_ id: Int, _ x: Int, _ y: Int) -> SIMD3<Float> {
        let n = hash01(x, y, id &* 17 + 3)
        let pore = (n - 0.5) * 0.07
        return clamp01(skinTone(id) + pore)
    }

    private static func skinPixel(_ id: Int, _ x: Int, _ y: Int) -> RGBA {
        let n = hash01(x / 2, y / 2, id &* 9)
        let rough: Float = 0.52 + (n - 0.5) * 0.08
        return pack(skinRGB(id, x, y), rough)
    }

    private static func clothPixel(_ id: Int, _ x: Int, _ y: Int) -> RGBA {
        let tr = traits[id]
        let n = sliceSize
        let clothH = max(1, Int(Float(n) * clothBand))
        let u = Float(x) / Float(n - 1)
        let cv = Float(y) / Float(clothH - 1)
        let neon = rgbHex(tr.neon)
        let accent = rgbHex(tr.accent)
        var col = SIMD3<Float>(0.22, 0.22, 0.26)
        var rough: Float = 0.55
        let o = tr.outfit
        if o.contains("cardigan") {
            col = mix(SIMD3(0.28, 0.16, 0.22), accent, 0.25)
            if ((x / 3) + (y / 2)) % 2 == 0 { col *= 0.88 }
            rough = 0.74
            if cv > 0.78 { col = mix(neon, accent, 0.35); rough = 0.42 }
        } else if o.contains("tuxedo") {
            col = SIMD3(0.07, 0.07, 0.09)
            rough = 0.34
            if u > 0.40 && u < 0.60 && cv < 0.48 { col = SIMD3(0.93, 0.92, 0.88); rough = 0.22 }
            if abs(cv - 0.20) < 0.045 && u > 0.38 && u < 0.62 { col = neon; rough = 0.30 }
        } else if o.contains("track") {
            col = mix(SIMD3(0.10, 0.12, 0.16), neon, 0.40)
            if abs(u - 0.18) < 0.045 || abs(u - 0.82) < 0.045 { col = accent }
            rough = 0.46
        } else if o.contains("vest") {
            col = mix(SIMD3(0.20, 0.12, 0.10), accent, 0.20)
            rough = 0.50
            if abs(u - 0.5) < 0.015 { col = SIMD3(0.15, 0.12, 0.08) }
            if abs(cv - 0.30) < 0.03 || abs(cv - 0.55) < 0.03 { col = SIMD3(0.85, 0.8, 0.55); rough = 0.28 }
            if u < 0.08 || u > 0.92 { col = neon * 0.7; rough = 0.4 }
        } else if o.contains("bomber") {
            col = mix(SIMD3(0.18, 0.14, 0.11), neon, 0.15)
            rough = 0.40
            if cv < 0.10 || cv > 0.88 { col *= 0.72; rough = 0.58 }
        } else if o.contains("hoodie") {
            col = mix(SIMD3(0.16, 0.17, 0.22), neon, 0.38)
            rough = 0.68
            if abs(u - 0.5) < 0.14 && cv > 0.48 && cv < 0.82 { col *= 0.78 }
            if cv < 0.12 && abs(u - 0.5) < 0.08 { col = SIMD3(0.85, 0.82, 0.75) }
        } else if o.contains("long coat") {
            col = mix(SIMD3(0.16, 0.14, 0.16), accent, 0.18)
            rough = 0.62
            if u < 0.07 || u > 0.93 { col = mix(col, neon, 0.55) }
        } else if o.contains("double-breasted") {
            col = mix(SIMD3(0.10, 0.12, 0.18), accent, 0.12)
            rough = 0.36
            if (abs(u - 0.38) < 0.02 || abs(u - 0.62) < 0.02) && (abs(cv - 0.35) < 0.03 || abs(cv - 0.58) < 0.03) {
                col = SIMD3(0.82, 0.78, 0.55); rough = 0.25
            }
        } else {
            col = mix(SIMD3(0.13, 0.15, 0.22), accent, 0.16)
            rough = 0.40
            if (x + y) % 3 == 0 { col *= 0.93 }
            if u > 0.46 && u < 0.54 && cv < 0.40 { col = SIMD3(0.90, 0.90, 0.88); rough = 0.24 }
        }
        col = mix(col, neon, 0.06)
        if x < 3 || x > n - 4 { col = mix(col, neon, 0.70); rough = min(rough, 0.36) }
        let grain = (hash01(x, y, id &* 5) - 0.5) * 0.05
        return pack(clamp01(col + grain), min(0.92, max(0.12, rough)))
    }

    private static func facePixel(_ id: Int, _ x: Int, _ y: Int) -> RGBA {
        let tr = traits[id]
        let n = sliceSize
        let y0 = Int(Float(n) * skinBand)
        let span = max(1, n - 1 - y0)
        let fx = Float(x) / Float(n - 1)
        let fy = Float(y - y0) / Float(span)
        var col = skinRGB(id, x, y)
        var rough: Float = 0.48
        let hair = hairColor(id)
        let e = tr.expression
        if tr.hair != "bald" && fy < 0.18 {
            let fringe = tr.hair == "spiky" ? (hash01(x, id, 4) > 0.35 && fy < 0.16) : fy < 0.14
            if fringe { col = hair; rough = 0.66 }
        }
        let wink = e.contains("wink")
        let wide = e.contains("shocked") || e.contains("wide-eyed") || e.contains("delight") || e.contains("yell")
        let squint = e.contains("squint") || e.contains("strain") || e.contains("glare") || e.contains("sneer") || e.contains("wince")
        let smile = e.contains("laugh") || e.contains("grin") || e.contains("smile") || e.contains("delight") || e.contains("smirk") || e.contains("wink") || e.contains("calm")
        let yell = e.contains("yell") || e.contains("shocked") || e.contains("laugh") || e.contains("tongue")
        let browY: Float = (e.contains("chin-up") || e.contains("glare") || e.contains("yell") || e.contains("strain")) ? 0.28 : 0.33
        let browLift: Float = e.contains("wince") || e.contains("cocked") ? 0.04 : 0
        if abs(fy - (browY - browLift)) < 0.018 && fx > 0.20 && fx < 0.44 { col = hair * 0.8 }
        let browR = e.contains("cocked") ? browY - 0.05 : browY
        if abs(fy - browR) < 0.018 && fx > 0.56 && fx < 0.80 { col = hair * 0.8 }
        let eyeH: Float = squint ? 0.020 : (wide ? 0.062 : 0.040)
        let iris = mix(SIMD3(0.10, 0.08, 0.06), rgbHex(tr.accent), 0.18)
        for (k, cx) in [Float(0.35), 0.65].enumerated() {
            if wink && k == 0 {
                if abs(fy - 0.46) < 0.012 && abs(fx - cx) < 0.07 { col = hair * 0.55 }
                continue
            }
            let dx = (fx - cx) / 0.085
            let dy = (fy - 0.46) / eyeH
            if dx * dx + dy * dy < 1 {
                col = SIMD3(0.95, 0.94, 0.90)
                rough = 0.28
                let px = (fx - cx) / 0.040
                let py = (fy - 0.46) / (eyeH * 0.72)
                if px * px + py * py < 1 {
                    col = iris
                    if px * px + py * py < 0.18 { col = SIMD3(0.04, 0.03, 0.03) }
                }
            }
        }
        if tr.glasses == "shades" && abs(fy - 0.46) < 0.07 && fx > 0.18 && fx < 0.82 {
            col = SIMD3(0.05, 0.05, 0.06)
            rough = 0.18
        } else if tr.glasses == "round" || tr.glasses == "square" {
            let rx: Float = tr.glasses == "round" ? 0.09 : 0.10
            let ry: Float = tr.glasses == "round" ? 0.07 : 0.055
            for cx in [Float(0.35), 0.65] {
                let ax = abs(fx - cx), ay = abs(fy - 0.46)
                let edge = tr.glasses == "round"
                    ? abs((ax / rx) * (ax / rx) + (ay / ry) * (ay / ry) - 1) < 0.18
                    : (abs(ax - rx) < 0.012 && ay < ry) || (abs(ay - ry) < 0.012 && ax < rx)
                if edge { col = SIMD3(0.08, 0.08, 0.09); rough = 0.20 }
            }
            if abs(fy - 0.44) < 0.01 && fx > 0.42 && fx < 0.58 { col = SIMD3(0.08, 0.08, 0.09) }
        }
        let my: Float = 0.74 + (smile ? -0.02 : 0) + (e.contains("pout") ? 0.03 : 0)
        if yell {
            let dx = (fx - 0.5) / 0.12
            let dy = (fy - 0.76) / 0.07
            if dx * dx + dy * dy < 1 {
                col = SIMD3(0.15, 0.05, 0.06)
                rough = 0.35
                if e.contains("tongue") && fy > 0.76 && abs(fx - 0.5) < 0.05 { col = SIMD3(0.75, 0.35, 0.38) }
            }
        } else if abs(fy - my) < (smile ? 0.022 : 0.012) && abs(fx - 0.5) < (smile ? 0.12 : 0.08) {
            let smirk: Float = e.contains("smirk") || e.contains("sneer") ? (fx - 0.5) * 0.08 : 0
            if abs(fy - (my + smirk)) < 0.014 { col = SIMD3(0.45, 0.18, 0.20); rough = 0.32 }
        }
        if tr.beard == "full" && fy > 0.60 { col = mix(col, hair, fy > 0.72 ? 0.85 : 0.45); rough = 0.70 }
        if tr.beard == "goatee" && fy > 0.78 && fx > 0.40 && fx < 0.60 { col = mix(col, hair, 0.8); rough = 0.68 }
        if tr.beard == "mustache" && fy > 0.62 && fy < 0.70 && fx > 0.36 && fx < 0.64 { col = hair; rough = 0.66 }
        let mx = 0.28 + hash01(id, 1, 8) * 0.20
        let markY = 0.56 + hash01(id, 2, 8) * 0.08
        if abs(fx - mx) < 0.015 && abs(fy - markY) < 0.012 { col *= 0.70 }
        return pack(clamp01(col), rough)
    }

    // MARK: corps

    private static func box(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float,
                            _ rgb: SIMD3<Float>, region: Float, slice: Float, rough: Float,
                            yaw: Float = 0, glow: Float = 0) -> Part {
        Part(x: x, y: y, z: z, sx: sx, sy: sy, sz: sz, yaw: yaw, rgb: rgb, alpha: 1, glow: glow,
             region: region, slice: slice, rough: rough)
    }

    /// Repère local : pieds à l'origine, nez vers +Z. `place` amène le tout dans la salle.
    static func figure(id: Int, time: Float, scale: Float, bob: Float = 0, hit: Float = 0, moveX: Float = 0) -> [Part] {
        let i = min(max(id, 0), sliceCount - 1)
        let tr = traits[i]
        let h = tr.height * 2.2 * scale
        let y0 = bob
        let sl = Float(i)
        let white = SIMD3<Float>(1, 1, 1)
        let strideAmp = min(1.0, 0.28 + abs(moveX) * 0.14)
        let legSwing = sin(time * 9.0 + Float(i)) * 0.24 * scale * strideAmp
        let lean = max(-0.20, min(0.20, moveX * 0.035))
        let smash = hit > 0 ? hit * 0.65 * scale : 0
        let swing = sin(time * 5 + Float(i)) * 0.22 * scale + smash
        let bulk = 0.82 + 0.22 * min(tr.bulk, 1.45)
        let tw = 0.46 * scale * bulk
        var parts: [Part] = []
        parts.append(box(lean * 0.35, y0 + h * 0.55, 0, tw, 0.52 * h, 0.24 * scale, white, region: regCloth, slice: sl, rough: 0, yaw: lean))
        parts.append(box(-0.16 * scale, y0 + h * 0.22, legSwing, 0.12 * scale, 0.40 * h, 0.12 * scale, white, region: regCloth, slice: sl, rough: 0))
        parts.append(box(0.16 * scale, y0 + h * 0.22, -legSwing, 0.12 * scale, 0.40 * h, 0.12 * scale, white, region: regCloth, slice: sl, rough: 0))
        parts.append(box(-0.38 * scale * bulk + lean * 0.2, y0 + h * 0.56 + smash * 0.35, swing, 0.10 * scale, 0.42 * h, 0.10 * scale, white, region: regCloth, slice: sl, rough: 0))
        parts.append(box(0.38 * scale * bulk + lean * 0.2, y0 + h * 0.56, -swing * 0.6, 0.10 * scale, 0.42 * h, 0.10 * scale, white, region: regCloth, slice: sl, rough: 0))
        let skin = skinTone(i)
        parts.append(box(-0.38 * scale * bulk + lean * 0.2, y0 + h * 0.32 + smash * 0.35, swing, 0.09 * scale, 0.09 * scale, 0.09 * scale, skin, region: regSkin, slice: sl, rough: 0))
        parts.append(box(0.38 * scale * bulk + lean * 0.2, y0 + h * 0.32, -swing * 0.6, 0.09 * scale, 0.09 * scale, 0.09 * scale, skin, region: regSkin, slice: sl, rough: 0))
        let headY = y0 + h * 0.95
        let headS = 0.30 * scale
        parts.append(box(lean * 0.5, headY, 0, headS, headS, headS, white, region: regFace, slice: sl, rough: 0, yaw: lean * 0.7))
        parts.append(contentsOf: hairParts(id: i, time: time, headY: headY, scale: scale))
        return parts
    }

    static func hairParts(id: Int, time: Float, headY: Float, scale: Float) -> [Part] {
        let style = traits[id].hair
        if style == "bald" { return [] }
        let col = hairColor(id)
        let hr = 0.15 * scale
        var out: [Part] = []
        func strand(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, _ yaw: Float) {
            out.append(box(x, y, z, sx, sy, sz, col, region: regHair, slice: -1, rough: 0.34, yaw: yaw, glow: 0.05))
        }
        let scalpZ: Float = style == "spiky" ? 0 : -hr * 0.15
        strand(0, headY + hr * 0.95, scalpZ, hr * 1.7, 0.05 * scale, hr * 1.35, 0)
        let count: Int
        let segs: Int
        switch style {
        case "long": count = 8; segs = 5
        case "ponytail": count = 6; segs = 5
        case "bun": count = 8; segs = 2
        case "spiky": count = 10; segs = 2
        default: count = 12; segs = 2
        }
        for i in 0..<count {
            let u = Float(i) / Float(max(count - 1, 1))
            let side = (u - 0.5) * 2
            for s in 0..<segs {
                let t = Float(s) / Float(max(segs - 1, 1))
                let sway = sin(time * 3.1 + Float(i) * 0.8 + t) * 0.04 * scale * t
                let thick = 0.032 * scale * (1 - 0.25 * t)
                if style == "spiky" {
                    let y = headY + hr + t * hr * 1.3
                    strand(side * hr * 0.8 + sway, y, (u - 0.5) * hr * 0.4, thick, hr * 0.7, thick, side * 0.4)
                } else if style == "bun" {
                    let a = u * 6.28318
                    strand(sin(a) * hr * 0.45, headY + hr * 1.05, -hr * 0.55 + cos(a) * hr * 0.28, thick * 1.4, thick * 1.4, thick * 1.4, 0)
                } else if style == "ponytail" {
                    let y = headY + hr * 0.4 - t * hr * 2.4
                    strand(sway * 0.4, y, -hr * (0.9 + t * 0.8), thick, hr * 0.7, thick, 0)
                } else if style == "long" {
                    let y = headY + hr * 0.7 - t * hr * 2.1
                    let z = -hr * (0.55 + t * 0.35)
                    strand(side * hr * 0.95 + sway, y, z, thick, hr * 0.62, thick, 0)
                } else {
                    let y = headY + hr * 0.85 + t * hr * 0.25
                    strand(side * hr * 0.9 + sway, y, -hr * 0.1 * t, thick, 0.06 * scale, thick, side * 0.2)
                }
            }
        }
        return out
    }

    static func place(_ parts: [Part], at o: SIMD3<Float>, yaw: Float) -> [Part] {
        let c = cos(yaw), s = sin(yaw)
        return parts.map { p in
            var q = p
            q.x = o.x + p.x * c + p.z * s
            q.y = o.y + p.y
            q.z = o.z - p.x * s + p.z * c
            q.yaw = p.yaw + yaw
            return q
        }
    }

    // MARK: Ozzy

    /// Veste, tête et cheveux dans le repère local (nez +Z). Le bras de service se lève avec `tossU`.
    static func ozzy(time: Float, tossing: Bool, tossU: Float) -> [Part] {
        var p: [Part] = []
        let alb = Leather.albedo
        p.append(box(0, 0.72, 0, 0.64, 0.92, 0.36, alb, region: regLeather, slice: -1, rough: Leather.roughness))
        p.append(box(-0.12, 0.98, 0.16, 0.12, 0.40, 0.045, alb * 1.2, region: regLeather, slice: -1, rough: Leather.roughness, yaw: 0.22))
        p.append(box(0.12, 0.98, 0.16, 0.12, 0.40, 0.045, alb * 1.2, region: regLeather, slice: -1, rough: Leather.roughness, yaw: -0.22))
        p.append(box(0, 0.78, 0.185, 0.04, 0.72, 0.03, alb * 0.65, region: regLeather, slice: -1, rough: Leather.creaseRoughness))
        p.append(box(0, 1.14, 0.02, 0.46, 0.08, 0.30, alb * 0.9, region: regLeather, slice: -1, rough: Leather.roughness))
        p.append(box(-0.42, 0.78, 0.02, 0.16, 0.58, 0.16, alb, region: regLeather, slice: -1, rough: Leather.roughness))
        p.append(box(0.42, 0.78, 0.02, 0.16, 0.58, 0.16, alb, region: regLeather, slice: -1, rough: Leather.roughness))
        let skin = SIMD3<Float>(0.25, 0.20, 0.18)
        let head = SIMD3<Float>(0, 1.42, 0)
        p.append(box(head.x, head.y, head.z, 0.34, 0.38, 0.34, skin, region: regFace, slice: -1, rough: 0.50))
        p.append(contentsOf: ozzyHair(time: time, head: head, half: 0.19))
        /* Pipe dans la bouche (+Z local = vers la table) : tuyau + fourneau. */
        p.append(box(0.05, head.y - 0.11, head.z + 0.25, 0.032, 0.028, 0.18, SIMD3(0.08, 0.06, 0.05), region: regSkin, slice: -1, rough: 0.35))
        p.append(box(0.05, head.y - 0.08, head.z + 0.35, 0.070, 0.095, 0.070, SIMD3(0.26, 0.12, 0.06), region: regSkin, slice: -1, rough: 0.42))
        p.append(box(0.05, head.y - 0.03, head.z + 0.35, 0.045, 0.022, 0.045, SIMD3(0.95, 0.35, 0.05), region: regSkin, slice: -1, rough: 0.30, glow: 0.9))
        let raise: Float = tossing ? min(1, tossU / 0.38) : 0
        let shoulder = SIMD3<Float>(-0.06, 1.05, 0.28)
        let dir = SIMD3<Float>(-0.15, -0.55 + 1.45 * raise, 0.35 + 0.2 * raise)
        let dn = len3(dir)
        let d = dn > 1e-4 ? dir / dn : SIMD3<Float>(0, 1, 0)
        for s in 0..<4 {
            let q = shoulder + d * (0.12 + Float(s) * 0.16)
            p.append(box(q.x, q.y, q.z, 0.09, 0.14, 0.09, skin, region: regSkin, slice: -1, rough: 0.52))
        }
        return p
    }

    /// Mèches posées sur le bloc de la tête : raie, chutes latérales, quelques mèches grises, frange.
    static func ozzyHair(time: Float, head: SIMD3<Float>, half: Float) -> [Part] {
        let colors: [SIMD3<Float>] = [
            SIMD3(0.05, 0.045, 0.04), SIMD3(0.09, 0.07, 0.06), SIMD3(0.24, 0.22, 0.20),
        ]
        var out: [Part] = []
        let scalp = colors[0]
        out.append(box(head.x, head.y + half * 0.95, head.z - half * 0.05, half * 1.75, 0.055, half * 1.45, scalp, region: regHair, slice: -1, rough: 0.36, glow: 0.04))
        let strands = 16
        let segs = 4
        for i in 0..<strands {
            let u = Float(i) / Float(strands - 1)
            let side = (u - 0.5) * 2
            let col = colors[i % colors.count]
            let bang = i % 5 == 0
            for s in 0..<segs {
                let t = Float(s) / Float(segs - 1)
                let sway = sin(time * 2.4 + Float(i) * 0.65) * 0.02 * t
                let thick = 0.03 * (1 - 0.35 * t)
                let len = half * 0.48
                if bang {
                    let y = head.y + half * 0.88 - t * half * 0.55
                    let z = head.z + half * 0.72 + t * half * 0.15
                    out.append(box(head.x + side * half * 0.55 + sway, y, z, thick, len, thick * 0.8, col, region: regHair, slice: -1, rough: 0.32, glow: 0.05))
                } else {
                    let y = head.y + half * 0.82 - t * half * 1.15
                    let z = head.z - half * 0.15 - t * half * 1.25
                    let x = head.x + side * half * 0.92 + sway
                    out.append(box(x, y, z, thick, len, thick, col, region: regHair, slice: -1, rough: 0.33, yaw: side * 0.15, glow: 0.04))
                }
            }
        }
        return out
    }

    // MARK: balle par salle

    /// Une salle, un motif. L'indice de surface est l'indice d'arène (0…26).
    static let ballStyles: [BallStyle] = [
        BallStyle(place: "New York", core: SIMD3(0.20, 0.19, 0.18), band: SIMD3(0.95, 0.42, 0.12), fleck: SIMD3(0.75, 0.72, 0.68), trail: SIMD3(1.0, 0.55, 0.15), burst: SIMD3(0.95, 0.75, 0.30), surface: 0, trailKind: 1, impact: 0),
        BallStyle(place: "Arizona", core: SIMD3(0.62, 0.40, 0.22), band: SIMD3(0.85, 0.55, 0.28), fleck: SIMD3(0.93, 0.78, 0.48), trail: SIMD3(0.80, 0.58, 0.32), burst: SIMD3(0.90, 0.70, 0.40), surface: 1, trailKind: 2, impact: 1),
        BallStyle(place: "Californie", core: SIMD3(0.85, 0.55, 0.38), band: SIMD3(0.35, 0.75, 0.78), fleck: SIMD3(0.95, 0.90, 0.80), trail: SIMD3(0.55, 0.85, 0.90), burst: SIMD3(1.0, 0.80, 0.55), surface: 2, trailKind: 2, impact: 2),
        BallStyle(place: "Texas", core: SIMD3(0.45, 0.22, 0.12), band: SIMD3(0.85, 0.62, 0.22), fleck: SIMD3(0.55, 0.32, 0.16), trail: SIMD3(0.90, 0.50, 0.15), burst: SIMD3(0.95, 0.78, 0.35), surface: 3, trailKind: 0, impact: 3),
        BallStyle(place: "Floride", core: SIMD3(0.15, 0.55, 0.58), band: SIMD3(0.95, 0.45, 0.62), fleck: SIMD3(0.98, 0.90, 0.55), trail: SIMD3(0.95, 0.40, 0.70), burst: SIMD3(0.40, 0.90, 0.85), surface: 4, trailKind: 4, impact: 4),
        BallStyle(place: "Illinois", core: SIMD3(0.42, 0.18, 0.14), band: SIMD3(0.25, 0.25, 0.28), fleck: SIMD3(0.70, 0.55, 0.40), trail: SIMD3(0.95, 0.45, 0.20), burst: SIMD3(1.0, 0.60, 0.25), surface: 5, trailKind: 1, impact: 0),
        BallStyle(place: "Massachusetts", core: SIMD3(0.25, 0.32, 0.18), band: SIMD3(0.72, 0.62, 0.40), fleck: SIMD3(0.85, 0.82, 0.70), trail: SIMD3(0.55, 0.70, 0.35), burst: SIMD3(0.90, 0.85, 0.65), surface: 6, trailKind: 0, impact: 7),
        BallStyle(place: "Colorado", core: SIMD3(0.75, 0.82, 0.86), band: SIMD3(0.25, 0.40, 0.28), fleck: SIMD3(0.95, 0.97, 1.0), trail: SIMD3(0.75, 0.90, 1.0), burst: SIMD3(0.90, 0.95, 1.0), surface: 7, trailKind: 3, impact: 5),
        BallStyle(place: "Yucatán", core: SIMD3(0.82, 0.78, 0.62), band: SIMD3(0.20, 0.55, 0.42), fleck: SIMD3(0.55, 0.75, 0.45), trail: SIMD3(0.40, 0.75, 0.55), burst: SIMD3(0.95, 0.85, 0.45), surface: 8, trailKind: 0, impact: 4),
        BallStyle(place: "Jalisco", core: SIMD3(0.72, 0.32, 0.16), band: SIMD3(0.90, 0.72, 0.25), fleck: SIMD3(0.95, 0.55, 0.30), trail: SIMD3(0.95, 0.60, 0.20), burst: SIMD3(0.98, 0.82, 0.35), surface: 9, trailKind: 4, impact: 4),
        BallStyle(place: "Mexico", core: SIMD3(0.32, 0.32, 0.34), band: SIMD3(0.85, 0.15, 0.55), fleck: SIMD3(0.70, 0.70, 0.72), trail: SIMD3(0.95, 0.20, 0.70), burst: SIMD3(0.60, 0.85, 1.0), surface: 10, trailKind: 1, impact: 8),
        BallStyle(place: "Nuevo León", core: SIMD3(0.45, 0.28, 0.18), band: SIMD3(0.70, 0.32, 0.12), fleck: SIMD3(0.90, 0.45, 0.15), trail: SIMD3(1.0, 0.40, 0.10), burst: SIMD3(1.0, 0.55, 0.15), surface: 11, trailKind: 5, impact: 6),
        BallStyle(place: "Oaxaca", core: SIMD3(0.85, 0.35, 0.48), band: SIMD3(0.95, 0.78, 0.25), fleck: SIMD3(0.25, 0.55, 0.35), trail: SIMD3(0.95, 0.70, 0.30), burst: SIMD3(0.30, 0.70, 0.45), surface: 12, trailKind: 4, impact: 4),
        BallStyle(place: "Sibérie", core: SIMD3(0.70, 0.82, 0.90), band: SIMD3(0.35, 0.55, 0.75), fleck: SIMD3(0.92, 0.96, 1.0), trail: SIMD3(0.65, 0.85, 1.0), burst: SIMD3(0.85, 0.95, 1.0), surface: 13, trailKind: 3, impact: 5),
        BallStyle(place: "Moscou", core: SIMD3(0.55, 0.18, 0.16), band: SIMD3(0.78, 0.65, 0.32), fleck: SIMD3(0.90, 0.88, 0.82), trail: SIMD3(0.90, 0.75, 0.40), burst: SIMD3(0.95, 0.90, 0.75), surface: 14, trailKind: 0, impact: 7),
        BallStyle(place: "Saint-Pétersbourg", core: SIMD3(0.18, 0.38, 0.42), band: SIMD3(0.78, 0.66, 0.35), fleck: SIMD3(0.85, 0.90, 0.88), trail: SIMD3(0.55, 0.80, 0.78), burst: SIMD3(0.92, 0.84, 0.55), surface: 15, trailKind: 0, impact: 7),
        BallStyle(place: "Tatarstan", core: SIMD3(0.15, 0.45, 0.32), band: SIMD3(0.20, 0.40, 0.75), fleck: SIMD3(0.95, 0.85, 0.30), trail: SIMD3(0.30, 0.75, 0.45), burst: SIMD3(0.95, 0.80, 0.25), surface: 16, trailKind: 4, impact: 9),
        BallStyle(place: "Oural", core: SIMD3(0.28, 0.27, 0.25), band: SIMD3(0.75, 0.62, 0.15), fleck: SIMD3(0.40, 0.38, 0.32), trail: SIMD3(0.90, 0.75, 0.20), burst: SIMD3(1.0, 0.55, 0.15), surface: 17, trailKind: 5, impact: 6),
        BallStyle(place: "Québec", core: SIMD3(0.72, 0.16, 0.18), band: SIMD3(0.90, 0.93, 0.95), fleck: SIMD3(0.85, 0.92, 1.0), trail: SIMD3(0.80, 0.90, 1.0), burst: SIMD3(0.95, 0.95, 1.0), surface: 18, trailKind: 3, impact: 5),
        BallStyle(place: "Colombie-Britannique", core: SIMD3(0.32, 0.22, 0.14), band: SIMD3(0.25, 0.40, 0.22), fleck: SIMD3(0.55, 0.48, 0.30), trail: SIMD3(0.45, 0.60, 0.40), burst: SIMD3(0.70, 0.75, 0.65), surface: 19, trailKind: 2, impact: 3),
        BallStyle(place: "Ontario", core: SIMD3(0.30, 0.48, 0.32), band: SIMD3(0.75, 0.78, 0.70), fleck: SIMD3(0.55, 0.58, 0.52), trail: SIMD3(0.70, 0.85, 0.55), burst: SIMD3(0.85, 0.90, 0.70), surface: 20, trailKind: 0, impact: 8),
        BallStyle(place: "Alberta", core: SIMD3(0.78, 0.68, 0.28), band: SIMD3(0.85, 0.92, 0.95), fleck: SIMD3(0.95, 0.90, 0.55), trail: SIMD3(0.80, 0.88, 0.95), burst: SIMD3(0.95, 0.95, 1.0), surface: 21, trailKind: 3, impact: 5),
        BallStyle(place: "Manitoba", core: SIMD3(0.48, 0.34, 0.20), band: SIMD3(0.30, 0.32, 0.34), fleck: SIMD3(0.70, 0.58, 0.40), trail: SIMD3(0.65, 0.50, 0.30), burst: SIMD3(0.80, 0.70, 0.50), surface: 22, trailKind: 0, impact: 3),
        BallStyle(place: "Nouvelle-Écosse", core: SIMD3(0.15, 0.28, 0.42), band: SIMD3(0.70, 0.78, 0.80), fleck: SIMD3(0.85, 0.88, 0.86), trail: SIMD3(0.55, 0.75, 0.82), burst: SIMD3(0.80, 0.90, 0.92), surface: 23, trailKind: 2, impact: 2),
        BallStyle(place: "Nouveau-Brunswick", core: SIMD3(0.70, 0.18, 0.16), band: SIMD3(0.15, 0.28, 0.60), fleck: SIMD3(0.95, 0.85, 0.40), trail: SIMD3(0.20, 0.40, 0.80), burst: SIMD3(0.95, 0.80, 0.30), surface: 24, trailKind: 4, impact: 9),
        BallStyle(place: "Saskatchewan", core: SIMD3(0.78, 0.64, 0.28), band: SIMD3(0.85, 0.72, 0.35), fleck: SIMD3(0.95, 0.88, 0.55), trail: SIMD3(0.90, 0.75, 0.30), burst: SIMD3(0.95, 0.85, 0.45), surface: 25, trailKind: 2, impact: 1),
        BallStyle(place: "Terre-Neuve", core: SIMD3(0.35, 0.40, 0.42), band: SIMD3(0.55, 0.62, 0.64), fleck: SIMD3(0.75, 0.78, 0.76), trail: SIMD3(0.70, 0.78, 0.80), burst: SIMD3(0.82, 0.88, 0.90), surface: 26, trailKind: 2, impact: 2),
    ]

    static func ballStyle(arena: Int) -> BallStyle {
        let i = min(max(arena, 0), ballStyles.count - 1)
        return ballStyles[i]
    }

    static func ballPixel(arena: Int, x: Int, y: Int) -> RGBA {
        let n = ballSliceSize
        let xx = min(max(x, 0), n - 1)
        let yy = min(max(y, 0), n - 1)
        let a = min(max(arena, 0), ballSliceCount - 1)
        let st = ballStyles[a]
        let u = Float(xx) / Float(n - 1)
        let v = Float(yy) / Float(n - 1)
        let h = hash01(xx, yy, a &* 13 + 9)
        var col = st.core
        var rough: Float = 0.50
        switch a {
        case 0:
            if abs(v - 0.5) < 0.07 { col = st.band }
            if h > 0.86 { col = st.fleck }
            rough = 0.60
        case 1:
            col = mix(st.core, st.fleck, h * h)
            rough = 0.80
        case 2:
            let w = sin(u * 18 + v * 6) * 0.5 + 0.5
            col = mix(st.core, st.band, w * 0.65)
            if h > 0.9 { col = st.fleck }
            rough = 0.28
        case 3:
            let ring = abs(sin(len2(SIMD2<Float>(u - 0.5, v - 0.5)) * 40))
            col = mix(st.core, st.band, ring * 0.55)
            rough = 0.42
        case 4:
            let chev = abs(fract(u * 6 + v * 2) - 0.5)
            col = chev < 0.18 ? st.band : (chev > 0.38 ? st.burst : st.core)
            rough = 0.36
        case 5:
            let brick = (Int(u * 8) + (Int(v * 6) % 2)) % 2 == 0
            col = brick ? st.core : st.band
            if abs(fract(v * 6) - 0.02) < 0.04 { col = st.fleck }
            rough = 0.72
        case 6:
            col = mix(st.core, st.fleck, h * 0.4)
            if hash01(xx / 4, yy / 4, 6) > 0.72 { col = st.band }
            rough = 0.58
        case 7:
            col = st.core
            if abs(u - 0.5) < 0.02 || abs(v - 0.5) < 0.02 { col = st.fleck }
            if h > 0.92 { col = st.band }
            rough = 0.22
        case 8:
            let gx = Int(u * 8), gy = Int(v * 8)
            col = (gx + gy) % 3 == 0 ? st.band : st.core
            if gx % 4 == 0 && gy % 4 == 0 { col = st.fleck }
            rough = 0.66
        case 9:
            let dmd = abs(u - 0.5) + abs(v - 0.5)
            col = dmd < 0.18 ? st.band : (dmd < 0.32 ? st.fleck : st.core)
            rough = 0.48
        case 10:
            col = ((xx / 16) + (yy / 16)) % 2 == 0 ? st.core : st.core * 0.8
            if abs(v - 0.15) < 0.03 || abs(u - 0.85) < 0.02 { col = st.band }
            rough = 0.70
        case 11:
            let rust = fract(u * 3 + v * 7)
            col = rust < 0.25 ? st.band : mix(st.core, st.fleck, h * 0.5)
            rough = 0.74
        case 12:
            if h > 0.82 { col = (xx + yy) % 3 == 0 ? st.band : ((xx + yy) % 3 == 1 ? st.fleck : st.burst) }
            rough = 0.44
        case 13:
            let hx = abs(fract(u * 7) - 0.5), hy = abs(fract(v * 6) - 0.5)
            col = (hx < 0.08 || hy < 0.08) ? st.fleck : st.core
            rough = 0.20
        case 14:
            let vein = sin(u * 10 + sin(v * 8) * 2)
            col = vein > 0.65 ? st.fleck : (vein < -0.2 ? st.band : st.core)
            rough = 0.24
        case 15:
            let fil = sin(u * 22) * sin(v * 14)
            col = abs(fil) > 0.85 ? st.band : st.core
            rough = 0.26
        case 16:
            col = Int(u * 5) % 2 == 0 ? st.core : st.band
            if h > 0.9 { col = st.fleck }
            rough = 0.45
        case 17:
            col = fract(u + v * 0.3) < 0.18 ? st.band : st.core
            rough = 0.32
        case 18:
            if v < 0.22 || v > 0.78 { col = st.band } else { col = st.core }
            if h > 0.88 { col = st.fleck }
            rough = 0.30
        case 19:
            col = mix(st.core, st.fleck, abs(sin(u * 36)) * 0.6)
            if Int(u * 18) % 6 == 0 { col = st.band }
            rough = 0.58
        case 20:
            col = mix(st.core, st.fleck, h * 0.35)
            if (xx / 2 + yy / 2) % 5 == 0 { col = st.band }
            rough = 0.64
        case 21:
            col = sin(v * 30 + u * 4) > 0.2 ? st.core : st.fleck
            if h > 0.93 { col = st.band }
            rough = 0.46
        case 22:
            col = Int(v * 7) % 2 == 0 ? st.core : st.fleck
            if abs(fract(v * 7) - 0.0) < 0.06 { col = st.band }
            rough = 0.55
        case 23:
            let twist = sin(u * 16 + v * 10)
            col = twist > 0 ? st.core : st.band
            rough = 0.50
        case 24:
            if abs(u - 0.33) < 0.06 { col = st.core }
            else if abs(u - 0.66) < 0.06 { col = st.band }
            else { col = st.fleck }
            rough = 0.40
        case 25:
            let arc = sin(u * 8 + v * 20)
            col = arc > 0.4 ? st.band : mix(st.core, st.fleck, 0.5)
            rough = 0.62
        default:
            let fog = sin(v * 8 + u * 2) * 0.5 + 0.5
            col = mix(st.core, st.band, fog)
            rough = 0.38
        }
        return pack(clamp01(col), rough)
    }

    static func ballBytes(arena: Int) -> [UInt8] {
        let n = ballSliceSize
        var b = [UInt8](repeating: 0, count: n * n * 4)
        for y in 0..<n {
            for x in 0..<n {
                let p = ballPixel(arena: arena, x: x, y: y)
                let o = (y * n + x) * 4
                b[o] = p.r
                b[o + 1] = p.g
                b[o + 2] = p.b
                b[o + 3] = p.rough
            }
        }
        return b
    }

    static func trailStamps(style: BallStyle, index: Int, count: Int, radius: Float) -> [TrailStamp] {
        let f = 1 - Float(index) / Float(max(count, 1))
        let thick = radius * (0.32 + 1.25 * f)
        switch style.trailKind {
        case 1:
            return [
                TrailStamp(color: style.trail, alpha: 0.72 * f, thick: thick * 0.42, gap: index % 2 == 1),
                TrailStamp(color: style.fleck, alpha: 0.50 * f, thick: thick * 0.18, gap: index % 3 != 0),
            ]
        case 2:
            return [TrailStamp(color: style.trail, alpha: 0.24 * f, thick: thick * 2.5, gap: false)]
        case 3:
            return [
                TrailStamp(color: style.trail, alpha: 0.58 * f, thick: thick, gap: false),
                TrailStamp(color: SIMD3(0.90, 0.95, 1), alpha: 0.36 * f, thick: thick * 0.38, gap: false),
            ]
        case 4:
            let cols = [style.trail, style.burst, style.fleck, style.band]
            return [TrailStamp(color: cols[index % 4], alpha: 0.78 * f, thick: thick * 0.70, gap: index % 2 == 1)]
        case 5:
            return [
                TrailStamp(color: style.core * 0.35, alpha: 0.55 * f, thick: thick * 1.35, gap: false),
                TrailStamp(color: style.trail, alpha: 0.42 * f, thick: thick * 0.22, gap: false),
            ]
        default:
            return [
                TrailStamp(color: style.band, alpha: 0.16 * f, thick: thick * 2.1, gap: false),
                TrailStamp(color: style.trail, alpha: 0.60 * f, thick: thick, gap: false),
            ]
        }
    }

    static func burst(for style: BallStyle, power: Float) -> Burst {
        let pw = min(max(power, 0.15), 2.4)
        func n(_ a: Float, _ b: Float) -> Int { Int(a + b * pw) }
        switch style.impact {
        case 1:
            return Burst(sparkN: n(2, 4), smokeN: n(8, 12), fireN: 0, energyN: n(1, 2), spark: style.fleck, smoke: style.core, fire: style.burst, energy: style.trail, up: 0.95, speed: 3.2)
        case 2:
            return Burst(sparkN: n(4, 6), smokeN: n(5, 8), fireN: 0, energyN: n(4, 6), spark: style.fleck, smoke: style.trail, fire: style.burst, energy: style.band, up: 0.70, speed: 4.0)
        case 3:
            return Burst(sparkN: n(5, 8), smokeN: n(2, 3), fireN: n(1, 2), energyN: n(1, 2), spark: style.band, smoke: style.core, fire: style.burst, energy: style.fleck, up: 0.40, speed: 4.4)
        case 4:
            return Burst(sparkN: n(10, 14), smokeN: n(1, 2), fireN: 0, energyN: n(3, 5), spark: style.burst, smoke: style.core, fire: style.band, energy: style.fleck, up: 0.85, speed: 5.0)
        case 5:
            return Burst(sparkN: n(8, 10), smokeN: n(2, 3), fireN: 0, energyN: n(5, 7), spark: style.fleck, smoke: style.trail, fire: style.burst, energy: SIMD3(0.85, 0.95, 1), up: 0.55, speed: 4.2)
        case 6:
            return Burst(sparkN: n(4, 6), smokeN: n(4, 6), fireN: n(6, 8), energyN: n(1, 2), spark: style.trail, smoke: style.core, fire: style.burst, energy: style.band, up: 1.15, speed: 5.4)
        case 7:
            return Burst(sparkN: n(6, 8), smokeN: n(1, 1), fireN: 0, energyN: n(3, 4), spark: style.band, smoke: style.fleck, fire: style.burst, energy: style.trail, up: 0.35, speed: 3.6)
        case 8:
            return Burst(sparkN: n(7, 9), smokeN: n(4, 5), fireN: n(1, 1), energyN: n(2, 3), spark: style.fleck, smoke: style.core, fire: style.burst, energy: style.trail, up: 0.50, speed: 4.6)
        case 9:
            return Burst(sparkN: n(8, 12), smokeN: n(1, 2), fireN: n(2, 3), energyN: n(4, 6), spark: style.burst, smoke: style.core, fire: style.band, energy: style.trail, up: 1.0, speed: 5.2)
        default:
            return Burst(sparkN: n(8, 12), smokeN: n(2, 3), fireN: n(2, 3), energyN: n(2, 3), spark: style.trail, smoke: style.core, fire: style.burst, energy: style.fleck, up: 0.45, speed: 5.2)
        }
    }
}
