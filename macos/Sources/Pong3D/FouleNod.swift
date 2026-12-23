import Foundation
import simd

/// Clin d'œil « légalisation », Hard as Fuck seulement.
/// Même foule instanciée que le reste des gradins : pas de texture nouvelle,
/// pas de particule allouée dans la boucle. Les ancres sont choisies dans le
/// coin des gradins que la caméra trois-quarts (œil 5,6 / 8 / 16, cible 0 / 1,2 / 0)
/// voit déjà, à distance de jeu, sans plan rapproché.
///
/// Pays dont l'usage récréatif adulte est légal au niveau national, et dont le
/// drapeau est agité. Ordre chronologique. Les drapeaux sont stylisés (bandes
/// et croix), pas des marques.
///
/// - Uruguay, décembre 2013 (loi 19.172) : usage, culture et vente encadrés.
/// - Géorgie, 30 juillet 2018 : la Cour constitutionnelle légalise l'usage
///   personnel. Pas de vente. Drapeau inclus : c'est une légalisation nationale
///   de l'usage, pas un commerce.
/// - Afrique du Sud, 18 septembre 2018 (Cour constitutionnelle, Prince) puis
///   Cannabis for Private Purposes Act (2024) : possession, usage et culture
///   privés légaux. La vente commerciale reste interdite. Drapeau inclus.
/// - Canada, 17 octobre 2018 (Cannabis Act) : usage et vente. Au Québec la
///   vente passe par une société d'État. Les partisans canadiens agitent le
///   drapeau dans les salles du Canada (arènes 18…26). Ailleurs, il rejoint
///   la tribune mixte.
/// - Malte, 14 décembre 2021 : possession, culture, associations sans but lucratif.
/// - Luxembourg, 21 juillet 2023 : culture à la maison et usage personnel.
/// - Allemagne, 1er avril 2024 (CanG) : possession, culture, clubs.
/// - Tchéquie, 1er janvier 2026 : possession (25 g en public, 100 g chez soi)
///   et trois plants pour les 21 ans et plus.
///
/// Hors gradins, et pourquoi :
/// - Mexique : la Cour (déclaration générale de 2021) protège la possession et
///   la culture personnelles avec permis. Il n'y a pas de loi nationale qui
///   organise l'usage récréatif. Pas de drapeau.
/// - Thaïlande : dépénalisation en 2022, puis retour au régime médical en 2025
///   (produits au-dessus de 0,2 % de THC sur ordonnance). Pas de drapeau.
///
/// La rangée du passage (salle Québec, arène 18) ne contient aucun modèle
/// enfant. Un cône taille lisible passe de main en main entre 5 adultes, au
/// tempo de la ola (`waveAngular`). Chaque remise soulève un peu le bras et
/// incline la tête. Pas de texte sur l'objet.
enum FouleNod {
    static let quebecArena = 18
    static let waveAngular: Float = 2.15
    static let passPeriod: Float = 2 * Float.pi / waveAngular
    static let passCount = 5
    /// Avant : cylindre 0,02 × 0,02 × 0,15 m, deux volutes de 0,012 × 0,05 m.
    /// À ~30 m, il faut cette taille pour séparer le cône, le filtre et la braise
    /// au trois-quarts et de côté, sans zoomer.
    static let jointLength: Float = 2.20
    static let jointWide: Float = 0.38
    static let jointNarrow: Float = 0.11
    static let jointFilterLength: Float = 0.26
    static let jointFilterDiameter: Float = 0.15
    static let jointSegments = 6
    static let smokeCount = 8
    static let smokeRise: Float = 1.80
    /// Braise au-dessus de 1 : la cible RGBA16F la garde, un bloom ultérieur la prend.
    static let emberHDR = SIMD3<Float>(3.4, 1.15, 0.28)
    static let paperLight = SIMD3<Float>(0.95, 0.92, 0.86)
    static let paperShade = SIMD3<Float>(0.86, 0.82, 0.74)
    static let filterColor = SIMD3<Float>(0.62, 0.48, 0.32)
    static let leafletCount = 7
    static let bannerCount = 3
    /// Le disque de Mars porte une feuille stylisée. Jamais un objet de consommation.
    static let marsShowsLeaf = true
    static let marsShowsJoint = false

    static let passRow = 1
    static let passFile = 0
    static let passSlot0 = 10

    static let signRow = 1
    static let signFile = 0
    static let signSlot = 18

    static let pocketRow = 0
    static let pocketFile = 1
    static let pocketSlot0 = 0

    static let canadaRow = 0
    static let canadaFile = 0
    static let canadaSlot0 = 22
    static let canadaShowcase = 4

    enum Nod: UInt8 {
        case none = 0, pass = 1, sign = 2, pocket = 3, canada = 4
    }

    /// Ordre de déclaration = ordre chronologique.
    enum Flag: UInt8, CaseIterable {
        case uruguay = 1
        case georgia
        case southAfrica
        case canada
        case malta
        case luxembourg
        case germany
        case czechia
    }

    struct Plate {
        var x, y, z, w, h: Float
    }

    static let gSp: UInt8 = 0
    static let gA: UInt8 = 1
    static let gD: UInt8 = 2
    static let gE: UInt8 = 3
    static let gG: UInt8 = 4
    static let gI: UInt8 = 5
    static let gL: UInt8 = 6
    static let gM: UInt8 = 7
    static let gN: UInt8 = 8
    static let gO: UInt8 = 9
    static let gP: UInt8 = 10
    static let gS: UInt8 = 11
    static let gT: UInt8 = 12
    static let gU: UInt8 = 13
    static let g0: UInt8 = 14
    static let g1: UInt8 = 15
    static let g2: UInt8 = 16
    static let g8: UInt8 = 17
    static let gEacc: UInt8 = 18

    /// « LÉGALISATION » / « MONDIALE » — tifo, deux lignes.
    static let lineLegalisation: [UInt8] = [gL, gEacc, gG, gA, gL, gI, gS, gA, gT, gI, gO, gN]
    static let lineMondiale: [UInt8] = [gM, gO, gN, gD, gI, gA, gL, gE]
    /// « LÉGAL » / « DEPUIS 2018 » — pancarte verte, société d'État nulle part écrite.
    static let lineLegal: [UInt8] = [gL, gEacc, gG, gA, gL]
    static let lineDepuis: [UInt8] = [gD, gE, gP, gU, gI, gS, gSp, g2, g0, g1, g8]

    static let banners: [Plate] = makeBanners()
    static let signPlate: Plate = Plate(
        x: FouleStand.benchX(signRow) + 0.28,
        y: 2.15,
        z: seatZ(signSlot),
        w: 1.70,
        h: 0.55
    )
    static let marsCenter = SIMD3<Float>(FouleStand.benchX(2) + 0.70, 2.15, seatZ(28))
    static let marsRadius: Float = 0.34

    static func isCanadaArena(_ arena: Int) -> Bool {
        FouleCulture.nation(arena) == 3
    }

    static func rowIsAdultOnly(arena: Int, row: Int) -> Bool {
        arena == quebecArena && row == passRow
    }

    static func seatZ(_ slot: Int) -> Float {
        let step: Float = 0.35
        return -FouleStand.D * 0.42 + step * 0.5 + Float(slot) * step
    }

    static func seatX(row: Int, file: Int) -> Float {
        FouleStand.benchX(row) + Float(file) * 0.22
    }

    static func pocketCount(_ arena: Int) -> Int {
        Flag.allCases.count - (isCanadaArena(arena) ? 1 : 0)
    }

    static func pocketFlagId(_ arena: Int, _ index: Int) -> UInt8 {
        var i = 0
        for flag in Flag.allCases {
            if isCanadaArena(arena) && flag == .canada { continue }
            if i == index { return flag.rawValue }
            i += 1
        }
        return 0
    }

    static func role(arena: Int, row: Int, file: Int, slot: Int) -> (nod: UInt8, flag: UInt8) {
        if arena == quebecArena && row == passRow && file == passFile
            && slot >= passSlot0 && slot < passSlot0 + passCount {
            return (Nod.pass.rawValue, 0)
        }
        if arena == quebecArena && row == signRow && file == signFile && slot == signSlot {
            return (Nod.sign.rawValue, 0)
        }
        if row == pocketRow && file == pocketFile && slot >= pocketSlot0 {
            let i = slot - pocketSlot0
            if i < pocketCount(arena) {
                return (Nod.pocket.rawValue, pocketFlagId(arena, i))
            }
        }
        if isCanadaArena(arena) && row == canadaRow && file == canadaFile
            && slot >= canadaSlot0 && slot < canadaSlot0 + canadaShowcase {
            return (Nod.canada.rawValue, Flag.canada.rawValue)
        }
        return (0, 0)
    }

    /// 1 au moment où le cône est dans cette main, 0 entre deux remises.
    static func passCheer(time: Float, z: Float) -> Float {
        let slotF = (z - seatZ(passSlot0)) / 0.35
        let u = time / passPeriod - slotF
        let dist = abs(sin(u * Float.pi))
        let k = 1 - dist / 0.35
        return k > 0 ? k : 0
    }

    /// `frac` brut 0…1, puis le lissé utilisé pour la position.
    static func passPhase(_ time: Float, count: Int) -> (Int, Int, Float, Float) {
        let n = max(count, 1)
        var x = (time / passPeriod).truncatingRemainder(dividingBy: Float(n))
        if x < 0 { x += Float(n) }
        let i0 = min(n - 1, Int(x))
        let frac = min(1, max(0, x - Float(i0)))
        let i1 = (i0 + 1) % n
        let s = frac * frac * (3 - 2 * frac)
        return (i0, i1, s, frac)
    }

    /// 3×5, bit 0 = haut-gauche. L'accent de É est dessiné au-dessus, hors du masque.
    static func glyphBits(_ g: UInt8) -> UInt16 {
        switch g {
        case gA: return 23530
        case gD: return 15211
        case gE, gEacc: return 29391
        case gG: return 27471
        case gI: return 29847
        case gL: return 29257
        case gM: return 23421
        case gN: return 23549
        case gO, g0: return 31599
        case gP: return 4843
        case gS: return 31183
        case gT: return 9367
        case gU: return 31597
        case g1: return 29843
        case g2: return 29671
        case g8: return 31727
        default: return 0
        }
    }

    static func spelling(_ line: [UInt8]) -> String {
        var s = ""
        for g in line {
            switch g {
            case gSp: s += " "
            case gA: s += "A"
            case gD: s += "D"
            case gE: s += "E"
            case gG: s += "G"
            case gI: s += "I"
            case gL: s += "L"
            case gM: s += "M"
            case gN: s += "N"
            case gO: s += "O"
            case gP: s += "P"
            case gS: s += "S"
            case gT: s += "T"
            case gU: s += "U"
            case g0: s += "0"
            case g1: s += "1"
            case g2: s += "2"
            case g8: s += "8"
            case gEacc: s += "É"
            default: s += "?"
            }
        }
        return s
    }

    static func inTroisQuarts(_ p: SIMD3<Float>, margin: Float = 0.98) -> Bool {
        let eye = SIMD3<Float>(5.6, 8, 16)
        let target = SIMD3<Float>(0, 1.2, 0)
        let look = simd_normalize(target - eye)
        let right = simd_normalize(simd_cross(look, SIMD3<Float>(0, 1, 0)))
        let camUp = simd_normalize(simd_cross(right, look))
        let v = p - eye
        let depth = simd_dot(v, look)
        if depth < 0.2 { return false }
        let hf: Float = 25 * .pi / 180
        let vf = atan(tan(hf) * 9 / 16)
        let ndcX = simd_dot(v, right) / depth / tan(hf)
        let ndcY = simd_dot(v, camUp) / depth / tan(vf)
        return abs(ndcX) < margin && abs(ndcY) < margin
    }

    static func runSelfTest() -> [String] {
        var fail: [String] = []
        func check(_ ok: Bool, _ name: String) { if !ok { fail.append(name) } }

        check(passCount >= 4 && passCount <= 6, "passage 4 à 6 adultes")
        check(bannerCount == 3 && banners.count == bannerCount, "trois bannières")
        check(smokeCount == 8 && leafletCount == 7, "huit bouffées, sept folioles")
        check(jointLength >= 2.0 && jointWide >= 0.30 && jointNarrow < jointWide * 0.4, "cône lisible")
        check(jointFilterLength > 0.08 && jointFilterDiameter < jointWide, "filtre plus étroit que la braise")
        check(emberHDR.x > 1.5 && smokeRise > 0.8, "braise HDR et traînée haute")
        check(passCheer(time: 0, z: seatZ(passSlot0)) > 0.9, "hochement à la remise")
        check(passCheer(time: passPeriod * 0.5, z: seatZ(passSlot0)) == 0, "pas de hochement entre deux mains")
        check(passCheer(time: passPeriod * 2, z: seatZ(passSlot0 + 2)) > 0.9, "hochement du troisième")
        check(marsShowsLeaf && !marsShowsJoint, "Mars : feuille, pas de cylindre")
        check(abs(passPeriod - 2 * Float.pi / waveAngular) < 0.0001, "tempo de la ola")

        var slots: [Int] = []
        for s in 0..<120 {
            let r = role(arena: quebecArena, row: passRow, file: passFile, slot: s)
            if r.nod == Nod.pass.rawValue { slots.append(s) }
        }
        check(slots.count == passCount, "cinq sièges de passage")
        if slots.count == passCount {
            check(slots.first == passSlot0 && slots.last == passSlot0 + passCount - 1, "sièges voisins")
            var prev = slots[0]
            var consec = true
            for s in slots.dropFirst() {
                if s != prev + 1 { consec = false }
                prev = s
            }
            check(consec, "rangée continue")
        }
        check(rowIsAdultOnly(arena: quebecArena, row: passRow), "rangée adulte")
        check(!rowIsAdultOnly(arena: quebecArena, row: passRow + 3), "les autres rangs inchangés")
        check(!rowIsAdultOnly(arena: 0, row: passRow), "adulte seulement au Québec")

        let sign = role(arena: quebecArena, row: signRow, file: signFile, slot: signSlot)
        check(sign.nod == Nod.sign.rawValue, "pancarte 2018")
        check(!slots.contains(signSlot), "la pancarte n'est pas dans le passage")

        let home = (0..<8).map { pocketFlagId(quebecArena, $0) }
        let away = (0..<8).map { pocketFlagId(0, $0) }
        check(pocketCount(quebecArena) == Flag.allCases.count - 1, "tribune sans le Canada local")
        check(pocketCount(0) == Flag.allCases.count, "tribune complète hors Canada")
        check(!home.contains(Flag.canada.rawValue), "le Canada agite dans sa section")
        check(away.contains(Flag.canada.rawValue), "le Canada rejoint la tribune ailleurs")
        for flag in [Flag.uruguay, .georgia, .southAfrica, .malta, .luxembourg, .germany, .czechia] {
            check(home.contains(flag.rawValue), "tribune \(flag.rawValue)")
        }
        check(Flag.allCases.count == 8, "huit drapeaux nationaux")
        let names = Flag.allCases.map(\.rawValue)
        check(!names.contains(0), "pas de drapeau mexicain ni thaïlandais dans l'énumération")

        check(spelling(lineLegalisation) == "LÉGALISATION", "ligne 1")
        check(spelling(lineMondiale) == "MONDIALE", "ligne 2")
        check(spelling(lineLegal) == "LÉGAL", "pancarte haut")
        check(spelling(lineDepuis) == "DEPUIS 2018", "pancarte bas")
        let shown = spelling(lineLegalisation) + spelling(lineMondiale) + spelling(lineLegal) + spelling(lineDepuis)
        check(!shown.uppercased().contains("SQDC"), "pas de marque")
        check(glyphBits(gA) != 0 && glyphBits(gEacc) != 0 && glyphBits(gSp) == 0, "glyphes")
        check(glyphBits(gEacc) == glyphBits(gE), "É reprend E")

        for plate in banners + [signPlate] {
            for dy: Float in [-plate.h * 0.5, plate.h * 0.5] {
                for dz: Float in [-plate.w * 0.5, plate.w * 0.5] {
                    let p = SIMD3<Float>(plate.x, plate.y + dy, plate.z + dz)
                    check(inTroisQuarts(p), "pancarte dans le trois-quarts")
                }
            }
        }
        check(inTroisQuarts(marsCenter), "Mars dans le trois-quarts")
        for s in passSlot0..<(passSlot0 + passCount) {
            let p = SIMD3<Float>(seatX(row: passRow, file: passFile), FouleStand.benchY(passRow) + 1.35, seatZ(s))
            check(inTroisQuarts(p), "passage visible")
        }
        for i in 0..<pocketCount(0) {
            let p = SIMD3<Float>(seatX(row: pocketRow, file: pocketFile), FouleStand.benchY(pocketRow) + 1.2, seatZ(pocketSlot0 + i))
            check(inTroisQuarts(p), "drapeau visible")
        }

        let (a0, b0, s0, f0) = passPhase(0, count: passCount)
        check(a0 == 0 && b0 == 1 && s0 == 0 && f0 == 0, "départ du passage")
        let midT = passPeriod * 0.5
        let (a1, b1, s1, f1) = passPhase(midT, count: passCount)
        check(a1 == 0 && b1 == 1 && f1 > 0.45 && f1 < 0.55 && s1 > 0.4 && s1 < 0.6, "milieu du geste")
        let wrapped = passPeriod * Float(passCount)
        let (a2, _, _, f2) = passPhase(wrapped, count: passCount)
        check(a2 == 0 || (a2 == passCount - 1 && f2 > 0.98), "le cylindre revient au premier")
        let (a3, b3, _, _) = passPhase(passPeriod * 4.2, count: passCount)
        check(a3 == 4 && b3 == 0, "retour du dernier vers le premier")

        let seats = FouleStand.seats()
        if let sample = seats.first(where: { $0.row == 0 && $0.file == 0 && $0.slot == 4 }) {
            check(abs(sample.z - seatZ(4)) < 0.001 && abs(sample.x - seatX(row: 0, file: 0)) < 0.001, "siège aligné")
        } else {
            fail.append("siège échantillon")
        }
        return fail
    }

    private static func makeBanners() -> [Plate] {
        let x = FouleStand.benchX(1) + 0.35
        let y: Float = 2.72
        let w: Float = 2.15
        let h: Float = 0.62
        return [3, 12, 24].map { slot in
            Plate(x: x, y: y, z: seatZ(slot), w: w, h: h)
        }
    }
}
