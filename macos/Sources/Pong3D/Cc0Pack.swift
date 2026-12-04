import Foundation

/// Affectation du pack CC0 (sols sportifs, métal brossé, verre, HDRI d'intro).
/// Les noms sont les dossiers de `assets/textures-cc0` et `assets/hdri-cc0`.
/// Si un JPEG manque, TextureLibrary répond par un repli et l'appelant garde
/// la couleur plate / le ciel procédural.
enum Cc0Pack {
    /// Ciel de la cinématique (20 plans). Le logo et le titre final restent froids.
    static func introName(shot: Int) -> String {
        switch shot {
        case 0, 18, 19: return "hdri-lutte"   /* logo, titre, pose menu */
        case 1, 4, 12: return "hdri-stade"    /* gymnase, Québec, quatre */
        case 3, 5, 11: return "hdri-orlando"  /* globe, côtes, Wyatt */
        case 6, 14, 17: return "hdri-cirque"  /* nuits, Ozzy, balle */
        case 8: return "hdri-lutte"           /* givre */
        default: return shot % 2 == 0 ? "hdri-cirque" : "hdri-stade"
        }
    }

    /// Reflet d'arène (jamais le ciel de jeu). Kits : voir core/src/arenas.c.
    static func arenaHdri(kit: Int) -> String {
        switch kit {
        case 0, 2, 7, 19, 21: return "hdri-orlando"
        case 3, 4, 9, 12, 16: return "hdri-cirque"
        case 1, 10, 11, 13, 17: return "hdri-lutte"
        default: return "hdri-stade"
        }
    }

    static func court(kit: Int) -> String {
        switch kit {
        case 0, 10, 11, 17, 21, 24: return "asphalte-piste"
        case 2, 4, 13, 16, 20: return "piste-bleue"
        case 1, 8, 9, 12: return "caoutchouc-gym"
        default: return "parquet-gymnase"
        }
    }

    static func metal(kit: Int) -> String {
        switch kit {
        case 2, 4, 8, 14, 15: return "alu-brosse"
        case 0, 10, 11, 13, 17: return "acier-brosse"
        default: return "acier-brosse-argent"
        }
    }

    /// Verre du portail. Le monde (néon, espace, disco) prime sur le kit, pour garder la palette.
    static func glass(world: Int, kit: Int) -> String {
        if world == 4 || kit == 4 || kit == 16 { return "onyx" }
        if world == 0 || world == 1 || kit == 0 || kit == 10 || kit == 13 { return "verre-nuit" }
        return "facade-verre"
    }
}
