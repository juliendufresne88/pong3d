import CPong3D
import Foundation
import Metal
import simd

// Cadre d'intégration des sections livrées en parallèle (30 nov. 2026).
// Voir contrib/sections-20261130/CONTRAT.md.

struct SectionKit {
    let device: MTLDevice
    let queue: MTLCommandQueue
    let cube: MTLBuffer
    let cubeCount: Int
    let sphere: MTLBuffer
    let sphereCount: Int
    let uniforms: MTLBuffer
    /* Cible de la passe principale (palier Graphismes) : toute pipeline de section doit la reprendre, MSAA compris. */
    var colorFormat: MTLPixelFormat { RenderTarget.colorFormat }
    var depthFormat: MTLPixelFormat { RenderTarget.depthFormat }
    var sampleCount: Int { RenderTarget.sampleCount }
}

struct SectionContext {
    let game: UnsafeMutablePointer<PgGame>
    let bv: PgView
    let phase: Int32
    let arena: Int
    let arenaName: String
    let region: String
    let country: String
    let flag: String
    let style: String
    let condition: String
    let kit: Int
    let seed: UInt32
    let arenaOffsetX: Float
    let arenaAlpha: Float
    let world: Int
    let time: Float
    let dt: Float
    let beat: Float
    let eye: SIMD3<Float>
    let target: SIMD3<Float>
    let viewProj: float4x4
    let screen: SIMD2<Float>
    var uiScale: Float { screen.y / 900 }
    let accent: SIMD3<Float>
    let accent2: SIMD3<Float>
    let uniforms: MTLBuffer
    /// Slot du ring-buffer ×3 de cette image (uniforms, instances, ciel, phare).
    let frameSlot: Int
    /// Carte d'ombre 4096, liée seulement en Hard as Fuck. Léger et Moyen : nil.
    var shadowMap: MTLTexture? = nil
    var shadowSampler: MTLSamplerState? = nil
    /// HDRI de reflet de l'image. rinkGlassPS ne le lit qu'en Hard as Fuck.
    var envMap: MTLTexture? = nil

    func trs(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, ry: Float = 0) -> float4x4 {
        pongTRS(x, y, z, sx, sy, sz, ry: ry)
    }
    func inst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, glow: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, 0, 0, 0))
    }
    /// Applique le glissement d'arène (menu) aux instances ajoutées depuis `from`.
    func place(_ arr: inout [GPUInstance], from: Int) {
        if from >= arr.count || (arenaOffsetX == 0 && arenaAlpha >= 1) { return }
        for i in from..<arr.count {
            arr[i].model.columns.3.x += arenaOffsetX
            arr[i].color.w *= arenaAlpha
        }
    }

    static func arenaInfo(_ ai: Int) -> (String, String, String, String, String, String, Int, UInt32) {
        guard ai >= 0 && ai < Int(PG_ARENA_COUNT) else { return ("", "", "", "", "", "", 0, 0) }
        let i = Int32(ai)
        func s(_ p: UnsafePointer<CChar>?) -> String { p.map { String(cString: $0) } ?? "" }
        return (s(pg_arena_name(i)), s(pg_arena_region(i)), s(pg_arena_country(i)), s(pg_arena_flag(i)),
                s(pg_arena_style(i)), s(pg_arena_condition(i)), Int(pg_arena_kit(i)), pg_arena_seed(i))
    }
}

struct SectionBatches {
    var opaqueCubes: [GPUInstance]
    var litSpheres: [GPUInstance]
    var transCubes: [GPUInstance]
    var transSpheres: [GPUInstance]
    var glow: [GPUInstance]
}

protocol PongSection: AnyObject {
    var id: String { get }
    var replaces: Set<String> { get }
    func setup(_ k: SectionKit) -> Bool
    func append(_ b: inout SectionBatches, _ c: SectionContext)
    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext)
    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    /// Vrai si `drawSky` recouvre tout l'écran de façon opaque : le fond plein écran du moteur est alors inutile.
    func coversSkyOpaque(_ c: SectionContext) -> Bool
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    /// Depth-only Hard as Fuck. Léger et Moyen n'ouvrent pas cette passe.
    func castShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer)
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext)
}

extension PongSection {
    var replaces: Set<String> { [] }
    func setup(_ k: SectionKit) -> Bool { true }
    func append(_ b: inout SectionBatches, _ c: SectionContext) {}
    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext) {}
    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func coversSkyOpaque(_ c: SectionContext) -> Bool { false }
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func castShadow(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer) {}
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext) {}
}

enum PongSectionRegistry {
    /// Ordre : 02-arenes, 08-tables, 03-foule, 04-etoiles, 05-ville, 06-phare.
    static func make() -> [PongSection] {
        var s: [PongSection] = []
        // INTEGRATION: ajouter les sections ici (ordre du contrat).
        s.append(SectionArenes())  // 02-arenes (La Tannante)
        s.append(SectionTables())  // 08-tables (La Tannante)
        s.append(SectionRinkBoards()) // bandes LNH + vitre (usure de balle)
        s.append(SectionFoule())   // 03-foule (Mousse de nombril)
        s.append(SectionCielEspace()) // A5-ciel-espace-x2 (Mardàmanger ; remplace 04)
        s.append(SectionVille())   // 05-ville (Madame Proprette Kosinski)
        s.append(SectionPhare())   // 06-phare (Monsieur Bonheur)
        return s
    }
}

// MARK: - Palette de drapeau par arène (source unique : table 08 + stroboscope du phare 06)

enum PongFlagPalette {
    /// La section 08-tables peut brancher sa propre palette ici (dans son setup).
    /// Retourner nil = palette de repli ci-dessous.
    nonisolated(unsafe) static var provider: ((Int) -> [SIMD3<Float>]?)? = nil

    static func colors(_ arena: Int) -> [SIMD3<Float>] {
        if let p = provider, let c = p(arena), !c.isEmpty { return c }
        return fallback(arena)
    }

    /// Couleurs principales (approximatives, sRGB) du drapeau de l'État / de la province / du pays.
    static func fallback(_ arena: Int) -> [SIMD3<Float>] {
        let W = SIMD3<Float>(0.97, 0.97, 0.97)
        let red = SIMD3<Float>(0.80, 0.08, 0.14), blue = SIMD3<Float>(0.00, 0.20, 0.53)
        let gold = SIMD3<Float>(1.00, 0.78, 0.10), green = SIMD3<Float>(0.00, 0.47, 0.24)
        switch arena {
        case 0: return [blue, gold, W]                                       /* New York */
        case 1: return [red, gold, SIMD3<Float>(0.80, 0.45, 0.20), blue]      /* Arizona */
        case 2: return [W, red, SIMD3<Float>(0.45, 0.30, 0.15)]               /* Californie */
        case 3: return [blue, W, red]                                        /* Texas */
        case 4: return [W, red]                                              /* Floride */
        case 5: return [W, SIMD3<Float>(0.45, 0.72, 0.93), red]               /* Illinois (Chicago) */
        case 6: return [W, blue, gold]                                       /* Massachusetts */
        case 7: return [blue, W, red, gold]                                  /* Colorado */
        case 8: return [green, W, red]                                       /* Yucatán */
        case 9: return [SIMD3<Float>(0.00, 0.22, 0.62), gold]                 /* Jalisco */
        case 10, 11, 12: return [green, W, red]                              /* Mexico, Nuevo León, Oaxaca */
        case 13: return [W, green]                                           /* Sibérie */
        case 14: return [red, W, blue]                                       /* Moscou (Saint-Georges) */
        case 15: return [red, W, gold]                                       /* Saint-Pétersbourg */
        case 16: return [green, W, red]                                      /* Tatarstan */
        case 17: return [W, SIMD3<Float>(0.00, 0.22, 0.65), red]              /* Oural (Russie) */
        case 18: return [SIMD3<Float>(0.00, 0.24, 0.60), W]                   /* Québec (fleurdelisé) */
        case 19: return [blue, W, red, gold]                                 /* Colombie-Britannique */
        case 20: return [red, W, blue]                                       /* Ontario */
        case 21: return [blue, gold, W]                                      /* Alberta */
        case 22: return [red, W, blue]                                       /* Manitoba */
        case 23: return [W, SIMD3<Float>(0.00, 0.30, 0.65), gold, red]        /* Nouvelle-Écosse */
        case 24: return [gold, red, blue, W]                                 /* Nouveau-Brunswick */
        case 25: return [green, gold]                                        /* Saskatchewan */
        case 26: return [blue, red, gold, W]                                 /* Terre-Neuve-et-Labrador */
        default: return [W, red]
        }
    }
}

// MARK: - Soutien de la foule (crowdSupport), branché sur le tournoi

/// Contexte d'enjeu lu par la foule (03) : pays hôte, camps, discipline, ronde, série, score.
/// Le calcul lui-même est en C (`pg_crowd_compute`, testé dans core/tests).
enum PongCrowdSupport {
    nonisolated(unsafe) static var active = false   /* match de tournoi en cours */
    nonisolated(unsafe) static var hostArena = -1
    nonisolated(unsafe) static var round = 0        /* 0 quarts … rounds-1 finale */
    nonisolated(unsafe) static var rounds = 3
    nonisolated(unsafe) static var decisive = false /* match qui peut clore la série des deux côtés */
    nonisolated(unsafe) static var arenaL = -1      /* salle (équipe) de chaque camp en tournoi */
    nonisolated(unsafe) static var arenaR = -1
    nonisolated(unsafe) static var seriesL = 0
    nonisolated(unsafe) static var seriesR = 0
    nonisolated(unsafe) static var winsNeeded = 0
    /// Dernier résultat calculé (lu par la foule et pour le débogage).
    nonisolated(unsafe) static var last = PgCrowdOut(share_l: 0.5, base_l: 0.5, intensity: 0.3, popularity: 0.4)

    /// Entrées du calcul pour la salle `host` : tournoi si actif, sinon région des personnages et série en cours.
    static func input(game: UnsafeMutablePointer<PgGame>, bv: PgView, host: Int) -> PgCrowdIn {
        var inp = PgCrowdIn()
        /* Tournoi : le pays hôte est celui du match (avantage de la glace), même pendant le voyage planète. */
        inp.host_arena = Int32(active && hostArena >= 0 ? hostArena : host)
        inp.discipline = pg_crowd_discipline_for_model(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL)))
        if active {
            inp.arena_l = Int32(arenaL); inp.arena_r = Int32(arenaR)
            inp.round = Int32(round); inp.rounds = Int32(rounds)
            inp.series_l = Int32(seriesL); inp.series_r = Int32(seriesR); inp.wins_needed = Int32(winsNeeded)
        } else {
            let cl = pg_char_id(game, Int32(PG_SIDE_LEFT)), cr = pg_char_id(game, Int32(PG_SIDE_RIGHT))
            inp.arena_l = (cl >= 0 && cl < pg_char_count()) ? pg_arena_for_char(cl) : -1
            inp.arena_r = (cr >= 0 && cr < pg_char_count()) ? pg_arena_for_char(cr) : -1
            inp.round = 0; inp.rounds = 1
            inp.series_l = bv.games_l; inp.series_r = bv.games_r
            inp.wins_needed = bv.series > 1 ? (bv.series + 1) / 2 : 0
        }
        inp.score_l = bv.score_l; inp.score_r = bv.score_r
        return inp
    }

    static func compute(game: UnsafeMutablePointer<PgGame>, bv: PgView, host: Int) -> PgCrowdOut {
        var inp = input(game: game, bv: bv, host: host)
        var out = PgCrowdOut()
        pg_crowd_compute(&inp, &out)
        last = out
        return out
    }
}
