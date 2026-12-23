import CPong3D
import Foundation
import Metal
import simd

// Section 02 — Arènes peuplées et démarquées par lieu (Pong 3D, alpha 1.0 « x2 », 30 nov. 2026).
// Remplace la livraison sections-20261130/02-arenes (même classe, même id).
// Auteur : La Tannante. Tout est procédural (boîtes et sphères instanciées), aucun actif externe.
// Contrat : contrib/sections-20261130/CONTRAT.md. Ne remplace rien ("scenery" et "crowd" restent) :
// la section ajoute l'INTÉRIEUR de la salle (maquettes de monuments, objets, végétation, bannières,
// fanions, bordure de sol aux couleurs du lieu) autour de la table, sans gêner les 4 caméras.

// ARENES-PURE-BEGIN  (partie sans Metal/CPong3D : testée seule par test/run-test.sh)

/// Face intérieure du mur des gradins. Même formule que `pg_stand_inner_x` :
/// bord avant − 24 rangs de 0,80 m − dégagement de 0,55 m.
/// Hard as Fuck : 48 rangs, le mur recule avec la foule.
fileprivate enum StandBay {
    static var inner: Float {
        if GfxProfile.current.crowdFullDetail {
            return -38.00 - Float(KrackheadCrowdCeiling.rows) * 0.80 - 0.55
        }
        return -38.00 - 24 * 0.80 - 0.55
    }
}


fileprivate func arenesHex(_ h: UInt32) -> SIMD3<Float> {
    SIMD3<Float>(Float((h >> 16) & 0xFF) / 255, Float((h >> 8) & 0xFF) / 255, Float(h & 0xFF) / 255)
}

/// M = T * Ry * Rz * S (cube et sphère partagés : unitaires, centrés).
fileprivate func arenesTRS(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float,
                           ry: Float, rz: Float) -> float4x4 {
    let cy = cos(ry), sy_ = sin(ry), cz = cos(rz), sz_ = sin(rz)
    let s = float4x4(diagonal: SIMD4<Float>(sx, sy, sz, 1))
    let mz = float4x4(columns: (SIMD4<Float>(cz, sz_, 0, 0), SIMD4<Float>(-sz_, cz, 0, 0),
                                SIMD4<Float>(0, 0, 1, 0), SIMD4<Float>(0, 0, 0, 1)))
    let my = float4x4(columns: (SIMD4<Float>(cy, 0, -sy_, 0), SIMD4<Float>(0, 1, 0, 0),
                                SIMD4<Float>(sy_, 0, cy, 0), SIMD4<Float>(0, 0, 0, 1)))
    var m = my * mz * s
    m.columns.3 = SIMD4<Float>(x, y, z, 1)
    return m
}

/// Fiche d'une arène : lieu réel, palette et motif de sol.
struct ArenesTheme {
    let place: String          /* lieu représenté (ville / paysage) */
    let props: String          /* résumé des objets (README, tests) */
    let ring: [UInt32]         /* bordure de sol autour de la table */
    let banners: [UInt32]      /* bannières du mur gauche (3 bandes) */
    let bunting: [UInt32]      /* fanions suspendus */
}

enum ArenesData {
    static let themes: [ArenesTheme] = [
        /* 0 */ ArenesTheme(place: "Manhattan, New York", props: "Statue de la Liberté, Empire State, taxi jaune, château d'eau, platanes",
                            ring: [0x1C2F6B, 0xF4F4F4, 0xE86A1B], banners: [0x1C2F6B, 0xF4F4F4, 0xE86A1B], bunting: [0x1C2F6B, 0xE86A1B, 0xF4F4F4]),
        /* 1 */ ArenesTheme(place: "Grand Canyon / Sonora, Arizona", props: "mesa du Grand Canyon, saguaros, crâne de bovin, banc d'adobe, turquoise",
                            ring: [0xB5542E, 0xE8C27A, 0x2FA4A0], banners: [0xBF0A30, 0xFED700, 0x002868], bunting: [0xBF0A30, 0xFED700, 0xC87533]),
        /* 2 */ ArenesTheme(place: "Venice Beach / San Francisco, Californie", props: "Golden Gate, poste de sauveteur, planches de surf, palmiers, séquoia",
                            ring: [0xF2D9A4, 0x5BB6D6, 0xF4F4F4], banners: [0xF4F4F4, 0xB22234, 0x6B3E1E], bunting: [0xF29E4C, 0x5BB6D6, 0xF2D9A4]),
        /* 3 */ ArenesTheme(place: "San Antonio, Texas", props: "façade de l'Alamo, balles de foin, crâne de longhorn, derrick, lupins bleus",
                            ring: [0x7A4A26, 0xD9B77E, 0x002868], banners: [0x002868, 0xF4F4F4, 0xBF0A30], bunting: [0x002868, 0xBF0A30, 0xF4F4F4]),
        /* 4 */ ArenesTheme(place: "Miami Beach / Cap Canaveral, Floride", props: "fusée, poste de sauveteur art déco, flamants roses, caisses d'oranges, palmiers",
                            ring: [0xF7C5CC, 0x7FD3C6, 0xFFF1D0], banners: [0xF4F4F4, 0xC8102E, 0xF4F4F4], bunting: [0xF7A1B5, 0x7FD3C6, 0xFFB347]),
        /* 5 */ ArenesTheme(place: "Chicago, Illinois", props: "Willis Tower, Cloud Gate, wagon du « L », réverbères, tilleuls",
                            ring: [0xB3DDF2, 0xF4F4F4, 0xC8102E], banners: [0xB3DDF2, 0xF4F4F4, 0xFF0000], bunting: [0xB3DDF2, 0xFF0000, 0xF4F4F4]),
        /* 6 */ ArenesTheme(place: "Boston / Cambridge, Massachusetts", props: "tour d'horloge de briques, phare de Boston, aviron de course, casiers à homard, érables d'automne",
                            ring: [0x8C2D19, 0xF4F4F4, 0x14316B], banners: [0xF4F4F4, 0x14316B, 0xF2C230], bunting: [0xA51C30, 0x14316B, 0xF2C230]),
        /* 7 */ ArenesTheme(place: "Rocheuses / Red Rocks, Colorado", props: "pic enneigé, rochers rouges, télésiège, skis, trembles dorés, sapins",
                            ring: [0x002868, 0xF4F4F4, 0xBF0A30], banners: [0x002868, 0xF4F4F4, 0xFFD700], bunting: [0x002868, 0xBF0A30, 0xFFD700]),
        /* 8 */ ArenesTheme(place: "Chichén Itzá, Yucatán", props: "pyramide El Castillo, cénote, fromager (ceiba), hamacs, agaves",
                            ring: [0xE8DCC0, 0x2E8B57, 0xC1272D], banners: [0x2E8B57, 0xF4F4F4, 0xC1272D], bunting: [0xE4572E, 0x29B6C5, 0xF2C14E, 0x2E8B57]),
        /* 9 */ ArenesTheme(place: "Guadalajara / Tequila, Jalisco", props: "flèches de la cathédrale, agaves bleus, tonneaux, guitarrón, jacaranda",
                            ring: [0xB5542E, 0x1F3A93, 0xE8B10D], banners: [0x1F3A93, 0xE8B10D, 0x1F3A93], bunting: [0xE6007E, 0xF5C200, 0x00A3E0, 0x7AC143]),
        /* 10 */ ArenesTheme(place: "Ville de Mexico (CDMX)", props: "Ange de l'Indépendance, Bellas Artes, trajinera de Xochimilco, jacarandas, cempasúchil",
                             ring: [0x006847, 0xF4F4F4, 0xCE1126], banners: [0x006847, 0xF4F4F4, 0xCE1126], bunting: [0xE6007E, 0x6A3D9A, 0xF5C200, 0x00A3E0]),
        /* 11 */ ArenesTheme(place: "Monterrey, Nuevo León", props: "Cerro de la Silla, Faro del Comercio (laser), poutres de la Fundidora, gril à carne asada, palo verde",
                             ring: [0x5B5B5B, 0xE8661C, 0xD8D2C4], banners: [0x006847, 0xF4F4F4, 0xCE1126], bunting: [0xE8661C, 0x9AA0A6, 0x006847]),
        /* 12 */ ArenesTheme(place: "Oaxaca", props: "terrasses de Monte Albán, arbre de Tule, alebrijes, barro negro, agaves à mezcal",
                             ring: [0xE6007E, 0xF5C200, 0x00A19A], banners: [0x006847, 0xF4F4F4, 0xCE1126], bunting: [0xE6007E, 0xF5C200, 0x00A19A, 0x6A3D9A]),
        /* 13 */ ArenesTheme(place: "Lac Baïkal / Transsibérien, Sibérie", props: "isba aux fenêtres sculptées, wagon du Transsibérien, glace du Baïkal, bouleaux, samovar",
                             ring: [0xF4F4F4, 0x0039A6, 0xD52B1E], banners: [0xF4F4F4, 0x0039A6, 0xD52B1E], bunting: [0xF4F4F4, 0x0039A6, 0xD52B1E]),
        /* 14 */ ArenesTheme(place: "Place Rouge, Moscou", props: "Saint-Basile, tour Spasskaïa et étoile rouge, matriochkas, sapins bleus",
                             ring: [0x9B1B1E, 0xE8C46A, 0x2C2C2C], banners: [0x9B1B1E, 0xE8C46A, 0x9B1B1E], bunting: [0x9B1B1E, 0xE8C46A, 0x2F6EBA]),
        /* 15 */ ArenesTheme(place: "Néva, Saint-Pétersbourg", props: "flèche Pierre-et-Paul, façade de l'Ermitage, pont levant, lustres, tilleuls",
                             ring: [0x5FA37E, 0xF4F4F4, 0xD9B44A], banners: [0xD52B1E, 0xF4F4F4, 0xD9B44A], bunting: [0xD52B1E, 0xF4F4F4, 0x5FA37E]),
        /* 16 */ ArenesTheme(place: "Kremlin de Kazan, Tatarstan", props: "mosquée Qolşärif, tour Söyembikä, remparts blancs, tulipes",
                             ring: [0x00A651, 0xF4F4F4, 0xE31E24], banners: [0x00A651, 0xF4F4F4, 0xE31E24], bunting: [0x00A651, 0xE31E24, 0x2D7FC1]),
        /* 17 */ ArenesTheme(place: "Iekaterinbourg / monts Oural", props: "crête de l'Oural, cheminée d'usine, wagonnet de minerai, malachite et gemmes, pins",
                             ring: [0xF4F4F4, 0x0E5FA6, 0x2E8B3E], banners: [0xF4F4F4, 0x0E5FA6, 0x2E8B3E], bunting: [0x2E8B3E, 0x0E5FA6, 0xF2B33D]),
        /* 18 */ ArenesTheme(place: "Vieux-Québec", props: "Château Frontenac, cabane à sucre, chaudières d'érable, filet et bâtons de hockey, érables rouges, iris",
                             ring: [0x003DA5, 0xF4F4F4, 0x003DA5], banners: [0x003DA5, 0xF4F4F4, 0x003DA5], bunting: [0x003DA5, 0xF4F4F4, 0xC8102E]),
        /* 19 */ ArenesTheme(place: "Vancouver / Gastown, Colombie-Britannique", props: "horloge à vapeur, montagnes côtières, kayak, saumons, cèdre rouge, sapins de Douglas, cornouillers",
                             ring: [0x1B4D8C, 0xF4F4F4, 0xF2B33D], banners: [0x1B4D8C, 0xF4F4F4, 0xF2B33D], bunting: [0x1B4D8C, 0xF2B33D, 0x2F7D4E]),
        /* 20 */ ArenesTheme(place: "Toronto / Ottawa, Ontario", props: "Tour CN, tour de la Paix, canot, chaises Muskoka, érables, trilles blancs",
                             ring: [0xC8102E, 0xF4F4F4, 0x1D7A3A], banners: [0xC8102E, 0x012169, 0xF2C230], bunting: [0xC8102E, 0xF4F4F4, 0x1D7A3A]),
        /* 21 */ ArenesTheme(place: "Calgary / Rocheuses, Alberta", props: "tour de Calgary, Rocheuses, chevalet de pompage, balles de foin, chapeau du Stampede, roses sauvages",
                             ring: [0x1F3C88, 0xF2C230, 0x2F7D4E], banners: [0x1F3C88, 0xF2C230, 0x1F3C88], bunting: [0x1F3C88, 0xF2C230, 0xE58FAE]),
        /* 22 */ ArenesTheme(place: "Winnipeg / Churchill, Manitoba", props: "Golden Boy sur dôme, bison, ours polaire, silo, crocus des prairies",
                             ring: [0xC8102E, 0xF2C230, 0x2F7D4E], banners: [0xC8102E, 0x012169, 0x2F7D4E], bunting: [0xC8102E, 0xF2C230, 0x8E6CC0]),
        /* 23 */ ArenesTheme(place: "Peggy's Cove / Lunenburg, Nouvelle-Écosse", props: "phare de Peggy's Cove, goélette Bluenose, casiers à homard, bouées, fleurs de mai",
                             ring: [0x005EB8, 0xF4F4F4, 0xF2C230], banners: [0xF4F4F4, 0x005EB8, 0xF2C230], bunting: [0xE03C31, 0xF2C230, 0x005EB8, 0x2FA36B]),
        /* 24 */ ArenesTheme(place: "Rochers Hopewell / Hartland, Nouveau-Brunswick", props: "rochers-pots, pont couvert rouge, drapeau acadien, homard, crosses de fougère, violettes",
                             ring: [0x003DA5, 0xF4F4F4, 0xEF3340], banners: [0xEF3340, 0xF2C230, 0x003DA5], bunting: [0x003DA5, 0xF4F4F4, 0xEF3340, 0xF2C230]),
        /* 25 */ ArenesTheme(place: "Prairies de la Saskatchewan", props: "silos-élévateurs rouges, piste de curling, blé et canola, lis de Philadelphie",
                             ring: [0x006A4E, 0xFFC72C, 0x006A4E], banners: [0x006A4E, 0xFFC72C, 0x006A4E], bunting: [0x006A4E, 0xFFC72C, 0xE4572E]),
        /* 26 */ ArenesTheme(place: "St. John's / Signal Hill, Terre-Neuve-et-Labrador", props: "tour Cabot, iceberg, maisons « jellybean », macareux, doris, sarracénies",
                             ring: [0x1B4F9C, 0xF4F4F4, 0xC8102E], banners: [0x1B4F9C, 0xF4F4F4, 0xF2C230], bunting: [0xE03C31, 0xF2C230, 0x2FA4D9, 0x6CBE45]),
    ]

    static var count: Int { themes.count }
}

/// Lots locaux : o = cubes opaques, s = sphères éclairées, t = cubes translucides, h = halos additifs.
struct ArenesBuilder {
    var o: [GPUInstance] = []
    var s: [GPUInstance] = []
    var t: [GPUInstance] = []
    var h: [GPUInstance] = []
    /// Dessus du plancher de la salle (Renderer : plancher centré en y = -0,4, épaisseur 0,3).
    static let floorY: Float = -0.25

    var total: Int { o.count + s.count + t.count + h.count }

    private func gi(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, _ glow: Float) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, 0, 0, 0))
    }

    /// Boîte posée : y = bas (relatif au plancher).
    mutating func box(_ x: Float, _ y: Float, _ z: Float, _ w: Float, _ hh: Float, _ d: Float, _ c: SIMD3<Float>,
                      ry: Float = 0, rz: Float = 0, glow: Float = 0, a: Float = 1) {
        let m = arenesTRS(x, ArenesBuilder.floorY + y + hh * 0.5, z, w, hh, d, ry: ry, rz: rz)
        if a < 0.999 { t.append(gi(m, c, a, glow)) } else { o.append(gi(m, c, 1, glow)) }
    }
    /// Sphère : y = CENTRE (relatif au plancher), tailles = diamètres.
    mutating func orb(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, _ c: SIMD3<Float>, glow: Float = 0) {
        s.append(gi(arenesTRS(x, ArenesBuilder.floorY + y, z, sx, sy, sz, ry: 0, rz: 0), c, 1, glow))
    }
    mutating func halo(_ x: Float, _ y: Float, _ z: Float, _ r: Float, _ c: SIMD3<Float>, _ a: Float) {
        h.append(gi(arenesTRS(x, ArenesBuilder.floorY + y, z, r, r, r, ry: 0, rz: 0), c, a, 0))
    }

    // MARK: mobilier commun

    @discardableResult
    mutating func pedestal(_ x: Float, _ z: Float, _ w: Float, _ hh: Float = 0.6, _ c: SIMD3<Float> = SIMD3<Float>(0.3, 0.3, 0.33)) -> Float {
        box(x, 0, z, w, hh, w, c)
        box(x, hh, z, w * 1.08, 0.08, w * 1.08, c * 1.25)
        return hh + 0.08
    }

    /// Carreaux autour de la table (juste à l'extérieur du plateau), couleurs du lieu.
    mutating func floorRing(_ cols: [UInt32], halfW: Float, halfL: Float) {
        let w: Float = 0.6, y: Float = 0.01, hh: Float = 0.03
        var k = 0
        var z = -halfL - w
        while z <= halfL + w + 0.01 {
            box(-halfW - w * 0.5 - 0.1, y, z, w, hh, 0.98, arenesHex(cols[k % cols.count]) * 0.8)
            box(halfW + w * 0.5 + 0.1, y, z, w, hh, 0.98, arenesHex(cols[(k + 1) % cols.count]) * 0.8)
            z += 1; k += 1
        }
        var x = -halfW + 0.5
        k = 0
        while x <= halfW - 0.49 {
            box(x, y, -halfL - w * 0.5 - 0.1, 0.98, hh, w, arenesHex(cols[k % cols.count]) * 0.8)
            box(x, y, halfL + w * 0.5 + 0.1, 0.98, hh, w, arenesHex(cols[(k + 2) % cols.count]) * 0.8)
            x += 1; k += 1
        }
    }

    /// Quatre bannières à trois bandes sur le mur du fond des gradins, au-dessus du promenoir.
    mutating func wallBanners(_ cols: [UInt32]) {
        let x = StandBay.inner + 0.18
        for (i, z) in ([-12, -4, 4, 12] as [Float]).enumerated() {
            box(x, 12.5, z, 0.08, 0.14, 2.0, SIMD3<Float>(0.85, 0.7, 0.3), glow: 0.2)
            for j in 0..<3 {
                box(x, 9.6, z - 0.6 + Float(j) * 0.6, 0.05, 2.9, 0.6, arenesHex(cols[(j + i) % cols.count]), glow: 0.12)
            }
            box(x + 0.02, 9.15, z, 0.05, 0.45, 1.0, arenesHex(cols[i % cols.count]), glow: 0.12)
        }
    }

    /// Fanions sur une corde le long de z (au-dessus des gradins, jamais au-dessus de la table).
    mutating func bunting(_ cols: [UInt32], x: Float, y: Float) {
        box(x, y + 0.6, 0, 0.04, 0.04, 30, SIMD3<Float>(0.85, 0.85, 0.85))
        var z: Float = -14.5
        var k = 0
        while z <= 14.5 {
            let c = arenesHex(cols[k % cols.count])
            box(x, y, z, 0.03, 0.6, 0.55, c, glow: 0.15)
            box(x, y - 0.25, z, 0.03, 0.25, 0.3, c, glow: 0.15)
            z += 1.0; k += 1
        }
    }

    // MARK: végétation

    mutating func conifer(_ x: Float, _ z: Float, _ hh: Float, snow: Bool = false, col: SIMD3<Float> = SIMD3<Float>(0.1, 0.36, 0.2)) {
        box(x, 0, z, 0.2, hh * 0.2, 0.2, SIMD3<Float>(0.36, 0.22, 0.12))
        for k in 0..<4 {
            let f = 1 - Float(k) * 0.22
            box(x, hh * 0.15 + Float(k) * hh * 0.2, z, hh * 0.42 * f, hh * 0.22, hh * 0.42 * f, col * (0.85 + 0.08 * Float(k)), ry: Float(k) * 0.4)
            if snow { box(x, hh * 0.35 + Float(k) * hh * 0.2, z, hh * 0.36 * f, hh * 0.04, hh * 0.36 * f, SIMD3<Float>(0.93, 0.96, 1), ry: Float(k) * 0.4) }
        }
    }
    mutating func roundTree(_ x: Float, _ z: Float, _ hh: Float, _ canopy: SIMD3<Float>, trunk: SIMD3<Float> = SIMD3<Float>(0.36, 0.24, 0.14)) {
        box(x, 0, z, 0.22, hh * 0.55, 0.22, trunk)
        orb(x, hh * 0.68, z, hh * 0.6, hh * 0.5, hh * 0.6, canopy)
        orb(x + hh * 0.18, hh * 0.82, z + 0.1, hh * 0.38, hh * 0.32, hh * 0.38, canopy * 1.1)
    }
    mutating func birch(_ x: Float, _ z: Float, _ hh: Float, _ canopy: SIMD3<Float>) {
        box(x, 0, z, 0.16, hh * 0.8, 0.16, SIMD3<Float>(0.94, 0.94, 0.9))
        for k in 0..<3 { box(x, hh * (0.15 + 0.2 * Float(k)), z, 0.17, 0.05, 0.17, SIMD3<Float>(0.12, 0.12, 0.12)) }
        orb(x, hh * 0.8, z, hh * 0.42, hh * 0.5, hh * 0.42, canopy)
    }
    mutating func palm(_ x: Float, _ z: Float, _ hh: Float) {
        for k in 0..<5 {
            let f = Float(k) / 5
            box(x + f * f * 0.6, f * hh, z, 0.2, hh / 5 + 0.04, 0.2, SIMD3<Float>(0.48, 0.34, 0.2))
        }
        for k in 0..<6 {
            let a = Float(k) * 1.047
            box(x + 0.6 + cos(a) * 0.55, hh, z + sin(a) * 0.55, 1.2, 0.06, 0.28, SIMD3<Float>(0.15, 0.5, 0.22), ry: -a, rz: -0.25)
        }
        orb(x + 0.6, hh - 0.05, z, 0.22, 0.22, 0.22, SIMD3<Float>(0.4, 0.28, 0.12))
    }
    mutating func saguaro(_ x: Float, _ z: Float, _ hh: Float) {
        let c = SIMD3<Float>(0.2, 0.5, 0.28)
        box(x, 0, z, 0.32, hh, 0.32, c)
        box(x - 0.32, hh * 0.4, z, 0.5, 0.24, 0.24, c); box(x - 0.52, hh * 0.4, z, 0.24, hh * 0.35, 0.24, c)
        box(x + 0.32, hh * 0.3, z, 0.5, 0.24, 0.24, c); box(x + 0.52, hh * 0.3, z, 0.24, hh * 0.4, 0.24, c)
    }
    mutating func agave(_ x: Float, _ z: Float, _ sc: Float, _ c: SIMD3<Float> = SIMD3<Float>(0.36, 0.58, 0.62)) {
        for k in 0..<7 {
            let a = Float(k) * 0.9
            box(x + cos(a) * 0.15 * sc, 0, z + sin(a) * 0.15 * sc, 0.12 * sc, 0.9 * sc, 0.12 * sc, c, ry: -a, rz: 0.45)
        }
    }
    mutating func flowers(_ x: Float, _ z: Float, n: Int, _ c: SIMD3<Float>, spread: Float = 1.6, stem: Float = 0.35) {
        for k in 0..<n {
            let fx = x + (Float(k % 4) - 1.5) * spread / 4
            let fz = z + (Float(k / 4) - 0.5) * 0.4
            box(fx, 0, fz, 0.04, stem, 0.04, SIMD3<Float>(0.2, 0.5, 0.2))
            box(fx, stem, fz, 0.16, 0.12, 0.16, c, glow: 0.1)
        }
    }
    mutating func planter(_ x: Float, _ z: Float, _ pot: SIMD3<Float>, _ leaf: SIMD3<Float>) {
        box(x, 0, z, 0.8, 0.5, 0.8, pot)
        orb(x, 0.8, z, 0.8, 0.7, 0.8, leaf)
    }

    // MARK: objets communs

    mutating func barrel(_ x: Float, _ z: Float, _ c: SIMD3<Float> = SIMD3<Float>(0.45, 0.28, 0.14)) {
        box(x, 0, z, 0.6, 0.8, 0.6, c, ry: 0.4)
        box(x, 0.15, z, 0.64, 0.06, 0.64, SIMD3<Float>(0.25, 0.25, 0.25), ry: 0.4)
        box(x, 0.6, z, 0.64, 0.06, 0.64, SIMD3<Float>(0.25, 0.25, 0.25), ry: 0.4)
    }
    mutating func crate(_ x: Float, _ z: Float, _ c: SIMD3<Float>, fruit: SIMD3<Float>? = nil) {
        box(x, 0, z, 0.7, 0.45, 0.5, c)
        if let f = fruit { for k in 0..<3 { orb(x - 0.2 + Float(k) * 0.2, 0.5, z, 0.18, 0.18, 0.18, f) } }
    }
    mutating func lamp(_ x: Float, _ z: Float, _ hh: Float, _ c: SIMD3<Float>) {
        box(x, 0, z, 0.1, hh, 0.1, SIMD3<Float>(0.15, 0.15, 0.17))
        box(x, hh, z, 0.32, 0.3, 0.32, c, glow: 1.2)
        halo(x, hh + 0.15, z, 1.0, c, 0.25)
    }
    mutating func lobsterTrap(_ x: Float, _ z: Float) {
        box(x, 0, z, 0.9, 0.5, 0.6, SIMD3<Float>(0.55, 0.42, 0.25))
        box(x, 0.5, z, 0.9, 0.06, 0.6, SIMD3<Float>(0.75, 0.2, 0.15))
        box(x + 0.6, 0, z, 0.35, 0.12, 0.2, SIMD3<Float>(0.85, 0.2, 0.12))
    }
    mutating func haybale(_ x: Float, _ z: Float) {
        box(x, 0, z, 1.0, 0.55, 0.6, SIMD3<Float>(0.85, 0.7, 0.35))
        box(x, 0.2, z, 1.02, 0.05, 0.62, SIMD3<Float>(0.6, 0.45, 0.2))
    }
}

// MARK: - Contenu par arène (statique, mis en cache)
//
// Zones sûres (pas de gêne pour les caméras trois-quarts, derrière, dessus, côté) :
// coins du fond (|x| ≥ 8, z ≈ -11,3 ; hauteur ≤ 6), coins proches (|x| ≥ 8, z ≈ 11,8 ; ≤ 2,5),
// allée gauche (x ≈ -10…-12, |z| ≤ 8 ; ≤ 2,4), allée droite (x ≈ 9,6…10,2, |z| ≈ 5 ; ≤ 0,8).
// Rien au-dessus de la table, rien sur le côté droit ouvert (portail, x > 13).

fileprivate let FLx: Float = -10.2, FRx: Float = 10.6, FZ: Float = -11.3, NZ: Float = 11.8
fileprivate func hex(_ h: UInt32) -> SIMD3<Float> { arenesHex(h) }

extension ArenesBuilder {
    static func build(_ ai: Int) -> ArenesBuilder {
        var b = ArenesBuilder()
        guard ai >= 0 && ai < ArenesData.count else { return b }
        let th = ArenesData.themes[ai]
        b.floorRing(th.ring, halfW: 6, halfL: 10)
        b.wallBanners(th.banners)
        b.bunting(th.bunting, x: -10.5, y: 11.2)
        switch ai {
        case 0...7: b.buildUS(ai)
        case 8...12: b.buildMX(ai)
        case 13...17: b.buildRU(ai)
        default: b.buildCA(ai)
        }
        b.detailPass(ai, th)
        return b
    }

    mutating func buildUS(_ ai: Int) {
        var b = self
        defer { self = b }
        switch ai {
        case 0: /* New York */
            var y = b.pedestal(FLx, FZ, 1.8, 1.0, hex(0x8A8578))
            b.box(FLx, y, FZ, 0.9, 0.6, 0.9, hex(0x7FB8A4)); y += 0.6                       /* Liberté, vert-de-gris */
            b.box(FLx, y, FZ, 0.6, 2.4, 0.5, hex(0x7FB8A4)); b.orb(FLx, y + 2.6, FZ, 0.42, 0.42, 0.42, hex(0x7FB8A4))
            for k in 0..<5 { b.box(FLx - 0.2 + Float(k) * 0.1, y + 2.8, FZ, 0.05, 0.3, 0.05, hex(0x7FB8A4), rz: (Float(k) - 2) * 0.3) }
            b.box(FLx + 0.38, y + 1.6, FZ, 0.14, 1.6, 0.14, hex(0x7FB8A4), rz: -0.15)
            b.box(FLx + 0.5, y + 3.2, FZ, 0.22, 0.3, 0.22, hex(0xFFC34D), glow: 1.5); b.halo(FLx + 0.5, y + 3.4, FZ, 1.0, hex(0xFFB030), 0.4)
            let yy = b.pedestal(FRx, FZ, 1.6, 0.4)                                             /* Empire State */
            var hgt: Float = yy
            for (w, hh) in [(1.4, 2.2), (1.1, 1.4), (0.8, 1.0), (0.5, 0.6), (0.25, 0.4)] as [(Float, Float)] {
                b.box(FRx, hgt, FZ, w, hh, w, hex(0xB8B2A6)); hgt += hh
            }
            b.box(FRx, hgt, FZ, 0.06, 0.8, 0.06, hex(0xDDDDDD), glow: 0.6)
            for r in 0..<6 { b.box(FRx, yy + 0.3 + Float(r) * 0.35, FZ + 0.71, 1.2, 0.08, 0.02, hex(0xFFE6A0), glow: 0.8) }
            b.box(FRx - 0.5, 0, NZ, 2.0, 0.5, 0.9, hex(0xF7C600)); b.box(FRx - 0.5, 0.5, NZ, 1.1, 0.4, 0.85, hex(0xF7C600)) /* taxi */
            b.box(FRx - 0.5, 0.9, NZ, 0.5, 0.12, 0.25, hex(0xF4F4F4), glow: 0.6)
            for (dx, dz) in [(-0.65, -0.45), (0.65, -0.45), (-0.65, 0.45), (0.65, 0.45)] as [(Float, Float)] { b.box(FRx - 0.5 + dx, 0, NZ + dz, 0.35, 0.3, 0.1, hex(0x1A1A1A)) }
            b.box(-9.0, 0, NZ, 0.3, 0.7, 0.3, hex(0xC8102E)); b.box(-9.0, 0.7, NZ, 0.4, 0.12, 0.4, hex(0xC8102E))         /* borne-fontaine */
            b.box(-11.2, 0, -5, 0.1, 1.2, 0.1, hex(0x333333)); b.box(-10.4, 0, -5, 0.1, 1.2, 0.1, hex(0x333333))          /* château d'eau */
            b.box(-10.8, 1.2, -5, 1.0, 1.0, 1.0, hex(0x7A5030)); b.box(-10.8, 2.2, -5, 1.1, 0.25, 1.1, hex(0x4A3020))
            for z in [-1.0, 3.0, 7.0] as [Float] { b.roundTree(-10.8, z, 2.0, hex(0x4E8A3A)) }                          /* platanes */
            b.lamp(9.6, -6, 0.8, hex(0xFFD28A)); b.lamp(9.6, 6, 0.8, hex(0xFFD28A))
        case 1: /* Arizona */
            let strata: [UInt32] = [0xB5542E, 0xD9844A, 0xC2683A, 0xE8B07A, 0xA4472A]
            for k in 0..<5 { b.box(FLx, Float(k) * 0.6, FZ, 2.8 - Float(k) * 0.35, 0.6, 1.6 - Float(k) * 0.1, hex(strata[k])) }
            b.box(FLx + 1.6, 0, FZ + 0.3, 1.0, 1.2, 1.0, hex(0xC2683A))
            b.saguaro(FRx, FZ, 3.2); b.saguaro(FRx - 2.0, FZ + 0.6, 2.2); b.saguaro(-11, NZ, 1.8)
            b.box(FRx - 0.5, 0, NZ, 0.1, 1.1, 0.1, hex(0x6B4A2A)); b.box(FRx + 0.5, 0, NZ, 0.1, 1.1, 0.1, hex(0x6B4A2A))
            b.box(FRx, 0.8, NZ, 1.2, 0.08, 0.08, hex(0x6B4A2A))
            b.box(FRx, 1.15, NZ + 0.05, 0.3, 0.35, 0.12, hex(0xEEE6D4)); b.box(FRx, 1.35, NZ + 0.05, 0.9, 0.08, 0.08, hex(0xEEE6D4), rz: 0.15)
            b.box(-11.2, 0, -2, 1.0, 0.5, 4.0, hex(0xC98B5A)); b.box(-11.6, 0.5, -2, 0.3, 0.6, 4.0, hex(0xC98B5A))        /* banc d'adobe */
            for k in 0..<3 { b.orb(-10.6, 0.3, 3.0 + Float(k) * 0.9, 0.5, 0.6, 0.5, hex(k == 1 ? 0x2FA4A0 : 0xB5542E)) }
            b.agave(9.6, -6, 0.9, hex(0x6E9A7A)); b.agave(9.6, 6, 0.9, hex(0x6E9A7A))
            b.flowers(10.0, 2.5, n: 6, hex(0xF2A33A))
        case 2: /* Californie */
            let og = hex(0xC0362C)                                                                    /* Golden Gate */
            for px in [FRx - 1.3, FRx + 1.3] {
                b.box(px - 0.2, 0, FZ, 0.14, 4.2, 0.2, og); b.box(px + 0.2, 0, FZ, 0.14, 4.2, 0.2, og)
                for yy in [1.6, 2.8, 4.0] as [Float] { b.box(px, yy, FZ, 0.55, 0.12, 0.2, og) }
            }
            b.box(FRx, 1.4, FZ, 4.2, 0.12, 0.6, og)
            for k in 0..<9 { let f = Float(k) / 8; b.box(FRx - 1.3 + f * 2.6, 1.5, FZ, 0.04, 2.7 - 8.8 * f * (1 - f) + 0.1, 0.04, og) }
            for (dx, dz) in [(-0.5, -0.4), (0.5, -0.4), (-0.5, 0.4), (0.5, 0.4)] as [(Float, Float)] { b.box(FLx + dx, 0, FZ + dz, 0.1, 1.4, 0.1, hex(0xEEEEEE)) }
            b.box(FLx, 1.4, FZ, 1.6, 1.0, 1.2, hex(0x5BB6D6)); b.box(FLx, 2.4, FZ, 1.9, 0.12, 1.5, hex(0xF29E4C))
            b.box(FLx - 1.1, 0, FZ + 0.3, 0.1, 1.6, 0.1, hex(0xEEEEEE)); b.box(FLx - 1.1, 1.3, FZ + 0.6, 0.02, 0.5, 0.7, hex(0xC8102E))
            let boards: [UInt32] = [0xF29E4C, 0x5BB6D6, 0xF4F4F4, 0xE85D75]
            for k in 0..<4 { b.box(-11.5, 0, -6 + Float(k) * 0.7, 0.1, 2.0, 0.5, hex(boards[k]), rz: 0.15) }
            b.palm(-10.6, 1, 3.4); b.palm(-10.6, 6, 3.0); b.palm(FRx, NZ, 2.4)
            b.box(-10, 0, NZ, 1.0, 2.5, 1.0, hex(0x7A3B22)); b.orb(-10, 2.9, NZ, 1.6, 1.2, 1.6, hex(0x2E5E3A))           /* séquoia */
            b.flowers(9.8, -5, n: 8, hex(0xF2A33A))                                                   /* pavots dorés */
        case 3: /* Texas */
            let lime = hex(0xD9C8A0)                                                                  /* Alamo */
            b.box(FLx, 0, FZ, 3.2, 2.2, 0.7, lime)
            b.box(FLx, 2.2, FZ, 1.4, 0.6, 0.7, lime); b.box(FLx, 2.8, FZ, 0.7, 0.3, 0.7, lime)
            b.box(FLx, 0, FZ + 0.36, 0.8, 1.3, 0.05, hex(0x3A2A1A))
            for dx in [-1.0, 1.0] as [Float] { b.box(FLx + dx, 0.2, FZ + 0.36, 0.2, 1.4, 0.06, lime * 0.85); b.box(FLx + dx, 1.5, FZ + 0.36, 0.4, 0.5, 0.05, hex(0x3A2A1A)) }
            for k in 0..<6 { let f = Float(k) / 6; b.box(FRx, f * 4.2, FZ, 1.4 * (1 - f) + 0.2, 0.1, 1.4 * (1 - f) + 0.2, hex(0x555555)) } /* derrick */
            for (dx, dz) in [(-0.6, -0.6), (0.6, -0.6), (-0.6, 0.6), (0.6, 0.6)] as [(Float, Float)] { b.box(FRx + dx * 0.6, 0, FZ + dz * 0.6, 0.08, 4.4, 0.08, hex(0x444444), rz: -dx * 0.12) }
            b.haybale(-11, -5); b.haybale(-11, -3.8); b.haybale(-11, 2)
            b.box(FRx, 0, NZ, 0.1, 1.2, 0.1, hex(0x6B4A2A))                                             /* longhorn */
            b.box(FRx, 1.0, NZ + 0.06, 0.32, 0.38, 0.12, hex(0xEEE6D4))
            b.box(FRx - 0.8, 1.25, NZ + 0.06, 1.3, 0.08, 0.08, hex(0xEEE6D4), rz: -0.25); b.box(FRx + 0.8, 1.25, NZ + 0.06, 1.3, 0.08, 0.08, hex(0xEEE6D4), rz: 0.25)
            b.box(-11, 0, NZ, 0.1, 1.6, 0.1, hex(0x444444))                                             /* étoile solitaire néon */
            for k in 0..<3 { b.box(-11, 1.9, NZ, 0.9, 0.1, 0.1, hex(0xF4F4F4), rz: Float(k) * 1.047, glow: 1.2) }
            b.flowers(9.8, -5, n: 8, hex(0x3D5BD9)); b.flowers(9.8, 5, n: 8, hex(0x3D5BD9))            /* lupins bleus */
        case 4: /* Floride */
            b.box(FRx, 0, FZ, 1.4, 0.3, 1.4, hex(0x555555))                                             /* fusée */
            b.box(FRx, 0.3, FZ, 0.5, 4.2, 0.5, hex(0xF4F4F4)); b.box(FRx, 4.5, FZ, 0.34, 0.5, 0.34, hex(0xF4F4F4)); b.box(FRx, 5.0, FZ, 0.16, 0.4, 0.16, hex(0xC8102E))
            for dx in [-0.45, 0.45] as [Float] { b.box(FRx + dx, 0.3, FZ, 0.3, 2.6, 0.3, hex(0xEEEEEE)) }
            b.box(FRx + 1.0, 0, FZ - 0.3, 0.3, 4.6, 0.3, hex(0xC8102E))
            b.halo(FRx, 0.4, FZ, 1.4, hex(0xFF9A3C), 0.35)
            for (dx, dz) in [(-0.5, -0.4), (0.5, -0.4), (-0.5, 0.4), (0.5, 0.4)] as [(Float, Float)] { b.box(FLx + dx, 0, FZ + dz, 0.1, 1.2, 0.1, hex(0xF4F4F4)) }
            b.box(FLx, 1.2, FZ, 1.8, 1.0, 1.2, hex(0xF7C5CC)); b.box(FLx, 1.5, FZ + 0.61, 1.6, 0.18, 0.02, hex(0x7FD3C6), glow: 0.6)
            b.box(FLx, 2.2, FZ, 2.0, 0.4, 1.3, hex(0x7FD3C6)); b.box(FLx, 2.6, FZ, 1.0, 0.3, 0.8, hex(0xFFF1D0))
            for (k, z) in ([-6, -4.8, 4.6] as [Float]).enumerated() {                                  /* flamants roses */
                let x: Float = -10.6 + Float(k % 2) * 0.6
                b.box(x, 0, z, 0.05, 0.9, 0.05, hex(0xF08CA8)); b.orb(x, 1.05, z, 0.5, 0.36, 0.3, hex(0xF7A1B5))
                b.box(x + 0.2, 1.1, z, 0.05, 0.55, 0.05, hex(0xF7A1B5), rz: -0.3); b.orb(x + 0.32, 1.65, z, 0.16, 0.16, 0.16, hex(0xF7A1B5))
            }
            b.crate(FRx - 0.4, NZ, hex(0x9A6A3A), fruit: hex(0xFF9A1F)); b.crate(FRx + 0.5, NZ, hex(0x9A6A3A), fruit: hex(0xFF9A1F))
            b.palm(-10.8, 0, 3.4); b.palm(-11, NZ, 2.4)
            b.flowers(9.8, -5, n: 8, hex(0xE85D9C))                                                   /* hibiscus */
        case 5: /* Illinois / Chicago */
            let blk = hex(0x1E1E22)                                                                   /* Willis Tower */
            let yy = b.pedestal(FRx, FZ, 1.6, 0.3)
            let tubes: [(Float, Float, Float)] = [(-0.35, -0.35, 3.0), (0, -0.35, 4.2), (0.35, -0.35, 3.4), (-0.35, 0, 5.0), (0, 0, 5.6),
                                                  (0.35, 0, 4.4), (-0.35, 0.35, 3.6), (0, 0.35, 4.8), (0.35, 0.35, 2.8)]
            for (dx, dz, hh) in tubes { b.box(FRx + dx, yy, FZ + dz, 0.34, hh, 0.34, blk) }
            b.box(FRx - 0.1, yy + 5.6, FZ, 0.04, 0.9, 0.04, hex(0xDDDDDD)); b.box(FRx + 0.1, yy + 5.6, FZ, 0.04, 0.9, 0.04, hex(0xDDDDDD))
            for r in 0..<8 { b.box(FRx, yy + 0.4 + Float(r) * 0.6, FZ + 0.53, 0.9, 0.05, 0.02, hex(0xFFE6A0), glow: 0.6) }
            b.orb(FLx, 0.9, FZ, 3.0, 1.4, 1.6, hex(0xC9CED6), glow: 0.15)                              /* Cloud Gate */
            b.orb(FLx - 0.8, 0.7, FZ, 1.4, 1.2, 1.4, hex(0xC9CED6), glow: 0.15); b.orb(FLx + 0.8, 0.7, FZ, 1.4, 1.2, 1.4, hex(0xC9CED6), glow: 0.15)
            for z in [-7.0, -3.5, 0.0] as [Float] { b.box(-11, 0, z, 0.15, 1.2, 0.15, hex(0x3C4A3C)) }  /* viaduc du « L » */
            b.box(-11, 1.2, -3.5, 0.9, 0.15, 7.6, hex(0x3C4A3C))
            b.box(-11, 1.35, -3.5, 0.9, 0.9, 4.4, hex(0xB8BCC2))
            for k in 0..<4 { b.box(-10.54, 1.7, -5.2 + Float(k) * 1.1, 0.02, 0.3, 0.6, hex(0xFFE6A0), glow: 0.8) }
            b.box(-10.54, 1.42, -3.5, 0.02, 0.08, 4.4, hex(0xC8102E))
            b.lamp(-10, NZ, 2.0, hex(0xFFD28A)); b.lamp(FRx, NZ, 2.0, hex(0xFFD28A))
            b.roundTree(-11, 5, 2.0, hex(0x5E8C3A)); b.planter(9.8, -5, hex(0x555555), hex(0x5E8C3A)); b.planter(9.8, 5, hex(0x555555), hex(0x5E8C3A))
        case 6: /* Massachusetts */
            let brick = hex(0x8C2D19)                                                                 /* tour d'horloge */
            b.box(FLx, 0, FZ, 1.4, 3.4, 1.4, brick)
            b.box(FLx, 3.4, FZ, 1.1, 1.0, 1.1, hex(0xF4F4F4))
            b.box(FLx, 2.4, FZ + 0.71, 0.7, 0.7, 0.02, hex(0xF4F0DC), glow: 0.7)
            b.box(FLx, 2.75, FZ + 0.73, 0.04, 0.3, 0.02, hex(0x222222)); b.box(FLx + 0.1, 2.75, FZ + 0.73, 0.2, 0.04, 0.02, hex(0x222222))
            for k in 0..<3 { let f = Float(k); b.box(FLx, 4.4 + f * 0.4, FZ, 0.7 - f * 0.2, 0.4, 0.7 - f * 0.2, hex(0xF4F4F4)) }
            b.box(FLx, 5.6, FZ, 0.06, 0.6, 0.06, hex(0xD4AF37), glow: 0.4)
            b.box(FRx, 0, FZ, 1.0, 3.6, 1.0, hex(0xF4F4F4)); b.box(FRx, 3.6, FZ, 0.8, 0.5, 0.8, hex(0xFFE08A), glow: 1.4) /* phare de Boston */
            b.box(FRx, 4.1, FZ, 1.0, 0.25, 1.0, hex(0x1A1A1A)); b.halo(FRx, 3.85, FZ, 1.4, hex(0xFFE08A), 0.35)
            b.box(-11.2, 0, -4, 0.1, 0.9, 0.1, hex(0x444444)); b.box(-11.2, 0, 2, 0.1, 0.9, 0.1, hex(0x444444))          /* aviron */
            b.box(-11.2, 0.9, -1, 0.45, 0.22, 7.6, hex(0xF2C230)); b.box(-11.2, 1.12, -1, 0.3, 0.02, 7.0, hex(0xA51C30))
            b.lobsterTrap(FRx - 0.4, NZ); b.lobsterTrap(FRx + 0.6, NZ - 0.5)
            b.roundTree(-10.8, 6, 2.0, hex(0xD9481E)); b.roundTree(-10.4, NZ, 2.2, hex(0xE88A1A)); b.roundTree(-10.8, -7, 1.8, hex(0xB8231A))
            b.flowers(9.8, -5, n: 6, hex(0xF2C230))
        default: /* 7 Colorado */
            for k in 0..<5 {                                                                          /* pic enneigé */
                let f = Float(k) / 5
                b.box(FLx, f * 5, FZ, 3.2 * (1 - f * 0.85), 1.02, 1.6 * (1 - f * 0.5), k >= 3 ? hex(0xEEF4FF) : hex(0x6B7280) * (1 - 0.05 * Float(k)))
            }
            b.box(FRx - 0.6, 0, FZ, 0.9, 3.2, 0.8, hex(0xA4472A), rz: 0.2); b.box(FRx + 0.6, 0, FZ + 0.2, 0.8, 2.6, 0.7, hex(0xB5542E), rz: -0.25) /* Red Rocks */
            b.box(-10, 0, NZ, 0.14, 2.6, 0.14, hex(0x666666)); b.box(-10, 2.6, NZ, 2.4, 0.08, 0.08, hex(0x333333))   /* télésiège */
            b.box(-9.4, 1.6, NZ, 0.04, 1.0, 0.04, hex(0x333333)); b.box(-9.4, 1.3, NZ, 0.9, 0.12, 0.5, hex(0x1F5AA6)); b.box(-9.4, 1.42, NZ - 0.2, 0.9, 0.5, 0.08, hex(0x1F5AA6))
            let skis: [UInt32] = [0xBF0A30, 0x002868, 0xFFD700, 0xF4F4F4, 0x2E8B57]
            for k in 0..<5 { b.box(FRx - 0.2, 0, NZ - 0.8 + Float(k) * 0.35, 0.06, 1.8, 0.1, hex(skis[k]), rz: 0.1) }
            for z in [-6.0, -1.5, 3.0, 7.0] as [Float] { b.birch(-10.8, z, 2.2, hex(0xE8C23A)) }       /* trembles dorés */
            b.conifer(-12.2, -3.5, 2.2, snow: true); b.conifer(-12.2, 5, 2.0, snow: true)
            b.flowers(9.8, -5, n: 6, hex(0x8EA6E8))                                                   /* ancolies */
        }
    }
}

extension ArenesBuilder {
    mutating func buildMX(_ ai: Int) {
        var b = self
        defer { self = b }
        switch ai {
        case 8: /* Yucatán */
            for k in 0..<9 { let w = 3.2 - Float(k) * 0.3; b.box(FLx, Float(k) * 0.34, FZ, w, 0.34, w * 0.8, hex(0xD8CCAA) * (0.9 + 0.012 * Float(k))) } /* El Castillo */
            b.box(FLx, 0, FZ + 1.0, 0.5, 2.9, 0.6, hex(0xBFB28E))
            b.box(FLx, 3.06, FZ, 0.9, 0.7, 0.8, hex(0xC9BC98)); b.box(FLx, 3.06, FZ + 0.41, 0.3, 0.45, 0.02, hex(0x1A1A1A))
            b.box(FRx, 0, FZ, 2.6, 0.5, 1.8, hex(0x8A7E66))                                                /* cénote */
            b.box(FRx, 0.3, FZ, 2.2, 0.22, 1.4, hex(0x29B6C5), glow: 0.3, a: 0.7)
            for k in 0..<4 { b.box(FRx - 0.9 + Float(k) * 0.6, 0.5, FZ - 0.7, 0.05, 1.6, 0.05, hex(0x2E7D32)) }
            b.box(-10.8, 0, 4, 0.5, 2.0, 0.5, hex(0x8A8070)); b.orb(-10.8, 2.3, 4, 2.6, 0.9, 2.6, hex(0x3E8E41))   /* ceiba */
            let ham: [UInt32] = [0xE4572E, 0x29B6C5, 0xF2C14E, 0x2E8B57]
            for (k, z) in ([-6, -3] as [Float]).enumerated() {                                             /* hamacs */
                b.box(-11.6, 0, z - 1, 0.1, 1.6, 0.1, hex(0x6B4A2A)); b.box(-11.6, 0, z + 1, 0.1, 1.6, 0.1, hex(0x6B4A2A))
                for j in 0..<4 { b.box(-11.6, 0.9 - Float(j % 2) * 0.05, z - 0.6 + Float(j) * 0.4, 0.6, 0.06, 0.4, hex(ham[(j + k) % 4])) }
            }
            b.agave(FRx, NZ, 1.0, hex(0x5E8C6A)); b.agave(9.6, 6, 0.8, hex(0x5E8C6A)); b.agave(9.6, -6, 0.8, hex(0x5E8C6A))
            b.palm(-10.4, NZ, 2.4)
        case 9: /* Jalisco */
            b.box(FLx, 0, FZ, 2.6, 2.0, 1.0, hex(0xEFE6D0))                                                /* cathédrale */
            for dx in [-1.0, 1.0] as [Float] {
                b.box(FLx + dx, 2.0, FZ, 0.6, 1.2, 0.6, hex(0xEFE6D0))
                for k in 0..<4 { let w = 0.5 - Float(k) * 0.11; b.box(FLx + dx, 3.2 + Float(k) * 0.45, FZ, w, 0.45, w, hex(0xF2C230)) }
            }
            b.box(FLx, 0, FZ + 0.51, 0.6, 1.2, 0.02, hex(0x5A3A1A))
            b.barrel(FRx - 0.7, FZ); b.barrel(FRx, FZ); b.barrel(FRx + 0.7, FZ); b.box(FRx, 0.8, FZ, 1.8, 0.05, 0.7, hex(0x6B4A2A)) /* tequila */
            for k in 0..<5 { b.agave(-10.6 - Float(k % 2) * 0.9, -7 + Float(k) * 1.4, 0.9) }                 /* agaves bleus */
            for k in 0..<3 { b.agave(9.6, -6 + Float(k) * 6, 0.8) }
            b.box(FRx, 0, NZ, 0.1, 0.8, 0.1, hex(0x333333)); b.orb(FRx, 1.3, NZ, 0.9, 1.0, 0.35, hex(0x8A4A1E))   /* guitarrón */
            b.box(FRx, 1.7, NZ, 0.12, 0.9, 0.06, hex(0x2A1A0A)); b.orb(FRx, 1.3, NZ + 0.18, 0.25, 0.25, 0.02, hex(0x1A1A1A))
            b.roundTree(-10.4, NZ, 2.2, hex(0x8E4FBF))                                                     /* jacaranda */
        case 10: /* Ville de Mexico */
            b.box(FRx, 0, FZ, 1.6, 0.5, 1.6, hex(0xD8D2C4)); b.box(FRx, 0.5, FZ, 1.0, 0.6, 1.0, hex(0xD8D2C4))  /* Ange */
            b.box(FRx, 1.1, FZ, 0.38, 3.6, 0.38, hex(0xE6E0D2))
            b.box(FRx, 4.7, FZ, 0.3, 0.55, 0.2, hex(0xD4AF37), glow: 0.6)
            b.box(FRx - 0.3, 5.0, FZ, 0.45, 0.25, 0.04, hex(0xD4AF37), rz: 0.4, glow: 0.6); b.box(FRx + 0.3, 5.0, FZ, 0.45, 0.25, 0.04, hex(0xD4AF37), rz: -0.4, glow: 0.6)
            b.halo(FRx, 5.0, FZ, 1.2, hex(0xFFD24A), 0.3)
            b.box(FLx, 0, FZ, 3.0, 1.6, 1.4, hex(0xEDE6D6))                                                /* Bellas Artes */
            b.orb(FLx, 1.9, FZ, 1.4, 1.2, 1.2, hex(0xE07B28)); b.orb(FLx, 2.6, FZ, 0.4, 0.4, 0.4, hex(0xD4AF37))
            for k in 0..<5 { b.box(FLx - 1.2 + Float(k) * 0.6, 0, FZ + 0.72, 0.14, 1.6, 0.06, hex(0xF4F0E4)) }
            b.box(-10.8, 0, -3, 1.2, 0.4, 4.2, hex(0x2A6FB0))                                               /* trajinera */
            b.box(-10.8, 0.4, -3, 1.0, 0.06, 4.0, hex(0xD9B77E))
            for z in [-4.8, -1.2] as [Float] { b.box(-10.8, 0.4, z, 0.08, 1.1, 0.08, hex(0x6B4A2A)) }
            b.box(-10.8, 1.5, -3, 1.2, 0.5, 4.0, hex(0xE6007E)); b.box(-10.18, 1.6, -3, 0.02, 0.3, 3.4, hex(0xF5C200), glow: 0.5)
            b.roundTree(-10.6, 5, 2.4, hex(0x8E4FBF)); b.roundTree(-10.6, NZ, 2.2, hex(0x9C5FD0)); b.roundTree(FRx, NZ, 2.2, hex(0x8E4FBF))
            b.flowers(9.8, -5, n: 8, hex(0xFF8C1A)); b.flowers(9.8, 5, n: 8, hex(0xFF8C1A))                  /* cempasúchil */
        case 11: /* Nuevo León */
            b.box(FLx, 0, FZ, 3.4, 1.4, 1.4, hex(0x6E6656))                                                /* Cerro de la Silla */
            b.box(FLx - 1.0, 1.4, FZ, 1.2, 2.2, 1.2, hex(0x6E6656), rz: 0.15); b.box(FLx + 1.0, 1.4, FZ, 1.0, 1.6, 1.1, hex(0x7A7262), rz: -0.15)
            b.box(FLx, 1.4, FZ, 1.0, 0.5, 1.1, hex(0x5E8C3A))
            b.box(FRx, 0, FZ, 0.7, 5.2, 0.35, hex(0xE8661C))                                                /* Faro del Comercio */
            b.box(FRx, 5.2, FZ - 3.0, 0.1, 0.1, 6.0, hex(0x39FF6A), glow: 2.0, a: 0.6)
            b.box(-11, 0, -4, 0.3, 2.0, 0.3, hex(0x6B6B70)); b.box(-11, 0, 0, 0.3, 2.0, 0.3, hex(0x6B6B70)); b.box(-11, 2.0, -2, 0.4, 0.3, 4.4, hex(0xA0522D))
            b.box(FRx, 0, NZ, 1.2, 0.8, 0.7, hex(0x2A2A2A)); b.box(FRx, 0.8, NZ, 1.2, 0.04, 0.7, hex(0xFF6A1A), glow: 1.0) /* gril */
            b.halo(FRx, 1.0, NZ, 1.0, hex(0xFF7A2A), 0.3)
            for z in [3.0, 7.0] as [Float] { b.roundTree(-10.8, z, 2.0, hex(0x9DBF3A), trunk: hex(0x7A9A3A)) } /* palo verde */
            b.agave(9.6, -5, 0.8, hex(0x6E9A7A)); b.agave(9.6, 5, 0.8, hex(0x6E9A7A))
        default: /* 12 Oaxaca */
            b.box(FLx, 0, FZ, 3.4, 0.6, 1.8, hex(0xBFAE8A)); b.box(FLx, 0.6, FZ, 2.6, 0.6, 1.4, hex(0xB5A47E)); b.box(FLx, 1.2, FZ, 1.6, 0.6, 1.0, hex(0xAB9A74))
            b.box(FLx, 0, FZ + 0.9, 0.8, 1.2, 0.4, hex(0xC9B894))                                          /* Monte Albán */
            b.box(FRx, 0, FZ, 1.4, 2.2, 1.4, hex(0x6B5032)); b.orb(FRx, 3.1, FZ, 3.2, 2.0, 2.6, hex(0x2F6B2A)) /* arbre de Tule */
            b.orb(FRx - 0.9, 2.7, FZ, 1.6, 1.4, 1.6, hex(0x3A7A32))
            let cs: [UInt32] = [0xE6007E, 0xF5C200, 0x00A19A, 0x6A3D9A, 0xFF6A1A]
            for (k, z) in ([-5, -1, 3] as [Float]).enumerated() {                                          /* alebrijes */
                b.box(-10.8, 0.3, z, 0.9, 0.45, 0.35, hex(cs[k % 5]))
                b.box(-10.3, 0.6, z, 0.35, 0.35, 0.3, hex(cs[(k + 1) % 5]))
                b.box(-11.3, 0.7, z, 0.5, 0.08, 0.08, hex(cs[(k + 2) % 5]), rz: 0.6)
                for dx in [-0.3, 0.3] as [Float] { b.box(-10.8 + dx, 0, z, 0.1, 0.3, 0.1, hex(cs[(k + 3) % 5])) }
                b.box(-10.2, 0.95, z, 0.06, 0.25, 0.06, hex(cs[(k + 4) % 5]))
            }
            for k in 0..<3 { b.orb(FRx - 0.5 + Float(k) * 0.5, 0.35, NZ, 0.4, 0.6, 0.4, hex(0x1C1C1E), glow: 0.05) } /* barro negro */
            b.agave(9.6, -5, 0.9); b.agave(9.6, 5, 0.9); b.agave(-10.4, NZ, 1.0)
        }
    }

    mutating func buildRU(_ ai: Int) {
        var b = self
        defer { self = b }
        switch ai {
        case 13: /* Sibérie */
            b.box(FLx, 0, FZ, 2.8, 1.8, 1.8, hex(0x6B4A2A))                                                /* isba */
            for k in 0..<5 { b.box(FLx, 0.18 + Float(k) * 0.36, FZ + 0.91, 2.84, 0.06, 0.02, hex(0x4A3020)) }
            b.box(FLx, 1.8, FZ, 3.0, 0.4, 1.9, hex(0x5A3A1E)); b.box(FLx, 2.2, FZ, 2.0, 0.4, 1.6, hex(0x5A3A1E)); b.box(FLx, 2.6, FZ, 1.0, 0.3, 1.3, hex(0x5A3A1E))
            b.box(FLx, 2.25, FZ, 3.0, 0.2, 1.9, hex(0xF0F4FA))
            for dx in [-0.7, 0.7] as [Float] { b.box(FLx + dx, 0.7, FZ + 0.93, 0.6, 0.7, 0.03, hex(0x2F7DC1)); b.box(FLx + dx, 0.8, FZ + 0.95, 0.35, 0.45, 0.02, hex(0xFFE08A), glow: 0.8) }
            b.box(FRx, 0.3, FZ, 3.2, 1.3, 1.2, hex(0x2E5E3A)); b.box(FRx, 1.6, FZ, 3.0, 0.2, 1.1, hex(0x4A4A4A))  /* Transsibérien */
            for k in 0..<4 { b.box(FRx - 1.1 + Float(k) * 0.72, 0.9, FZ + 0.61, 0.4, 0.4, 0.02, hex(0xFFE08A), glow: 0.8) }
            b.box(FRx, 0.0, FZ, 3.6, 0.12, 1.0, hex(0x3A3A3A))
            b.box(-11.2, 0, -3, 1.4, 0.8, 2.2, hex(0x9FD8F2), glow: 0.3, a: 0.6); b.box(-11.0, 0.8, -2.6, 0.8, 0.6, 1.0, hex(0xBEE8FA), glow: 0.3, a: 0.6) /* Baïkal */
            b.box(FRx, 0, NZ, 0.5, 0.5, 0.5, hex(0x4A3020)); b.orb(FRx, 0.85, NZ, 0.55, 0.6, 0.55, hex(0xC9A227), glow: 0.15); b.box(FRx, 1.15, NZ, 0.12, 0.3, 0.12, hex(0xC9A227)) /* samovar */
            for z in [-7.0, 1.0, 5.0] as [Float] { b.birch(-10.8, z, 2.2, hex(0xE6E2B0)) }
            b.conifer(-10.4, NZ, 2.2, snow: true)
            for z in [-6.0, 6.0] as [Float] { b.box(9.8, 0, z, 1.4, 0.3, 1.0, hex(0xF0F4FA)) }
        case 14: /* Moscou */
            b.box(FLx, 0, FZ, 3.0, 1.4, 1.6, hex(0xB0402A))                                                /* Saint-Basile */
            let bulbs: [(Float, Float, Float, UInt32)] = [(-1.1, 1.4, 0.7, 0x2F8F4E), (-0.4, 1.8, 0.8, 0xE8C46A), (0.4, 1.6, 0.75, 0x2F6EBA),
                                                          (1.1, 1.4, 0.7, 0xD52B1E), (0, 2.6, 0.5, 0xE8C46A)]
            for (dx, base, r, c) in bulbs {
                b.box(FLx + dx, base, FZ, r * 0.6, 0.6, r * 0.6, hex(0xF2E6CF))
                b.orb(FLx + dx, base + 0.6 + r * 0.45, FZ, r, r * 1.1, r, hex(c))
                b.box(FLx + dx, base + 0.6 + r, FZ, 0.06, 0.4, 0.06, hex(0xD4AF37), glow: 0.4)
            }
            b.box(FRx, 0, FZ, 1.4, 2.6, 1.4, hex(0xA52A24)); b.box(FRx, 2.6, FZ, 1.0, 1.0, 1.0, hex(0xA52A24))  /* Spasskaïa */
            b.box(FRx, 2.9, FZ + 0.51, 0.6, 0.6, 0.02, hex(0xF4F0DC), glow: 0.6)
            b.box(FRx, 3.6, FZ, 0.7, 1.4, 0.7, hex(0x2E7D4F)); b.box(FRx, 5.0, FZ, 0.06, 0.3, 0.06, hex(0xD4AF37))
            for k in 0..<3 { b.box(FRx, 5.45, FZ, 0.5, 0.1, 0.1, hex(0xFF2A2A), rz: Float(k) * 1.047, glow: 1.5) }
            b.halo(FRx, 5.45, FZ, 1.0, hex(0xFF3030), 0.35)
            for (k, sc) in ([1.0, 0.8, 0.62, 0.46] as [Float]).enumerated() {                              /* matriochkas */
                let x: Float = -10.6, z: Float = -4 + Float(k) * 0.9
                b.orb(x, 0.45 * sc, z, 0.7 * sc, 0.9 * sc, 0.7 * sc, hex(0xD52B1E))
                b.orb(x, 1.05 * sc, z, 0.5 * sc, 0.5 * sc, 0.5 * sc, hex(0xD52B1E))
                b.orb(x + 0.18 * sc, 1.05 * sc, z, 0.2 * sc, 0.3 * sc, 0.3 * sc, hex(0xF7E0C8))
                b.orb(x + 0.3 * sc, 0.4 * sc, z, 0.12 * sc, 0.3 * sc, 0.4 * sc, hex(0xE8C46A))
            }
            b.conifer(-10.8, 4, 2.4, col: hex(0x3D6E78)); b.conifer(-10.8, 7.5, 2.2, col: hex(0x3D6E78)); b.conifer(FRx, NZ, 2.3, col: hex(0x3D6E78))
            b.lamp(-10, NZ, 2.0, hex(0xFFD28A))
            b.flowers(9.8, -5, n: 6, hex(0xD52B1E))
        case 15: /* Saint-Pétersbourg */
            b.box(FLx, 0, FZ, 1.6, 2.0, 1.2, hex(0xE8D8A8)); b.box(FLx, 2.0, FZ, 1.1, 0.8, 1.0, hex(0xE8D8A8))  /* Pierre-et-Paul */
            b.box(FLx, 2.8, FZ, 0.5, 0.6, 0.5, hex(0xD4AF37), glow: 0.3)
            b.box(FLx, 3.4, FZ, 0.12, 2.4, 0.12, hex(0xE8C33A), glow: 0.5)
            b.box(FLx, 5.8, FZ, 0.4, 0.2, 0.04, hex(0xE8C33A), glow: 0.6)
            b.box(FRx, 0, FZ, 3.4, 2.0, 0.6, hex(0x5FA37E))                                                /* Ermitage */
            for k in 0..<7 { b.box(FRx - 1.5 + Float(k) * 0.5, 0, FZ + 0.32, 0.14, 2.0, 0.08, hex(0xF4F4F4)) }
            b.box(FRx, 2.0, FZ, 3.5, 0.25, 0.7, hex(0xF4F4F4))
            for k in 0..<5 { b.box(FRx - 1.4 + Float(k) * 0.7, 2.25, FZ, 0.14, 0.4, 0.14, hex(0xD4AF37)) }
            b.box(-11, 0, -6, 0.6, 0.8, 0.6, hex(0x7A7A80)); b.box(-11, 0, 0, 0.6, 0.8, 0.6, hex(0x7A7A80))   /* pont levant */
            b.box(-11, 0.8, -4.6, 0.7, 0.1, 2.6, hex(0x3C5A78)); b.box(-11, 1.2, -1.6, 0.7, 0.1, 2.0, hex(0x3C5A78))
            b.box(-11, 0, -3, 1.4, 0.15, 6.4, hex(0x2A5F8F), glow: 0.2, a: 0.75)
            for z in [-6.0, 0.0, 6.0] as [Float] {                                                          /* lustres */
                b.box(-12, 9.5, z, 0.03, 2.0, 0.03, hex(0x777777)); b.orb(-12, 9.2, z, 0.8, 0.5, 0.8, hex(0xFFE6A0), glow: 1.2); b.halo(-12, 9.2, z, 1.6, hex(0xFFD88A), 0.3)
            }
            for z in [3.0, 7.0] as [Float] { b.roundTree(-10.8, z, 2.2, hex(0x6A9A3A)) }
            b.roundTree(FRx, NZ, 2.2, hex(0x6A9A3A)); b.lamp(-10.2, NZ, 2.0, hex(0xFFD28A))
        case 16: /* Tatarstan */
            b.box(FLx, 0, FZ, 2.2, 1.4, 1.4, hex(0xF2F2EE))                                                /* Qolşärif */
            b.orb(FLx, 1.9, FZ, 1.4, 1.2, 1.2, hex(0x2D7FC1)); b.box(FLx, 2.5, FZ, 0.06, 0.4, 0.06, hex(0xD4AF37), glow: 0.4)
            for dx in [-1.3, 1.3] as [Float] {
                b.box(FLx + dx, 0, FZ, 0.3, 4.2, 0.3, hex(0xF2F2EE)); b.box(FLx + dx, 2.6, FZ, 0.42, 0.12, 0.42, hex(0x2D7FC1))
                b.box(FLx + dx, 4.2, FZ, 0.22, 0.6, 0.22, hex(0x2D7FC1)); b.box(FLx + dx, 4.8, FZ, 0.04, 0.3, 0.04, hex(0xD4AF37))
            }
            for k in 0..<5 { let w = 1.3 - Float(k) * 0.2; b.box(FRx, Float(k) * 0.8, FZ, w, 0.8, w, hex(0xB23A2E) * (1 - 0.04 * Float(k))) } /* Söyembikä */
            b.box(FRx, 4.0, FZ, 0.3, 1.2, 0.3, hex(0x2E8B57)); b.box(FRx, 5.2, FZ, 0.04, 0.4, 0.04, hex(0xD4AF37))
            b.box(-11.6, 0, -2, 0.6, 1.6, 10.0, hex(0xEDEDE8))                                              /* remparts */
            for k in 0..<10 { b.box(-11.6, 1.6, -6.5 + Float(k), 0.6, 0.3, 0.45, hex(0xEDEDE8)) }
            b.flowers(-10.4, -5, n: 8, hex(0xE31E24)); b.flowers(-10.4, 1, n: 8, hex(0xF2C230))             /* tulipes */
            b.flowers(9.8, -5, n: 8, hex(0xE31E24)); b.flowers(9.8, 5, n: 8, hex(0x00A651))
            b.roundTree(-10.4, NZ, 2.2, hex(0x4E8A3A)); b.lamp(FRx, NZ, 2.0, hex(0x9FD8F2))
        default: /* 17 Oural */
            for k in 0..<4 { b.box(FLx - 1.2 + Float(k) * 0.8, 0, FZ, 1.4, 1.8 + Float((k * 5) % 3) * 0.6, 1.4, hex(0x5A6A5A) * (0.9 + 0.05 * Float(k)), rz: k % 2 == 0 ? 0.1 : -0.1) }
            b.conifer(FLx - 1.6, FZ + 0.6, 1.6); b.conifer(FLx + 1.6, FZ + 0.6, 1.8)
            b.box(FRx, 0, FZ, 2.2, 1.6, 1.4, hex(0x6B4A3A))                                                /* usine */
            b.box(FRx + 0.6, 1.6, FZ, 0.5, 3.6, 0.5, hex(0xB23A2E)); b.box(FRx + 0.6, 3.2, FZ, 0.54, 0.4, 0.54, hex(0xF4F4F4))
            for k in 0..<3 { b.orb(FRx + 0.6 + Float(k) * 0.3, 5.5 + Float(k) * 0.5, FZ, 0.6 + Float(k) * 0.2, 0.5, 0.6, hex(0x9A9AA0)) }
            b.box(-11, 0, -3, 0.9, 0.06, 7.0, hex(0x4A4A4A))                                               /* wagonnet */
            b.box(-11, 0.15, -3, 0.9, 0.6, 1.4, hex(0x5A5A60))
            for k in 0..<4 { b.orb(-11.15 + Float(k % 2) * 0.3, 0.8, -3.4 + Float(k) * 0.25, 0.35, 0.3, 0.35, hex(0x8A6A3A)) }
            b.box(FRx, 0, NZ, 0.8, 0.5, 0.5, hex(0x1E8A5A), glow: 0.15); b.box(FRx + 0.9, 0, NZ, 0.6, 0.4, 0.4, hex(0x14704A), glow: 0.15) /* malachite */
            let gems: [UInt32] = [0x9C3FD0, 0x2FA4D9, 0xE8C23A]
            for k in 0..<3 { b.box(FRx - 0.2 + Float(k) * 0.2, 0.5, NZ, 0.12, 0.25, 0.12, hex(gems[k]), glow: 0.8) }
            for z in [0.0, 4.0, 7.5] as [Float] { b.conifer(-10.8, z, 2.2, col: hex(0x1E4A2A)) }
            b.birch(-10.4, NZ, 2.2, hex(0xC9D46A))
        }
    }
}

extension ArenesBuilder {
    mutating func buildCA(_ ai: Int) {
        var b = self
        defer { self = b }
        switch ai {
        case 18: /* Québec */
            let brick = hex(0x9A4A32), copper = hex(0x6FAE97)                                              /* Château Frontenac */
            b.box(FLx, 0, FZ, 3.2, 2.0, 1.4, brick)
            b.box(FLx, 2.0, FZ, 3.3, 0.5, 1.5, copper); b.box(FLx, 2.5, FZ, 2.4, 0.4, 1.1, copper)
            b.box(FLx, 0, FZ - 0.2, 1.1, 3.6, 1.1, brick); b.box(FLx, 3.6, FZ - 0.2, 1.2, 0.7, 1.2, copper); b.box(FLx, 4.3, FZ - 0.2, 0.5, 0.6, 0.5, copper)
            for dx in [-1.5, 1.5] as [Float] { b.box(FLx + dx, 0, FZ, 0.6, 2.6, 0.6, brick); b.box(FLx + dx, 2.6, FZ, 0.5, 0.8, 0.5, copper) }
            for r in 0..<3 { for k in 0..<5 { b.box(FLx - 1.2 + Float(k) * 0.6, 0.4 + Float(r) * 0.55, FZ + 0.71, 0.22, 0.28, 0.02, hex(0xFFE08A), glow: 0.8) } }
            b.box(FRx, 0, FZ, 2.4, 1.4, 1.4, hex(0x8A2A1E)); b.box(FRx, 1.4, FZ, 2.6, 0.3, 1.6, hex(0x3A2A1A)); b.box(FRx, 1.7, FZ, 1.8, 0.3, 1.2, hex(0x3A2A1A)) /* cabane à sucre */
            b.box(FRx + 0.5, 1.6, FZ, 0.2, 1.0, 0.2, hex(0x555555))
            for k in 0..<3 { b.orb(FRx + 0.5 + Float(k) * 0.2, 2.9 + Float(k) * 0.4, FZ, 0.5, 0.4, 0.5, hex(0xE6E6EA)) }
            b.box(FRx - 1.6, 0, FZ + 0.4, 0.7, 0.4, 0.7, hex(0x2A2A2A)); b.box(FRx - 1.6, 0.4, FZ + 0.4, 0.6, 0.05, 0.6, hex(0xC87A1A), glow: 0.5)
            b.box(-10.6, 0, NZ, 1.6, 1.1, 0.06, hex(0xC8102E)); b.box(-10.6, 0, NZ - 0.5, 1.6, 0.06, 1.0, hex(0xC8102E))   /* filet de hockey */
            b.box(-10.6, 0.05, NZ - 0.45, 1.5, 1.0, 0.9, hex(0xF4F4F4), a: 0.35)
            for k in 0..<3 { b.box(-9.2, 0, NZ - 0.6 + Float(k) * 0.3, 0.06, 1.4, 0.06, hex(0x8A6A3A), rz: 0.15); b.box(-9.05, 0, NZ - 0.6 + Float(k) * 0.3, 0.35, 0.08, 0.08, hex(0x1A1A1A)) }
            for z in [-6.0, -1.5, 3.0, 7.0] as [Float] {                                                    /* érables + chaudières */
                b.roundTree(-10.8, z, 2.2, hex(z < 0 ? 0xC8102E : 0xE0561A))
                b.box(-10.6, 0.6, z + 0.14, 0.18, 0.2, 0.12, hex(0xA8A8B0))
            }
            b.flowers(9.8, -5, n: 6, hex(0x5A6FD8)); b.flowers(9.8, 5, n: 6, hex(0x5A6FD8))                  /* iris versicolore */
            b.lamp(FRx, NZ, 2.0, hex(0xFFD28A))
        case 19: /* Colombie-Britannique */
            b.box(FLx, 0, FZ, 3.4, 2.0, 1.4, hex(0x4A5A6A)); b.box(FLx - 0.4, 2.0, FZ, 2.0, 1.6, 1.2, hex(0x5A6A7A)); b.box(FLx - 0.4, 3.6, FZ, 1.0, 0.7, 0.9, hex(0xEEF4FF))
            b.box(FLx + 1.0, 2.0, FZ, 1.2, 0.9, 1.0, hex(0x5A6A7A)); b.box(FLx + 1.0, 2.9, FZ, 0.6, 0.4, 0.6, hex(0xEEF4FF))
            b.box(FRx, 0, FZ, 0.9, 0.5, 0.9, hex(0x4A3A2A)); b.box(FRx, 0.5, FZ, 0.6, 2.4, 0.6, hex(0x6A4A2A))  /* horloge à vapeur */
            for k in 0..<4 { b.box(FRx, 1.6, FZ, 0.66, 0.5, 0.02, hex(0xF4F0DC), ry: Float(k) * 1.5708, glow: 0.6) }
            b.box(FRx, 2.9, FZ, 0.7, 0.3, 0.7, hex(0xC9A227)); b.box(FRx, 3.2, FZ, 0.12, 0.5, 0.12, hex(0xC9A227))
            for k in 0..<3 { b.orb(FRx + Float(k) * 0.15, 3.9 + Float(k) * 0.4, FZ, 0.5, 0.4, 0.5, hex(0xEDEDF2)) }
            b.box(-11.3, 0.3, -3, 0.6, 0.35, 4.2, hex(0xE8661C)); b.box(-11.3, 0.65, -3, 0.35, 0.05, 0.8, hex(0x1A1A1A)) /* kayak */
            b.box(-11.3, 0, -4.5, 0.4, 0.3, 0.2, hex(0x555555)); b.box(-11.3, 0, -1.5, 0.4, 0.3, 0.2, hex(0x555555))
            b.box(FRx, 0, NZ, 0.08, 1.4, 0.08, hex(0x6B4A2A)); b.box(FRx, 1.3, NZ, 1.2, 0.05, 0.05, hex(0x6B4A2A))     /* saumons */
            for k in 0..<3 { b.box(FRx - 0.4 + Float(k) * 0.4, 0.8, NZ, 0.12, 0.5, 0.25, hex(0xE0604A)) }
            for z in [0.0, 4.0, 7.5] as [Float] { b.conifer(-10.8, z, 2.4, col: hex(0x1E4A30)) }             /* sapins de Douglas */
            b.box(-10.4, 0, NZ, 0.5, 1.4, 0.5, hex(0x8A3A22)); b.orb(-10.4, 1.9, NZ, 1.4, 1.2, 1.4, hex(0x2A5A3A)) /* cèdre rouge */
            b.flowers(9.8, -5, n: 6, hex(0xF2F2F2)); b.flowers(9.8, 5, n: 6, hex(0xE58FAE))                  /* cornouiller */
        case 20: /* Ontario */
            b.box(FRx, 0, FZ, 0.9, 0.3, 0.9, hex(0x777777))                                                /* Tour CN */
            b.box(FRx, 0.3, FZ, 0.34, 3.8, 0.34, hex(0xC9C9CC)); b.box(FRx - 0.22, 0.3, FZ, 0.12, 2.6, 0.12, hex(0xBDBDC0)); b.box(FRx + 0.22, 0.3, FZ, 0.12, 2.6, 0.12, hex(0xBDBDC0))
            b.orb(FRx, 4.1, FZ, 0.8, 0.45, 0.8, hex(0xB0B0B4)); b.box(FRx, 4.05, FZ, 0.82, 0.1, 0.82, hex(0xFFE08A), glow: 0.9)
            b.box(FRx, 4.35, FZ, 0.12, 1.6, 0.12, hex(0xDDDDDD)); b.box(FRx, 5.9, FZ, 0.05, 0.4, 0.05, hex(0xFF3030), glow: 1.4)
            let sand = hex(0xCFC3A2)                                                                       /* tour de la Paix */
            b.box(FLx, 0, FZ, 3.0, 1.4, 1.2, sand)
            b.box(FLx, 1.4, FZ, 0.9, 2.4, 0.9, sand); b.box(FLx, 2.9, FZ + 0.46, 0.5, 0.5, 0.02, hex(0xF4F0DC), glow: 0.6)
            b.box(FLx, 3.8, FZ, 0.7, 0.8, 0.7, hex(0x6FAE97)); b.box(FLx, 4.6, FZ, 0.06, 0.4, 0.06, hex(0xC8102E))
            for dx in [-1.2, 1.2] as [Float] { b.box(FLx + dx, 1.4, FZ, 0.6, 0.6, 1.0, hex(0x6FAE97)) }
            b.box(-11.2, 0.15, -3, 0.7, 0.4, 4.0, hex(0xC8102E)); b.box(-11.2, 0.5, -3, 0.5, 0.04, 3.6, hex(0xD9B77E)) /* canot */
            b.box(-11.2, 0.55, -3.5, 0.1, 0.04, 1.2, hex(0x8A6A3A), ry: 1.2)
            let chairs: [UInt32] = [0x1D7A3A, 0xF2C230]
            for k in 0..<2 {                                                                               /* chaises Muskoka */
                let x = FRx - 0.4 + Float(k) * 0.9, z = NZ - 0.4 + Float(k) * 0.9
                b.box(x, 0, z, 0.7, 0.3, 0.7, hex(chairs[k])); b.box(x, 0.3, z - 0.35, 0.7, 0.8, 0.08, hex(chairs[k]))
            }
            for z in [-6.0, 0.0, 6.0] as [Float] { b.roundTree(-10.8, z + 0.5, 2.2, hex(0xD9481E)) }
            b.conifer(-10.4, NZ, 2.2)
            b.flowers(9.8, -5, n: 8, hex(0xF6F6F0)); b.flowers(9.8, 5, n: 8, hex(0xF6F6F0))                  /* trilles blancs */
        case 21: /* Alberta */
            b.box(FRx, 0, FZ, 0.6, 4.6, 0.6, hex(0xD8D8DC)); b.box(FRx, 4.6, FZ, 1.2, 0.6, 1.2, hex(0xC8102E)); b.box(FRx, 5.2, FZ, 0.9, 0.2, 0.9, hex(0x777777))
            b.box(FRx, 4.7, FZ + 0.61, 1.0, 0.25, 0.02, hex(0xFFE08A), glow: 0.8)                          /* tour de Calgary */
            for k in 0..<5 { let f = Float(k) / 5; b.box(FLx, f * 4.6, FZ, 3.2 * (1 - f * 0.85), 0.94, 1.5 * (1 - f * 0.4), k >= 3 ? hex(0xEEF4FF) : hex(0x5A6474)) }
            b.box(-11.2, 0, -3, 1.4, 0.3, 0.8, hex(0x404040)); b.box(-11.2, 0.3, -3, 0.2, 1.4, 0.2, hex(0xE8961C))   /* chevalet de pompage */
            b.box(-11.2, 1.7, -3, 2.0, 0.16, 0.22, hex(0xE8961C), rz: 0.15); b.box(-10.3, 0.9, -3, 0.12, 0.9, 0.12, hex(0x333333))
            b.haybale(-11, 2); b.haybale(-11, 3.2)
            b.barrel(FRx, NZ, hex(0x6B4A2A)); b.box(FRx, 0.86, NZ, 0.9, 0.04, 0.9, hex(0xF4F4F4)); b.box(FRx, 0.9, NZ, 0.45, 0.3, 0.45, hex(0xF4F4F4)) /* chapeau du Stampede */
            b.flowers(9.8, -5, n: 8, hex(0xE58FAE)); b.flowers(9.8, 5, n: 8, hex(0xF2D23A))                  /* roses sauvages, canola */
            b.conifer(-10.6, 7, 2.2, snow: true); b.conifer(-10.2, NZ, 2.0, snow: true)
        case 22: /* Manitoba */
            b.box(FLx, 0, FZ, 3.0, 1.4, 1.4, hex(0xD8CEB4))                                                /* Palais législatif */
            for k in 0..<6 { b.box(FLx - 1.25 + Float(k) * 0.5, 0, FZ + 0.72, 0.16, 1.4, 0.06, hex(0xEDE6D6)) }
            b.box(FLx, 1.4, FZ, 1.2, 0.8, 1.2, hex(0xD8CEB4)); b.orb(FLx, 2.6, FZ, 1.2, 1.0, 1.2, hex(0x8FA9A0))
            b.box(FLx, 3.05, FZ, 0.16, 0.5, 0.12, hex(0xE8C33A), glow: 1.0); b.halo(FLx, 3.3, FZ, 0.9, hex(0xFFD24A), 0.35) /* Golden Boy */
            b.box(FRx, 0, FZ, 0.18, 0.6, 0.18, hex(0x3A2A1A)); b.box(FRx + 1.2, 0, FZ, 0.18, 0.6, 0.18, hex(0x3A2A1A))   /* bison */
            b.box(FRx + 0.6, 0.6, FZ, 1.8, 0.8, 0.8, hex(0x5A3A1E)); b.box(FRx - 0.3, 0.7, FZ, 0.9, 1.1, 0.95, hex(0x3E2A16)); b.box(FRx - 0.85, 0.55, FZ, 0.4, 0.5, 0.5, hex(0x2E1E10))
            b.orb(-10.8, 0.6, -3, 0.9, 0.9, 1.8, hex(0xF2F0E8)); b.orb(-10.8, 0.8, -1.8, 0.6, 0.55, 0.65, hex(0xF2F0E8)); b.orb(-10.8, 0.82, -1.48, 0.12, 0.12, 0.12, hex(0x1A1A1A)) /* ours polaire */
            b.box(FRx, 0, NZ, 1.0, 2.2, 1.0, hex(0xA8A8AC)); b.box(FRx, 2.2, NZ, 0.8, 0.3, 0.8, hex(0x8A8A8E))  /* silo */
            for z in [4.0, 7.5] as [Float] { b.birch(-10.8, z, 2.2, hex(0x8AB04A)) }
            b.roundTree(-10.4, NZ, 2.0, hex(0x5A8A3A))
            b.flowers(9.8, -5, n: 8, hex(0x8E6CC0)); b.flowers(9.8, 5, n: 8, hex(0xD9B23A))                  /* crocus, blé */
        case 23: /* Nouvelle-Écosse */
            b.box(FLx, 0, FZ, 3.0, 0.7, 1.6, hex(0x9A9A96)); b.box(FLx - 0.8, 0.7, FZ, 1.2, 0.4, 1.0, hex(0xA8A8A4)) /* Peggy's Cove */
            b.box(FLx + 0.4, 0.7, FZ, 0.9, 3.0, 0.9, hex(0xF4F4F4)); b.box(FLx + 0.4, 3.7, FZ, 0.7, 0.6, 0.7, hex(0xFFE08A), glow: 0.3) /* intégrateur : lanterne éteinte, le vrai phare (06) tourne au fond */
            b.box(FLx + 0.4, 4.3, FZ, 0.9, 0.3, 0.9, hex(0xC8102E))
            b.box(FRx, 0, FZ, 3.4, 0.6, 0.8, hex(0x1A1A1A)); b.box(FRx, 0.4, FZ, 3.4, 0.1, 0.82, hex(0xC8102E))   /* Bluenose */
            for dx in [-0.6, 0.7] as [Float] { b.box(FRx + dx, 0.6, FZ, 0.08, 3.6, 0.08, hex(0x8A6A3A)); b.box(FRx + dx + 0.5, 0.9, FZ, 1.0, 2.6, 0.03, hex(0xF2EAD8)) }
            b.lobsterTrap(-11, -5); b.lobsterTrap(-11, -4.3); b.lobsterTrap(-10.8, 1)
            let buoys: [UInt32] = [0xE03C31, 0xF2C230, 0x005EB8, 0x2FA36B]
            for k in 0..<4 { b.orb(-11.5, 1.6 - Float(k % 2) * 0.1, 2.6 + Float(k) * 0.45, 0.3, 0.45, 0.3, hex(buoys[k])) }
            b.box(-11.7, 0, 3.3, 0.1, 2.0, 2.4, hex(0x6B5A44))
            b.conifer(-10.6, 6.5, 2.2); b.conifer(-10.4, NZ, 2.0); b.lobsterTrap(FRx, NZ)
            b.flowers(9.8, -5, n: 8, hex(0xF5B5C8)); b.flowers(9.8, 5, n: 8, hex(0xF5B5C8))                  /* fleur de mai */
        case 24: /* Nouveau-Brunswick */
            for (k, dx) in ([-1.1, 0.0, 1.1] as [Float]).enumerated() {                                     /* rochers Hopewell */
                let hh: Float = 2.2 + Float(k % 2) * 0.8
                b.box(FLx + dx, 0, FZ, 0.7, hh * 0.6, 0.7, hex(0x8A5A44)); b.box(FLx + dx, hh * 0.6, FZ, 1.0, hh * 0.4, 0.9, hex(0x9A6A50))
                b.box(FLx + dx, hh, FZ, 0.5, 0.6, 0.5, hex(0x1E5A30))
            }
            b.box(FRx, 0, FZ, 3.6, 0.3, 1.0, hex(0x6B6B6B))                                                /* pont couvert */
            b.box(FRx, 0.3, FZ, 3.4, 1.2, 1.0, hex(0xA0281E)); b.box(FRx, 1.5, FZ, 3.6, 0.4, 1.2, hex(0x3A3A3A))
            b.box(FRx - 1.71, 0.3, FZ, 0.02, 0.9, 0.6, hex(0x1A1A1A))
            b.box(-11, 0, NZ, 0.08, 2.4, 0.08, hex(0xBBBBBB))                                              /* drapeau acadien */
            b.box(-11, 1.6, NZ + 0.24, 0.03, 0.8, 0.4, hex(0x003DA5)); b.box(-11, 1.6, NZ + 0.64, 0.03, 0.8, 0.4, hex(0xF4F4F4)); b.box(-11, 1.6, NZ + 1.04, 0.03, 0.8, 0.4, hex(0xEF3340))
            b.box(-11.02, 2.1, NZ + 0.24, 0.03, 0.16, 0.16, hex(0xF2C230), glow: 0.6)
            b.box(FRx, 0, NZ, 0.9, 0.25, 0.5, hex(0xC8281E)); b.box(FRx + 0.6, 0.05, NZ - 0.2, 0.45, 0.15, 0.2, hex(0xC8281E)); b.box(FRx + 0.6, 0.05, NZ + 0.2, 0.45, 0.15, 0.2, hex(0xC8281E)) /* homard */
            for k in 0..<5 { b.box(-10.6, 0, -5 + Float(k) * 0.5, 0.06, 0.5, 0.06, hex(0x4A9A3A)); b.orb(-10.6, 0.55, -5 + Float(k) * 0.5, 0.18, 0.18, 0.18, hex(0x4A9A3A)) } /* crosses de fougère */
            for z in [1.0, 5.0] as [Float] { b.conifer(-10.8, z, 2.2) }
            b.flowers(9.8, -5, n: 8, hex(0x7A4FB8)); b.flowers(9.8, 5, n: 8, hex(0x7A4FB8))                  /* violettes */
        case 25: /* Saskatchewan */
            for (k, dx) in ([-0.9, 0.9] as [Float]).enumerated() {                                          /* silos-élévateurs */
                let hh: Float = 3.4 + Float(k) * 0.4
                b.box(FLx + dx, 0, FZ, 1.4, hh, 1.2, hex(0xA8281E)); b.box(FLx + dx, hh, FZ, 0.9, 0.7, 0.9, hex(0xA8281E))
                b.box(FLx + dx, hh + 0.2, FZ, 1.0, 0.1, 1.0, hex(0xF4F4F4))
            }
            b.box(FRx, 0, FZ, 3.6, 0.05, 1.6, hex(0xDDEEF8))                                               /* piste de curling */
            for (r, c) in [(1.4, 0x1F5AA6), (0.9, 0xF4F4F4), (0.5, 0xC8102E)] as [(Float, UInt32)] { b.box(FRx + 1.0, 0.05, FZ, r, 0.01, r, hex(c), ry: 0.785) }
            for k in 0..<3 {
                b.orb(FRx - 0.6 + Float(k) * 0.6, 0.15, FZ + 0.3, 0.3, 0.2, 0.3, hex(0x6A6A6E))
                b.box(FRx - 0.6 + Float(k) * 0.6, 0.25, FZ + 0.3, 0.12, 0.06, 0.06, hex(k % 2 == 0 ? 0xF2C230 : 0xC8102E))
            }
            b.flowers(-10.8, -6, n: 8, hex(0xD9B23A), spread: 2.0, stem: 0.6); b.flowers(-10.8, -3, n: 8, hex(0xF2D23A), spread: 2.0, stem: 0.5)
            b.flowers(-10.8, 0, n: 8, hex(0xD9B23A), spread: 2.0, stem: 0.6)
            b.flowers(9.8, -5, n: 8, hex(0xF2D23A)); b.flowers(9.8, 5, n: 8, hex(0xE4572E))                  /* canola, lis */
            b.haybale(FRx, NZ); b.birch(-10.4, NZ, 2.2, hex(0xC9B04A)); b.birch(-10.8, 5, 2.2, hex(0x8AB04A))
        default: /* 26 Terre-Neuve-et-Labrador */
            b.box(FLx, 0, FZ, 3.0, 0.8, 1.6, hex(0x5A7A4A))                                                /* tour Cabot */
            b.box(FLx, 0.8, FZ, 1.4, 2.0, 1.0, hex(0xB8A88A)); b.box(FLx + 0.7, 0.8, FZ, 0.7, 2.8, 0.7, hex(0xB8A88A))
            for k in 0..<3 { b.box(FLx - 0.5 + Float(k) * 0.45, 2.8, FZ, 0.25, 0.25, 1.0, hex(0xB8A88A)) }
            b.box(FLx + 0.7, 3.6, FZ, 0.06, 0.8, 0.06, hex(0xBBBBBB)); b.box(FLx + 0.95, 4.1, FZ, 0.5, 0.3, 0.02, hex(0xC8102E))
            b.box(FRx, 0, FZ, 2.6, 1.2, 1.6, hex(0xD6EEF8), glow: 0.2); b.box(FRx + 0.3, 1.2, FZ, 1.6, 1.4, 1.2, hex(0xE8F6FC), glow: 0.2) /* iceberg */
            b.box(FRx - 0.2, 2.6, FZ, 0.8, 0.9, 0.8, hex(0xF4FCFF), glow: 0.2)
            b.box(FRx, 0, FZ, 3.2, 0.3, 2.0, hex(0x2A7FB8), a: 0.5)
            let jelly: [UInt32] = [0xE03C31, 0xF2C230, 0x2FA4D9, 0x6CBE45]
            for (k, z) in ([-6.5, -4.7, -2.9, -1.1] as [Float]).enumerated() {                              /* maisons jellybean */
                b.box(-11.2, 0, z, 1.4, 2.0, 1.6, hex(jelly[k])); b.box(-11.2, 2.0, z, 1.5, 0.15, 1.7, hex(0x2A2A2A))
                b.box(-10.48, 0.9, z - 0.3, 0.02, 0.4, 0.3, hex(0xF4F4F4), glow: 0.4); b.box(-10.48, 0, z + 0.4, 0.02, 0.8, 0.35, hex(0xF4F4F4))
            }
            for (k, z) in ([2.6, 3.4] as [Float]).enumerated() {                                            /* macareux */
                let x: Float = -10.8 + Float(k) * 0.4
                b.orb(x, 0.35, z, 0.32, 0.5, 0.32, hex(0x141418)); b.orb(x + 0.12, 0.32, z, 0.12, 0.34, 0.24, hex(0xF4F4F4))
                b.orb(x, 0.7, z, 0.24, 0.24, 0.24, hex(0x141418)); b.box(x + 0.15, 0.62, z, 0.14, 0.1, 0.1, hex(0xFF7A1A))
            }
            b.box(FRx, 0, NZ, 2.4, 0.4, 0.8, hex(0x3A7AB8)); b.box(FRx, 0.4, NZ, 2.4, 0.06, 0.82, hex(0xF4F4F4)) /* doris */
            b.conifer(-10.6, 6.5, 2.0); b.conifer(-10.4, NZ, 2.0, col: hex(0x24503A))
            b.flowers(9.8, -5, n: 8, hex(0x8A2A5A)); b.flowers(9.8, 5, n: 8, hex(0x8A2A5A))                  /* sarracénie */
        }
    }
}



// MARK: - Passe de détail alpha 1.0 (x2) : biseaux, ombres de contact, éclairage local, signatures régionales

fileprivate func arenesHash(_ n: Int) -> Float {
    var x = UInt32(truncatingIfNeeded: n) &* 2654435761
    x ^= x >> 13; x = x &* 1597334677; x ^= x >> 16
    return Float(x & 0xFFFF) / 65535
}

extension ArenesBuilder {
    mutating func detailPass(_ ai: Int, _ th: ArenesTheme) {
        /* Léger : pas de biseaux ni d'ombres de contact (ils triplent les grosses boîtes). */
        if GfxProfile.current.arenaDetail { bevelAndShadows() }
        ringInlay(th.ring, halfW: 6, halfL: 10)
        bannerTrims(th.banners)
        sconces(th.banners)
        lightRig(th.bunting)
        medallions(th.ring)
        scatter(ai)
        signature(ai, th)
    }

    /// Matériaux / « normales » : chaque grosse boîte reçoit un chapeau clair (arête éclairée)
    /// et une plinthe sombre ; ombre de contact translucide au sol.
    mutating func bevelAndShadows() {
        let snap = o
        let F = ArenesBuilder.floorY
        for inst in snap {
            let m = inst.model
            let ax = SIMD3<Float>(m.columns.0.x, m.columns.0.y, m.columns.0.z)
            let ay = SIMD3<Float>(m.columns.1.x, m.columns.1.y, m.columns.1.z)
            let az = SIMD3<Float>(m.columns.2.x, m.columns.2.y, m.columns.2.z)
            let sx = simd_length(ax), sy = simd_length(ay), sz = simd_length(az)
            guard sx > 0.3, sy > 0.3, sz > 0.3, abs(ay.x) < 1e-3, abs(ay.z) < 1e-3 else { continue }
            let ux = ax / sx, uz = az / sz
            let c = SIMD3<Float>(inst.color.x, inst.color.y, inst.color.z)
            let p = SIMD3<Float>(m.columns.3.x, m.columns.3.y, m.columns.3.z)
            func put(_ y: Float, _ w: Float, _ h: Float, _ d: Float, _ col: SIMD3<Float>, _ a: Float, _ glow: Float) {
                var mm = float4x4(columns: (SIMD4<Float>(ux * w, 0), SIMD4<Float>(0, h, 0, 0), SIMD4<Float>(uz * d, 0), SIMD4<Float>(p.x, y, p.z, 1)))
                mm.columns.3.w = 1
                let g = GPUInstance(model: mm, color: SIMD4<Float>(col, a), extra: SIMD4<Float>(glow, 0, 0, 0))
                if a < 0.999 { t.append(g) } else { o.append(g) }
            }
            let top = p.y + sy * 0.5, bot = p.y - sy * 0.5
            put(top + 0.025, sx + 0.06, 0.05, sz + 0.06, simd_min(c * 1.22 + 0.04, SIMD3<Float>(repeating: 1)), 1, inst.extra.x + 0.05)
            if bot < F + 0.05 {
                put(F + 0.06, sx + 0.08, 0.12, sz + 0.08, c * 0.55, 1, 0)
                put(F + 0.006, sx * 1.35 + 0.3, 0.01, sz * 1.35 + 0.3, SIMD3<Float>(0.02, 0.02, 0.03), 0.35, 0)
            }
        }
    }

    /// Bordure : liseré clair + joints sombres sur chaque carreau.
    mutating func ringInlay(_ cols: [UInt32], halfW: Float, halfL: Float) {
        let y: Float = 0.04
        let acc = arenesHex(cols[cols.count > 1 ? 1 : 0])
        for sx in [-1.0, 1.0] as [Float] {
            box(sx * (halfW + 0.4), y, 0, 0.06, 0.012, halfL * 2 + 1.2, acc, glow: 0.25)
            var z = -halfL - 0.1
            while z <= halfL + 0.2 { box(sx * (halfW + 0.4), y, z + 0.5, 0.62, 0.01, 0.04, SIMD3<Float>(0.08, 0.08, 0.09)); z += 1 }
        }
        for sz in [-1.0, 1.0] as [Float] {
            box(0, y, sz * (halfL + 0.4), halfW * 2 + 1.2, 0.012, 0.06, acc, glow: 0.25)
            var x = -halfW
            while x <= halfW { box(x, y, sz * (halfL + 0.4), 0.04, 0.01, 0.62, SIMD3<Float>(0.08, 0.08, 0.09)); x += 1 }
        }
    }

    /// Bannières : galons or haut/bas, glands, médaillon aux couleurs du lieu.
    mutating func bannerTrims(_ cols: [UInt32]) {
        let gold = SIMD3<Float>(0.86, 0.7, 0.3)
        let x = StandBay.inner + 0.22
        for (i, z) in ([-12, -4, 4, 12] as [Float]).enumerated() {
            box(x, 12.35, z, 0.06, 0.12, 1.86, gold, glow: 0.2)
            box(x, 9.5, z, 0.06, 0.1, 1.86, gold, glow: 0.2)
            for dz in [-0.8, 0.0, 0.8] as [Float] { box(x, 9.05, z + dz, 0.05, 0.22, 0.08, gold); orb(x, 9.0, z + dz, 0.10, 0.10, 0.10, gold) }
            box(x - 0.01, 11.0, z, 0.04, 0.7, 0.7, arenesHex(cols[(i + 1) % cols.count]), ry: 0, glow: 0.2)
            box(x - 0.02, 11.0, z, 0.04, 0.7, 0.7, arenesHex(cols[(i + 2) % cols.count]), ry: Float.pi / 4, glow: 0.2)
        }
    }

    /// Éclairage local : appliques murales chaudes + flaques de lumière au sol de l'allée gauche.
    mutating func sconces(_ cols: [UInt32]) {
        let warm = SIMD3<Float>(1.0, 0.82, 0.55)
        var k = 0
        let wx = StandBay.inner + 0.22
        for z in stride(from: Float(-12), through: 12, by: 4) {
            let tint = simd_mix(warm, arenesHex(cols[k % cols.count]), SIMD3<Float>(repeating: 0.3))
            box(wx, 10.15, z, 0.28, 0.08, 0.12, SIMD3<Float>(0.2, 0.2, 0.22))
            box(wx + 0.12, 10.25, z, 0.20, 0.28, 0.20, tint, glow: 1.3)
            halo(wx + 0.2, 10.4, z, 1.4, tint, 0.22)
            if abs(z) <= 10 { box(-11.2, 0.012, z, 1.6, 0.01, 1.4, tint, glow: 0.6, a: 0.16) }
            k += 1
        }
    }

    /// Rampe d'éclairage sous le toit des gradins (x < -12,5 : jamais au-dessus de la table).
    mutating func lightRig(_ cols: [UInt32]) {
        let steel = SIMD3<Float>(0.28, 0.29, 0.32)
        box(-17.2, 12.6, 0, 0.18, 0.18, 26, steel)
        box(-22.4, 12.6, 0, 0.18, 0.18, 26, steel)
        for z in stride(from: Float(-12), through: 12, by: 6) { box(-19.8, 12.6, z, 5.6, 0.12, 0.12, steel) }
        var k = 0
        for z in stride(from: Float(-11), through: 11, by: 5.5) {
            let c = simd_mix(SIMD3<Float>(1, 0.95, 0.85), arenesHex(cols[k % cols.count]), SIMD3<Float>(repeating: 0.45))
            box(-17.2, 12.15, z, 0.3, 0.4, 0.3, SIMD3<Float>(0.12, 0.12, 0.13), rz: 0.35)
            box(-17.0, 12.0, z, 0.2, 0.06, 0.2, c, glow: 1.5)
            halo(-17.0, 11.9, z, 1.2, c, 0.2)
            k += 1
        }
    }

    /// Médaillons au sol (aux deux bouts de la table, hors zone de jeu) aux couleurs du lieu.
    mutating func medallions(_ cols: [UInt32]) {
        for z in [-12.4, 12.6] as [Float] {
            for (j, r) in ([1.5, 1.05, 0.6] as [Float]).enumerated() {
                let c = arenesHex(cols[j % cols.count]) * 0.85
                for q in 0..<2 { box(0, 0.005 + Float(j) * 0.004, z, r, 0.008, r, c, ry: Float(q) * Float.pi / 4 + Float(j) * 0.2, glow: 0.08) }
            }
        }
    }

    /// Jonchée régionale au sol des allées : neige, feuilles d'érable, pétales, sable, aiguilles.
    mutating func scatter(_ ai: Int) {
        let pal: [SIMD3<Float>]
        switch ai {
        case 13, 7, 21, 22, 26, 17: pal = [SIMD3(0.92, 0.95, 1.0), SIMD3(0.85, 0.9, 0.98)]                  /* neige */
        case 18, 20, 6, 24, 23: pal = [SIMD3(0.85, 0.12, 0.1), SIMD3(0.92, 0.45, 0.1), SIMD3(0.8, 0.65, 0.15)] /* feuilles */
        case 8, 9, 10, 11, 12: pal = [SIMD3(1.0, 0.55, 0.1), SIMD3(0.9, 0.1, 0.5), SIMD3(0.98, 0.8, 0.2)]     /* pétales */
        case 2, 4: pal = [SIMD3(0.93, 0.85, 0.65), SIMD3(0.98, 0.92, 0.85)]                                  /* sable, coquillages */
        case 1, 3: pal = [SIMD3(0.75, 0.5, 0.3), SIMD3(0.6, 0.45, 0.3)]                                     /* poussière rouge */
        default: pal = [SIMD3(0.35, 0.3, 0.2), SIMD3(0.25, 0.4, 0.2)]                                      /* feuilles, aiguilles */
        }
        for k in 0..<44 {
            let left = k % 2 == 0
            let x = left ? -8.4 - arenesHash(ai * 131 + k) * 3.8 : 8.6 + arenesHash(ai * 131 + k) * 3.6
            let z = -9 + arenesHash(ai * 977 + k * 7) * 18
            let s = 0.12 + arenesHash(ai * 53 + k * 3) * 0.16
            box(x, 0.012, z, s, 0.012, s * 0.7, pal[k % pal.count], ry: arenesHash(k * 11 + ai) * 3.1)
        }
    }

    /// Signatures régionales (par pays) dans les zones sûres.
    mutating func signature(_ ai: Int, _ th: ArenesTheme) {
        switch ai {
        case 0...7: /* États-Unis : panneaux de rue verts, boîte aux lettres bleue, mini-drapeau étoilé */
            for (k, z) in ([-8.5, 8.5] as [Float]).enumerated() {
                box(-8.6, 0, z, 0.08, 2.2, 0.08, SIMD3(0.3, 0.3, 0.32))
                box(-8.6, 2.0, z, 0.04, 0.22, 1.1, SIMD3(0.05, 0.42, 0.22), ry: Float(k) * 0.3)
                box(-8.62, 2.06, z, 0.02, 0.05, 0.8, SIMD3(0.95, 0.95, 0.95), ry: Float(k) * 0.3, glow: 0.3)
                box(-8.6, 1.7, z, 0.04, 0.22, 1.1, SIMD3(0.05, 0.42, 0.22), ry: 1.57)
            }
            box(-12.4, 0, 9.5, 0.5, 0.7, 0.4, SIMD3(0.1, 0.25, 0.6)); orb(-12.4, 0.75, 9.5, 0.5, 0.3, 0.4, SIMD3(0.1, 0.25, 0.6))
            box(-12.4, 0, 9.5, 0.08, 0.08, 0.08, SIMD3(0.1, 0.1, 0.1))
            box(-12.6, 0, -9.0, 0.06, 2.2, 0.06, SIMD3(0.8, 0.8, 0.82))
            for j in 0..<7 { box(-12.6, 1.4 + Float(j) * 0.1, -8.55, 0.02, 0.1, 0.9, j % 2 == 0 ? SIMD3(0.75, 0.1, 0.15) : SIMD3(0.95, 0.95, 0.95)) }
            box(-12.61, 1.82, -8.78, 0.02, 0.32, 0.42, SIMD3(0.1, 0.2, 0.5))
        case 8...12: /* Mexique : 2e guirlande de papel picado + pots de talavera */
            let pc: [SIMD3<Float>] = [SIMD3(0.9, 0.0, 0.5), SIMD3(0.96, 0.76, 0.0), SIMD3(0.0, 0.64, 0.88), SIMD3(0.48, 0.76, 0.26), SIMD3(0.42, 0.24, 0.6)]
            box(-8.4, 10.6, 0, 0.03, 0.03, 28, SIMD3(0.9, 0.9, 0.9))
            var z: Float = -13.5; var k = 0
            while z <= 13.5 {
                box(-8.4, 9.8, z, 0.02, 0.75, 0.62, pc[k % 5], glow: 0.35)
                box(-8.41, 10.1, z, 0.02, 0.22, 0.22, SIMD3(1, 1, 1), ry: 0.78, glow: 0.2)
                z += 0.9; k += 1
            }
            for (j, zz) in ([-8.5, -7.6, 8.4] as [Float]).enumerated() {
                let x: Float = -8.7
                orb(x, 0.35, zz, 0.6, 0.7, 0.6, SIMD3(0.95, 0.95, 0.92))
                box(x, 0.3, zz, 0.62, 0.1, 0.62, SIMD3(0.1, 0.25, 0.7), ry: Float(j))
                box(x, 0.5, zz, 0.5, 0.06, 0.5, SIMD3(0.95, 0.75, 0.1), ry: Float(j) + 0.4)
                orb(x, 0.85, zz, 0.5, 0.4, 0.5, SIMD3(0.2, 0.55, 0.25))
            }
        case 13...17: /* Russie : palissade de bois sculptée + lanternes */
            for k in 0..<12 {
                let z = -9.0 + Float(k) * 0.5
                box(-12.6, 0, z, 0.12, 1.1 + (k % 2 == 0 ? 0.15 : 0), 0.4, SIMD3(0.45, 0.3, 0.16))
                box(-12.6, 1.1 + (k % 2 == 0 ? 0.15 : 0), z, 0.14, 0.12, 0.2, SIMD3(0.45, 0.3, 0.16), ry: 0.78)
            }
            box(-12.6, 0.4, -6.25, 0.1, 0.08, 6.0, SIMD3(0.35, 0.22, 0.12))
            for z in [-3.0, 3.0, 9.0] as [Float] {
                box(-12.6, 0, z, 0.08, 1.8, 0.08, SIMD3(0.15, 0.15, 0.15))
                box(-12.6, 1.8, z, 0.3, 0.35, 0.3, SIMD3(1.0, 0.8, 0.45), glow: 1.2); halo(-12.6, 2.0, z, 1.1, SIMD3(1.0, 0.75, 0.4), 0.25)
                box(-12.6, 2.15, z, 0.38, 0.08, 0.38, SIMD3(0.15, 0.15, 0.15))
            }
        default: /* Canada : bande NHL vitrée (patinoires) ou signature de la province + feuilles d'érable au sol + bancs */
            if ArenesBuilder.hockeyRinks.contains(ai) {
                rinkBoards(ai, th)
            } else {
                provinceSignature(ai)
            }
            for (k, z) in ([-7.5, -4.0, 4.5, 7.8] as [Float]).enumerated() {
                let x: Float = k % 2 == 0 ? -9.0 : 9.4
                let c = SIMD3<Float>(0.82, 0.1, 0.12)
                box(x, 0.006, z, 0.5, 0.01, 0.12, c, ry: 0.0); box(x, 0.006, z, 0.5, 0.01, 0.12, c, ry: 1.05); box(x, 0.006, z, 0.5, 0.01, 0.12, c, ry: -1.05)
                box(x, 0.006, z + 0.2, 0.04, 0.01, 0.3, c)
            }
            for z in [-7.0, 7.0] as [Float] { box(-11.8, 0, z, 0.5, 0.45, 2.0, SIMD3(0.45, 0.3, 0.18)); box(-12.0, 0.45, z, 0.1, 0.5, 2.0, SIMD3(0.45, 0.3, 0.18)) }
        }
    }

    /// Arènes de hockey : Québec, Ontario, Alberta, Manitoba (index 0 = New York).
    static let hockeyRinks: Set<Int> = [18, 20, 21, 22]

    /// Plexiglas (rôle 3 : verre PBR si le pack CC0 est là). `y` = bas, relatif au plancher.
    mutating func glassPane(_ x: Float, _ y: Float, _ z: Float, _ w: Float, _ hh: Float, _ d: Float,
                            _ c: SIMD3<Float>, a: Float, env: Float = 0.45) {
        let m = arenesTRS(x, ArenesBuilder.floorY + y + hh * 0.5, z, w, hh, d, ry: 0, rz: 0)
        t.append(GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(0.05, 3, 0, env)))
    }
    /// Montant ou lisse en aluminium (rôle 2 : métal brossé PBR).
    mutating func metalPost(_ x: Float, _ y: Float, _ z: Float, _ w: Float, _ hh: Float, _ d: Float, _ c: SIMD3<Float>) {
        let m = arenesTRS(x, ArenesBuilder.floorY + y + hh * 0.5, z, w, hh, d, ry: 0, rz: 0)
        o.append(GPUInstance(model: m, color: SIMD4<Float>(c, 1), extra: SIMD4<Float>(0, 2, 0, 0.3)))
    }

    /// Bande NHL : muret blanc, plinthe jaune, lisse rouge, publicités, puis baies de plexiglas usées
    /// (rayures de bâtons, traces de rondelles, givre à Québec, jaunissement en Ontario / Alberta).
    mutating func rinkBoards(_ ai: Int, _ th: ArenesTheme) {
        let x: Float = -12.7
        box(x, 0, 0, 0.12, 1.0, 16, SIMD3(0.95, 0.95, 0.95))
        box(-12.62, 0, 0, 0.02, 0.22, 16, SIMD3(0.95, 0.8, 0.1))
        box(x, 1.0, 0, 0.18, 0.08, 16, SIMD3(0.85, 0.1, 0.12))
        for z in [-6.0, -2.0, 2.0, 6.0] as [Float] { box(-12.63, 0.55, z, 0.02, 0.3, 0.8, arenesHex(th.banners[0]), glow: 0.2) }
        /* Traces noires de rondelles sur le muret et la plinthe. */
        for k in 0..<36 {
            let u = arenesHash(ai * 977 + k), v = arenesHash(ai * 313 + k * 7)
            let z = -7.8 + u * 15.6, y = 0.04 + v * 0.85
            box(-12.636, y, z, 0.004, 0.035 + 0.04 * v, 0.05 + 0.08 * u, SIMD3(0.06, 0.06, 0.07), a: 0.35 + 0.3 * u)
        }
        let y0: Float = 1.08, hh: Float = 1.55
        let frosty = ai == 18
        let yellowed = ai == 20 || ai == 21
        let tint: SIMD3<Float> = yellowed ? SIMD3(0.86, 0.86, 0.74) : SIMD3(0.80, 0.90, 0.95)
        for k in 0..<8 {
            let z = -7.0 + Float(k) * 2.0
            glassPane(x, y0, z, 0.03, hh, 1.94, tint, a: yellowed ? 0.20 : 0.15)
            metalPost(x, y0, z - 1.0, 0.07, hh + 0.04, 0.07, SIMD3(0.72, 0.74, 0.76))
            /* Rayures : surtout horizontales (bâtons), quelques verticales (joints, nettoyage). */
            let n = 4 + Int(arenesHash(ai * 131 + k) * 5)
            for s in 0..<n {
                let u = arenesHash(ai * 1009 + k * 41 + s), v = arenesHash(ai * 2003 + k * 17 + s * 3)
                let sy = 0.12 + v * (hh - 0.3)
                if s % 4 == 3 {
                    glassPane(x + 0.018, y0 + sy * 0.5, z - 0.8 + u * 1.6, 0.003, 0.18 + 0.35 * v, 0.006, SIMD3(1, 1, 1), a: 0.22, env: 0.1)
                } else {
                    glassPane(x + 0.018, y0 + sy, z - 0.85 + u * 1.2, 0.003, 0.006, 0.18 + 0.5 * v, SIMD3(1, 1, 1), a: 0.18 + 0.12 * u, env: 0.1)
                }
            }
            /* Impacts de rondelle : petites étoiles mates sur le bas de la vitre. */
            if arenesHash(ai * 71 + k) > 0.45 {
                let zz = z - 0.6 + arenesHash(ai * 19 + k) * 1.2, yy = y0 + 0.15 + arenesHash(ai * 23 + k) * 0.5
                glassPane(x + 0.02, yy, zz, 0.003, 0.07, 0.07, SIMD3(0.92, 0.94, 0.96), a: 0.35, env: 0.05)
                glassPane(x + 0.02, yy + 0.03, zz, 0.003, 0.012, 0.16, SIMD3(0.92, 0.94, 0.96), a: 0.22, env: 0.05)
            }
        }
        metalPost(x, y0 + hh, 0, 0.08, 0.05, 16.04, SIMD3(0.70, 0.72, 0.75))
        metalPost(x, y0 - 0.01, 0, 0.09, 0.04, 16.04, SIMD3(0.55, 0.57, 0.60))
        /* Givre ou film jauni au bas des baies. */
        if frosty {
            glassPane(x + 0.02, y0, 0, 0.004, 0.32, 16, SIMD3(0.94, 0.97, 1.0), a: 0.32, env: 0.2)
            glassPane(x + 0.02, y0 + 0.32, 0, 0.004, 0.12, 16, SIMD3(0.94, 0.97, 1.0), a: 0.14, env: 0.2)
        } else {
            glassPane(x + 0.02, y0, 0, 0.004, 0.14, 16, yellowed ? SIMD3(0.85, 0.78, 0.50) : SIMD3(0.90, 0.92, 0.94), a: 0.18, env: 0.2)
        }
    }

    /// Provinces sans patinoire : cèdre (C.-B.), port de pêche (Maritimes, Terre-Neuve), prairie (Saskatchewan).
    mutating func provinceSignature(_ ai: Int) {
        switch ai {
        case 19: /* Colombie-Britannique : mâts de cèdre sculptés, bandes rouge et noir */
            for z in [-8.0, 0.0, 8.0] as [Float] {
                box(-12.4, 0, z, 0.45, 3.4, 0.45, SIMD3(0.48, 0.28, 0.16))
                for j in 0..<4 {
                    let y = 0.5 + Float(j) * 0.75
                    box(-12.15, y, z, 0.06, 0.3, 0.5, j % 2 == 0 ? SIMD3(0.75, 0.12, 0.10) : SIMD3(0.08, 0.08, 0.09))
                    box(-12.13, y + 0.1, z, 0.04, 0.08, 0.14, SIMD3(0.95, 0.95, 0.90), glow: 0.1)
                }
                box(-12.4, 3.4, z, 1.4, 0.12, 0.35, SIMD3(0.48, 0.28, 0.16))
            }
        case 23, 24, 26: /* Nouvelle-Écosse, Nouveau-Brunswick, Terre-Neuve : casiers à homard, bouées, cordage */
            for k in 0..<6 {
                let z = -8.0 + Float(k) * 3.2
                box(-12.2, Float(k % 2) * 0.55, z, 0.9, 0.55, 0.6, SIMD3(0.55, 0.40, 0.24))
                box(-12.2, Float(k % 2) * 0.55 + 0.27, z, 0.92, 0.02, 0.62, SIMD3(0.20, 0.30, 0.22))
                orb(-12.6, 1.6 + Float(k % 3) * 0.3, z + 0.8, 0.3, 0.42, 0.3,
                    k % 2 == 0 ? SIMD3(0.92, 0.35, 0.10) : SIMD3(0.95, 0.85, 0.15))
            }
            box(-12.65, 1.9, 0, 0.03, 0.03, 18, SIMD3(0.78, 0.70, 0.52))
            if ai == 26 { box(-12.62, 0.4, 0, 0.02, 1.2, 1.6, SIMD3(0.10, 0.45, 0.25), glow: 0.15) }
        case 25: /* Saskatchewan : balles de foin, silo à grain miniature */
            for (k, z) in ([-8.0, -5.5, 5.5, 8.0] as [Float]).enumerated() {
                box(-12.0, 0, z, 1.1, 0.7, 1.4, SIMD3(0.85, 0.72, 0.38), ry: Float(k) * 0.12)
                box(-12.0, 0.7, z, 1.12, 0.02, 1.42, SIMD3(0.70, 0.56, 0.26))
            }
            box(-12.5, 0, 0, 1.2, 3.6, 1.2, SIMD3(0.70, 0.18, 0.14))
            box(-12.5, 3.6, 0, 0.9, 0.9, 0.9, SIMD3(0.70, 0.18, 0.14), ry: 0.78)
            box(-11.88, 2.6, 0, 0.02, 0.5, 0.9, SIMD3(0.95, 0.95, 0.92), glow: 0.1)
        default: /* Repli : muret communautaire sans vitre */
            box(-12.7, 0, 0, 0.12, 1.0, 16, SIMD3(0.92, 0.92, 0.90))
            box(-12.7, 1.0, 0, 0.16, 0.06, 16, SIMD3(0.20, 0.30, 0.65))
        }
    }
}

// ARENES-PURE-END

/// Section 02 — décors intérieurs par lieu. Ne remplace rien.
final class SectionArenes: PongSection {
    let id = "02-arenes"
    var replaces: Set<String> { [] }
    /// Budget du contrat : 2 500 instances / image.
    static let budget = 2500
    private var cache: [Int: ArenesBuilder] = [:]

    func setup(_ k: SectionKit) -> Bool {
        /* Préconstruit les 27 salles une fois (aucune allocation Metal, aucun fichier). */
        for i in 0..<ArenesData.count { cache[i] = ArenesBuilder.build(i) }
        return true
    }

    func append(_ b: inout SectionBatches, _ c: SectionContext) {
        let ai = c.arena
        guard ai >= 0 && ai < ArenesData.count else { return }
        let room: ArenesBuilder
        if let r = cache[ai] { room = r } else { room = ArenesBuilder.build(ai); cache[ai] = room }
        let o0 = b.opaqueCubes.count, s0 = b.litSpheres.count, t0 = b.transCubes.count, g0 = b.glow.count
        b.opaqueCubes.append(contentsOf: room.o)
        b.litSpheres.append(contentsOf: room.s)
        b.transCubes.append(contentsOf: room.t)
        b.glow.append(contentsOf: room.h)
        /* Halos qui respirent doucement (lampes, torches, phares). */
        if g0 < b.glow.count {
            let k = 0.85 + 0.15 * sin(c.time * 2.3)
            for i in g0..<b.glow.count { b.glow[i].color.w *= k }
        }
        /* Glissement entre arènes (menu « Choisir l'arène ») : décalage + fondu. */
        if c.arenaOffsetX != 0 || c.arenaAlpha < 1 {
            c.place(&b.opaqueCubes, from: o0); c.place(&b.litSpheres, from: s0)
            c.place(&b.transCubes, from: t0); c.place(&b.glow, from: g0)
            if c.arenaAlpha < 0.999 {
                /* Les opaques passent dans les lots translucides pendant le fondu. */
                b.transCubes.append(contentsOf: b.opaqueCubes[o0...]); b.opaqueCubes.removeSubrange(o0...)
                b.transSpheres.append(contentsOf: b.litSpheres[s0...]); b.litSpheres.removeSubrange(s0...)
            }
        }
    }
}
