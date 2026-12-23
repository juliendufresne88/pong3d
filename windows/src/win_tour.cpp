/* Tournoi des nations — écrans, matchs, sauvegarde %APPDATA%\Pong3D\tournoi.txt.
 * Tableau, séries, avantage de la glace et simulation : core/src/tournament.c. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "win_tour.h"

enum { TOUR_CLOSED = 0, TOUR_SETUP = 1, TOUR_BRACKET = 2 };
enum { HIT_TOUR = 5 };
enum {
    ID_PREV = 1, ID_NEXT = 2, ID_SIZE = 3, ID_WUP = 4, ID_WDN = 5,
    ID_START = 6, ID_BACK = 7, ID_PLAY = 8, ID_SIM = 9
};

static const int kTeams8[8] = {18, 20, 3, 0, 14, 10, 2, 15};
static const int kTeams16[16] = {18, 20, 3, 0, 14, 10, 2, 15, 19, 21, 4, 5, 9, 13, 16, 23};

static int g_screen = TOUR_CLOSED;
static int g_started = 0;
static int g_size = 8;
static int g_wins = 3;
static int g_pick = 0;
static int g_pending = 0;
static int g_pend_r = 0, g_pend_k = 0;
static int g_saved_players = -1, g_saved_series = -1;
static int g_last_phase = -1;
static uint32_t g_pad_prev = 0;
static PgTour g_tour;
static char g_msg[160];
static wchar_t g_path[MAX_PATH];

static const int *teams(void) { return g_size == 16 ? kTeams16 : kTeams8; }

static int team_arena(int seed) {
    if (seed < 0 || seed >= 16) return -1;
    return g_tour.team[seed];
}

static const char *arena_name(int a) {
    const char *n = (a >= 0) ? pg_arena_name(a) : "?";
    return n && n[0] ? n : "?";
}

static void say(const char *s) {
    std::snprintf(g_msg, sizeof(g_msg), "%s", s ? s : "");
}

static const char *round_name(int r) {
    int left = g_tour.rounds - r;
    if (left == 1) return "Finale";
    if (left == 2) return "Demi-finales";
    if (left == 3) return "Quarts de finale";
    return "Huitiemes de finale";
}

static void tour_path(void) {
    wchar_t app[MAX_PATH], dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    g_path[0] = 0;
    if (!n || n >= MAX_PATH) return;
    if (swprintf(dir, MAX_PATH, L"%s\\Pong3D", app) < 0) return;
    CreateDirectoryW(dir, nullptr);
    if (swprintf(g_path, MAX_PATH, L"%s\\tournoi.txt", dir) < 0) g_path[0] = 0;
}

void win_tour_boot(void) {
    g_screen = TOUR_CLOSED;
    g_started = 0;
    g_size = 8;
    g_wins = 3;
    g_pick = 0;
    g_pending = 0;
    g_saved_players = -1;
    g_saved_series = -1;
    g_last_phase = -1;
    g_pad_prev = 0;
    g_msg[0] = 0;
    std::memset(&g_tour, 0, sizeof(g_tour));
    tour_path();
}

void win_tour_save(void) {
    char body[4096], file[4608];
    int n, m;
    HANDLE f;
    DWORD wrote = 0;
    if (!g_path[0] || !g_started) return;
    n = pg_tour_save(&g_tour, body, (int)sizeof(body));
    if (n < 0) return;
    m = std::snprintf(file, sizeof(file), "started 1\nsize %d\nwins %d\npick %d\n%s",
                      g_size, g_wins, g_pick, body);
    if (m < 0 || m >= (int)sizeof(file)) return;
    f = CreateFileW(g_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, file, (DWORD)m, &wrote, nullptr);
    CloseHandle(f);
}

void win_tour_load(void) {
    HANDLE f;
    char buf[4608];
    DWORD n = 0;
    const char *p;
    int started = 0, size = 8, wins = 3, pick = 0;
    if (!g_path[0]) tour_path();
    if (!g_path[0]) return;
    f = CreateFileW(g_path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    if (!ReadFile(f, buf, sizeof(buf) - 1, &n, nullptr)) {
        CloseHandle(f);
        return;
    }
    CloseHandle(f);
    buf[n] = 0;
    p = buf;
    if (std::sscanf(p, "started %d", &started) != 1) return;
    p = std::strchr(p, '\n');
    if (!p) return;
    p++;
    if (std::sscanf(p, "size %d", &size) != 1) return;
    p = std::strchr(p, '\n');
    if (!p) return;
    p++;
    if (std::sscanf(p, "wins %d", &wins) != 1) return;
    p = std::strchr(p, '\n');
    if (!p) return;
    p++;
    if (std::sscanf(p, "pick %d", &pick) != 1) return;
    p = std::strchr(p, '\n');
    if (!p) return;
    p++;
    if (!started) return;
    if (size != 8 && size != 16) return;
    if (wins < 1) wins = 1;
    if (wins > 4) wins = 4;
    if (pick < 0 || pick >= size) pick = 0;
    if (!pg_tour_load(&g_tour, p)) return;
    g_started = 1;
    g_size = g_tour.size;
    g_wins = g_tour.wins_needed;
    g_pick = pick;
    g_pending = 0;
    say("Tournoi repris.");
}

int win_tour_open(void) { return g_screen != TOUR_CLOSED; }

void win_tour_request_open(void) {
    g_screen = g_started ? TOUR_BRACKET : TOUR_SETUP;
}

static void restore_opts(PgGame *g) {
    if (!g || g_pending || g_saved_players < 0) return;
    pg_opt_set(g, PG_OPT_PLAYERS, g_saved_players);
    pg_opt_set(g, PG_OPT_SERIES, g_saved_series);
    g_saved_players = -1;
    g_saved_series = -1;
}

static void begin_tour(void) {
    int arr[16];
    int i;
    unsigned seed;
    const int *src = teams();
    for (i = 0; i < g_size; i++) arr[i] = src[i];
    seed = (unsigned)std::time(nullptr);
    if (seed == 0) seed = 1u;
    seed |= 1u;
    pg_tour_init(&g_tour, g_size, g_wins, arr, g_pick, seed);
    g_started = 1;
    g_pending = 0;
    g_screen = TOUR_BRACKET;
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Tournoi lance : %s est tete de serie n. %d",
                      arena_name(src[g_pick]), g_pick + 1);
        say(line);
    }
    win_tour_save();
}

static int play_next(PgGame *g) {
    int k, r, host, opp, hostArena, oppArena, ci, human, aiSide, gameNo;
    PgTourSeries s;
    if (!g || !g_started) return 0;
    k = pg_tour_player_series(&g_tour);
    if (k < 0) return 0;
    r = g_tour.round;
    s = g_tour.s[r][k];
    host = pg_tour_next_host(&g_tour, r, k);
    opp = (s.hi == g_tour.player) ? s.lo : s.hi;
    hostArena = team_arena(host);
    oppArena = team_arena(opp);
    if (g_saved_players < 0) {
        g_saved_players = pg_opt_get(g, PG_OPT_PLAYERS);
        g_saved_series = pg_opt_get(g, PG_OPT_SERIES);
    }
    pg_opt_set(g, PG_OPT_PLAYERS, 1);
    pg_opt_set(g, PG_OPT_SERIES, 1);
    pg_arena_set_choice(g, hostArena);
    ci = -1;
    for (int i = 0; i < pg_char_count(); i++) {
        if (pg_arena_for_char(i) == oppArena) { ci = i; break; }
    }
    human = pg_human_side(g);
    aiSide = (human == PG_SIDE_LEFT) ? PG_SIDE_RIGHT : PG_SIDE_LEFT;
    if (ci >= 0) pg_char_set(g, aiSide, ci);
    g_pending = 1;
    g_pend_r = r;
    g_pend_k = k;
    g_screen = TOUR_CLOSED;
    pg_match_start(g, 1);
    gameNo = s.w_hi + s.w_lo + 1;
    {
        char line[160];
        std::snprintf(line, sizeof(line), "%s - match %d a %s",
                      round_name(r), gameNo, arena_name(hostArena));
        say(line);
    }
    win_tour_save();
    return 1;
}

static void record_match(PgGame *g, int humanWon) {
    PgTourSeries s;
    int playerIsHi, ended, j, n, won;
    if (!g_pending || !g_started) return;
    g_pending = 0;
    s = g_tour.s[g_pend_r][g_pend_k];
    playerIsHi = (s.hi == g_tour.player);
    ended = pg_tour_record(&g_tour, g_pend_r, g_pend_k, (playerIsHi == humanWon) ? 1 : 0);
    n = pg_tour_series_count(&g_tour, g_pend_r);
    for (j = 0; j < n; j++) {
        if (j == g_pend_k) continue;
        if (!g_tour.s[g_pend_r][j].done)
            pg_tour_record(&g_tour, g_pend_r, j, pg_tour_sim_game(&g_tour, g_pend_r, j));
    }
    if (!ended) {
        say(humanWon ? "Match gagne !" : "Match perdu.");
        win_tour_save();
        return;
    }
    pg_tour_sim_round(&g_tour);
    won = (g_tour.s[g_pend_r][g_pend_k].winner == g_tour.player);
    pg_tour_advance(&g_tour);
    if (g_tour.champion == g_tour.player) say("LA COUPE EST A VOUS !");
    else if (won) {
        char line[160];
        std::snprintf(line, sizeof(line), "Serie gagnee ! Prochaine ronde : %s", round_name(g_tour.round));
        say(line);
    } else say("Elimine. Entree : voir la suite du tableau.");
    win_tour_save();
    (void)g;
}

static void abandon_match(void) {
    if (!g_pending) return;
    g_pending = 0;
    say("Match non compte. Il reste a rejouer.");
    win_tour_save();
}

static void simulate_rest(void) {
    int g = 0;
    while (g_tour.champion < 0 && g++ < 8) {
        pg_tour_sim_round(&g_tour);
        pg_tour_advance(&g_tour);
    }
    {
        char line[160];
        std::snprintf(line, sizeof(line), "Champion : %s", arena_name(team_arena(g_tour.champion)));
        say(line);
    }
    win_tour_save();
}

static void confirm(PgGame *g) {
    if (g_screen == TOUR_SETUP) {
        begin_tour();
        return;
    }
    if (g_screen != TOUR_BRACKET) return;
    if (!play_next(g)) {
        if (g_tour.champion < 0) simulate_rest();
        else g_screen = TOUR_CLOSED;
    }
}

int win_tour_try_t(int vk, int title_main) {
    if (vk != 'T' || !title_main || g_pending) return 0;
    if (g_screen != TOUR_CLOSED) return 0;
    win_tour_request_open();
    return 1;
}

int win_tour_key(PgGame *g, int vk) {
    if (g_screen == TOUR_CLOSED) return 0;
    if (g_screen == TOUR_SETUP) {
        if (vk == VK_LEFT || vk == 'A') g_pick = (g_pick + g_size - 1) % g_size;
        else if (vk == VK_RIGHT || vk == 'D') g_pick = (g_pick + 1) % g_size;
        else if (vk == VK_UP || vk == 'W') { if (g_wins < 4) g_wins++; }
        else if (vk == VK_DOWN || vk == 'S') { if (g_wins > 1) g_wins--; }
        else if (vk == VK_TAB) {
            g_size = (g_size == 8) ? 16 : 8;
            if (g_pick >= g_size) g_pick = g_size - 1;
        } else if (vk == VK_RETURN || vk == VK_SPACE) begin_tour();
        else if (vk == VK_ESCAPE) g_screen = TOUR_CLOSED;
        return 1;
    }
    if (vk == VK_RETURN || vk == VK_SPACE) confirm(g);
    else if (vk == VK_ESCAPE) g_screen = TOUR_CLOSED;
    return 1;
}

void win_tour_pad(PgGame *g, uint32_t keys) {
    uint32_t edge = keys & ~g_pad_prev;
    g_pad_prev = keys;
    if (g_screen == TOUR_CLOSED) return;
    if (g_screen == TOUR_SETUP) {
        if (edge & (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT)) g_pick = (g_pick + g_size - 1) % g_size;
        if (edge & (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT)) g_pick = (g_pick + 1) % g_size;
        if (edge & (PG_KEY_P1_UP | PG_KEY_P2_UP)) { if (g_wins < 4) g_wins++; }
        if (edge & (PG_KEY_P1_DOWN | PG_KEY_P2_DOWN)) { if (g_wins > 1) g_wins--; }
        if (edge & PG_KEY_OK) begin_tour();
        if (edge & PG_KEY_BACK) g_screen = TOUR_CLOSED;
        return;
    }
    if (edge & PG_KEY_OK) confirm(g);
    if (edge & PG_KEY_BACK) g_screen = TOUR_CLOSED;
}

void win_tour_click(PgGame *g, int kind, int id) {
    if (kind != HIT_TOUR || g_screen == TOUR_CLOSED) return;
    if (g_screen == TOUR_SETUP) {
        if (id == ID_PREV) g_pick = (g_pick + g_size - 1) % g_size;
        else if (id == ID_NEXT) g_pick = (g_pick + 1) % g_size;
        else if (id == ID_SIZE) {
            g_size = (g_size == 8) ? 16 : 8;
            if (g_pick >= g_size) g_pick = g_size - 1;
        } else if (id == ID_WUP) { if (g_wins < 4) g_wins++; }
        else if (id == ID_WDN) { if (g_wins > 1) g_wins--; }
        else if (id == ID_START) begin_tour();
        else if (id == ID_BACK) g_screen = TOUR_CLOSED;
        return;
    }
    if (id == ID_PLAY || id == ID_SIM) confirm(g);
    else if (id == ID_BACK) g_screen = TOUR_CLOSED;
}

void win_tour_after_tick(PgGame *g) {
    PgView view;
    if (!g) return;
    pg_view(g, &view);
    if (view.phase != g_last_phase) {
        if (view.phase == PG_PHASE_OVER && g_pending) {
            record_match(g, view.winner == pg_human_side(g));
        }
        if (view.phase == PG_PHASE_TITLE &&
            (g_last_phase == PG_PHASE_PLAY || g_last_phase == PG_PHASE_PAUSE) && g_pending) {
            abandon_match();
            g_screen = TOUR_BRACKET;
        }
        if (view.phase == PG_PHASE_TITLE && g_last_phase == PG_PHASE_OVER && g_started) {
            g_screen = TOUR_BRACKET;
        }
        if (view.phase == PG_PHASE_TITLE) restore_opts(g);
        g_last_phase = view.phase;
    }
}

void win_tour_draw(const WinTourUi *ui, float W, float H, float u,
                   float ar, float ag, float ab, float a2r, float a2g, float a2b) {
    char line[192];
    int r, k, n, j;
    if (!ui || !ui->solid) return;
    if (g_screen == TOUR_CLOSED) {
        if (g_msg[0])
            ui->text_c(ui->r, W * 0.5f, H * 0.20f, 22.f * u, g_msg, 1.f, 0.95f, 0.7f, 1.f);
        return;
    }
    ui->solid(ui->r, 0, 0, W, H, 0.01f, 0.02f, 0.05f, 0.86f);
    ui->text_c(ui->r, W * 0.5f, 22.f * u, 32.f * u, "TOURNOI DES NATIONS", ar, ag, ab, 1.f);

    if (g_screen == TOUR_SETUP) {
        float pw = 920.f * u, ph = 500.f * u;
        float px = (W - pw) * 0.5f, py = 120.f * u;
        int a = teams()[g_pick];
        ui->frame(ui->r, px, py, pw, ph, 0.06f, 0.07f, 0.13f, 0.92f, ar, ag, ab, 1.f, 2.f * u);
        ui->text_c(ui->r, W * 0.5f, py + 24.f * u, 26.f * u, "Choisissez votre pays", 0.88f, 0.90f, 0.96f, 1.f);
        std::snprintf(line, sizeof(line), "<  %s  >", arena_name(a));
        ui->text_c(ui->r, W * 0.5f, py + 120.f * u, 32.f * u, line, 1.f, 1.f, 1.f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_PREV, W * 0.5f - 220.f * u, py + 110.f * u, 80.f * u, 50.f * u);
        ui->hit(ui->r, HIT_TOUR, ID_NEXT, W * 0.5f + 140.f * u, py + 110.f * u, 80.f * u, 50.f * u);
        std::snprintf(line, sizeof(line), "Tete de serie n. %d sur %d    %s",
                      g_pick + 1, g_size, pg_arena_country(a));
        ui->text_c(ui->r, W * 0.5f, py + 180.f * u, 18.f * u, line, 0.62f, 0.66f, 0.76f, 1.f);
        std::snprintf(line, sizeof(line), "Series : premier a %d victoire%s (meilleur de %d)    Haut / Bas",
                      g_wins, g_wins > 1 ? "s" : "", g_wins * 2 - 1);
        ui->text_c(ui->r, W * 0.5f, py + 240.f * u, 18.f * u, line, 0.88f, 0.90f, 0.96f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_WUP, px + 80.f * u, py + 230.f * u, pw - 160.f * u, 28.f * u);
        ui->hit(ui->r, HIT_TOUR, ID_WDN, px + 80.f * u, py + 258.f * u, pw - 160.f * u, 22.f * u);
        std::snprintf(line, sizeof(line), "Tableau : %d pays    Tab pour changer", g_size);
        ui->text_c(ui->r, W * 0.5f, py + 300.f * u, 18.f * u, line, 0.88f, 0.90f, 0.96f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_SIZE, px + 200.f * u, py + 292.f * u, pw - 400.f * u, 32.f * u);
        ui->frame(ui->r, W * 0.5f - 150.f * u, py + 360.f * u, 300.f * u, 44.f * u,
                  a2r * 0.25f, a2g * 0.25f, a2b * 0.25f, 0.9f, a2r, a2g, a2b, 1.f, 2.f * u);
        ui->text_c(ui->r, W * 0.5f, py + 370.f * u, 20.f * u, "Entree : lancer le tournoi", 1.f, 1.f, 1.f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_START, W * 0.5f - 150.f * u, py + 360.f * u, 300.f * u, 44.f * u);
        ui->text_c(ui->r, W * 0.5f, py + 430.f * u, 16.f * u,
                   "Gauche / Droite : pays    Echap : retour", 0.62f, 0.66f, 0.76f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_BACK, px + 20.f * u, py + ph - 40.f * u, 120.f * u, 28.f * u);
        return;
    }

    /* Tableau des series : rondes en colonnes. */
    {
        int rounds = g_tour.rounds;
        float colW = (W - 80.f * u) / (float)rounds;
        float top = 100.f * u, bottom = H - 110.f * u;
        for (r = 0; r < rounds; r++) {
            float x = 40.f * u + colW * (float)r + 6.f * u;
            int isCur = (r == g_tour.round && g_tour.champion < 0);
            n = g_tour.size >> (r + 1);
            ui->text_c(ui->r, x + (colW - 20.f * u) * 0.5f, top - 28.f * u, 16.f * u,
                       round_name(r), isCur ? ar : 0.62f, isCur ? ag : 0.66f, isCur ? ab : 0.76f, 1.f);
            {
                float slotH = (bottom - top) / (float)n;
                float bh = slotH - 10.f * u;
                if (bh > 78.f * u) bh = 78.f * u;
                if (bh < 44.f * u) bh = 44.f * u;
                for (k = 0; k < n; k++) {
                    float y = top + slotH * (float)k + (slotH - bh) * 0.5f;
                    float bw = colW - 16.f * u;
                    int played = (r < g_tour.round) || (r == g_tour.round);
                    PgTourSeries s = g_tour.s[r][k];
                    int mine = played && (s.hi == g_tour.player || s.lo == g_tour.player);
                    ui->frame(ui->r, x, y, bw, bh,
                              mine ? ar * 0.25f : 0.05f, mine ? ag * 0.25f : 0.06f, mine ? ab * 0.25f : 0.10f, 0.92f,
                              mine ? ar : 0.40f, mine ? ag : 0.45f, mine ? ab : 0.55f, 1.f, 1.5f * u);
                    if (!played) {
                        ui->text_c(ui->r, x + bw * 0.5f, y + bh * 0.35f, 14.f * u, "A determiner",
                                   0.62f, 0.66f, 0.76f, 1.f);
                        continue;
                    }
                    for (j = 0; j < 2; j++) {
                        int seed = (j == 0) ? s.hi : s.lo;
                        int a = team_arena(seed);
                        int w = (j == 0) ? s.w_hi : s.w_lo;
                        int lost = s.done && s.winner != seed;
                        float yy = y + 6.f * u + (float)j * (bh * 0.42f);
                        float cr = lost ? 0.62f : (seed == g_tour.player ? 1.f : 0.88f);
                        float cg = lost ? 0.66f : (seed == g_tour.player ? 0.95f : 0.90f);
                        float cb = lost ? 0.76f : (seed == g_tour.player ? 0.60f : 0.96f);
                        std::snprintf(line, sizeof(line), "%d. %s", seed + 1, arena_name(a));
                        ui->text_at(ui->r, x + 8.f * u, yy, 13.f * u, line, cr, cg, cb, 1.f);
                        std::snprintf(line, sizeof(line), "%d", w);
                        ui->text_r(ui->r, x + bw - 8.f * u, yy, 16.f * u, line, 1.f, 1.f, 1.f, 1.f);
                    }
                }
            }
        }
    }
    if (g_tour.champion >= 0) {
        std::snprintf(line, sizeof(line), "Champion : %s", arena_name(team_arena(g_tour.champion)));
        ui->text_c(ui->r, W * 0.5f, H - 96.f * u, 24.f * u, line, 1.f, 0.85f, 0.3f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_PLAY, W * 0.5f - 160.f * u, H - 100.f * u, 320.f * u, 32.f * u);
    } else if (pg_tour_player_series(&g_tour) >= 0) {
        int kk = pg_tour_player_series(&g_tour);
        int host = pg_tour_next_host(&g_tour, g_tour.round, kk);
        PgTourSeries s = g_tour.s[g_tour.round][kk];
        std::snprintf(line, sizeof(line), "Entree : jouer le match %d (%d-%d) chez %s",
                      s.w_hi + s.w_lo + 1, s.w_hi, s.w_lo, arena_name(team_arena(host)));
        ui->text_c(ui->r, W * 0.5f, H - 96.f * u, 18.f * u, line, 0.88f, 0.90f, 0.96f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_PLAY, W * 0.5f - 280.f * u, H - 100.f * u, 560.f * u, 32.f * u);
    } else {
        ui->text_c(ui->r, W * 0.5f, H - 96.f * u, 18.f * u, "Entree : simuler la suite du tableau",
                   0.88f, 0.90f, 0.96f, 1.f);
        ui->hit(ui->r, HIT_TOUR, ID_SIM, W * 0.5f - 220.f * u, H - 100.f * u, 440.f * u, 32.f * u);
    }
    ui->text_c(ui->r, W * 0.5f, H - 58.f * u, 15.f * u,
               "Echap : menu (tournoi conserve)    T : rouvrir", 0.62f, 0.66f, 0.76f, 1.f);
    ui->hit(ui->r, HIT_TOUR, ID_BACK, 20.f * u, H - 64.f * u, 80.f * u, 28.f * u);
    if (g_msg[0])
        ui->text_c(ui->r, W * 0.5f, H - 130.f * u, 18.f * u, g_msg, 1.f, 0.95f, 0.7f, 1.f);
}
