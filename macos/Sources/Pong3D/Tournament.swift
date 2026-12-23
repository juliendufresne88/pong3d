import CPong3D
import Foundation
import QuartzCore
import simd

// Tournoi inter-pays façon séries éliminatoires de la LNH.
// Logique (tableau, séries, avantage de la glace, simulation IA) : core/src/tournament.c (testée).
// Ici : écran de préparation, tableau des séries, lancement des matchs, célébrations.

final class TournamentController {
    enum Screen { case closed, setup, bracket }
    var screen: Screen = .closed
    var tour = PgTour()
    var started = false
    /* Réglages */
    static let teams8 = [18, 20, 3, 0, 14, 10, 2, 15]               /* Québec, Ontario, Texas, New York, Moscou, Mexico, Californie, Saint-Pétersbourg */
    static let teams16 = [18, 20, 3, 0, 14, 10, 2, 15, 19, 21, 4, 5, 9, 13, 16, 23]
    var size = 8
    var winsNeeded = 3
    var pick = 0                       /* tête de série choisie par le joueur */
    var pending: (round: Int, k: Int)? = nil
    var lastPhase: Int32 = -1
    var message = ""
    var messageAt: Double = 0
    var openedAt: Double = 0
    /* Réglages du joueur forcés pendant un match de tournoi (1 joueur, 1 manche), rendus au retour au menu. */
    var savedOpts: (players: Int32, series: Int32)? = nil

    var teams: [Int] { size == 16 ? Self.teams16 : Self.teams8 }

    func arenaName(_ a: Int) -> String { a >= 0 ? String(cString: pg_arena_name(Int32(a))) : "?" }
    func flagCode(_ a: Int) -> String { a >= 0 ? String(cString: pg_arena_flag(Int32(a))) : "" }
    func teamArena(_ seed: Int) -> Int { seed >= 0 && seed < 16 ? Int(withUnsafeBytes(of: tour.team) { $0.bindMemory(to: Int32.self)[seed] }) : -1 }
    func series(_ r: Int, _ k: Int) -> PgTourSeries {
        withUnsafeBytes(of: tour.s) { raw in raw.bindMemory(to: PgTourSeries.self)[r * 8 + k] }
    }

    static var fileURL: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSTemporaryDirectory())
        return base.appendingPathComponent("Pong3D", isDirectory: true).appendingPathComponent("tournoi.txt")
    }

    func persist() {
        guard started else { return }
        var buf = [CChar](repeating: 0, count: 4096)
        let n = buf.withUnsafeMutableBufferPointer { pg_tour_save(&tour, $0.baseAddress, Int32($0.count)) }
        guard n > 0 else { return }
        let body = String(cString: buf)
        let text = "started 1\nsize \(size)\nwins \(winsNeeded)\npick \(pick)\n" + body
        let url = Self.fileURL
        try? FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try? text.write(to: url, atomically: true, encoding: .utf8)
    }

    func restore() {
        guard let text = try? String(contentsOf: Self.fileURL, encoding: .utf8) else { return }
        let lines = text.split(separator: "\n", omittingEmptySubsequences: false).map(String.init)
        guard lines.count >= 5 else { return }
        func field(_ line: String, _ key: String) -> Int? {
            let parts = line.split(separator: " ")
            guard parts.count >= 2, parts[0] == key, let v = Int(parts[1]) else { return nil }
            return v
        }
        guard field(lines[0], "started") == 1,
              let sizeN = field(lines[1], "size"),
              let winsN = field(lines[2], "wins"),
              let pickN = field(lines[3], "pick") else { return }
        let body = lines.dropFirst(4).joined(separator: "\n")
        var loaded = PgTour()
        let ok = body.withCString { pg_tour_load(&loaded, $0) }
        guard ok != 0 else { return }
        tour = loaded
        started = true
        size = (loaded.size == 16) ? 16 : 8
        winsNeeded = Int(loaded.wins_needed)
        if sizeN == 8 || sizeN == 16 { size = sizeN }
        if winsN >= 1 && winsN <= 4 { winsNeeded = winsN }
        pick = max(0, min(size - 1, pickN))
        pending = nil
        say("Tournoi repris.")
    }

    func begin() {
        var arr = teams.map { Int32($0) }
        let seed = UInt32(truncatingIfNeeded: Int(Date().timeIntervalSince1970)) | 1
        arr.withUnsafeMutableBufferPointer { pg_tour_init(&tour, Int32(size), Int32(winsNeeded), $0.baseAddress, Int32(pick), seed) }
        started = true
        screen = .bracket
        say("Tournoi lancé : \(arenaName(teams[pick])) est tête de série n° \(pick + 1)")
        persist()
    }

    func say(_ s: String) { message = s; messageAt = CACurrentMediaTime() }

    /// Prépare et lance le prochain match du joueur. Renvoie false si rien à jouer.
    func playNext(_ game: UnsafeMutablePointer<PgGame>) -> Bool {
        let k = Int(pg_tour_player_series(&tour))
        guard started, k >= 0 else { return false }
        let r = Int(tour.round)
        let s = series(r, k)
        let host = Int(pg_tour_next_host(&tour, Int32(r), Int32(k)))
        let opp = s.hi == tour.player ? Int(s.lo) : Int(s.hi)
        let hostArena = teamArena(host), oppArena = teamArena(opp)
        if savedOpts == nil { savedOpts = (pg_opt_get(game, Int32(PG_OPT_PLAYERS)), pg_opt_get(game, Int32(PG_OPT_SERIES))) }
        _ = pg_opt_set(game, Int32(PG_OPT_PLAYERS), 1)
        _ = pg_opt_set(game, Int32(PG_OPT_SERIES), 1)
        let fromArena = Int(pg_arena_current(game))
        if !(PlanetTravel.shared?.ready ?? false) { pg_arena_set_choice(game, Int32(hostArena)) }
        /* Adversaire : un personnage de la région adverse si possible. */
        var ci = -1
        for i in 0..<Int(pg_char_count()) where Int(pg_arena_for_char(Int32(i))) == oppArena { ci = i; break }
        let human = Int(pg_human_side(game))
        let aiSide = human == Int(PG_SIDE_LEFT) ? Int(PG_SIDE_RIGHT) : Int(PG_SIDE_LEFT)
        if ci >= 0 { pg_char_set(game, Int32(aiSide), Int32(ci)) }
        pending = (r, k)
        let gameNo = Int(s.w_hi + s.w_lo + 1)
        PongCrowdSupport.active = true
        PongCrowdSupport.hostArena = hostArena
        PongCrowdSupport.round = r
        PongCrowdSupport.rounds = Int(tour.rounds)
        PongCrowdSupport.decisive = Int(s.w_hi) == winsNeeded - 1 && Int(s.w_lo) == winsNeeded - 1
        /* Camps : l'humain porte l'équipe choisie, l'IA l'équipe adverse. */
        let myArena = teamArena(Int(tour.player))
        let theirArena = oppArena
        let humanHi = Int(s.hi) == Int(tour.player)
        let myWins = Int(humanHi ? s.w_hi : s.w_lo), theirWins = Int(humanHi ? s.w_lo : s.w_hi)
        if human == Int(PG_SIDE_LEFT) {
            PongCrowdSupport.arenaL = myArena; PongCrowdSupport.arenaR = theirArena
            PongCrowdSupport.seriesL = myWins; PongCrowdSupport.seriesR = theirWins
        } else {
            PongCrowdSupport.arenaL = theirArena; PongCrowdSupport.arenaR = myArena
            PongCrowdSupport.seriesL = theirWins; PongCrowdSupport.seriesR = myWins
        }
        PongCrowdSupport.winsNeeded = winsNeeded
        screen = .closed
        /* Transition 3D : salle actuelle → planète → arc géodésique → plongée dans la salle hôte. */
        if let pt = PlanetTravel.shared, pt.ready {
            let g = game, from = fromArena
            pt.travel(from: from, to: hostArena,
                      onSwitch: { a in pg_arena_set_choice(g, Int32(a)) },
                      onDone: { pg_match_start(g, 1) })
        } else {
            pg_match_start(game, 1)
        }
        say("\(roundName(r)) · match \(gameNo) à \(arenaName(hostArena))")
        return true
    }

    func roundName(_ r: Int) -> String {
        let left = Int(tour.rounds) - r
        switch left {
        case 1: return "Finale"
        case 2: return "Demi-finales"
        case 3: return "Quarts de finale"
        default: return "Huitièmes de finale"
        }
    }

    enum Outcome { case none, matchWon, matchLost, seriesWon, seriesLost, cup }

    /// Enregistre un match du joueur ; fait avancer les autres séries d'un match (en parallèle).
    func record(humanWon: Bool) -> Outcome {
        guard let p = pending, started else { return .none }
        pending = nil
        let s = series(p.round, p.k)
        let playerIsHi = Int(s.hi) == Int(tour.player)
        let ended = pg_tour_record(&tour, Int32(p.round), Int32(p.k), (playerIsHi == humanWon) ? 1 : 0) != 0
        /* Les autres séries jouent aussi leur match (simulation déterministe). */
        for k in 0..<Int(pg_tour_series_count(&tour, Int32(p.round))) where k != p.k {
            let o = series(p.round, k)
            if o.done == 0 { _ = pg_tour_record(&tour, Int32(p.round), Int32(k), pg_tour_sim_game(&tour, Int32(p.round), Int32(k))) }
        }
        PongCrowdSupport.active = false
        if !ended {
            say(humanWon ? "Match gagné !" : "Match perdu.")
            persist()
            return humanWon ? .matchWon : .matchLost
        }
        pg_tour_sim_round(&tour)
        let won = Int(series(p.round, p.k).winner) == Int(tour.player)
        _ = pg_tour_advance(&tour)
        persist()
        if Int(tour.champion) == Int(tour.player) { say("LA COUPE EST À VOUS !"); return .cup }
        if won { say("Série gagnée ! Prochaine ronde : \(roundName(Int(tour.round)))"); return .seriesWon }
        say("Éliminé. Entrée : voir la suite du tableau.")
        return .seriesLost
    }

    /// Match de tournoi quitté avant la fin (pause → menu principal) : rien n'est enregistré,
    /// et le prochain match hors tournoi n'est plus compté comme un match de série.
    func abandon() {
        guard pending != nil else { return }
        pending = nil
        PongCrowdSupport.active = false
        say("Match non compté. Il reste à rejouer.")
        persist()
    }

    /// Rend les réglages Joueurs / Manches du joueur une fois revenu au menu.
    func restoreOptions(_ game: UnsafeMutablePointer<PgGame>) {
        guard pending == nil, let s = savedOpts else { return }
        savedOpts = nil
        _ = pg_opt_set(game, Int32(PG_OPT_PLAYERS), s.players)
        _ = pg_opt_set(game, Int32(PG_OPT_SERIES), s.series)
    }

    func simulateRest() {
        var g = 0
        while tour.champion < 0 && g < 8 { pg_tour_sim_round(&tour); _ = pg_tour_advance(&tour); g += 1 }
        say("Champion : \(arenaName(teamArena(Int(tour.champion))))")
        persist()
    }

    /// Test / capture : le joueur gagne tout jusqu'à la coupe.
    func forceCup() -> Bool {
        if !started { begin() }
        var guardN = 0
        while tour.champion < 0 && guardN < 40 {
            guardN += 1
            let k = Int(pg_tour_player_series(&tour))
            if k < 0 { pg_tour_sim_round(&tour); _ = pg_tour_advance(&tour); continue }
            pending = (Int(tour.round), k)
            _ = record(humanWon: true)
        }
        return Int(tour.champion) == Int(tour.player)
    }
}

extension MetalRenderer {
    func drawTournament(_ ui: inout [UIVert], _ tc: TournamentController, W: Float, H: Float, u: Float,
                        accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float) {
        let now = CACurrentMediaTime()
        if tc.screen == .closed {
            if !tc.message.isEmpty && now - tc.messageAt < 4 {
                let a = Float(min(1, (4 - (now - tc.messageAt)) / 0.6))
                textC(&ui, W * 0.5, H * 0.20, 30 * u, tc.message, SIMD4<Float>(1, 0.95, 0.7, a), .title)
            }
            return
        }
        panel(&ui, 0, 0, W, H, SIMD4<Float>(0.01, 0.02, 0.05, 0.86))
        let A4 = SIMD4<Float>(accent, 1), soft = SIMD4<Float>(0.88, 0.9, 0.96, 1), dim = SIMD4<Float>(0.62, 0.66, 0.76, 1)
        glowTitle(&ui, W * 0.5, 26 * u, 64 * u, "TOURNOI DES NATIONS", accent, accent2, beat)
        func flagChip(_ x: Float, _ y: Float, _ a: Int, _ h: Float) {
            let cols = PongFlagPalette.colors(a)
            let w = h * 1.5
            panel(&ui, x - 2 * u, y - 2 * u, w + 4 * u, h + 4 * u, SIMD4<Float>(0, 0, 0, 0.7))
            for (i, c) in cols.enumerated() {
                let sw = w / Float(max(cols.count, 1))
                panel(&ui, x + sw * Float(i), y, sw, h, SIMD4<Float>(c, 1))
            }
        }
        if tc.screen == .setup {
            let pw = 1000 * u, ph = 560 * u, px = (W - pw) * 0.5, py = 150 * u
            frame(&ui, px, py, pw, ph, SIMD4<Float>(0.06, 0.07, 0.13, 0.92), A4, 3 * u)
            textC(&ui, W * 0.5, py + 30 * u, 34 * u, "Choisissez votre pays", soft, .title)
            let a = tc.teams[tc.pick]
            flagChip(W * 0.5 - 90 * u, py + 100 * u, a, 120 * u)
            textC(&ui, W * 0.5, py + 240 * u, 44 * u, "‹  \(tc.arenaName(a))  ›", SIMD4<Float>(1, 1, 1, 1), .title)
            textC(&ui, W * 0.5, py + 300 * u, 22 * u, "Tête de série n° \(tc.pick + 1) sur \(tc.size)  ·  \(String(cString: pg_arena_country(Int32(a))))", dim)
            textC(&ui, W * 0.5, py + 360 * u, 26 * u, "Séries : premier à \(tc.winsNeeded) victoire\(tc.winsNeeded > 1 ? "s" : "") (meilleur de \(tc.winsNeeded * 2 - 1))   ·   Haut / Bas", soft)
            textC(&ui, W * 0.5, py + 405 * u, 26 * u, "Tableau : \(tc.size) pays   ·   Tab", soft)
            textC(&ui, W * 0.5, py + 470 * u, 24 * u, "Gauche / Droite : pays   ·   Entrée : lancer le tournoi   ·   Échap : retour", dim)
            return
        }
        /* Tableau des séries, style LNH : rondes en colonnes, gagnants vers la droite. */
        let t = tc.tour
        let rounds = Int(t.rounds)
        let colW = (W - 160 * u) / Float(rounds)
        let top = 130 * u, bottom = H - 120 * u
        for r in 0..<rounds {
            let n = Int(tc.size) >> (r + 1)
            let x = 80 * u + colW * Float(r) + 10 * u
            let isCur = r == Int(t.round) && t.champion < 0
            textC(&ui, x + (colW - 40 * u) * 0.5, top - 44 * u, 24 * u, tc.roundName(r), isCur ? A4 : dim, .title)
            let slotH = (bottom - top) / Float(n)
            for k in 0..<n {
                let y = top + slotH * Float(k) + slotH * 0.5 - 50 * u
                let bw = colW - 40 * u, bh = 100 * u
                let played = r < Int(t.round) || (r == Int(t.round))
                let s = tc.series(r, k)
                let mine = played && (Int(s.hi) == Int(t.player) || Int(s.lo) == Int(t.player))
                frame(&ui, x, y, bw, bh, SIMD4<Float>(mine ? accent * 0.25 : SIMD3<Float>(0.05, 0.06, 0.1), 0.92),
                      SIMD4<Float>(mine ? accent : SIMD3<Float>(0.4, 0.45, 0.55), 1), 2 * u)
                if !played { textC(&ui, x + bw * 0.5, y + 34 * u, 22 * u, "À déterminer", dim); continue }
                for (j, seed) in [Int(s.hi), Int(s.lo)].enumerated() {
                    let a = tc.teamArena(seed)
                    let yy = y + 12 * u + Float(j) * 42 * u
                    let w = j == 0 ? Int(s.w_hi) : Int(s.w_lo)
                    let lost = s.done != 0 && Int(s.winner) != seed
                    flagChip(x + 12 * u, yy + 4 * u, a, 24 * u)
                    let nm = "\(seed + 1). \(tc.arenaName(a))"
                    text(&ui, x + 60 * u, yy, 22 * u, nm, lost ? dim : (seed == Int(t.player) ? SIMD4<Float>(1, 0.95, 0.6, 1) : soft))
                    textR(&ui, x + bw - 14 * u, yy - 2 * u, 28 * u, "\(w)", lost ? dim : SIMD4<Float>(1, 1, 1, 1), .title)
                }
                if s.done == 0 && (s.w_hi + s.w_lo) > 0 {
                    let host = Int(pg_tour_next_host(&tc.tour, Int32(r), Int32(k)))
                    text(&ui, x + 12 * u, y + bh + 2 * u, 15 * u, "Prochain match chez \(tc.arenaName(tc.teamArena(host)))", dim)
                }
            }
        }
        if t.champion >= 0 {
            let a = tc.teamArena(Int(t.champion))
            textC(&ui, W * 0.5, H - 108 * u, 34 * u, "Champion : \(tc.arenaName(a))", SIMD4<Float>(1, 0.85, 0.3, 1), .title)
        } else if pg_tour_player_series(&tc.tour) >= 0 {
            let r = Int(t.round), k = Int(pg_tour_player_series(&tc.tour))
            let host = Int(pg_tour_next_host(&tc.tour, Int32(r), Int32(k)))
            let s = tc.series(r, k)
            textC(&ui, W * 0.5, H - 108 * u, 26 * u, "Entrée : jouer le match \(s.w_hi + s.w_lo + 1) (\(s.w_hi)-\(s.w_lo)) chez \(tc.arenaName(tc.teamArena(host)))", soft)
        } else {
            textC(&ui, W * 0.5, H - 108 * u, 26 * u, "Entrée : simuler la suite du tableau", soft)
        }
        textC(&ui, W * 0.5, H - 66 * u, 20 * u, "Échap : menu (tournoi conservé) · T : rouvrir", dim)
        if !tc.message.isEmpty && now - tc.messageAt < 5 {
            textC(&ui, W * 0.5, H - 150 * u, 24 * u, tc.message, SIMD4<Float>(1, 0.95, 0.7, 1))
        }
    }
}
