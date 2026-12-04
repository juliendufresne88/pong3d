import Foundation
import simd

/// Matières de vêtement. L'identifiant part au nuanceur (`extra.w`) : 1…10.
enum FouleCloth: Int {
    case cotton = 1, wool, denim, leather, silk, linen, embroidery, synthetic, fur, nylon
}

/// Motifs. Encodés avec le type de surface dans `extra.z`.
enum FoulePattern: Int {
    case plain = 0, stripe, plaid, dot, floral, geometric, ikat, bandana, houndstooth, chevron
}

/// Texture de cheveux, réaliste et distincte dans le nuanceur (anisotrope, mèches).
enum FouleHairTex: Int {
    case straight = 1, wavy, curly, coily, buzz
}

enum FouleShadeKind: Int {
    case cloth = 1, skin = 2, hair = 3
}

enum FouleHat: Int {
    case none = 0, cap, tuque, brim, ushanka, headband, ivy, beanie
}

/// Tenue d'un spectateur, tirée de la nation et de la région de la salle.
struct FouleLook {
    var skin: SIMD3<Float>
    var hair: SIMD3<Float>
    var hairTex: Int
    var shirt: SIMD3<Float>
    var pants: SIMD3<Float>
    var outer: SIMD3<Float>
    var material: Int
    var pattern: Int
    var pantsMaterial: Int
    var hat: Int
    var outerChance: Float
    var scarfChance: Float
}

/// Place d'un spectateur. Miroir Swift de `pg_stand_seat` (pong3d.h) pour le test
/// compilé sans le cœur C. Le jeu, lui, appelle le cœur.
struct FouleSeat {
    var row: Int
    var file: Int
    var slot: Int
    var x: Float
    var yBench: Float
    var z: Float
    var lod: Int
}

enum FouleStand {
    static let L: Float = 32
    static let D: Float = 36
    /// Ancien coefficient « ×10 ». Conservé pour l'effectif de référence du hall d'origine.
    static let populationScale = 10
    static let rows = 18
    static let lowerRows = 12
    static let upperRows = 6
    static let sections = 4
    static let seatsPerSection = 12
    static let lowerRiser: Float = 0.464
    static let upperRiser: Float = 0.562
    static let tread: Float = 0.800
    static let frontNosing: Float = -12.85
    static let lowerTop0: Float = 0.40
    static let footInset: Float = 0.40
    static let z0: Float = -13
    static let sectionW: Float = 5.60
    static let aisleW: Float = 1.20
    static let pitch: Float = 0.45

    /// Effectif de l'ancien hall (5 rangées, un pas large) : 204. Sert de référence historique.
    static func baselineCount() -> Int {
        let z0 = -D * 0.3
        let z1 = D * 0.3
        var n = 0
        for r in 0..<5 {
            let step: Float = r < 2 ? 0.42 : (r == 2 ? 0.52 : (r == 3 ? 0.64 : 0.82))
            var z = z0 + step * 0.5
            while z < z1 {
                n += 1
                z += step
            }
        }
        return n
    }

    static func rakeDeg(tier: Int) -> Float {
        let riser = tier == 0 ? lowerRiser : upperRiser
        return atan(riser / tread) * 180 / .pi
    }

    /// Nez (bord côté terrain), arrière, dessus. Rang 0 = le plus près et le plus bas.
    static func rowGeom(_ r: Int) -> (nosing: Float, back: Float, top: Float, foot: Float) {
        if r < lowerRows {
            let nosing = frontNosing - Float(r) * tread
            let top = lowerTop0 + Float(r) * lowerRiser
            return (nosing, nosing - tread, top, nosing - footInset)
        }
        let k = r - lowerRows
        let lowerBack = frontNosing - Float(lowerRows) * tread
        let lowerTop = lowerTop0 + Float(lowerRows - 1) * lowerRiser
        let nosing = lowerBack - Float(k) * tread
        let top = lowerTop + upperRiser + Float(k) * upperRiser
        return (nosing, nosing - tread, top, nosing - footInset)
    }

    static func benchY(_ r: Int) -> Float { rowGeom(min(max(r, 0), rows - 1)).top }
    static func benchX(_ r: Int) -> Float { rowGeom(min(max(r, 0), rows - 1)).foot }

    static func seatZ(_ section: Int, _ slot: Int) -> Float {
        var z = z0
        let seg = section * 2
        if seg > 0 {
            for i in 0..<seg { z += (i % 2 == 0) ? sectionW : aisleW }
        }
        let used = Float(seatsPerSection) * pitch
        let pad = (sectionW - used) * 0.5
        return z + pad + (Float(slot) + 0.5) * pitch
    }

    static func footOnTread(_ x: Float, _ y: Float, _ z: Float) -> Bool {
        for r in 0..<rows {
            let g = rowGeom(r)
            if x < g.back + 0.12 || x > g.nosing - 0.12 { continue }
            if abs(y - g.top) > 0.03 { continue }
            for s in 0..<sections {
                let zA = seatZ(s, 0) - pitch * 0.5 - 0.02
                let zB = seatZ(s, seatsPerSection - 1) + pitch * 0.5 + 0.02
                if z >= zA && z <= zB { return true }
            }
        }
        return false
    }

    static func seats() -> [FouleSeat] {
        var out: [FouleSeat] = []
        out.reserveCapacity(rows * sections * seatsPerSection)
        for r in 0..<rows {
            let g = rowGeom(r)
            let lod = r < 5 ? 0 : (r < 13 ? 2 : 4)
            for s in 0..<sections {
                for slot in 0..<seatsPerSection {
                    out.append(FouleSeat(row: r, file: s, slot: slot, x: g.foot, yBench: g.top,
                                         z: seatZ(s, slot), lod: lod))
                }
            }
        }
        return out
    }
}

/// Garderobe, peau et cheveux par nation (US, MX, RU, CA) et par région.
/// Les teintes sont des distributions qui se recouvrent : aucune salle n'a une seule peau.
/// `localAgitation` doit rester égal à `PG_CROWD_LOCAL_AGITATION` (1,35).
enum FouleCulture {
    static let localAgitation: Float = 1.35
    static let awayAgitation: Float = 1
    static let shadeStride = 32
    static let arenaCount = 27

    static func agitation(local: Bool) -> Float { local ? localAgitation : awayAgitation }

    static func nation(_ arena: Int) -> Int {
        if arena < 8 { return 0 }
        if arena < 13 { return 1 }
        if arena < 18 { return 2 }
        return 3
    }

    static func packShade(kind: Int, pattern: Int, material: Int) -> SIMD2<Float> {
        SIMD2<Float>(Float(kind * shadeStride + pattern), Float(material))
    }

    static func look(arena: Int, uSkin: Float, uHair: Float, uHairTex: Float, uOutfit: Float) -> FouleLook {
        let a = clampArena(arena)
        let skinW = skinWeights[a]
        let hairW = hairColorWeights[a]
        let texW = hairTexWeights[a]
        let clothes = outfits[a]
        let cloth = clothes[pick(uOutfit, clothes.map { _ in UInt8(1) })]
        return FouleLook(
            skin: tone(uSkin, skinW, skinTones),
            hair: tone(uHair, hairW, hairColors),
            hairTex: pick(uHairTex, texW) + 1,
            shirt: cloth.shirt,
            pants: cloth.pants,
            outer: cloth.outer,
            material: cloth.material,
            pattern: cloth.pattern,
            pantsMaterial: cloth.pantsMaterial,
            hat: cloth.hat,
            outerChance: cloth.outerChance,
            scarfChance: cloth.scarfChance
        )
    }

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) { if !ok { fail.append(name) } }

        check(localAgitation == 1.35 && awayAgitation == 1, "agitation 1,35 / 1")
        check(abs(localAgitation / awayAgitation - 1.35) < 0.0001, "rapport d'agitation")
        check(agitation(local: true) == localAgitation && agitation(local: false) == awayAgitation, "choix d'agitation")

        check(skinWeights.count == arenaCount && hairColorWeights.count == arenaCount, "poids par salle")
        check(hairTexWeights.count == arenaCount && outfits.count == arenaCount, "textures et tenues")
        for a in 0..<arenaCount {
            check(skinWeights[a].count == skinTones.count && skinWeights[a].reduce(0) { $0 + Int($1) } == 100, "peau \(a)")
            check(hairColorWeights[a].count == hairColors.count && hairColorWeights[a].reduce(0) { $0 + Int($1) } == 100, "cheveux \(a)")
            check(hairTexWeights[a].count == 5 && hairTexWeights[a].reduce(0) { $0 + Int($1) } == 100, "texture \(a)")
            check(outfits[a].count >= 4, "au moins 4 tenues \(a)")
            let pats = Set(outfits[a].map { $0.pattern })
            let mats = Set(outfits[a].map { $0.material })
            let shirts = Set(outfits[a].map { $0.shirt })
            check(pats.count >= 2 && mats.count >= 2 && shirts.count >= 2, "variations \(a)")
        }

        let qc = outfits[18]
        check(qc.allSatisfy { $0.hat == FouleHat.tuque.rawValue }, "Québec : tuque")
        check(qc.contains { $0.pattern == FoulePattern.plaid.rawValue }, "Québec : tartan")
        check(qc.contains { $0.material == FouleCloth.wool.rawValue }, "Québec : laine")

        let tx = outfits[3]
        check(tx.allSatisfy { $0.hat == FouleHat.brim.rawValue }, "Texas : bord western")
        check(tx.contains { $0.pattern == FoulePattern.bandana.rawValue || $0.material == FouleCloth.denim.rawValue },
              "Texas : denim ou bandana")

        let yu = outfits[8]
        check(yu.contains { $0.material == FouleCloth.embroidery.rawValue || $0.material == FouleCloth.linen.rawValue },
              "Yucatán : lin ou broderie")
        check(yu.contains { $0.pattern == FoulePattern.floral.rawValue || $0.pattern == FoulePattern.geometric.rawValue },
              "Yucatán : motif")

        let sib = outfits[13]
        check(sib.contains { $0.hat == FouleHat.ushanka.rawValue }, "Sibérie : ouchanka")
        check(sib.contains { $0.material == FouleCloth.fur.rawValue || $0.material == FouleCloth.wool.rawValue },
              "Sibérie : fourrure ou laine")

        check(outfits[14].contains { $0.material == FouleCloth.wool.rawValue }, "Moscou : laine")
        check(outfits[15].contains { $0.pattern == FoulePattern.houndstooth.rawValue }, "Saint-Pétersbourg : pied-de-poule")
        check(outfits[10].contains { $0.material == FouleCloth.synthetic.rawValue }, "Mexico : synthétique")
        check(nation(0) == 0 && nation(8) == 1 && nation(13) == 2 && nation(18) == 3, "nations")

        var light = false, deep = false
        var usTex: Set<Int> = []
        var mxStraight = 0, mxOther = 0
        var lumaUS: Float = 0, lumaMX: Float = 0, lumaRU: Float = 0
        let n = 400
        for i in 0..<n {
            let u = (Float(i) + 0.5) / Float(n)
            let us = look(arena: 0, uSkin: u, uHair: (u * 3).truncatingRemainder(dividingBy: 1), uHairTex: (u * 7).truncatingRemainder(dividingBy: 1), uOutfit: u)
            let mx = look(arena: 8, uSkin: u, uHair: u, uHairTex: u, uOutfit: u)
            let ru = look(arena: 14, uSkin: u, uHair: u, uHairTex: u, uOutfit: u)
            if us.skin.max() > 0.90 { light = true }
            if us.skin.max() < 0.30 { deep = true }
            usTex.insert(us.hairTex)
            lumaUS += luma(us.skin)
            lumaMX += luma(mx.skin)
            lumaRU += luma(ru.skin)
            if mx.hairTex <= FouleHairTex.wavy.rawValue { mxStraight += 1 } else { mxOther += 1 }
            let again = look(arena: 0, uSkin: u, uHair: (u * 3).truncatingRemainder(dividingBy: 1), uHairTex: (u * 7).truncatingRemainder(dividingBy: 1), uOutfit: u)
            if us.skin != again.skin || us.hairTex != again.hairTex || us.material != again.material || us.pattern != again.pattern {
                fail.append("déterminisme \(i)")
                break
            }
        }
        check(light && deep, "États-Unis : peaux claires et profondes")
        check(usTex.contains(FouleHairTex.straight.rawValue) && usTex.contains(FouleHairTex.coily.rawValue),
              "États-Unis : cheveux lisses et crépus")
        check(mxStraight > mxOther, "Mexique : surtout lisse et ondulé")
        check(lumaRU > lumaUS && lumaUS > lumaMX, "teintes moyennes RU > US > MX, distributions larges")

        let base = FouleStand.baselineCount()
        let seats = FouleStand.seats()
        check(base == 204, "effectif de référence \(base)")
        check(seats.count == FouleStand.rows * FouleStand.sections * FouleStand.seatsPerSection,
              "places \(seats.count)")
        check(seats.map(\.row).max() == FouleStand.rows - 1, "rangées jusqu'en haut")
        let lo = FouleStand.rakeDeg(tier: 0)
        let hi = FouleStand.rakeDeg(tier: 1)
        check(lo >= 30 && lo <= 45, "râteau bas \(lo)")
        check(hi >= 30 && hi <= 45 && hi <= 40, "râteau haut \(hi)")
        check(lo < hi, "le balcon est un peu plus raide")
        let topY = seats.map(\.yBench).max() ?? 0
        check(topY > 6 && topY < 12, "gradins vers le plafond, sans le traverser")
        let front = seats.filter { $0.row == 0 }
        let rear = seats.filter { $0.row == FouleStand.rows - 1 }
        check((front.map(\.x).max() ?? 0) > (rear.map(\.x).max() ?? 0), "le premier rang est le plus près du terrain")
        check((front.map(\.yBench).max() ?? 0) < (rear.map(\.yBench).min() ?? 0), "le fond est plus haut")
        check(seats.allSatisfy { FouleStand.footOnTread($0.x, $0.yBench, $0.z) }, "pieds sur le giron")
        let lod0 = seats.filter { $0.lod == 0 }.count
        let lod4 = seats.filter { $0.lod == 4 }.count
        check(lod0 > 0 && lod4 > 0 && lod0 < seats.count, "niveaux de détail")

        let packed = packShade(kind: FouleShadeKind.cloth.rawValue, pattern: FoulePattern.plaid.rawValue, material: FouleCloth.wool.rawValue)
        check(packed.x == Float(FouleShadeKind.cloth.rawValue * shadeStride + FoulePattern.plaid.rawValue), "encodage motif")
        check(packed.y == Float(FouleCloth.wool.rawValue), "encodage matière")
        let hair = packShade(kind: FouleShadeKind.hair.rawValue, pattern: 0, material: FouleHairTex.coily.rawValue)
        check(Int(hair.x) / shadeStride == FouleShadeKind.hair.rawValue, "encodage cheveux")
        return fail
    }

    // MARK: - Données

    private struct Outfit {
        var shirt, pants, outer: SIMD3<Float>
        var material: Int
        var pattern: Int
        var pantsMaterial: Int
        var hat: Int
        var outerChance: Float
        var scarfChance: Float
    }

    private static let skinTones: [SIMD3<Float>] = [
        SIMD3(0.96, 0.84, 0.74),
        SIMD3(0.90, 0.74, 0.60),
        SIMD3(0.83, 0.64, 0.48),
        SIMD3(0.72, 0.52, 0.38),
        SIMD3(0.58, 0.40, 0.28),
        SIMD3(0.45, 0.30, 0.20),
        SIMD3(0.33, 0.21, 0.14),
        SIMD3(0.22, 0.14, 0.10)
    ]

    private static let hairColors: [SIMD3<Float>] = [
        SIMD3(0.07, 0.05, 0.04),
        SIMD3(0.16, 0.09, 0.05),
        SIMD3(0.33, 0.18, 0.09),
        SIMD3(0.52, 0.34, 0.16),
        SIMD3(0.74, 0.58, 0.30),
        SIMD3(0.52, 0.20, 0.10),
        SIMD3(0.48, 0.12, 0.07),
        SIMD3(0.78, 0.76, 0.72)
    ]

    /// Huit poids (clair → profond) sommant à 100, une ligne par salle.
    private static let skinWeights: [[UInt8]] = [
        [10, 14, 16, 16, 14, 12, 10, 8],  // New York
        [6, 12, 16, 16, 16, 14, 12, 8],   // Arizona
        [8, 14, 16, 16, 14, 12, 12, 8],   // Californie
        [6, 12, 16, 16, 16, 14, 12, 8],   // Texas
        [8, 14, 16, 16, 14, 12, 12, 8],   // Floride
        [10, 14, 16, 16, 14, 12, 10, 8],  // Illinois
        [12, 16, 16, 16, 14, 12, 8, 6],   // Massachusetts
        [8, 14, 16, 16, 16, 12, 10, 8],   // Colorado
        [2, 6, 12, 18, 22, 20, 14, 6],    // Yucatán
        [3, 8, 14, 18, 20, 18, 12, 7],    // Jalisco
        [3, 8, 14, 18, 20, 18, 12, 7],    // Mexico
        [4, 10, 16, 20, 20, 16, 10, 4],   // Nuevo León
        [2, 6, 12, 16, 22, 20, 14, 8],    // Oaxaca
        [18, 26, 22, 14, 8, 6, 4, 2],     // Sibérie
        [14, 22, 22, 16, 10, 8, 5, 3],    // Moscou
        [16, 24, 22, 16, 10, 6, 4, 2],    // Saint-Pétersbourg
        [8, 16, 20, 18, 14, 12, 8, 4],    // Tatarstan
        [14, 22, 22, 16, 12, 8, 4, 2],    // Oural
        [12, 18, 18, 16, 14, 10, 8, 4],   // Québec
        [8, 14, 16, 16, 14, 12, 12, 8],   // Colombie-Britannique
        [8, 14, 16, 16, 14, 12, 12, 8],   // Ontario
        [10, 16, 16, 16, 14, 12, 10, 6],  // Alberta
        [10, 16, 18, 16, 14, 12, 8, 6],   // Manitoba
        [12, 18, 18, 16, 14, 10, 8, 4],   // Nouvelle-Écosse
        [12, 18, 18, 16, 14, 10, 8, 4],   // Nouveau-Brunswick
        [10, 16, 18, 16, 14, 12, 8, 6],   // Saskatchewan
        [14, 20, 18, 16, 12, 10, 6, 4]    // Terre-Neuve
    ]

    /// Noir, brun foncé, brun, châtain, blond, auburn, roux, gris.
    private static let hairColorWeights: [[UInt8]] = [
        [18, 18, 16, 12, 12, 8, 6, 10],
        [22, 20, 16, 12, 12, 6, 4, 8],
        [16, 16, 14, 12, 18, 8, 6, 10],
        [20, 18, 16, 12, 14, 8, 4, 8],
        [16, 16, 14, 12, 16, 8, 6, 12],
        [18, 18, 16, 14, 10, 8, 6, 10],
        [12, 16, 16, 14, 14, 12, 8, 8],
        [16, 18, 16, 14, 16, 8, 4, 8],
        [42, 28, 14, 6, 2, 2, 1, 5],
        [38, 28, 16, 8, 2, 2, 1, 5],
        [36, 26, 16, 8, 3, 3, 2, 6],
        [34, 26, 18, 10, 4, 2, 1, 5],
        [44, 28, 12, 6, 2, 2, 1, 5],
        [8, 14, 18, 16, 22, 8, 6, 8],
        [14, 18, 18, 14, 14, 8, 6, 8],
        [10, 16, 18, 16, 18, 8, 6, 8],
        [28, 24, 18, 10, 6, 4, 4, 6],
        [16, 20, 18, 14, 12, 6, 4, 10],
        [14, 18, 18, 14, 10, 12, 8, 6],
        [16, 16, 14, 12, 16, 8, 6, 12],
        [16, 18, 16, 12, 12, 8, 6, 12],
        [12, 16, 16, 14, 20, 8, 6, 8],
        [14, 18, 16, 14, 16, 8, 6, 8],
        [12, 16, 16, 14, 14, 12, 8, 8],
        [12, 16, 16, 14, 14, 12, 8, 8],
        [14, 16, 16, 14, 18, 8, 6, 8],
        [16, 18, 16, 14, 12, 10, 6, 8]
    ]

    /// Lisse, ondulé, bouclé, crépu, ras.
    private static let hairTexWeights: [[UInt8]] = [
        [28, 24, 22, 16, 10], [30, 24, 20, 16, 10], [26, 24, 22, 16, 12], [30, 26, 20, 14, 10],
        [26, 24, 22, 16, 12], [28, 24, 22, 16, 10], [30, 26, 20, 14, 10], [28, 26, 20, 14, 12],
        [48, 32, 12, 4, 4], [46, 32, 14, 4, 4], [42, 30, 16, 6, 6], [44, 32, 14, 5, 5],
        [50, 30, 12, 4, 4],
        [52, 30, 10, 2, 6], [46, 32, 12, 4, 6], [48, 32, 12, 3, 5], [40, 32, 16, 6, 6],
        [48, 30, 12, 4, 6],
        [34, 28, 18, 12, 8], [28, 24, 22, 16, 10], [28, 24, 22, 16, 10], [32, 26, 20, 12, 10],
        [32, 26, 20, 12, 10], [34, 28, 18, 12, 8], [34, 28, 18, 12, 8], [32, 28, 18, 12, 10],
        [36, 28, 16, 10, 10]
    ]

    private static let outfits: [[Outfit]] = makeOutfits()

    private static func makeOutfits() -> [[Outfit]] {
        let navy = SIMD3<Float>(0.10, 0.16, 0.34)
        let red = SIMD3<Float>(0.70, 0.10, 0.12)
        let denim = SIMD3<Float>(0.18, 0.28, 0.48)
        let white = SIMD3<Float>(0.93, 0.92, 0.88)
        let black = SIMD3<Float>(0.10, 0.10, 0.12)
        let cream = SIMD3<Float>(0.88, 0.82, 0.70)
        let gold = SIMD3<Float>(0.78, 0.62, 0.22)
        let forest = SIMD3<Float>(0.12, 0.32, 0.22)
        let orange = SIMD3<Float>(0.78, 0.38, 0.12)
        let pink = SIMD3<Float>(0.78, 0.40, 0.48)
        let terr = SIMD3<Float>(0.62, 0.32, 0.22)
        let indigo = SIMD3<Float>(0.16, 0.16, 0.42)
        let grey = SIMD3<Float>(0.45, 0.46, 0.48)
        let fur = SIMD3<Float>(0.42, 0.30, 0.18)
        let ice = SIMD3<Float>(0.75, 0.82, 0.86)
        let jeans = SIMD3<Float>(0.16, 0.20, 0.30)
        let woolPants = SIMD3<Float>(0.22, 0.18, 0.16)
        let khaki = SIMD3<Float>(0.48, 0.40, 0.28)

        func fit(_ shirt: SIMD3<Float>, _ pants: SIMD3<Float>, _ outer: SIMD3<Float>,
                 _ mat: FouleCloth, _ pat: FoulePattern, _ pantsMat: FouleCloth,
                 _ hat: FouleHat, _ outerP: Float, _ scarfP: Float) -> Outfit {
            Outfit(shirt: shirt, pants: pants, outer: outer, material: mat.rawValue, pattern: pat.rawValue,
                   pantsMaterial: pantsMat.rawValue, hat: hat.rawValue, outerChance: outerP, scarfChance: scarfP)
        }
        let C = FouleCloth.self
        let P = FoulePattern.self
        let H = FouleHat.self
        return [
            /* New York */
            [fit(black, jeans, navy, C.wool, P.plain, C.denim, H.beanie, 0.7, 0.45),
             fit(navy, black, grey, C.wool, P.stripe, C.wool, H.cap, 0.55, 0.3),
             fit(red, jeans, black, C.synthetic, P.stripe, C.denim, H.cap, 0.35, 0.15),
             fit(white, black, black, C.leather, P.plain, C.denim, H.beanie, 0.4, 0.2)],
            /* Arizona */
            [fit(terr, khaki, denim, C.denim, P.geometric, C.cotton, H.brim, 0.35, 0.05),
             fit(cream, jeans, terr, C.cotton, P.geometric, C.denim, H.brim, 0.3, 0.05),
             fit(white, khaki, orange, C.linen, P.stripe, C.cotton, H.cap, 0.2, 0.02),
             fit(indigo, jeans, denim, C.denim, P.plain, C.denim, H.brim, 0.4, 0.05)],
            /* Californie */
            [fit(white, khaki, ice, C.linen, P.plain, C.cotton, H.cap, 0.25, 0.02),
             fit(orange, jeans, navy, C.synthetic, P.stripe, C.nylon, H.cap, 0.3, 0.02),
             fit(cream, khaki, white, C.cotton, P.floral, C.linen, H.headband, 0.15, 0.02),
             fit(navy, jeans, grey, C.nylon, P.chevron, C.denim, H.cap, 0.4, 0.05)],
            /* Texas */
            [fit(denim, jeans, terr, C.denim, P.bandana, C.denim, H.brim, 0.45, 0.08),
             fit(white, jeans, denim, C.cotton, P.stripe, C.denim, H.brim, 0.4, 0.05),
             fit(red, khaki, denim, C.cotton, P.plaid, C.denim, H.brim, 0.35, 0.08),
             fit(cream, jeans, terr, C.leather, P.plain, C.denim, H.brim, 0.5, 0.05)],
            /* Floride */
            [fit(white, khaki, ice, C.linen, P.floral, C.linen, H.cap, 0.15, 0.0),
             fit(pink, white, orange, C.cotton, P.floral, C.cotton, H.headband, 0.1, 0.0),
             fit(navy, khaki, white, C.synthetic, P.stripe, C.cotton, H.cap, 0.2, 0.0),
             fit(cream, jeans, ice, C.linen, P.dot, C.cotton, H.cap, 0.15, 0.02)],
            /* Illinois */
            [fit(navy, jeans, black, C.wool, P.plain, C.denim, H.beanie, 0.75, 0.5),
             fit(red, black, navy, C.synthetic, P.stripe, C.wool, H.cap, 0.4, 0.25),
             fit(denim, jeans, grey, C.denim, P.plain, C.denim, H.cap, 0.45, 0.3),
             fit(forest, woolPants, red, C.wool, P.plaid, C.wool, H.beanie, 0.6, 0.4)],
            /* Massachusetts */
            [fit(navy, khaki, grey, C.wool, P.houndstooth, C.wool, H.ivy, 0.7, 0.4),
             fit(cream, navy, navy, C.wool, P.plain, C.wool, H.ivy, 0.65, 0.35),
             fit(red, jeans, navy, C.cotton, P.stripe, C.denim, H.cap, 0.4, 0.2),
             fit(forest, khaki, grey, C.wool, P.plaid, C.wool, H.ivy, 0.55, 0.3)],
            /* Colorado */
            [fit(forest, jeans, orange, C.synthetic, P.plain, C.nylon, H.beanie, 0.6, 0.2),
             fit(navy, khaki, grey, C.nylon, P.chevron, C.denim, H.cap, 0.55, 0.15),
             fit(red, jeans, forest, C.wool, P.plaid, C.denim, H.beanie, 0.5, 0.25),
             fit(cream, jeans, navy, C.fleece(), P.plain, C.denim, H.beanie, 0.45, 0.15)],
            /* Yucatán */
            [fit(white, cream, white, C.linen, P.stripe, C.linen, H.none, 0.15, 0.02),
             fit(white, white, pink, C.embroidery, P.floral, C.cotton, H.headband, 0.35, 0.05),
             fit(terr, cream, gold, C.cotton, P.geometric, C.linen, H.brim, 0.2, 0.02),
             fit(indigo, white, white, C.linen, P.plain, C.cotton, H.none, 0.1, 0.0)],
            /* Jalisco */
            [fit(black, black, gold, C.embroidery, P.floral, C.wool, H.brim, 0.55, 0.1),
             fit(white, jeans, red, C.cotton, P.stripe, C.denim, H.brim, 0.3, 0.05),
             fit(terr, khaki, black, C.leather, P.plain, C.cotton, H.brim, 0.4, 0.05),
             fit(red, black, white, C.cotton, P.geometric, C.wool, H.cap, 0.25, 0.05)],
            /* Mexico */
            [fit(black, jeans, grey, C.synthetic, P.chevron, C.denim, H.cap, 0.4, 0.08),
             fit(white, black, red, C.cotton, P.stripe, C.denim, H.cap, 0.3, 0.05),
             fit(navy, jeans, black, C.synthetic, P.geometric, C.nylon, H.beanie, 0.35, 0.1),
             fit(terr, khaki, denim, C.denim, P.plain, C.cotton, H.cap, 0.25, 0.05)],
            /* Nuevo León */
            [fit(denim, jeans, grey, C.denim, P.plain, C.denim, H.cap, 0.55, 0.05),
             fit(navy, jeans, orange, C.nylon, P.stripe, C.denim, H.cap, 0.5, 0.05),
             fit(grey, black, denim, C.cotton, P.plain, C.denim, H.brim, 0.35, 0.02),
             fit(white, jeans, terr, C.leather, P.plain, C.cotton, H.cap, 0.3, 0.02)],
            /* Oaxaca */
            [fit(white, indigo, pink, C.embroidery, P.floral, C.cotton, H.none, 0.4, 0.08),
             fit(red, black, gold, C.embroidery, P.geometric, C.wool, H.headband, 0.35, 0.1),
             fit(terr, cream, white, C.cotton, P.geometric, C.linen, H.none, 0.2, 0.05),
             fit(indigo, white, red, C.linen, P.ikat, C.cotton, H.brim, 0.25, 0.05)],
            /* Sibérie */
            [fit(grey, woolPants, fur, C.fur, P.plain, C.wool, H.ushanka, 0.9, 0.7),
             fit(navy, black, fur, C.wool, P.plain, C.wool, H.ushanka, 0.85, 0.65),
             fit(forest, woolPants, grey, C.wool, P.plaid, C.wool, H.ushanka, 0.8, 0.6),
             fit(black, jeans, navy, C.nylon, P.plain, C.wool, H.beanie, 0.75, 0.55)],
            /* Moscou */
            [fit(black, black, grey, C.wool, P.plain, C.wool, H.beanie, 0.8, 0.45),
             fit(red, black, navy, C.synthetic, P.stripe, C.nylon, H.cap, 0.4, 0.2),
             fit(navy, grey, fur, C.leather, P.plain, C.wool, H.ushanka, 0.55, 0.35),
             fit(cream, navy, black, C.wool, P.houndstooth, C.wool, H.ivy, 0.6, 0.3)],
            /* Saint-Pétersbourg */
            [fit(navy, grey, cream, C.wool, P.houndstooth, C.wool, H.ivy, 0.75, 0.5),
             fit(black, black, grey, C.wool, P.plain, C.wool, H.beanie, 0.7, 0.45),
             fit(ice, navy, white, C.wool, P.stripe, C.wool, H.ivy, 0.65, 0.55),
             fit(red, black, fur, C.leather, P.plain, C.wool, H.ushanka, 0.4, 0.3)],
            /* Tatarstan */
            [fit(forest, black, gold, C.embroidery, P.geometric, C.wool, H.brim, 0.5, 0.25),
             fit(greenSoft(), cream, red, C.wool, P.geometric, C.cotton, H.cap, 0.4, 0.2),
             fit(white, jeans, forest, C.cotton, P.ikat, C.denim, H.none, 0.3, 0.15),
             fit(navy, black, grey, C.synthetic, P.stripe, C.nylon, H.beanie, 0.45, 0.2)],
            /* Oural */
            [fit(grey, jeans, orange, C.nylon, P.plain, C.denim, H.cap, 0.7, 0.3),
             fit(navy, woolPants, black, C.wool, P.plain, C.wool, H.beanie, 0.65, 0.4),
             fit(denim, jeans, grey, C.denim, P.stripe, C.denim, H.cap, 0.4, 0.15),
             fit(black, black, fur, C.wool, P.plain, C.wool, H.ushanka, 0.55, 0.35)],
            /* Québec */
            [fit(red, jeans, navy, C.wool, P.plaid, C.denim, H.tuque, 0.8, 0.7),
             fit(navy, black, red, C.synthetic, P.stripe, C.wool, H.tuque, 0.55, 0.45),
             fit(forest, jeans, cream, C.wool, P.plaid, C.denim, H.tuque, 0.75, 0.65),
             fit(white, navy, red, C.fleece(), P.plain, C.nylon, H.tuque, 0.6, 0.5)],
            /* Colombie-Britannique */
            [fit(forest, jeans, ice, C.nylon, P.plain, C.denim, H.beanie, 0.7, 0.35),
             fit(navy, khaki, forest, C.wool, P.plaid, C.wool, H.tuque, 0.6, 0.4),
             fit(denim, jeans, grey, C.denim, P.plain, C.denim, H.cap, 0.4, 0.15),
             fit(cream, jeans, forest, C.fleece(), P.chevron, C.nylon, H.beanie, 0.5, 0.2)],
            /* Ontario */
            [fit(navy, jeans, red, C.synthetic, P.stripe, C.denim, H.cap, 0.45, 0.3),
             fit(black, jeans, grey, C.wool, P.plain, C.wool, H.beanie, 0.65, 0.4),
             fit(denim, black, navy, C.denim, P.plain, C.denim, H.cap, 0.35, 0.2),
             fit(white, khaki, red, C.cotton, P.stripe, C.cotton, H.tuque, 0.4, 0.25)],
            /* Alberta */
            [fit(denim, jeans, orange, C.denim, P.plain, C.denim, H.brim, 0.45, 0.25),
             fit(navy, khaki, grey, C.fleece(), P.chevron, C.nylon, H.beanie, 0.6, 0.35),
             fit(red, jeans, forest, C.wool, P.plaid, C.denim, H.tuque, 0.55, 0.4),
             fit(cream, jeans, navy, C.nylon, P.plain, C.denim, H.cap, 0.4, 0.2)],
            /* Manitoba */
            [fit(red, jeans, navy, C.wool, P.plaid, C.denim, H.tuque, 0.8, 0.6),
             fit(grey, woolPants, fur, C.nylon, P.plain, C.wool, H.beanie, 0.75, 0.55),
             fit(denim, jeans, forest, C.denim, P.plain, C.denim, H.cap, 0.4, 0.25),
             fit(navy, black, red, C.fleece(), P.stripe, C.wool, H.tuque, 0.6, 0.45)],
            /* Nouvelle-Écosse */
            [fit(navy, jeans, gold, C.wool, P.stripe, C.wool, H.beanie, 0.7, 0.5),
             fit(cream, navy, red, C.wool, P.plain, C.cotton, H.ivy, 0.55, 0.4),
             fit(forest, khaki, navy, C.nylon, P.plain, C.denim, H.cap, 0.5, 0.3),
             fit(white, jeans, navy, C.cotton, P.dot, C.denim, H.beanie, 0.35, 0.25)],
            /* Nouveau-Brunswick */
            [fit(gold, navy, red, C.wool, P.plaid, C.wool, H.tuque, 0.65, 0.45),
             fit(navy, jeans, gold, C.cotton, P.stripe, C.denim, H.cap, 0.4, 0.3),
             fit(red, black, navy, C.wool, P.plain, C.wool, H.beanie, 0.6, 0.4),
             fit(forest, khaki, cream, C.cotton, P.plaid, C.cotton, H.tuque, 0.5, 0.35)],
            /* Saskatchewan */
            [fit(denim, jeans, gold, C.denim, P.plain, C.denim, H.brim, 0.4, 0.3),
             fit(gold, khaki, forest, C.cotton, P.plaid, C.cotton, H.cap, 0.35, 0.25),
             fit(navy, jeans, grey, C.fleece(), P.chevron, C.nylon, H.tuque, 0.6, 0.45),
             fit(red, jeans, denim, C.wool, P.plaid, C.denim, H.beanie, 0.55, 0.4)],
            /* Terre-Neuve */
            [fit(navy, jeans, gold, C.wool, P.cable(), C.wool, H.tuque, 0.8, 0.6),
             fit(grey, black, navy, C.nylon, P.plain, C.wool, H.beanie, 0.75, 0.55),
             fit(cream, navy, red, C.wool, P.stripe, C.wool, H.tuque, 0.65, 0.5),
             fit(forest, jeans, grey, C.wool, P.plaid, C.denim, H.tuque, 0.7, 0.5)]
        ]
    }

    private static func clampArena(_ arena: Int) -> Int {
        if arena < 0 || arena >= arenaCount { return 0 }
        return arena
    }

    private static func pick(_ u: Float, _ weights: [UInt8]) -> Int {
        let sum = weights.reduce(0) { $0 + Int($1) }
        if sum <= 0 { return 0 }
        var t = Int((min(max(u, 0), 0.9999) * Float(sum)).rounded(.down))
        if t >= sum { t = sum - 1 }
        if t < 0 { t = 0 }
        var acc = 0
        for (i, w) in weights.enumerated() {
            acc += Int(w)
            if t < acc { return i }
        }
        return weights.count - 1
    }

    private static func tone(_ u: Float, _ weights: [UInt8], _ palette: [SIMD3<Float>]) -> SIMD3<Float> {
        let i = pick(u, weights)
        let sum = weights.reduce(0) { $0 + Int($1) }
        let x = min(max(u, 0), 0.9999) * Float(sum)
        let frac = x - Float(Int(x.rounded(.down)))
        let nxt = min(i + 1, palette.count - 1)
        return palette[i] + (palette[nxt] - palette[i]) * (frac * 0.35)
    }

    private static func luma(_ c: SIMD3<Float>) -> Float {
        c.x * 0.2126 + c.y * 0.7152 + c.z * 0.0722
    }
}

private extension FouleCloth {
    static func fleece() -> FouleCloth { .synthetic }
}

private extension FoulePattern {
    static func cable() -> FoulePattern { .chevron }
}

private extension SIMD3 where Scalar == Float {
    func max() -> Float { Swift.max(x, Swift.max(y, z)) }
}

private func greenSoft() -> SIMD3<Float> { SIMD3(0.15, 0.42, 0.28) }
