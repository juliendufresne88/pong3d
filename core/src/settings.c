/* Intégration v2 (Master-Bait) — options, règles, séries, touches, statistiques,
 * préférences. Tout est déterministe et testable sans client. */
#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- options ---------------- */

typedef struct PgOptDef {
    const char *name;
    int n;
    int vals[11];
    const char *txt[11];
    int def;
    int clamp; /* 1 : pas de bouclage (volumes) */
} PgOptDef;

static const PgOptDef kOpt[PG_OPT_COUNT] = {
    /* PLAYERS   */ {"Joueurs", 2, {1, 2}, {"1 joueur contre l'ordinateur", "2 joueurs"}, 1, 0},
    /* AI        */ {"Difficulté", 4, {0, 1, 2, 3}, {"Facile", "Normal", "Difficile", "Expert"}, PG_AI_NORMAL, 0},
    /* SIDE      */ {"Votre raquette", 2, {PG_SIDE_LEFT, PG_SIDE_RIGHT}, {"Loin (au fond)", "Près (devant)"}, PG_SIDE_RIGHT, 0},
    /* SERIES    */ {"Série", 3, {1, 3, 5}, {"Une manche", "2 manches gagnantes", "3 manches gagnantes"}, 1, 0},
    /* CAMERA    */ {"Caméra", 4, {0, 1, 2, 3}, {"Trois-quarts", "Derrière votre raquette", "Vue du dessus", "Vue de côté"}, PG_CAM_TROIS_QUARTS, 0},
    /* POINTS    */ {"Points pour gagner", 4, {5, 7, 11, 21}, {"5", "7", "11", "21"}, 7, 0},
    /* WINBY2    */ {"Écart de 2 points", 2, {0, 1}, {"Non", "Oui"}, 0, 0},
    /* BALLSPEED */ {"Vitesse de la balle", 3, {0, 1, 2}, {"Lente", "Normale", "Rapide"}, 1, 0},
    /* PADDLE    */ {"Taille des raquettes", 3, {0, 1, 2}, {"Petite", "Normale", "Grande"}, 1, 0},
    /* SPIN      */ {"Effets en vol (ping-pong)", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* WORLD     */ {"Monde", 5, {0, 1, 2, 3, 4}, {"Néon", "Espace", "Plage tropicale", "Rétro arcade", "Disco"}, PG_WORLD_NEON, 0},
    /* MUSIC_VOL */ {"Volume de la musique", 11, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
                     {"0 %", "10 %", "20 %", "30 %", "40 %", "50 %", "60 %", "70 %", "80 %", "90 %", "100 %"}, 6, 1},
    /* SFX_VOL   */ {"Volume des effets", 11, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10},
                     {"0 %", "10 %", "20 %", "30 %", "40 %", "50 %", "60 %", "70 %", "80 %", "90 %", "100 %"}, 8, 1},
    /* MUTE      */ {"Muet", 2, {0, 1}, {"Non", "Oui"}, 0, 0},
    /* PARTICLES */ {"Particules", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* TRAIL     */ {"Traînée de la balle", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* FULLSCREEN*/ {"Plein écran", 2, {0, 1}, {"Non", "Oui"}, 0, 0},
    /* AIM       */ {"Aide de visée", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* PADDLE MD */ {"Modèle de raquette", 6, {0, 1, 2, 3, 4, 5},
                     {"Raquette stylo", "Ping-pong classique", "Tennis", "Padel", "Plage (bois)", "Badminton"}, 1, 0},
    /* CAMEO HOG */ {"Hologramme Hogan", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* CAMEO OZZ */ {"Arbitre Ozzy", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* CAMEO DJ  */ {"DJ robot", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* CAMEO ALN */ {"Alien disco", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* CAMEO SAM */ {"Samouraï cyber", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* CAMEO LUC */ {"Luchador néon", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* OZZY SMOK */ {"Fumée d'Ozzy", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* GFX       */ {"Graphismes", 3, {PG_GFX_LIGHT, PG_GFX_MEDIUM, PG_GFX_HARD},
                     {"Léger", "Moyen", "Hard as Fuck"}, PG_GFX_HARD, 1},
    /* BALL PHYS */ {"Physique de la balle", 2, {0, 1}, {"Pong classique", "Ping-pong (gravité)"}, 0, 0},
    /* BALL_COL  */ {"Couleur de la balle", 5,
                     {PG_BALLCOL_AUTO, PG_BALLCOL_WHITE, PG_BALLCOL_YELLOW, PG_BALLCOL_ORANGE, PG_BALLCOL_CYAN},
                     {"Auto", "Blanc", "Jaune fluo", "Orange vif", "Cyan"}, PG_BALLCOL_AUTO, 0},
    /* REPLAY    */ {"Ralentis 3 s", 2, {0, 1}, {"Non", "Oui"}, 1, 0},
    /* BLOOM     */ {"Éclat HDR / Bloom", 4,
                     {PG_BLOOM_OFF, PG_BLOOM_SOFT, PG_BLOOM_NORMAL, PG_BLOOM_SPECTACLE},
                     {"Désactivé", "Doux", "Normal", "Spectacle"}, PG_BLOOM_SOFT, 1},
    /* CROWD     */ {"Foule dans les gradins", 3,
                     {PG_CROWD_FULL, PG_CROWD_REDUCED, PG_CROWD_OFF},
                     {"Complète", "Réduite", "Désactivée"}, PG_CROWD_FULL, 0},
    /* SHOW_FPS  */ {"Afficher FPS / Ping", 2, {0, 1}, {"Non", "Oui"}, 0, 0},
    /* SMASH     */ {"Coup Smash", 2, {0, 1}, {"Non", "Oui"}, 0, 0},
};

static int pg_opt_index(int opt, int value) {
    int i;
    if (opt < 0 || opt >= PG_OPT_COUNT) return -1;
    for (i = 0; i < kOpt[opt].n; i++)
        if (kOpt[opt].vals[i] == value) return i;
    return -1;
}

int pg_opt_default(int opt) { return (opt >= 0 && opt < PG_OPT_COUNT) ? kOpt[opt].def : 0; }
const char *pg_opt_name(int opt) { return (opt >= 0 && opt < PG_OPT_COUNT) ? kOpt[opt].name : ""; }

const char *pg_opt_text(int opt, int value) {
    int i = pg_opt_index(opt, value);
    return i < 0 ? "" : kOpt[opt].txt[i];
}

int pg_opt_get(const PgGame *g, int opt) {
    if (opt < 0 || opt >= PG_OPT_COUNT) return 0;
    if (!g) return kOpt[opt].def;
    if (opt == PG_OPT_PLAYERS) return g->players;
    if (opt == PG_OPT_BALL_PHYSICS &&
        (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT) &&
        (g->net_ball_peer || g->net_peer_ok)) {
        if (!(g->net_peer_feat & pg_net_feat_local() & PG_NET_FEAT_BALLPHYS))
            return 1; /* adversaire en ancienne version : physique de cette version */
        if (g->net_role == PG_NET_CLIENT) return g->net_ball_physics;
    }
    if ((opt == PG_OPT_SMASH || opt == PG_OPT_REPLAY) &&
        (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT) &&
        (g->net_ball_peer || g->net_peer_ok)) {
        if (!pg_net_smash_negotiated(g))
            return opt == PG_OPT_SMASH ? 0 : 1; /* ancien pair : pas de Smash, ralentis d'origine */
        if (g->net_role == PG_NET_CLIENT)
            return opt == PG_OPT_SMASH ? g->net_smash_enabled : g->net_replay_enabled;
    }
    return g->opt[opt];
}

int pg_opt_set(PgGame *g, int opt, int value) {
    if (!g || pg_opt_index(opt, value) < 0) return 0;
    if (opt == PG_OPT_PLAYERS) g->players = value;
    g->opt[opt] = value;
    g->prefs_dirty = 1;
    return 1;
}

int pg_opt_step(PgGame *g, int opt, int dir) {
    int i, n;
    if (!g || opt < 0 || opt >= PG_OPT_COUNT) return 0;
    n = kOpt[opt].n;
    i = pg_opt_index(opt, pg_opt_get(g, opt));
    if (i < 0) i = pg_opt_index(opt, kOpt[opt].def);
    if (dir > 0) i++;
    else if (dir < 0) i--;
    if (kOpt[opt].clamp) {
        if (i < 0) i = 0;
        if (i >= n) i = n - 1;
    } else {
        i = ((i % n) + n) % n;
    }
    pg_opt_set(g, opt, kOpt[opt].vals[i]);
    return kOpt[opt].vals[i];
}

void pg_settings_init(PgGame *g) {
    int i;
    if (!g) return;
    for (i = 0; i < PG_OPT_COUNT; i++) g->opt[i] = kOpt[i].def;
    g->players = kOpt[PG_OPT_PLAYERS].def;
    g->bind_capture = -1;
    pg_bind_defaults(g);
    g->prefs_dirty = 0;
}

/* ---------------- règles ---------------- */

int pg_rules_target(const PgGame *g) { return pg_opt_get(g, PG_OPT_POINTS); }

int pg_rules_is_win(const PgGame *g, int score, int other) {
    if (score < pg_rules_target(g)) return 0;
    if (pg_opt_get(g, PG_OPT_WINBY2) && score - other < 2) return 0;
    return score > other;
}

static const float kServe[3] = {6.0f, 8.0f, 10.5f};
static const float kMax[3] = {18.0f, 24.0f, 30.0f};
static const float kSpeedup[3] = {1.04f, 1.06f, 1.08f};
static const float kPaddle[3] = {0.75f, 1.0f, 1.35f};

float pg_rules_serve_speed(const PgGame *g) { return kServe[pg_opt_get(g, PG_OPT_BALLSPEED)]; }
float pg_rules_max_speed(const PgGame *g) { return kMax[pg_opt_get(g, PG_OPT_BALLSPEED)]; }
float pg_rules_speedup(const PgGame *g) { return kSpeedup[pg_opt_get(g, PG_OPT_BALLSPEED)]; }
float pg_rules_paddle_scale(const PgGame *g) { return kPaddle[pg_opt_get(g, PG_OPT_PADDLE)]; }

int pg_series_needed(const PgGame *g) { return pg_opt_get(g, PG_OPT_SERIES) / 2 + 1; }
int pg_series_over(const PgGame *g) { return g ? g->series_done : 0; }

void pg_series_game_over(PgGame *g, int winner) {
    int need;
    if (!g) return;
    pg_lb_note_game(g, winner);
    if (winner == PG_SIDE_LEFT) g->games_l++;
    else g->games_r++;
    need = pg_series_needed(g);
    g->stats[PG_STAT_GAMES]++;
    if (g->players == 1) {
        int human = pg_opt_get(g, PG_OPT_SIDE);
        int won = (winner == human);
        int ai = human == PG_SIDE_LEFT ? 1 : 0;
        if (won) g->stats[PG_STAT_WINS]++;
        else g->stats[PG_STAT_LOSSES]++;
        pg_rank_record_match(g, g->char_id[ai], won);
    }
    if (g->games_l >= need || g->games_r >= need) {
        g->series_done = 1;
        if (g->players == 1 && pg_opt_get(g, PG_OPT_SERIES) > 1) {
            int won = (g->games_l >= need) == (pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT);
            g->stats[won ? PG_STAT_SERIES_WON : PG_STAT_SERIES_LOST]++;
        }
    }
    if (g->series_done) pg_lb_close_series(g);
    g->prefs_dirty = 1;
}

/* Temps caractéristique du freinage des raquettes (décroissance exponentielle).
 * τ ≈ 30 ms : au bout de ~0,1 s, il reste moins de 5 % de la vitesse ;
 * en dessous d'un petit seuil, on arrête net. Une seule constante, partagée
 * par le clavier, la souris et la manette. */
static const float kPaddleCoastTau = 0.030f;
float pg_paddle_coast_tau(void) { return kPaddleCoastTau; }


void pg_rally_point(PgGame *g) {
    if (!g) return;
    if (g->rally > 0) {
        g->lb_rallies += g->rally;
        if (g->rally > g->lb_best_rally) g->lb_best_rally = g->rally;
    }
    if (g->rally > g->stats[PG_STAT_BEST_RALLY]) {
        g->stats[PG_STAT_BEST_RALLY] = g->rally;
        g->prefs_dirty = 1;
    }
    g->rally = 0;
}

/* ---------------- touches ---------------- */

/* Codes clavier macOS (kVK_*) par défaut. */
static const uint16_t kBindDef[PG_ACT_COUNT][PG_BIND_SLOTS] = {
    {0, PG_KEYCODE_NONE, PG_KEYCODE_NONE},    /* J1 gauche : A */
    {2, PG_KEYCODE_NONE, PG_KEYCODE_NONE},    /* J1 droite : D */
    {13, PG_KEYCODE_NONE, PG_KEYCODE_NONE},   /* J1 haut : W */
    {1, PG_KEYCODE_NONE, PG_KEYCODE_NONE},    /* J1 bas : S */
    {123, PG_KEYCODE_NONE, PG_KEYCODE_NONE},  /* J2 gauche : flèche */
    {124, PG_KEYCODE_NONE, PG_KEYCODE_NONE},
    {126, PG_KEYCODE_NONE, PG_KEYCODE_NONE},
    {125, PG_KEYCODE_NONE, PG_KEYCODE_NONE},
    {35, PG_KEYCODE_NONE, PG_KEYCODE_NONE},   /* Pause : P */
    {53, PG_KEYCODE_NONE, PG_KEYCODE_NONE},   /* Retour : Échap */
    {36, 49, 76},                             /* Valider : Entrée, Espace, Entrée pavé */
    {12, PG_KEYCODE_NONE, PG_KEYCODE_NONE},   /* Menu : Q */
};

static const char *kActName[PG_ACT_COUNT] = {
    "Joueur 1 - gauche", "Joueur 1 - droite", "Joueur 1 - haut", "Joueur 1 - bas",
    "Joueur 2 - gauche", "Joueur 2 - droite", "Joueur 2 - haut", "Joueur 2 - bas",
    "Pause", "Retour", "Valider", "Quitter vers le menu",
};

const char *pg_action_name(int a) { return (a >= 0 && a < PG_ACT_COUNT) ? kActName[a] : ""; }

void pg_bind_defaults(PgGame *g) {
    if (!g) return;
    memcpy(g->bind, kBindDef, sizeof(g->bind));
    g->prefs_dirty = 1;
}

int pg_bind_get(const PgGame *g, int a, int s) {
    if (!g || a < 0 || a >= PG_ACT_COUNT || s < 0 || s >= PG_BIND_SLOTS) return PG_KEYCODE_NONE;
    return g->bind[a][s];
}

static int pg_ok_keys_left(const PgGame *g, int skip_key) {
    int s, n = 0;
    for (s = 0; s < PG_BIND_SLOTS; s++)
        if (g->bind[10][s] != PG_KEYCODE_NONE && g->bind[10][s] != skip_key) n++;
    return n;
}

int pg_bind_set(PgGame *g, int a, int s, int key) {
    int i, j;
    if (!g || a < 0 || a >= PG_ACT_COUNT || s < 0 || s >= PG_BIND_SLOTS) return 0;
    if (key < 0 || key >= PG_KEYCODE_NONE) return 0;
    /* « Valider » doit garder au moins une touche. */
    if (a != 10 && pg_ok_keys_left(g, key) == 0) return 0;
    if (a == 10 && g->bind[10][s] != PG_KEYCODE_NONE && key == PG_KEYCODE_NONE) return 0;
    for (i = 0; i < PG_ACT_COUNT; i++)
        for (j = 0; j < PG_BIND_SLOTS; j++)
            if (g->bind[i][j] == key) g->bind[i][j] = PG_KEYCODE_NONE;
    g->bind[a][s] = (uint16_t)key;
    g->prefs_dirty = 1;
    return 1;
}

uint32_t pg_bind_mask(const PgGame *g, const uint16_t *held, int count) {
    uint32_t m = 0;
    int k, a, s;
    if (!g || !held || count <= 0) return 0;
    for (k = 0; k < count; k++) {
        for (a = 0; a < PG_ACT_COUNT; a++)
            for (s = 0; s < PG_BIND_SLOTS; s++)
                if (g->bind[a][s] != PG_KEYCODE_NONE && g->bind[a][s] == held[k]) {
                    if (a == 10 && (held[k] == 36 || held[k] == 76) &&
                        g->players == 2 && g->net_role == PG_NET_OFF &&
                        g->phase == PG_PHASE_PLAY && pg_opt_get(g, PG_OPT_SMASH))
                        m |= (uint32_t)PG_KEY_P2_SMASH; /* Espace reste le Smash du joueur 1 */
                    else
                        m |= 1u << a;
                }
    }
    return m | PG_KEY_ANY;
}

int pg_bind_capturing(const PgGame *g) { return g ? g->bind_capture : -1; }

void pg_bind_capture_start(PgGame *g, int a) {
    if (!g || a < 0 || a >= PG_ACT_COUNT) return;
    g->bind_capture = a;
}

int pg_bind_capture_key(PgGame *g, int key) {
    int ok;
    if (!g || g->bind_capture < 0) return 0;
    ok = pg_bind_set(g, g->bind_capture, 0, key);
    g->bind_capture = -1;
    g->keys_prev = 0xFFFFFFFFu; /* la touche tenue ne déclenche rien au prochain tick */
    return ok;
}

void pg_bind_capture_cancel(PgGame *g) {
    if (!g) return;
    g->bind_capture = -1;
    g->keys_prev = 0xFFFFFFFFu;
}

/* ---------------- statistiques ---------------- */

static const char *kStatName[PG_STAT_COUNT] = {
    "Manches jouées", "Victoires contre l'ordinateur", "Défaites contre l'ordinateur",
    "Séries gagnées", "Séries perdues", "Plus long échange",
};

const char *pg_stat_name(int s) { return (s >= 0 && s < PG_STAT_COUNT) ? kStatName[s] : ""; }
int pg_stat_get(const PgGame *g, int s) { return (g && s >= 0 && s < PG_STAT_COUNT) ? g->stats[s] : 0; }

void pg_stats_reset(PgGame *g) {
    if (!g) return;
    memset(g->stats, 0, sizeof(g->stats));
    g->prefs_dirty = 1;
}

/* ---------------- préférences ---------------- */

int pg_prefs_dirty(const PgGame *g) { return g ? g->prefs_dirty : 0; }
void pg_prefs_clear_dirty(PgGame *g) { if (g) g->prefs_dirty = 0; }

static int pg_put(char *buf, int cap, int *len, const char *fmt, int a, int b, int c, int d) {
    int n = snprintf(buf + *len, (size_t)(cap - *len), fmt, a, b, c, d);
    if (n < 0 || *len + n >= cap) return 0;
    *len += n;
    return 1;
}

int pg_prefs_save(const PgGame *g, char *buf, int cap) {
    int len = 0, i;
    if (!g || !buf || cap <= 0) return -1;
    buf[0] = 0;
    if (!pg_put(buf, cap, &len, "v=%d;", 2, 0, 0, 0)) return -1;
    for (i = 0; i < PG_OPT_COUNT; i++)
        if (!pg_put(buf, cap, &len, "o%d=%d;", i,
                    (i == PG_OPT_BALL_PHYSICS || i == PG_OPT_SMASH || i == PG_OPT_REPLAY) ? g->opt[i] : pg_opt_get(g, i), 0, 0)) return -1;
    for (i = 0; i < PG_ACT_COUNT; i++)
        if (!pg_put(buf, cap, &len, "b%d=%d,%d,%d;", i, g->bind[i][0], g->bind[i][1], g->bind[i][2])) return -1;
    for (i = 0; i < PG_STAT_COUNT; i++)
        if (!pg_put(buf, cap, &len, "s%d=%d;", i, g->stats[i], 0, 0)) return -1;
    if (!pg_put(buf, cap, &len, "ch=%d;", g->char_id[0], 0, 0, 0)) return -1;
    if (!pg_put(buf, cap, &len, "ar=%d;", g->arena_sel, 0, 0, 0)) return -1;
    if (!pg_put(buf, cap, &len, "re=%d;", g->player_elo, 0, 0, 0)) return -1;
    if (!pg_put(buf, cap, &len, "rp=%d;", g->player_points, 0, 0, 0)) return -1;
    for (i = 0; i < PG_CHAR_COUNT; i++)
        if (!pg_put(buf, cap, &len, "ce%d=%d,%d;", i, g->char_elo[i], g->char_points[i], 0)) return -1;
    return len;
}

int pg_prefs_load(PgGame *g, const char *text) {
    const char *p = text;
    int applied = 0;
    if (!g || !text) return 0;
    while (*p) {
        char key[16], val[64];
        int kl = 0, vl = 0, idx;
        char kind;
        while (*p && *p != '=' && *p != ';' && kl < 15) key[kl++] = *p++;
        key[kl] = 0;
        if (*p != '=') { while (*p && *p != ';') p++; if (*p) p++; continue; }
        p++;
        while (*p && *p != ';' && vl < 63) val[vl++] = *p++;
        val[vl] = 0;
        while (*p && *p != ';') p++;
        if (*p) p++;
        if (key[0] == 'a' && key[1] == 'r' && key[2] == 0) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && v >= -1 && v < PG_ARENA_COUNT) { g->arena_sel = (int)v; applied++; }
            continue;
        }
        if (key[0] == 'r' && key[1] == 'e' && key[2] == 0) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && v >= 100 && v <= 4000) { g->player_elo = (int)v; applied++; pg_rank_sort(g); }
            continue;
        }
        if (key[0] == 'r' && key[1] == 'p' && key[2] == 0) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && v >= 0 && v < 100000000L) { g->player_points = (int)v; applied++; }
            continue;
        }
        if (key[0] == 'c' && key[1] == 'e' && key[2] >= '0' && key[2] <= '9') {
            char *end;
            long idx = strtol(key + 2, &end, 10);
            if (*end == 0 && idx >= 0 && idx < PG_CHAR_COUNT) {
                long e, pts = 0;
                e = strtol(val, &end, 10);
                if (*end == ',') pts = strtol(end + 1, &end, 10);
                if (e >= 100 && e <= 4000) {
                    g->char_elo[(int)idx] = (int)e;
                    if (pts >= 0) g->char_points[(int)idx] = (int)pts;
                    applied++;
                    pg_rank_sort(g);
                }
            }
            continue;
        }
        if (key[0] == 'c' && key[1] == 'h' && key[2] == 0) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && v >= 0 && v < PG_CHAR_COUNT) { g->char_id[0] = (int)v; applied++; }
            continue;
        }
        if (kl < 2) continue;
        kind = key[0];
        {
            char *end;
            long li = strtol(key + 1, &end, 10);
            if (*end != 0 || li < 0 || li > 64) continue;
            idx = (int)li;
        }
        if (kind == 'o' && idx < PG_OPT_COUNT) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && pg_opt_set(g, idx, (int)v)) applied++;
        } else if (kind == 'b' && idx < PG_ACT_COUNT) {
            long k[3];
            char *q = val, *end;
            int s, okb = 1;
            for (s = 0; s < 3; s++) {
                k[s] = strtol(q, &end, 10);
                if (end == q || k[s] < 0 || k[s] > PG_KEYCODE_NONE) { okb = 0; break; }
                q = end;
                if (s < 2) { if (*q != ',') { okb = 0; break; } q++; }
            }
            if (okb && *q == 0) {
                for (s = 0; s < 3; s++) g->bind[idx][s] = (uint16_t)k[s];
                applied++;
            }
        } else if (kind == 's' && idx < PG_STAT_COUNT) {
            char *end;
            long v = strtol(val, &end, 10);
            if (*end == 0 && v >= 0 && v < 100000000L) { g->stats[idx] = (int)v; applied++; }
        }
    }
    /* Sécurité : « Valider » ne doit jamais rester sans touche. */
    if (pg_ok_keys_left(g, -1) == 0) memcpy(g->bind[10], kBindDef[10], sizeof(g->bind[10]));
    g->prefs_dirty = 0;
    return applied;
}

static const char *kPaddleStats[6] = {
    "Taille 0,95  ·  Accroche 1,00",
    "Taille 1,00  ·  Accroche 1,00",
    "Taille 1,05  ·  Accroche 0,95",
    "Taille 0,90  ·  Accroche 1,05",
    "Taille 1,10  ·  Accroche 1,10",
    "Taille 1,00  ·  Accroche 0,90",
};

const char *pg_paddle_model_name(int model) {
    const char *n = pg_opt_text(PG_OPT_PADDLE_MODEL, model);
    return n ? n : "";
}
const char *pg_paddle_model_stats(int model) {
    if (model < 0 || model > 5) return "";
    return kPaddleStats[model];
}


void pg_ball_color_rgb(const PgGame *g, float out[3]) {
    int col;
    if (!out) return;
    col = pg_opt_get(g, PG_OPT_BALL_COLOR);
    switch (col) {
    case PG_BALLCOL_WHITE:
        out[0] = 1.00f; out[1] = 1.00f; out[2] = 1.00f;
        return;
    case PG_BALLCOL_YELLOW:
        out[0] = 1.00f; out[1] = 0.96f; out[2] = 0.12f;
        return;
    case PG_BALLCOL_ORANGE:
        out[0] = 1.00f; out[1] = 0.42f; out[2] = 0.06f;
        return;
    case PG_BALLCOL_CYAN:
        out[0] = 0.10f; out[1] = 0.96f; out[2] = 1.00f;
        return;
    default: {
        int arena = g ? pg_arena_current(g) : -1;
        int world = pg_opt_get(g, PG_OPT_WORLD);
        if (arena == 18 || arena == 8 || arena == 13 || arena == 14 || arena == 21 || world == PG_WORLD_PLAGE) {
            out[0] = 1.00f; out[1] = 0.48f; out[2] = 0.08f;
            return;
        }
        {
            PgPalette pal;
            pg_world_palette(world, &pal);
            out[0] = pal.ball[0]; out[1] = pal.ball[1]; out[2] = pal.ball[2];
        }
        return;
    }
    }
}
