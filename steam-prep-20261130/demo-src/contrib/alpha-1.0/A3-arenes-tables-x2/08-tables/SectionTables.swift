import CPong3D
import Foundation
import Metal
import simd

// Section 08 — Table aux couleurs du drapeau du lieu (Pong 3D, alpha 1.0 « x2 », 30 nov. 2026).
// Remplace la livraison sections-20261130/08-tables (même classe, même id, même API flagPalette).
// Auteur : La Tannante. Drapeaux stylisés en boîtes plates (procédural, aucun actif sous licence ;
// les drapeaux officiels sont des symboles publics, reproduits ici de façon simplifiée et respectueuse).
// Priorité : ville > province/État > pays (voir CONTRAT.md, champ `region`).
//
// Plateau : le drapeau couvre toute la table, hampe côté caméra (z = +L/2), haut du drapeau à gauche (x < 0).
// La boîte 0 (plateau) est abaissée de 5 cm : les couches du drapeau sont DANS l'épaisseur du plateau
// (dessus entre -0,045 et -0,005), donc l'ombre de la balle (y = 0,012) et les lignes restent au-dessus.

// TABLES-PURE-BEGIN


fileprivate func tablesHex(_ h: UInt32) -> SIMD3<Float> {
    SIMD3<Float>(Float((h >> 16) & 0xFF) / 255, Float((h >> 8) & 0xFF) / 255, Float(h & 0xFF) / 255)
}

/// Forme dans le repère du drapeau : u ∈ [0,1] de la hampe vers le battant, v ∈ [0,1] du haut vers le bas.
enum TablesShape {
    case rect(Float, Float, Float, Float, UInt32, Int)            /* u0, v0, u1, v1, couleur, couche */
    case bar(Float, Float, Float, Float, Float, UInt32, Int)      /* uA, vA, uB, vB, épaisseur (en v), couleur, couche */
    case star(Float, Float, Float, UInt32, Int)                   /* u, v, rayon (en v), couleur, couche : 6 branches */
    case disc(Float, Float, Float, UInt32, Int)                   /* u, v, rayon (en v), couleur, couche : octogone */
}

struct TablesFlag {
    let name: String          /* drapeau représenté */
    let base: UInt32          /* couleur du plateau (fond du drapeau) */
    let line: UInt32          /* lignes du terrain (contraste) */
    let railTop: UInt32
    let railLow: UInt32
    let shapes: [TablesShape]
}

/// Aides de composition.
enum TablesKit {
    static func cat(_ parts: [TablesShape]...) -> [TablesShape] { parts.flatMap { $0 } }
    static func vstripes(_ cols: [UInt32], layer: Int = 0) -> [TablesShape] {
        let n = Float(cols.count)
        return cols.enumerated().map { TablesShape.rect(Float($0.offset) / n, 0, Float($0.offset + 1) / n, 1, $0.element, layer) }
    }
    static func hstripes(_ cols: [UInt32], _ cuts: [Float], layer: Int = 0) -> [TablesShape] {
        /* cuts : bornes en v, cols.count + 1 valeurs */
        cols.enumerated().map { TablesShape.rect(0, cuts[$0.offset], 1, cuts[$0.offset + 1], $0.element, layer) }
    }
    /// Union Jack dans le canton (u0…u1, v0…v1), couches 0 à 4.
    static func unionJack(_ u0: Float, _ v0: Float, _ u1: Float, _ v1: Float) -> [TablesShape] {
        let blue: UInt32 = 0x012169, white: UInt32 = 0xF4F4F4, red: UInt32 = 0xC8102E
        let hv = v1 - v0, hu = u1 - u0, cu = (u0 + u1) / 2, cv = (v0 + v1) / 2
        return [
            .rect(u0, v0, u1, v1, blue, 0),
            .bar(u0, v0, u1, v1, hv * 0.2, white, 1), .bar(u0, v1, u1, v0, hv * 0.2, white, 1),
            .bar(u0, v0, u1, v1, hv * 0.07, red, 2), .bar(u0, v1, u1, v0, hv * 0.07, red, 2),
            .rect(cu - hu * 0.1, v0, cu + hu * 0.1, v1, white, 3), .rect(u0, cv - hv * 0.17, u1, cv + hv * 0.17, white, 3),
            .rect(cu - hu * 0.06, v0, cu + hu * 0.06, v1, red, 4), .rect(u0, cv - hv * 0.1, u1, cv + hv * 0.1, red, 4),
        ]
    }
    /// Fleur de lys stylisée (centre u, v ; taille s en v).
    static func fleur(_ u: Float, _ v: Float, _ s: Float, _ c: UInt32, layer: Int) -> [TablesShape] {
        let su = s * 0.6   /* table 20 x 12 : 1 unité de v ≈ 0,6 unité de u */
        return [
            .rect(u - su * 0.12, v - s * 0.55, u + su * 0.12, v + s * 0.25, c, layer),     /* pétale central */
            .bar(u - su * 0.05, v + s * 0.05, u - su * 0.45, v - s * 0.35, s * 0.16, c, layer),
            .bar(u + su * 0.05, v + s * 0.05, u + su * 0.45, v - s * 0.35, s * 0.16, c, layer),
            .rect(u - su * 0.4, v + s * 0.1, u + su * 0.4, v + s * 0.22, c, layer),        /* bandeau */
            .rect(u - su * 0.08, v + s * 0.22, u + su * 0.08, v + s * 0.5, c, layer),      /* pied */
            .bar(u, v - s * 0.55, u - su * 0.0001, v - s * 0.72, s * 0.12, c, layer),         /* pointe du pétale central */
            .disc(u - su * 0.47, v - s * 0.36, s * 0.07, c, layer), .disc(u + su * 0.47, v - s * 0.36, s * 0.07, c, layer), /* volutes */
            .rect(u - su * 0.25, v + s * 0.42, u + su * 0.25, v + s * 0.5, c, layer),      /* socle */
        ]
    }
    /// Triangle en escalier : pour u de uA à uB, bande v = [top(t), bot(t)] interpolée linéairement.
    static func wedge(_ uA: Float, _ uB: Float, topA: Float, botA: Float, topB: Float, botB: Float,
                      steps: Int, _ c: UInt32, layer: Int) -> [TablesShape] {
        (0..<steps).map { i in
            let t = (Float(i) + 0.5) / Float(steps)
            let ua = uA + (uB - uA) * Float(i) / Float(steps), ub = uA + (uB - uA) * Float(i + 1) / Float(steps)
            return .rect(min(ua, ub), topA + (topB - topA) * t, max(ua, ub), botA + (botB - botA) * t, c, layer)
        }
    }
}

enum TablesData {
    static let W: UInt32 = 0xF4F4F4, DARK: UInt32 = 0x1A1A2A
    static let mexico: [TablesShape] = TablesKit.cat(TablesKit.vstripes([0x006847, 0xF4F4F4, 0xCE1126]), [
        .disc(0.5, 0.48, 0.1, 0x8B5A2B, 1), .rect(0.47, 0.58, 0.53, 0.62, 0x2E7D32, 1), .disc(0.5, 0.47, 0.04, 0xC9A227, 2),
    ])
    static let russia: [TablesShape] = TablesKit.hstripes([0xF4F4F4, 0x0039A6, 0xD52B1E], [0, 1.0 / 3, 2.0 / 3, 1])

    /// Un drapeau par arène (index 0…26 = pg_arena_*). Construit pas à pas (vérif. de types rapide).
    static let flags: [TablesFlag] = makeFlags()

    private static func makeFlags() -> [TablesFlag] {
        var f: [TablesFlag] = []
        /* 0 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.vstripes([0x003884, 0xF4F4F4, 0xFF6319]), [.disc(0.5, 0.5, 0.12, 0x003884, 1), .disc(0.5, 0.5, 0.06, 0xF4F4F4, 2)])
            f.append(TablesFlag(name: "Ville de New York", base: W, line: DARK, railTop: 0x003884, railLow: 0xFF6319, shapes: sh))
        }
        /* 1 */
        do {
            let sh: [TablesShape] = TablesKit.cat([.rect(0, 0.5, 1, 1, 0x002868, 0)], [(0.0, 0.18), (0.13, 0.0), (0.37, 0.0), (0.63, 0.0), (0.87, 0.0), (1.0, 0.18)].map { TablesShape.bar(0.5, 0.5, Float($0.0), Float($0.1), 0.085, 0xBF0A30, 1) }, [.star(0.5, 0.5, 0.15, 0xCE5C17, 2)])
            f.append(TablesFlag(name: "Arizona", base: 0xFED700, line: W, railTop: 0xBF0A30, railLow: 0x002868, shapes: sh))
        }
        /* 2 */
        do {
            let sh: [TablesShape] = [.rect(0, 0.88, 1, 1, 0xB22234, 0), .star(0.1, 0.13, 0.07, 0xB22234, 1),
                                    .rect(0.36, 0.44, 0.64, 0.66, 0x6B3E1E, 1), .rect(0.6, 0.38, 0.71, 0.52, 0x6B3E1E, 1),
                                    .rect(0.38, 0.66, 0.42, 0.75, 0x6B3E1E, 1), .rect(0.58, 0.66, 0.62, 0.75, 0x6B3E1E, 1),
                                    .rect(0.3, 0.75, 0.7, 0.79, 0x3C7A2E, 1)]
            f.append(TablesFlag(name: "Californie", base: W, line: DARK, railTop: 0xB22234, railLow: 0x6B3E1E, shapes: sh))
        }
        /* 3 */
        do {
            let sh: [TablesShape] = [.rect(0, 0, 1.0 / 3, 1, 0x002868, 0), .rect(1.0 / 3, 0.5, 1, 1, 0xBF0A30, 0), .star(1.0 / 6, 0.5, 0.17, W, 1)]
            f.append(TablesFlag(name: "Texas", base: W, line: DARK, railTop: 0x002868, railLow: 0xBF0A30, shapes: sh))
        }
        /* 4 */
        do {
            let sh: [TablesShape] = [.bar(0, 0, 1, 1, 0.14, 0xC8102E, 0), .bar(0, 1, 1, 0, 0.14, 0xC8102E, 0),
                                    .disc(0.5, 0.5, 0.13, 0x1E5AA8, 1), .disc(0.5, 0.5, 0.08, 0xF2C230, 2)]
            f.append(TablesFlag(name: "Floride", base: W, line: DARK, railTop: 0xC8102E, railLow: 0x1E5AA8, shapes: sh))
        }
        /* 5 */
        do {
            let sh: [TablesShape] = TablesKit.cat([.rect(0, 1.0 / 6, 1, 2.0 / 6, 0x41B6E6, 0), .rect(0, 4.0 / 6, 1, 5.0 / 6, 0x41B6E6, 0)], [0.2, 0.4, 0.6, 0.8].map { TablesShape.star(Float($0), 0.5, 0.09, 0xE4002B, 1) })
            f.append(TablesFlag(name: "Ville de Chicago", base: W, line: DARK, railTop: 0x41B6E6, railLow: 0xE4002B, shapes: sh))
        }
        /* 6 */
        do {
            let sh: [TablesShape] = [.rect(0.4, 0.22, 0.6, 0.7, 0x14316B, 0), .rect(0.44, 0.7, 0.56, 0.8, 0x14316B, 0),
                                    .rect(0.485, 0.3, 0.515, 0.64, 0xF2C230, 1), .star(0.44, 0.3, 0.035, W, 1)]
            f.append(TablesFlag(name: "Massachusetts", base: W, line: DARK, railTop: 0x14316B, railLow: 0xF2C230, shapes: sh))
        }
        /* 7 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.hstripes([0x002868], [0, 1.0 / 3]), TablesKit.hstripes([0x002868], [2.0 / 3, 1]), [.disc(0.42, 0.5, 0.25, 0xBF0A30, 1), .disc(0.42, 0.5, 0.13, 0xFFD700, 2), .rect(0.5, 0.43, 0.6, 0.57, W, 2)])
            f.append(TablesFlag(name: "Colorado", base: W, line: DARK, railTop: 0x002868, railLow: 0xBF0A30, shapes: sh))
        }
        /* 8 */
        do {
            let sh: [TablesShape] = TablesKit.cat([.rect(0, 0, 1.0 / 3, 1, 0x2E8B57, 0), .rect(1.0 / 3, 0, 1, 1.0 / 3, 0xC1272D, 0), .rect(1.0 / 3, 2.0 / 3, 1, 1, 0xC1272D, 0)], [0.14, 0.32, 0.5, 0.68, 0.86].map { TablesShape.star(1.0 / 6, Float($0), 0.06, W, 1) })
            f.append(TablesFlag(name: "Yucatán (république de 1841)", base: W, line: DARK, railTop: 0x2E8B57, railLow: 0xC1272D, shapes: sh))
        }
        /* 9 */
        do {
            let sh: [TablesShape] = [.rect(0, 0, 0.5, 1, 0x1F3A93, 0), .rect(0.42, 0.3, 0.58, 0.7, 0xD4AF37, 1), .rect(0.45, 0.36, 0.55, 0.62, 0x1F3A93, 2),
                                    .disc(0.5, 0.49, 0.05, 0xC8102E, 3)]
            f.append(TablesFlag(name: "Jalisco", base: 0xE8B10D, line: W, railTop: 0x1F3A93, railLow: 0xE8B10D, shapes: sh))
        }
        /* 10 */
        do {
            let sh: [TablesShape] = mexico
            f.append(TablesFlag(name: "Mexique (CDMX)", base: W, line: DARK, railTop: 0x006847, railLow: 0xCE1126, shapes: sh))
        }
        /* 11 */
        do {
            let sh: [TablesShape] = mexico
            f.append(TablesFlag(name: "Mexique (Nuevo León)", base: W, line: DARK, railTop: 0x006847, railLow: 0xCE1126, shapes: sh))
        }
        /* 12 */
        do {
            let sh: [TablesShape] = mexico
            f.append(TablesFlag(name: "Mexique (Oaxaca)", base: W, line: DARK, railTop: 0x006847, railLow: 0xCE1126, shapes: sh))
        }
        /* 13 */
        do {
            let sh: [TablesShape] = russia
            f.append(TablesFlag(name: "Russie (Sibérie)", base: W, line: 0xF2C230, railTop: 0x0039A6, railLow: 0xD52B1E, shapes: sh))
        }
        /* 14 */
        do {
            let sh: [TablesShape] = [.rect(0.42, 0.42, 0.6, 0.6, 0xE6E6E6, 1), .rect(0.47, 0.28, 0.53, 0.43, 0xE6E6E6, 1),
                                     .rect(0.5, 0.3, 0.56, 0.38, 0x2F6EBA, 2), .bar(0.38, 0.7, 0.6, 0.3, 0.02, 0xE8C46A, 2),
                                     .rect(0.42, 0.6, 0.45, 0.68, 0xE6E6E6, 1), .rect(0.57, 0.6, 0.6, 0.68, 0xE6E6E6, 1)]
            f.append(TablesFlag(name: "Ville de Moscou", base: 0x9B1B1E, line: W, railTop: 0xE8C46A, railLow: 0x2F6EBA, shapes: sh))
        }
        /* 15 */
        do {
            let sh: [TablesShape] = [.bar(0.32, 0.2, 0.68, 0.8, 0.06, W, 1), .bar(0.68, 0.2, 0.32, 0.8, 0.06, W, 1),
                                     .rect(0.27, 0.74, 0.37, 0.8, W, 1), .rect(0.63, 0.74, 0.73, 0.8, W, 1),
                                     .rect(0.485, 0.14, 0.515, 0.86, 0xE8C33A, 2), .disc(0.5, 0.14, 0.05, 0xE8C33A, 2)]
            f.append(TablesFlag(name: "Ville de Saint-Pétersbourg", base: 0xD52B1E, line: W, railTop: 0xE8C33A, railLow: W, shapes: sh))
        }
        /* 16 */
        do {
            let sh: [TablesShape] = [.rect(0, 0, 1, 0.45, 0x00A651, 0), .rect(0, 0.55, 1, 1, 0xE31E24, 0)]
            f.append(TablesFlag(name: "Tatarstan", base: W, line: DARK, railTop: 0x00A651, railLow: 0xE31E24, shapes: sh))
        }
        /* 17 */
        do {
            let sh: [TablesShape] = [.rect(0, 0.4, 1, 0.6, 0x0E5FA6, 0), .rect(0, 0.6, 1, 1, 0x2E8B3E, 0)]
            f.append(TablesFlag(name: "Oblast de Sverdlovsk (Oural, stylisé)", base: W, line: DARK, railTop: 0x0E5FA6, railLow: 0x2E8B3E, shapes: sh))
        }
        /* 18 */
        do {
            let sh: [TablesShape] = TablesKit.cat([.rect(0.46, 0, 0.54, 1, W, 1), .rect(0, 0.433, 1, 0.567, W, 1)], TablesKit.fleur(0.23, 0.22, 0.26, W, layer: 1), TablesKit.fleur(0.77, 0.22, 0.26, W, layer: 1), TablesKit.fleur(0.23, 0.76, 0.26, W, layer: 1), TablesKit.fleur(0.77, 0.76, 0.26, W, layer: 1))
            f.append(TablesFlag(name: "Québec (fleurdelisé)", base: 0x003DA5, line: W, railTop: W, railLow: 0x003DA5, shapes: sh))
        }
        /* 19 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.unionJack(0, 0, 1, 0.5), [.disc(0.5, 0.62, 0.13, 0xF2B33D, 1)], [0.62, 0.76, 0.9].map { TablesShape.rect(0, Float($0), 1, Float($0) + 0.07, 0x1B4D8C, 2) })
            f.append(TablesFlag(name: "Colombie-Britannique", base: W, line: DARK, railTop: 0x1B4D8C, railLow: 0xF2B33D, shapes: sh))
        }
        /* 20 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.unionJack(0, 0, 0.5, 0.5), [.rect(0.68, 0.3, 0.82, 0.68, 0x1D7A3A, 1), .rect(0.68, 0.3, 0.82, 0.4, W, 2),
                                .rect(0.735, 0.3, 0.765, 0.4, 0xC8102E, 3), .rect(0.68, 0.335, 0.82, 0.365, 0xC8102E, 3)], [0.71, 0.75, 0.79].map { TablesShape.disc(Float($0), 0.52, 0.035, 0xF2C230, 2) })
            f.append(TablesFlag(name: "Ontario", base: 0xC8102E, line: W, railTop: 0x012169, railLow: 0xF2C230, shapes: sh))
        }
        /* 21 */
        do {
            let sh: [TablesShape] = [.rect(0.4, 0.2, 0.6, 0.3, W, 1), .rect(0.49, 0.2, 0.51, 0.3, 0xC8102E, 2), .rect(0.4, 0.24, 0.6, 0.26, 0xC8102E, 2),
                                     .rect(0.4, 0.3, 0.6, 0.48, 0x5A9AD6, 1), .rect(0.4, 0.44, 0.6, 0.52, W, 2),
                                     .rect(0.4, 0.52, 0.6, 0.62, 0x2F7D4E, 1), .rect(0.4, 0.62, 0.6, 0.8, 0xF2C230, 1)]
            f.append(TablesFlag(name: "Alberta", base: 0x1F3C88, line: W, railTop: 0xF2C230, railLow: W, shapes: sh))
        }
        /* 22 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.unionJack(0, 0, 0.5, 0.5), [.rect(0.68, 0.3, 0.82, 0.7, 0x1D7A3A, 1), .rect(0.68, 0.3, 0.82, 0.4, W, 2),
                                .rect(0.735, 0.3, 0.765, 0.4, 0xC8102E, 3), .rect(0.68, 0.335, 0.82, 0.365, 0xC8102E, 3),
                                .rect(0.71, 0.5, 0.79, 0.62, 0x6B3E1E, 2), .rect(0.785, 0.52, 0.81, 0.6, 0x6B3E1E, 2)])
            f.append(TablesFlag(name: "Manitoba", base: 0xC8102E, line: W, railTop: 0x012169, railLow: 0x2F7D4E, shapes: sh))
        }
        /* 23 */
        do {
            let sh: [TablesShape] = [.bar(0, 0, 1, 1, 0.16, 0x005EB8, 1), .bar(0, 1, 1, 0, 0.16, 0x005EB8, 1),
                                     .rect(0.42, 0.3, 0.58, 0.7, 0xF2C230, 2), .rect(0.46, 0.4, 0.54, 0.62, 0xC8102E, 3), .rect(0.52, 0.36, 0.55, 0.44, 0xC8102E, 3)]
            f.append(TablesFlag(name: "Nouvelle-Écosse", base: W, line: DARK, railTop: 0x005EB8, railLow: 0xF2C230, shapes: sh))
        }
        /* 24 */
        do {
            let sh: [TablesShape] = [.rect(0, 0, 1, 0.33, 0xEF3340, 0), .rect(0.3, 0.12, 0.66, 0.24, 0xF2C230, 1), .rect(0.64, 0.06, 0.74, 0.17, 0xF2C230, 1),
                                     .rect(0.3, 0.55, 0.7, 0.64, 0x1A1A1A, 1), .rect(0.49, 0.38, 0.51, 0.55, 0x1A1A1A, 1), .rect(0.43, 0.4, 0.57, 0.51, 0x1A1A1A, 1),
                                     .rect(0, 0.7, 1, 1, W, 0), .rect(0, 0.75, 1, 0.81, 0x003DA5, 1), .rect(0, 0.87, 1, 0.93, 0x003DA5, 1)]
            f.append(TablesFlag(name: "Nouveau-Brunswick", base: 0xF2C230, line: DARK, railTop: 0xEF3340, railLow: 0x003DA5, shapes: sh))
        }
        /* 25 */
        do {
            let sh: [TablesShape] = TablesKit.cat([.rect(0, 0, 1, 0.5, 0x006A4E, 0), .rect(0.1, 0.1, 0.22, 0.18, 0xC8102E, 1), .rect(0.1, 0.18, 0.22, 0.4, 0x1D7A3A, 1)], [0.13, 0.16, 0.19].map { TablesShape.disc(Float($0), 0.3, 0.03, 0xFFC72C, 2) }, [.bar(0.82, 0.95, 0.82, 0.58, 0.02, 0x2E7D32, 1), .disc(0.8, 0.52, 0.05, 0xE4572E, 2), .disc(0.84, 0.52, 0.05, 0xE4572E, 2), .disc(0.82, 0.46, 0.05, 0xE4572E, 2)])
            f.append(TablesFlag(name: "Saskatchewan", base: 0xFFC72C, line: DARK, railTop: 0x006A4E, railLow: 0xFFC72C, shapes: sh))
        }
        /* 26 */
        do {
            let sh: [TablesShape] = TablesKit.cat(TablesKit.wedge(0, 0.42, topA: 0, botA: 0.45, topB: 0, botB: 0.02, steps: 6, 0x1B4F9C, layer: 0), TablesKit.wedge(0, 0.42, topA: 0.55, botA: 1, topB: 0.98, botB: 1, steps: 6, 0x1B4F9C, layer: 0), TablesKit.wedge(0.55, 1, topA: 0.44, botA: 0.45, topB: 0.05, botB: 0.45, steps: 6, 0xC8102E, layer: 0), TablesKit.wedge(0.55, 1, topA: 0.55, botA: 0.56, topB: 0.55, botB: 0.95, steps: 6, 0xC8102E, layer: 0), [.bar(0.5, 0.5, 0.98, 0.5, 0.07, 0xF2C230, 1), .disc(0.52, 0.5, 0.06, 0xF2C230, 1)])
            f.append(TablesFlag(name: "Terre-Neuve-et-Labrador", base: W, line: DARK, railTop: 0x1B4F9C, railLow: 0xC8102E, shapes: sh))
        }
        return f
    }

    static var count: Int { flags.count }

    /// Couleurs du drapeau, sans doublon : fond d'abord, puis les formes dans l'ordre.
    static func palette(_ f: TablesFlag) -> [UInt32] {
        var out: [UInt32] = [f.base]
        for s in f.shapes {
            let c: UInt32
            switch s {
            case let .rect(_, _, _, _, cc, _): c = cc
            case let .bar(_, _, _, _, _, cc, _): c = cc
            case let .star(_, _, _, cc, _): c = cc
            case let .disc(_, _, _, cc, _): c = cc
            }
            if !out.contains(c) { out.append(c) }
        }
        return out
    }
}

/// Fabrique les instances du drapeau pour une table de largeur W (x) et longueur L (z).
enum TablesBuild {
    /// Dessus des couches (le plateau d'origine est abaissé à -0,05).
    static let layerTop: [Float] = [-0.045, -0.035, -0.025, -0.015, -0.005]
    static let tableTop: Float = -0.05
    static let dim: Float = 0.9   /* légère atténuation pour garder la balle lisible */

    /// Lisibilité de la balle : les couleurs très claires (blanc, jaune pâle) sont ramenées vers un
    /// gris chaud moyen (luminance ≤ ~0,68) ; les autres sont atténuées de 10 %.
    static func readable(_ h: UInt32) -> SIMD3<Float> {
        let c = tablesHex(h)
        let lum = 0.2126 * c.x + 0.7152 * c.y + 0.0722 * c.z
        if lum > 0.7 { return c * (0.68 / lum) * SIMD3<Float>(1.0, 0.99, 0.96) }
        return c * dim
    }

    static func instances(_ f: TablesFlag, W: Float, L: Float) -> [GPUInstance] {
        var out: [GPUInstance] = []
        func wx(_ v: Float) -> Float { -W * 0.5 + min(max(v, 0), 1) * W }
        func wz(_ u: Float) -> Float { L * 0.5 - min(max(u, 0), 1) * L }
        func top(_ layer: Int) -> Float { layerTop[min(max(layer, 0), layerTop.count - 1)] }
        func add(_ x: Float, _ z: Float, _ sx: Float, _ sz: Float, _ ry: Float, _ col: UInt32, _ layer: Int) {
            let y0: Float = -0.07, y1 = top(layer)
            let cy = cos(ry), sy = sin(ry)
            var m = float4x4(columns: (SIMD4<Float>(cy * sx, 0, -sy * sx, 0), SIMD4<Float>(0, y1 - y0, 0, 0),
                                       SIMD4<Float>(sy * sz, 0, cy * sz, 0), SIMD4<Float>(x, (y0 + y1) * 0.5, z, 1)))
            m.columns.3.w = 1
            out.append(GPUInstance(model: m, color: SIMD4<Float>(TablesBuild.readable(col), 1), extra: SIMD4<Float>(0.04, 0, 0, 0)))
        }
        let inset: Float = 0.02
        for s in f.shapes {
            switch s {
            case let .rect(u0, v0, u1, v1, c, l):
                let xa = wx(min(v0, v1)), xb = wx(max(v0, v1)), za = wz(max(u0, u1)), zb = wz(min(u0, u1))
                let sx = max(0.01, xb - xa - inset), sz = max(0.01, zb - za - inset)
                add((xa + xb) * 0.5, (za + zb) * 0.5, sx, sz, 0, c, l)
            case let .bar(ua, va, ub, vb, th, c, l):
                let xa = wx(va), xb = wx(vb), za = wz(ua), zb = wz(ub)
                let dx = xb - xa, dz = zb - za
                let len = sqrt(dx * dx + dz * dz)
                let t = th * W
                /* raccourcit pour ne pas déborder du plateau aux coins */
                let ln = max(0.05, len - t * 0.9)
                add((xa + xb) * 0.5, (za + zb) * 0.5, t, ln, atan2(dx, dz), c, l)
            case let .star(u, v, r, c, l):
                /* étoile à 6 branches effilées : 6 rayons en 2 tronçons + cœur à 16 côtés */
                let cx = wx(v), cz = wz(u), R = r * W
                for k in 0..<6 {
                    let a = Float(k) * Float.pi / 3
                    let dx = sin(a), dz = cos(a)
                    add(cx + dx * R * 0.3, cz + dz * R * 0.3, R * 0.34, R * 0.6, a, c, l)
                    add(cx + dx * R * 0.72, cz + dz * R * 0.72, R * 0.16, R * 0.56, a, c, l)
                }
                for q in 0..<2 { add(cx, cz, R * 0.5, R * 0.5, Float(q) * Float.pi / 4, c, l) }
            case let .disc(u, v, r, c, l):
                /* disque à 16 côtés (4 carrés tournés de 22,5°) */
                let d = r * W * 2 * 0.89
                for q in 0..<4 { add(wx(v), wz(u), d, d, Float(q) * Float.pi / 8, c, l) }
            }
        }
        /* Cadre de lisibilité : liseré sombre sur les 4 bords + coins (couche du dessus). */
        let fc: UInt32 = 0x14141C
        let e: Float = 0.12
        add(-W * 0.5 + e * 0.5 + 0.01, 0, e, L - 0.04, 0, fc, 4)
        add(W * 0.5 - e * 0.5 - 0.01, 0, e, L - 0.04, 0, fc, 4)
        add(0, -L * 0.5 + e * 0.5 + 0.01, W - 0.04, e, 0, fc, 4)
        add(0, L * 0.5 - e * 0.5 - 0.01, W - 0.04, e, 0, fc, 4)
        for sx in [-1.0, 1.0] as [Float] { for sz in [-1.0, 1.0] as [Float] {
            add(sx * (W * 0.5 - 0.5), sz * (L * 0.5 - 0.5), 0.5, 0.5, Float.pi / 4, f.line, 4)
        } }
        return out
    }
}

// TABLES-PURE-END

/// Section 08 — recolore la table (boîtes 0 à 13) et y peint le drapeau du lieu.
final class SectionTables: PongSection {
    let id = "08-tables"
    var replaces: Set<String> { [] }
    /// Budget alpha 1.0 : 128 bandes de drapeau (était 64).
    static let budget = 128
    private var cache: [Int: [GPUInstance]] = [:]
    private var cacheSize = SIMD2<Float>(0, 0)
    /// Texture discrète du plateau (feutre / grain), sous les lignes, au-dessus des couches du drapeau.
    private let tex = A3TexturePass()
    private var texOK = false

    func setup(_ k: SectionKit) -> Bool {
        /* Source unique des couleurs de drapeau (aussi utilisée par le stroboscope du phare 06). */
        texOK = tex.setup(k)
        PongFlagPalette.provider = { ai in
            guard ai >= 0 && ai < TablesData.count else { return nil }
            return TablesData.palette(TablesData.flags[ai]).map { tablesHex($0) }
        }
        return true
    }

    /// Plateau : détail multiplicatif très faible (force 0,22, moyenne conservée) : la luminance du drapeau
    /// et son plafond de lisibilité (TablesBuild.readable) ne bougent pas en moyenne.
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard texOK, flagFor(c) != nil else { return }
        let W = c.bv.court_wid, L = c.bv.court_len
        guard W > 0 && L > 0 else { return }
        /* y = -0,003 : au-dessus des couches du drapeau (≤ -0,005), sous les lignes et l'ombre de la balle. */
        tex.draw(enc, c, [(.tableFelt, [A3TexturePass.flat(0, -0.003, 0, W, L, tile: 1.2, SectionTables.feltStrength)])], shift: false)
    }
    static let feltStrength: Float = 0.22

    private func flagFor(_ c: SectionContext) -> TablesFlag? {
        guard c.arena >= 0 && c.arena < TablesData.count else { return nil }
        return TablesData.flags[c.arena]
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        guard let f = flagFor(c) else { return }
        let size = SIMD2<Float>(c.bv.court_wid, c.bv.court_len)
        if size != cacheSize { cache.removeAll(); cacheSize = size }
        let inst: [GPUInstance]
        if let hit = cache[c.arena] { inst = hit } else {
            inst = Array(TablesBuild.instances(f, W: size.x, L: size.y).prefix(SectionTables.budget))
            cache[c.arena] = inst
        }
        b.opaqueCubes.append(contentsOf: inst)
    }

    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext) {
        guard let f = flagFor(c), boxes.count >= 14 else { return }
        func rgb(_ h: UInt32) -> SIMD3<Float> { tablesHex(h) }
        /* 0 plateau : couleur de fond du drapeau, abaissé de 5 cm (dessus à y = -0,05). */
        boxes[0].color = SIMD4<Float>(TablesBuild.readable(f.base), 1)
        boxes[0].model.columns.3.y -= 0.05
        /* 1, 10-13 lignes : couleur de contraste. */
        for i in [1, 10, 11, 12, 13] { boxes[i].color = SIMD4<Float>(rgb(f.line), boxes[i].color.w) }
        /* 2-3 bandes translucides : teinte du drapeau, alpha conservé. */
        for i in [2, 3] { boxes[i].color = SIMD4<Float>(rgb(f.railTop), boxes[i].color.w) }
        /* 6-7 rails hauts, 8-9 rails bas (lumineux). Buts 4-5 et cadres 14-15 gardent la couleur des joueurs. */
        for i in [6, 7] { boxes[i].color = SIMD4<Float>(rgb(f.railTop), boxes[i].color.w) }
        for i in [8, 9] { boxes[i].color = SIMD4<Float>(rgb(f.railLow), boxes[i].color.w) }
        /* Intégrateur : fondu (~0,3 s) entre deux drapeaux pendant le défilement du menu. */
        if tablesFade.count == boxes.count {
            let k = min(1, max(c.dt, 0) / 0.3)
            for i in 0..<boxes.count {
                let cur = tablesFade[i] + (boxes[i].color - tablesFade[i]) * k
                boxes[i].color = cur
            }
        }
        tablesFade = boxes.map { $0.color }
    }
    private var tablesFadeStore: [SIMD4<Float>] = []
    private var tablesFade: [SIMD4<Float>] {
        get { tablesFadeStore }
        set { tablesFadeStore = newValue }
    }
}

/// Palette unique du drapeau d'une arène (0…26), couleurs sRGB 0…1, fond d'abord puis formes.
/// Lue par le phare (06), les feux d'artifice du tournoi et la foule. Tableau vide si arène inconnue.
/// API inchangée depuis sections-20261130 (couleurs brutes du drapeau, pas l'atténuation de lisibilité).
func flagPalette(_ arenaId: Int) -> [SIMD3<Float>] {
    guard arenaId >= 0 && arenaId < TablesData.count else { return [] }
    return TablesData.palette(TablesData.flags[arenaId]).map { tablesHex($0) }
}
