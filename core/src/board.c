#if !defined(_WIN32)
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#else
#define _GNU_SOURCE 1
#endif
#endif
/* Classement local (top 10) et formule de score.
 *
 * score = (points marqués par le joueur × multiplicateur) + manches gagnées × 50
 *   2 joueurs : × 1
 *   Facile : × 1
 *   Normal : × 3/2
 *   Difficile : × 2
 *   Expert : × 5/2
 * Division entière. Le joueur nommé est le camp humain en solo, le joueur 1
 * (gauche) à deux. Le fichier JSON (v = 1) est le cache hors ligne ; un texte
 * illisible est refusé sans modifier la mémoire.
 */
#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define PG_LB_CAP 10
#define PG_LB_NAME 40

static const char *const kGlyphs[] = {
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
    "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    " ", "-", "'",
    "É", "È", "Ê", "Ë", "À", "Â", "Ù", "Û", "Ô", "Î", "Ï", "Ç"
};
#define PG_GLYPH_N ((int)(sizeof(kGlyphs) / sizeof(kGlyphs[0])))

static const struct { const char *code; const char *name; } kPays[] = {
#include "lb_countries.inc"
};
#define PG_PAYS_N ((int)(sizeof(kPays) / sizeof(kPays[0])))

static const char *const kBad[] = {
    "merde", "putain", "fuck", "shit", "bitch", "connard", "salope",
    "encul", "nigg", "faggot", "batard", "fdp", "ntm"
};

static int pg_lb_cp(const char *s, const char **next) {
    const unsigned char *p = (const unsigned char *)s;
    if (!p || !*p) { if (next) *next = s; return 0; }
    if (p[0] < 0x80) { if (next) *next = s + 1; return p[0]; }
    if ((p[0] & 0xE0) == 0xC0 && p[1]) { if (next) *next = s + 2; return ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); }
    if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
        if (next) *next = s + 3;
        return ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    if (next) *next = s + 1;
    return 0xFFFD;
}

static int pg_lb_cps(const char *s) {
    int n = 0;
    const char *p = s;
    while (p && *p) { pg_lb_cp(p, &p); n++; }
    return n;
}

static int pg_lb_allowed_cp(int cp) {
    if (cp >= 'A' && cp <= 'Z') return 1;
    if (cp >= 'a' && cp <= 'z') return 1;
    if (cp >= '0' && cp <= '9') return 1;
    if (cp == ' ' || cp == '-' || cp == '\'' || cp == 0x2019) return 1;
    switch (cp) {
    case 0xC9: case 0xC8: case 0xCA: case 0xCB: case 0xC0: case 0xC2:
    case 0xD9: case 0xDB: case 0xD4: case 0xCE: case 0xCF: case 0xC7:
    case 0xE9: case 0xE8: case 0xEA: case 0xEB: case 0xE0: case 0xE2:
    case 0xF9: case 0xFB: case 0xF4: case 0xEE: case 0xEF: case 0xE7:
        return 1;
    default: return 0;
    }
}

static char pg_lb_fold_cp(int cp) {
    if (cp >= 'A' && cp <= 'Z') return (char)(cp - 'A' + 'a');
    if (cp >= 'a' && cp <= 'z') return (char)cp;
    switch (cp) {
    case 0xC9: case 0xC8: case 0xCA: case 0xCB:
    case 0xE9: case 0xE8: case 0xEA: case 0xEB: return 'e';
    case 0xC0: case 0xC2: case 0xE0: case 0xE2: return 'a';
    case 0xD9: case 0xDB: case 0xF9: case 0xFB: return 'u';
    case 0xD4: case 0xF4: return 'o';
    case 0xCE: case 0xCF: case 0xEE: case 0xEF: return 'i';
    case 0xC7: case 0xE7: return 'c';
    default: return 0;
    }
}

static int pg_lb_profane(const char *name) {
    char flat[64];
    int n = 0, i;
    const char *p = name;
    while (p && *p && n < (int)sizeof(flat) - 1) {
        char c = pg_lb_fold_cp(pg_lb_cp(p, &p));
        if (c) flat[n++] = c;
    }
    flat[n] = 0;
    for (i = 0; i < (int)(sizeof(kBad) / sizeof(kBad[0])); i++)
        if (strstr(flat, kBad[i])) return 1;
    return 0;
}

int pg_lb_name_ok(const char *name) {
    const char *p;
    int n = 0, cp;
    if (!name) return 0;
    while (*name == ' ') name++;
    p = name;
    if (!*p) return 0;
    while ((cp = pg_lb_cp(p, &p)) != 0) {
        if (!pg_lb_allowed_cp(cp)) return 0;
        n++;
        if (n > 16) return 0;
    }
    while (n > 0 && name[strlen(name) - 1] == ' ') return 0;
    if (n < 2) return 0;
    if (pg_lb_profane(name)) return 0;
    return 1;
}

int pg_lb_country_ok(const char *code) {
    int i;
    if (!code || strlen(code) != 3) return 0;
    for (i = 0; i < PG_PAYS_N; i++)
        if (strcmp(kPays[i].code, code) == 0) return 1;
    return 0;
}

int pg_lb_country_count(void) { return PG_PAYS_N; }
const char *pg_lb_country_code(int i) {
    if (i < 0 || i >= PG_PAYS_N) return "";
    return kPays[i].code;
}
const char *pg_lb_country_label(int i) {
    if (i < 0 || i >= PG_PAYS_N) return "";
    return kPays[i].name;
}

static int pg_lb_cc_index(const char *code) {
    int i;
    for (i = 0; i < PG_PAYS_N; i++)
        if (strcmp(kPays[i].code, code) == 0) return i;
    return -1;
}

static void pg_lb_set_cc(PgGame *g, int i) {
    if (i < 0) i = 0;
    if (i >= PG_PAYS_N) i = PG_PAYS_N - 1;
    g->lb_cc_i = i;
    snprintf(g->lb_cc, sizeof(g->lb_cc), "%s", kPays[i].code);
}

void pg_lb_init(PgGame *g) {
    if (!g) return;
    snprintf(g->lb_name, sizeof(g->lb_name), "Joueur");
    pg_lb_set_cc(g, 0); /* Québec, en tête de la table culturelle */
    g->lb_glyph = 0;
    g->lb_err[0] = 0;
    g->lb_local_n = 0;
    g->lb_remote_n = 0;
    g->lb_pending = 0;
    g->lb_dirty = 0;
    g->lb_sent = 0;
}

const char *pg_lb_name(const PgGame *g) { return g ? g->lb_name : ""; }
const char *pg_lb_country(const PgGame *g) { return g ? g->lb_cc : ""; }
const char *pg_lb_country_name(const PgGame *g) {
    if (!g) return "";
    return pg_lb_country_label(g->lb_cc_i);
}
const char *pg_lb_glyph(const PgGame *g) {
    int i = g ? g->lb_glyph : 0;
    if (i < 0 || i >= PG_GLYPH_N) i = 0;
    return kGlyphs[i];
}
const char *pg_lb_hint(const PgGame *g) { return g ? g->lb_err : ""; }

const char *pg_lb_formula(void) {
    return "points × difficulté + manches × 50";
}

int pg_lb_score(int points_for, int players, int ai_level, int sets_won) {
    int num = 1, den = 1;
    if (points_for < 0) points_for = 0;
    if (sets_won < 0) sets_won = 0;
    if (players == 1) {
        switch (ai_level) {
        case PG_AI_FACILE: num = 1; den = 1; break;
        case PG_AI_NORMAL: num = 3; den = 2; break;
        case PG_AI_DIFFICILE: num = 2; den = 1; break;
        case PG_AI_EXPERT: num = 5; den = 2; break;
        default: num = 3; den = 2; break;
        }
    }
    return (points_for * num) / den + sets_won * 50;
}

static int pg_lb_cmp(const PgLbSlot *a, const PgLbSlot *b) {
    int c;
    if (a->score != b->score) return (a->score > b->score) ? -1 : 1;
    if (a->sets != b->sets) return (a->sets > b->sets) ? -1 : 1;
    c = strcasecmp(a->name, b->name);
    if (c) return c;
    return strcmp(a->country, b->country);
}

static void pg_lb_sort(PgLbSlot *s, int n) {
    int i, j;
    for (i = 1; i < n; i++) {
        PgLbSlot key = s[i];
        j = i;
        while (j > 0 && pg_lb_cmp(&s[j - 1], &key) > 0) {
            s[j] = s[j - 1];
            j--;
        }
        s[j] = key;
    }
}

static int pg_lb_same(const char *a, const char *b) {
    return strcasecmp(a ? a : "", b ? b : "") == 0;
}

int pg_lb_offer(PgGame *g, const char *name, const char *country,
                int score, int won, int sets_won, int sets_lost,
                int points_for, int points_against, int duration_ms) {
    int i, found = -1;
    PgLbSlot neu;
    if (!g) return -1;
    if (!pg_lb_name_ok(name) || !pg_lb_country_ok(country)) return -1;
    if (score < 0) score = 0;
    if (sets_won < 0) sets_won = 0;
    if (sets_lost < 0) sets_lost = 0;
    if (won) won = 1;
    memset(&neu, 0, sizeof(neu));
    snprintf(neu.name, sizeof(neu.name), "%s", name);
    snprintf(neu.country, sizeof(neu.country), "%s", country);
    neu.score = score;
    neu.wins = won ? 1 : 0;
    neu.losses = won ? 0 : 1;
    neu.played = 1;
    neu.sets = sets_won;
    neu.best_rally = g->lb_best_rally;
    for (i = 0; i < g->lb_local_n; i++) {
        if (pg_lb_same(g->lb_local[i].name, name)) { found = i; break; }
    }
    if (found >= 0) {
        PgLbSlot *s = &g->lb_local[found];
        s->wins += neu.wins;
        s->losses += neu.losses;
        s->played += 1;
        s->sets += sets_won;
        if (score > s->score) s->score = score;
        if (g->lb_best_rally > s->best_rally) s->best_rally = g->lb_best_rally;
        snprintf(s->country, sizeof(s->country), "%s", country);
        snprintf(s->name, sizeof(s->name), "%s", name);
        pg_lb_sort(g->lb_local, g->lb_local_n);
        g->lb_dirty = 1;
    } else if (g->lb_local_n < PG_LB_CAP || pg_lb_cmp(&neu, &g->lb_local[g->lb_local_n - 1]) < 0) {
        if (g->lb_local_n < PG_LB_CAP) g->lb_local_n++;
        g->lb_local[g->lb_local_n - 1] = neu;
        pg_lb_sort(g->lb_local, g->lb_local_n);
        g->lb_dirty = 1;
    }
    memset(&g->lb_pend, 0, sizeof(g->lb_pend));
    snprintf(g->lb_pend.name, sizeof(g->lb_pend.name), "%s", name);
    snprintf(g->lb_pend.country, sizeof(g->lb_pend.country), "%s", country);
    g->lb_pend.score = score;
    g->lb_pend.won = won;
    g->lb_pend.sets_won = sets_won;
    g->lb_pend.sets_lost = sets_lost;
    g->lb_pend.points_for = points_for < 0 ? 0 : points_for;
    g->lb_pend.points_against = points_against < 0 ? 0 : points_against;
    g->lb_pend.duration_ms = duration_ms < 0 ? 0 : duration_ms;
    g->lb_pend.ts = (long long)time(NULL) * 1000LL;
    g->lb_pending = 1;
    {
        PgLbMatch m;
        memset(&m, 0, sizeof(m));
        snprintf(m.name, sizeof(m.name), "%s", name);
        snprintf(m.country, sizeof(m.country), "%s", country);
        m.score = score;
        m.won = won;
        m.sets_won = sets_won;
        m.sets_lost = sets_lost;
        m.points_for = points_for < 0 ? 0 : points_for;
        m.points_against = points_against < 0 ? 0 : points_against;
        m.rallies = g->lb_rallies;
        m.best_rally = g->lb_best_rally;
        m.ts = g->lb_pend.ts;
        if (g->lb_hist_n < PG_LB_HIST_CAP) g->lb_hist_n++;
        for (i = g->lb_hist_n - 1; i > 0; i--) g->lb_hist[i] = g->lb_hist[i - 1];
        g->lb_hist[0] = m;
        g->lb_dirty = 1;
    }
    return 1;
}

int pg_lb_hist_count(const PgGame *g) { return g ? g->lb_hist_n : 0; }

int pg_lb_hist_at(const PgGame *g, int i, PgLbMatch *out) {
    if (!g || i < 0 || i >= g->lb_hist_n || !out) return 0;
    *out = g->lb_hist[i];
    return 1;
}

int pg_lb_local_count(const PgGame *g) { return g ? g->lb_local_n : 0; }
int pg_lb_remote_count(const PgGame *g) { return g ? g->lb_remote_n : 0; }

int pg_lb_view_is_remote(const PgGame *g) { return g && g->lb_remote_n > 0; }
int pg_lb_view_count(const PgGame *g) {
    if (!g) return 0;
    return g->lb_remote_n > 0 ? g->lb_remote_n : g->lb_local_n;
}

static int pg_lb_copy_slot(const PgLbSlot *s, int i, PgLbSlot *out) {
    if (!out) return 0;
    *out = *s;
    (void)i;
    return 1;
}

int pg_lb_view_at(const PgGame *g, int i, PgLbSlot *out) {
    if (!g || i < 0 || !out) return 0;
    if (g->lb_remote_n > 0) {
        if (i >= g->lb_remote_n) return 0;
        return pg_lb_copy_slot(&g->lb_remote[i], i, out);
    }
    if (i >= g->lb_local_n) return 0;
    return pg_lb_copy_slot(&g->lb_local[i], i, out);
}

int pg_lb_view_fields(const PgGame *g, int i, const char **name, const char **country,
                      int *score, int *wins, int *losses, int *played) {
    const PgLbSlot *s;
    if (!g || i < 0) return 0;
    if (g->lb_remote_n > 0) {
        if (i >= g->lb_remote_n) return 0;
        s = &g->lb_remote[i];
    } else {
        if (i >= g->lb_local_n) return 0;
        s = &g->lb_local[i];
    }
    if (name) *name = s->name;
    if (country) *country = s->country;
    if (score) *score = s->score;
    if (wins) *wins = s->wins;
    if (losses) *losses = s->losses;
    if (played) *played = s->played;
    return 1;
}

int pg_lb_local_at(const PgGame *g, int i, PgLbSlot *out) {
    if (!g || i < 0 || i >= g->lb_local_n || !out) return 0;
    *out = g->lb_local[i];
    return 1;
}

void pg_lb_remote_begin(PgGame *g) {
    if (!g) return;
    g->lb_remote_n = 0;
}

int pg_lb_remote_add(PgGame *g, const char *name, const char *country,
                     int score, int wins, int losses, int played, int sets) {
    PgLbSlot *s;
    if (!g || g->lb_remote_n >= PG_LB_CAP) return 0;
    if (!pg_lb_name_ok(name) || !pg_lb_country_ok(country)) return 0;
    if (score < 0 || wins < 0 || losses < 0 || played < 0 || sets < 0) return 0;
    s = &g->lb_remote[g->lb_remote_n++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    snprintf(s->country, sizeof(s->country), "%s", country);
    s->score = score;
    s->wins = wins;
    s->losses = losses;
    s->played = played;
    s->sets = sets;
    return 1;
}

void pg_lb_remote_end(PgGame *g) {
    if (!g) return;
    g->lb_dirty = 1;
}

void pg_lb_note_game(PgGame *g, int winner) {
    int human, pf, pa;
    if (!g) return;
    human = (g->players == 1) ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
    pf = (human == PG_SIDE_LEFT) ? g->score_l : g->score_r;
    pa = (human == PG_SIDE_LEFT) ? g->score_r : g->score_l;
    g->lb_pf += pf;
    g->lb_pa += pa;
    if (winner == human) g->lb_sw++;
    else g->lb_sl++;
}

void pg_lb_close_series(PgGame *g) {
    int human, need, won, score, dur;
    if (!g || g->lb_sent) return;
    g->lb_sent = 1;
    human = (g->players == 1) ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
    need = pg_series_needed(g);
    won = ((human == PG_SIDE_LEFT) ? g->games_l : g->games_r) >= need;
    score = pg_lb_score(g->lb_pf, g->players, pg_opt_get(g, PG_OPT_AI), g->lb_sw);
    dur = (int)((g->time_sec - g->lb_t0) * 1000.0);
    if (dur < 0) dur = 0;
    (void)pg_lb_offer(g, g->lb_name, g->lb_cc, score, won, g->lb_sw, g->lb_sl, g->lb_pf, g->lb_pa, dur);
}

void pg_lb_series_reset(PgGame *g) {
    if (!g) return;
    g->lb_pf = g->lb_pa = g->lb_sw = g->lb_sl = 0;
    g->lb_rallies = g->lb_best_rally = 0;
    g->lb_sent = 0;
    g->lb_t0 = g->time_sec;
}

int pg_lb_pending(const PgGame *g) { return g && g->lb_pending; }

int pg_lb_take_pending(PgGame *g, PgLbSubmit *out) {
    if (!g || !g->lb_pending || !out) return 0;
    *out = g->lb_pend;
    g->lb_pending = 0;
    return 1;
}

int pg_lb_dirty(const PgGame *g) { return g && g->lb_dirty; }
void pg_lb_clear_dirty(PgGame *g) { if (g) g->lb_dirty = 0; }

int pg_lb_ident_step(PgGame *g, int what, int dir) {
    if (!g || dir == 0) return 0;
    if (dir > 0) dir = 1;
    if (dir < 0) dir = -1;
    g->lb_err[0] = 0;
    if (what == 1) {
        g->lb_glyph = (g->lb_glyph + dir + PG_GLYPH_N) % PG_GLYPH_N;
        return 1;
    }
    if (what == 4) {
        int i = (g->lb_cc_i + dir + PG_PAYS_N) % PG_PAYS_N;
        pg_lb_set_cc(g, i);
        g->lb_dirty = 1;
        return 1;
    }
    return 0;
}

static void pg_lb_append_glyph(PgGame *g) {
    const char *gly;
    int n;
    if (pg_lb_cps(g->lb_name) >= 16) return;
    gly = kGlyphs[g->lb_glyph];
    n = (int)strlen(g->lb_name);
    if (n + (int)strlen(gly) >= (int)sizeof(g->lb_name) - 1) return;
    memcpy(g->lb_name + n, gly, strlen(gly) + 1);
    g->lb_dirty = 1;
    g->lb_err[0] = 0;
}

static void pg_lb_erase(PgGame *g) {
    const char *p = g->lb_name, *last = g->lb_name;
    if (!g->lb_name[0]) return;
    while (*p) { last = p; pg_lb_cp(p, &p); }
    g->lb_name[last - g->lb_name] = 0;
    g->lb_dirty = 1;
    g->lb_err[0] = 0;
}

int pg_lb_name_row(const PgGame *g) {
    return g && g->phase == PG_PHASE_TITLE && g->menu_page == PG_PAGE_IDENTITY && g->menu_cursor == 0;
}

int pg_lb_name_edit(PgGame *g, int ch) {
    int n;
    if (!g) return 0;
    if (ch == 8) {
        pg_lb_erase(g);
        return 1;
    }
    if (ch < 32 || ch >= 127) return 0;
    if (pg_lb_cps(g->lb_name) >= 16) return 1;
    n = (int)strlen(g->lb_name);
    if (n + 1 >= (int)sizeof(g->lb_name)) return 1;
    g->lb_name[n] = (char)ch;
    g->lb_name[n + 1] = 0;
    g->lb_dirty = 1;
    g->lb_err[0] = 0;
    return 1;
}

int pg_lb_ident_activate(PgGame *g, int what) {
    if (!g) return 0;
    if (what == 2) { pg_lb_append_glyph(g); return 0; }
    if (what == 3) { pg_lb_erase(g); return 0; }
    if (what != 5) return 0;
    if (!pg_lb_name_ok(g->lb_name)) {
        if (pg_lb_cps(g->lb_name) < 2) snprintf(g->lb_err, sizeof(g->lb_err), "2 caractères minimum");
        else snprintf(g->lb_err, sizeof(g->lb_err), "Nom refusé");
        return 0;
    }
    g->lb_err[0] = 0;
    g->lb_dirty = 1;
    pg_char_begin_select(g);
    return 1;
}

/* ---------- SHA-256 et HMAC (FIPS 180-4 / 198-1) ---------- */

static uint32_t pg_rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void pg_sha256_block(uint32_t h[8], const uint8_t block[64]) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t w[64], a, b, c, d, e, f, g, hh;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | block[i * 4 + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = pg_rotr(w[i - 15], 7) ^ pg_rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = pg_rotr(w[i - 2], 17) ^ pg_rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = pg_rotr(e, 6) ^ pg_rotr(e, 11) ^ pg_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = hh + S1 + ch + K[i] + w[i];
        uint32_t S0 = pg_rotr(a, 2) ^ pg_rotr(a, 13) ^ pg_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

static void pg_sha256(const uint8_t *msg, size_t len, uint8_t out[32]) {
    uint32_t h[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    uint8_t pad[1024];
    size_t nlen, i;
    uint64_t bits;
    if (len > 512) len = 512;
    nlen = len + 1 + 8;
    if (nlen % 64) nlen += 64 - (nlen % 64);
    memset(pad, 0, nlen);
    if (len) memcpy(pad, msg, len);
    pad[len] = 0x80;
    bits = (uint64_t)len * 8ull;
    for (i = 0; i < 8; i++) pad[nlen - 1 - i] = (uint8_t)(bits >> (8 * i));
    for (i = 0; i < nlen; i += 64) pg_sha256_block(h, pad + i);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)h[i];
    }
}

static void pg_hmac_sha256(const uint8_t *key, size_t keylen, const uint8_t *msg, size_t msglen, uint8_t out[32]) {
    uint8_t k[64], ipad[64], opad[64], inner[32], buf[64 + 512];
    size_t i;
    memset(k, 0, 64);
    if (keylen > 64) pg_sha256(key, keylen, k);
    else memcpy(k, key, keylen);
    for (i = 0; i < 64; i++) { ipad[i] = (uint8_t)(k[i] ^ 0x36); opad[i] = (uint8_t)(k[i] ^ 0x5c); }
    if (msglen > 512) msglen = 512;
    memcpy(buf, ipad, 64);
    memcpy(buf + 64, msg, msglen);
    pg_sha256(buf, 64 + msglen, inner);
    memcpy(buf, opad, 64);
    memcpy(buf + 64, inner, 32);
    pg_sha256(buf, 96, out);
}

int pg_lb_canonical(const PgLbSubmit *s, char *buf, int cap) {
    int n;
    if (!s || !buf || cap < 16) return -1;
    n = snprintf(buf, (size_t)cap,
                 "v=1\nname=%s\ncountry=%s\nscore=%d\nwon=%d\nsets_won=%d\nsets_lost=%d\n"
                 "points_for=%d\npoints_against=%d\nduration_ms=%d\nts=%lld\n",
                 s->name, s->country, s->score, s->won ? 1 : 0, s->sets_won, s->sets_lost,
                 s->points_for, s->points_against, s->duration_ms, s->ts);
    if (n < 0 || n >= cap) return -1;
    return n;
}

int pg_lb_hmac_hex(const char *key, const char *msg, char *hex, int cap) {
    uint8_t mac[32];
    int i;
    if (!key || !msg || !hex || cap < 65) return -1;
    pg_hmac_sha256((const uint8_t *)key, strlen(key), (const uint8_t *)msg, strlen(msg), mac);
    for (i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", mac[i]);
    return 64;
}

static int pg_lb_json_str(char *dst, int cap, const char *s) {
    int n = 0;
    if (n + 1 >= cap) return -1;
    dst[n++] = '"';
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            if (n + 2 >= cap) return -1;
            dst[n++] = '\\';
            dst[n++] = (char)c;
        } else if (c < 0x20) {
            return -1;
        } else {
            if (n + 1 >= cap) return -1;
            dst[n++] = (char)c;
        }
    }
    if (n + 1 >= cap) return -1;
    dst[n++] = '"';
    dst[n] = 0;
    return n;
}

int pg_lb_pack(const PgLbSubmit *s, const char *key, char *json, int jcap, char *hex, int hcap) {
    char can[512], name[96], cc[16];
    int n, kn;
    if (!s || !key || !json || jcap < 64) return -1;
    if (pg_lb_canonical(s, can, (int)sizeof(can)) < 0) return -1;
    if (hex && pg_lb_hmac_hex(key, can, hex, hcap) < 0) return -1;
    if (pg_lb_json_str(name, (int)sizeof(name), s->name) < 0) return -1;
    if (pg_lb_json_str(cc, (int)sizeof(cc), s->country) < 0) return -1;
    n = snprintf(json, (size_t)jcap,
                 "{\"v\":1,\"name\":%s,\"country\":%s,\"score\":%d,\"won\":%d,"
                 "\"sets_won\":%d,\"sets_lost\":%d,\"points_for\":%d,\"points_against\":%d,"
                 "\"duration_ms\":%d,\"ts\":%lld}",
                 name, cc, s->score, s->won ? 1 : 0, s->sets_won, s->sets_lost,
                 s->points_for, s->points_against, s->duration_ms, s->ts);
    if (n < 0 || n >= jcap) return -1;
    kn = (int)strlen(key);
    (void)kn;
    return n;
}

/* ---------- JSON v1 ---------- */

static int pg_lb_app(char *buf, int cap, int *n, const char *s) {
    int L = (int)strlen(s);
    if (*n + L >= cap) return 0;
    memcpy(buf + *n, s, (size_t)L);
    *n += L;
    buf[*n] = 0;
    return 1;
}

static int pg_lb_write_slot(char *buf, int cap, int *n, const PgLbSlot *s) {
    char name[96], line[288];
    if (pg_lb_json_str(name, (int)sizeof(name), s->name) < 0) return 0;
    snprintf(line, sizeof(line),
             "{\"name\":%s,\"country\":\"%s\",\"score\":%d,\"wins\":%d,\"losses\":%d,\"played\":%d,\"sets\":%d,\"best_rally\":%d}",
             name, s->country, s->score, s->wins, s->losses, s->played, s->sets, s->best_rally);
    return pg_lb_app(buf, cap, n, line);
}

static int pg_lb_write_match(char *buf, int cap, int *n, const PgLbMatch *m) {
    char name[96], line[384];
    if (pg_lb_json_str(name, (int)sizeof(name), m->name) < 0) return 0;
    snprintf(line, sizeof(line),
             "{\"name\":%s,\"country\":\"%s\",\"score\":%d,\"won\":%d,"
             "\"sets_won\":%d,\"sets_lost\":%d,\"points_for\":%d,\"points_against\":%d,"
             "\"rallies\":%d,\"best_rally\":%d,\"ts\":%lld}",
             name, m->country, m->score, m->won ? 1 : 0,
             m->sets_won, m->sets_lost, m->points_for, m->points_against,
             m->rallies, m->best_rally, m->ts);
    return pg_lb_app(buf, cap, n, line);
}

int pg_lb_export(const PgGame *g, char *buf, int cap) {
    int n = 0, i;
    char name[96];
    if (!g || !buf || cap < 32) return -1;
    buf[0] = 0;
    if (pg_lb_json_str(name, (int)sizeof(name), g->lb_name) < 0) return -1;
    if (!pg_lb_app(buf, cap, &n, "{\"v\":1,\"name\":")) return -1;
    if (!pg_lb_app(buf, cap, &n, name)) return -1;
    if (!pg_lb_app(buf, cap, &n, ",\"country\":\"")) return -1;
    if (!pg_lb_app(buf, cap, &n, g->lb_cc)) return -1;
    if (!pg_lb_app(buf, cap, &n, "\",\"local\":[")) return -1;
    for (i = 0; i < g->lb_local_n; i++) {
        if (i && !pg_lb_app(buf, cap, &n, ",")) return -1;
        if (!pg_lb_write_slot(buf, cap, &n, &g->lb_local[i])) return -1;
    }
    if (!pg_lb_app(buf, cap, &n, "],\"remote\":[")) return -1;
    for (i = 0; i < g->lb_remote_n; i++) {
        if (i && !pg_lb_app(buf, cap, &n, ",")) return -1;
        if (!pg_lb_write_slot(buf, cap, &n, &g->lb_remote[i])) return -1;
    }
    if (!pg_lb_app(buf, cap, &n, "],\"matches\":[")) return -1;
    for (i = 0; i < g->lb_hist_n; i++) {
        if (i && !pg_lb_app(buf, cap, &n, ",")) return -1;
        if (!pg_lb_write_match(buf, cap, &n, &g->lb_hist[i])) return -1;
    }
    if (!pg_lb_app(buf, cap, &n, "]}")) return -1;
    return n;
}

typedef struct PgJs {
    const char *p, *end;
    int err;
} PgJs;

static void pg_jskip(PgJs *j) {
    while (j->p < j->end) {
        char c = *j->p;
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') break;
        j->p++;
    }
}
static int pg_jeat(PgJs *j, char c) {
    pg_jskip(j);
    if (j->p >= j->end || *j->p != c) { j->err = 1; return 0; }
    j->p++;
    return 1;
}
static int pg_jstr(PgJs *j, char *dst, int cap) {
    int n = 0;
    pg_jskip(j);
    if (j->p >= j->end || *j->p != '"') { j->err = 1; return 0; }
    j->p++;
    while (j->p < j->end) {
        unsigned char c = (unsigned char)*j->p++;
        if (c == '"') { if (n < cap) dst[n] = 0; else j->err = 1; return j->err ? 0 : 1; }
        if (c == '\\') {
            if (j->p >= j->end) { j->err = 1; return 0; }
            c = (unsigned char)*j->p++;
            if (c == 'u') {
                int h, v = 0;
                for (h = 0; h < 4; h++) {
                    unsigned char d;
                    if (j->p >= j->end) { j->err = 1; return 0; }
                    d = (unsigned char)*j->p++;
                    v <<= 4;
                    if (d >= '0' && d <= '9') v += d - '0';
                    else if (d >= 'a' && d <= 'f') v += d - 'a' + 10;
                    else if (d >= 'A' && d <= 'F') v += d - 'A' + 10;
                    else { j->err = 1; return 0; }
                }
                if (v < 0x80) c = (unsigned char)v;
                else if (v < 0x800) {
                    if (n + 2 >= cap) { j->err = 1; return 0; }
                    dst[n++] = (char)(0xC0 | (v >> 6));
                    dst[n++] = (char)(0x80 | (v & 0x3F));
                    continue;
                } else {
                    if (n + 3 >= cap) { j->err = 1; return 0; }
                    dst[n++] = (char)(0xE0 | (v >> 12));
                    dst[n++] = (char)(0x80 | ((v >> 6) & 0x3F));
                    dst[n++] = (char)(0x80 | (v & 0x3F));
                    continue;
                }
            } else if (c != '"' && c != '\\' && c != '/') { j->err = 1; return 0; }
        }
        if (c < 0x20) { j->err = 1; return 0; }
        if (n + 1 >= cap) { j->err = 1; return 0; }
        dst[n++] = (char)c;
    }
    j->err = 1;
    return 0;
}
static int pg_jint(PgJs *j, int *out) {
    int sign = 1, v = 0, any = 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == '-') { sign = -1; j->p++; }
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
        any = 1;
        if (v > 100000000) { j->err = 1; return 0; }
        v = v * 10 + (*j->p - '0');
        j->p++;
    }
    if (!any) { j->err = 1; return 0; }
    *out = sign < 0 ? -v : v;
    return 1;
}
static int pg_jkey(PgJs *j, char *dst, int cap) {
    if (!pg_jstr(j, dst, cap)) return 0;
    return pg_jeat(j, ':');
}
static int pg_jslot(PgJs *j, PgLbSlot *s) {
    int got = 0;
    memset(s, 0, sizeof(*s));
    if (!pg_jeat(j, '{')) return 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == '}') { j->err = 1; return 0; }
    while (!j->err) {
        char key[32];
        if (!pg_jkey(j, key, (int)sizeof(key))) return 0;
        if (strcmp(key, "name") == 0) { if (!pg_jstr(j, s->name, (int)sizeof(s->name))) return 0; got |= 1; }
        else if (strcmp(key, "country") == 0) { if (!pg_jstr(j, s->country, (int)sizeof(s->country))) return 0; got |= 2; }
        else if (strcmp(key, "score") == 0) { if (!pg_jint(j, &s->score)) return 0; got |= 4; }
        else if (strcmp(key, "wins") == 0) { if (!pg_jint(j, &s->wins)) return 0; got |= 8; }
        else if (strcmp(key, "losses") == 0) { if (!pg_jint(j, &s->losses)) return 0; got |= 16; }
        else if (strcmp(key, "played") == 0) { if (!pg_jint(j, &s->played)) return 0; got |= 32; }
        else if (strcmp(key, "sets") == 0) { if (!pg_jint(j, &s->sets)) return 0; got |= 64; }
        else if (strcmp(key, "best_rally") == 0) { if (!pg_jint(j, &s->best_rally)) return 0; }
        else { j->err = 1; return 0; }
        pg_jskip(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        break;
    }
    if (!pg_jeat(j, '}')) return 0;
    if (got != 127) { j->err = 1; return 0; }
    if (!pg_lb_name_ok(s->name) || !pg_lb_country_ok(s->country)) { j->err = 1; return 0; }
    if (s->score < 0 || s->wins < 0 || s->losses < 0 || s->played < 0 || s->sets < 0 || s->best_rally < 0) { j->err = 1; return 0; }
    return 1;
}

static int pg_jll(PgJs *j, long long *out) {
    int neg = 0;
    long long v = 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == '-') { neg = 1; j->p++; }
    if (j->p >= j->end || *j->p < '0' || *j->p > '9') { j->err = 1; return 0; }
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
        int d = *j->p++ - '0';
        if (v > (9223372036854775807LL - d) / 10) { j->err = 1; return 0; }
        v = v * 10 + d;
    }
    *out = neg ? -v : v;
    return 1;
}

static int pg_jmatch(PgJs *j, PgLbMatch *m) {
    char key[32];
    int got = 0;
    memset(m, 0, sizeof(*m));
    if (!pg_jeat(j, '{')) return 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == '}') { j->err = 1; return 0; }
    while (!j->err) {
        if (!pg_jkey(j, key, (int)sizeof(key))) return 0;
        if (strcmp(key, "name") == 0) { if (!pg_jstr(j, m->name, (int)sizeof(m->name))) return 0; got |= 1; }
        else if (strcmp(key, "country") == 0) { if (!pg_jstr(j, m->country, (int)sizeof(m->country))) return 0; got |= 2; }
        else if (strcmp(key, "score") == 0) { if (!pg_jint(j, &m->score)) return 0; got |= 4; }
        else if (strcmp(key, "won") == 0) { if (!pg_jint(j, &m->won)) return 0; got |= 8; }
        else if (strcmp(key, "sets_won") == 0) { if (!pg_jint(j, &m->sets_won)) return 0; got |= 16; }
        else if (strcmp(key, "sets_lost") == 0) { if (!pg_jint(j, &m->sets_lost)) return 0; got |= 32; }
        else if (strcmp(key, "points_for") == 0) { if (!pg_jint(j, &m->points_for)) return 0; got |= 64; }
        else if (strcmp(key, "points_against") == 0) { if (!pg_jint(j, &m->points_against)) return 0; got |= 128; }
        else if (strcmp(key, "rallies") == 0) { if (!pg_jint(j, &m->rallies)) return 0; }
        else if (strcmp(key, "best_rally") == 0) { if (!pg_jint(j, &m->best_rally)) return 0; }
        else if (strcmp(key, "ts") == 0) { if (!pg_jll(j, &m->ts)) return 0; got |= 256; }
        else { j->err = 1; return 0; }
        pg_jskip(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        break;
    }
    if (!pg_jeat(j, '}')) return 0;
    if ((got & 511) != 511) { j->err = 1; return 0; }
    if (!pg_lb_name_ok(m->name) || !pg_lb_country_ok(m->country)) { j->err = 1; return 0; }
    if (m->score < 0 || m->sets_won < 0 || m->sets_lost < 0 || m->points_for < 0 || m->points_against < 0 || m->rallies < 0 || m->best_rally < 0) { j->err = 1; return 0; }
    return 1;
}

static int pg_jmatches(PgJs *j, PgLbMatch *arr, int *n) {
    *n = 0;
    if (!pg_jeat(j, '[')) return 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == ']') { j->p++; return 1; }
    while (!j->err) {
        PgLbMatch m;
        if (!pg_jmatch(j, &m)) return 0;
        if (*n < PG_LB_HIST_CAP) arr[(*n)++] = m;
        pg_jskip(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        break;
    }
    return pg_jeat(j, ']');
}

static int pg_jslots(PgJs *j, PgLbSlot *arr, int *n) {
    *n = 0;
    if (!pg_jeat(j, '[')) return 0;
    pg_jskip(j);
    if (j->p < j->end && *j->p == ']') { j->p++; return 1; }
    while (!j->err) {
        PgLbSlot s;
        if (*n >= PG_LB_CAP) { j->err = 1; return 0; }
        if (!pg_jslot(j, &s)) return 0;
        arr[(*n)++] = s;
        pg_jskip(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        break;
    }
    return pg_jeat(j, ']');
}

typedef struct PgLbParsed {
    char name[PG_LB_NAME];
    char cc[8];
    int cci;
    PgLbSlot local[PG_LB_CAP];
    int local_n;
    PgLbSlot remote[PG_LB_CAP];
    int remote_n;
    PgLbMatch hist[PG_LB_HIST_CAP];
    int hist_n;
} PgLbParsed;

static int pg_lb_parse_doc(const char *text, PgLbParsed *out) {
    PgJs j;
    char key[32];
    int ver = -1, got = 0;
    if (!text || !out) return -1;
    memset(out, 0, sizeof(*out));
    memset(&j, 0, sizeof(j));
    j.p = text;
    j.end = text + strlen(text);
    if (!pg_jeat(&j, '{')) return -1;
    pg_jskip(&j);
    if (j.p < j.end && *j.p == '}') return -1;
    while (!j.err) {
        if (!pg_jkey(&j, key, (int)sizeof(key))) return -1;
        if (strcmp(key, "v") == 0) { if (!pg_jint(&j, &ver)) return -1; got |= 1; }
        else if (strcmp(key, "name") == 0) { if (!pg_jstr(&j, out->name, (int)sizeof(out->name))) return -1; got |= 2; }
        else if (strcmp(key, "country") == 0) { if (!pg_jstr(&j, out->cc, (int)sizeof(out->cc))) return -1; got |= 4; }
        else if (strcmp(key, "local") == 0) { if (!pg_jslots(&j, out->local, &out->local_n)) return -1; got |= 8; }
        else if (strcmp(key, "remote") == 0) { if (!pg_jslots(&j, out->remote, &out->remote_n)) return -1; got |= 16; }
        else if (strcmp(key, "matches") == 0) { if (!pg_jmatches(&j, out->hist, &out->hist_n)) return -1; }
        else return -1;
        pg_jskip(&j);
        if (j.p < j.end && *j.p == ',') { j.p++; continue; }
        break;
    }
    if (j.err || !pg_jeat(&j, '}')) return -1;
    pg_jskip(&j);
    if (j.p != j.end) return -1;
    if (got != 31 || ver != 1) return -1;
    if (!pg_lb_name_ok(out->name) || !pg_lb_country_ok(out->cc)) return -1;
    out->cci = pg_lb_cc_index(out->cc);
    if (out->cci < 0) return -1;
    pg_lb_sort(out->local, out->local_n);
    return 0;
}

int pg_lb_import(PgGame *g, const char *text) {
    PgLbParsed d;
    if (!g || pg_lb_parse_doc(text, &d) < 0) return -1;
    snprintf(g->lb_name, sizeof(g->lb_name), "%s", d.name);
    pg_lb_set_cc(g, d.cci);
    memcpy(g->lb_local, d.local, sizeof(d.local));
    g->lb_local_n = d.local_n;
    memcpy(g->lb_remote, d.remote, sizeof(d.remote));
    g->lb_remote_n = d.remote_n;
    memcpy(g->lb_hist, d.hist, sizeof(d.hist));
    g->lb_hist_n = d.hist_n;
    g->lb_dirty = 0;
    return 0;
}

static void pg_lb_sort_hist(PgLbMatch *arr, int n) {
    int i, j;
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (arr[j].ts > arr[i].ts) {
                PgLbMatch tmp = arr[i];
                arr[i] = arr[j];
                arr[j] = tmp;
            }
        }
    }
}

int pg_lb_merge_import(PgGame *g, const char *text) {
    PgLbParsed d;
    int i, k;
    if (!g || pg_lb_parse_doc(text, &d) < 0) return -1;
    for (i = 0; i < d.local_n; i++) {
        const PgLbSlot *in = &d.local[i];
        int found = -1;
        for (k = 0; k < g->lb_local_n; k++) {
            if (pg_lb_same(g->lb_local[k].name, in->name) &&
                pg_lb_same(g->lb_local[k].country, in->country)) {
                found = k;
                break;
            }
        }
        if (found >= 0) {
            /* Deux copies du même classement : garder le maximum, sans additionner deux fois. */
            PgLbSlot *s = &g->lb_local[found];
            PgLbSlot before = *s;
            if (in->wins > s->wins) s->wins = in->wins;
            if (in->losses > s->losses) s->losses = in->losses;
            if (in->played > s->played) s->played = in->played;
            if (in->sets > s->sets) s->sets = in->sets;
            if (in->score > s->score) s->score = in->score;
            if (in->best_rally > s->best_rally) s->best_rally = in->best_rally;
            if (before.wins != s->wins || before.losses != s->losses || before.played != s->played ||
                before.sets != s->sets || before.score != s->score || before.best_rally != s->best_rally)
                g->lb_dirty = 1;
        } else if (g->lb_local_n < PG_LB_CAP) {
            g->lb_local[g->lb_local_n++] = *in;
            g->lb_dirty = 1;
        } else if (pg_lb_cmp(in, &g->lb_local[g->lb_local_n - 1]) < 0) {
            g->lb_local[g->lb_local_n - 1] = *in;
            g->lb_dirty = 1;
        }
        pg_lb_sort(g->lb_local, g->lb_local_n);
    }
    for (i = 0; i < d.hist_n; i++) {
        const PgLbMatch *m = &d.hist[i];
        int dup = 0;
        for (k = 0; k < g->lb_hist_n; k++) {
            if (g->lb_hist[k].ts == m->ts && g->lb_hist[k].score == m->score &&
                pg_lb_same(g->lb_hist[k].name, m->name)) {
                dup = 1;
                break;
            }
        }
        if (dup) continue;
        if (g->lb_hist_n < PG_LB_HIST_CAP) {
            g->lb_hist[g->lb_hist_n++] = *m;
            g->lb_dirty = 1;
        } else if (m->ts > g->lb_hist[g->lb_hist_n - 1].ts) {
            g->lb_hist[g->lb_hist_n - 1] = *m;
            g->lb_dirty = 1;
        }
        pg_lb_sort_hist(g->lb_hist, g->lb_hist_n);
    }
    return 0;
}

#include <errno.h>
#include <limits.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static int lb_wide(const char *s, wchar_t *w, int cap) {
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, cap) > 0;
}
static FILE *lb_open(const char *path) {
    wchar_t w[2048];
    if (!lb_wide(path, w, 2048)) return NULL;
    return _wfopen(w, L"rb");
}
static int lb_exists(const char *path) {
    wchar_t w[2048];
    DWORD err;
    if (!lb_wide(path, w, 2048)) return 1;
    if (GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES) return 1;
    err = GetLastError();
    return !(err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND);
}
static int lb_move_exclusive(const char *from, const char *to) {
    wchar_t a[2048], b[2048];
    if (!lb_wide(from, a, 2048) || !lb_wide(to, b, 2048)) return -1;
    if (MoveFileW(a, b)) return 0;
    {
        DWORD e = GetLastError();
        return (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS) ? 1 : -1;
    }
}
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
static FILE *lb_open(const char *path) { return fopen(path, "rb"); }
static int lb_exists(const char *path) {
    struct stat st;
    if (lstat(path, &st) == 0) return 1;
    return errno != ENOENT;
}
/* 0 : déplacé ; 1 : nom déjà pris ; -1 : erreur. Ne remplace jamais la destination. */
static int lb_move_exclusive(const char *from, const char *to) {
    int in, out, ok = 1;
    struct stat st;
    char buf[4096];
    if (lstat(from, &st) < 0) return -1;
    in = open(from, O_RDONLY);
    if (in < 0) return -1;
    out = open(to, O_WRONLY | O_CREAT | O_EXCL, (mode_t)(st.st_mode & 0777));
    if (out < 0) {
        int e = errno;
        close(in);
        return e == EEXIST ? 1 : -1;
    }
    for (;;) {
        ssize_t n = read(in, buf, sizeof buf);
        ssize_t off = 0;
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { ok = 0; break; }
        if (n == 0) break;
        while (off < n) {
            ssize_t w = write(out, buf + off, (size_t)(n - off));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) { ok = 0; break; }
            off += w;
        }
        if (!ok) break;
    }
    close(in);
    if (close(out) != 0) ok = 0;
    if (!ok) { unlink(to); return -1; }
    if (unlink(from) != 0) return -1;
    return 0;
}
#endif

static int lb_quarantine(const char *path) {
    time_t now = time(NULL);
    struct tm tmv;
    char stamp[32];
    int i;
    memset(&tmv, 0, sizeof tmv);
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
    for (i = 0; i < 10000; i++) {
        char dst[4096];
        int n, r;
        if (i == 0) n = snprintf(dst, sizeof dst, "%s.bad-%s", path, stamp);
        else n = snprintf(dst, sizeof dst, "%s.bad-%s-%d", path, stamp, i);
        if (n < 0 || n >= (int)sizeof dst) return -1;
        if (lb_exists(dst)) continue;
        r = lb_move_exclusive(path, dst);
        if (r == 1) continue;
        return r;
    }
    return -1;
}

/* Lecture dynamique. NULL si absent ou illisible. */
static char *lb_read_file(const char *path) {
    FILE *f = lb_open(path);
    size_t cap = 8192, n = 0;
    char *buf;
    if (!f) return NULL;
    buf = (char *)malloc(cap);
    if (!buf) { fclose(f); return NULL; }
    for (;;) {
        size_t got = fread(buf + n, 1, cap - n - 1, f);
        n += got;
        if (ferror(f)) { free(buf); fclose(f); return NULL; }
        if (feof(f)) break;
        if (n + 1 >= cap) {
            char *next;
            if (cap >= 16u * 1024u * 1024u) { free(buf); fclose(f); return NULL; }
            cap *= 2;
            next = (char *)realloc(buf, cap);
            if (!next) { free(buf); fclose(f); return NULL; }
            buf = next;
        }
    }
    fclose(f);
    buf[n] = 0;
    /* Un octet nul au milieu rend le fichier corrompu. */
    if (memchr(buf, 0, n) != NULL) buf[0] = 'x';
    return buf;
}

int pg_lb_load_file(PgGame *g, const char *path) {
    char bak[4096];
    char *text;
    int result = 0, loaded = 0, n;
    if (!g || !path || !path[0]) return -1;
    n = snprintf(bak, sizeof bak, "%s.bak", path);
    if (n < 0 || n >= (int)sizeof bak) return -1;

    if (lb_exists(path)) {
        text = lb_read_file(path);
        if (!text) {
            /* Erreur de lecture : conserver le fichier sur place et interdire son écrasement. */
            result = -1;
        } else {
            if (pg_lb_import(g, text) == 0) loaded = 1;
            else result = lb_quarantine(path) == 0 ? 1 : -1;
            free(text);
        }
    }
    if (lb_exists(bak)) {
        text = lb_read_file(bak);
        if (text) {
            if (!loaded) {
                PgLbParsed d;
                if (pg_lb_parse_doc(text, &d) == 0) {
                    snprintf(g->lb_name, sizeof g->lb_name, "%s", d.name);
                    pg_lb_set_cc(g, d.cci);
                    if (g->lb_remote_n == 0 && d.remote_n > 0) {
                        memcpy(g->lb_remote, d.remote, sizeof d.remote);
                        g->lb_remote_n = d.remote_n;
                    }
                    g->lb_dirty = 1;
                }
            }
            (void)pg_lb_merge_import(g, text); /* sauvegarde invalide : laissée intacte */
            free(text);
        }
    }
    return result;
}

char *pg_lb_export_alloc(const PgGame *g, int *len) {
    int cap = 8192;
    if (len) *len = 0;
    if (!g) return NULL;
    while (cap <= 16 * 1024 * 1024) {
        char *buf = (char *)malloc((size_t)cap);
        int n;
        if (!buf) return NULL;
        n = pg_lb_export(g, buf, cap);
        if (n > 0 && n < cap) {
            if (len) *len = n;
            return buf;
        }
        free(buf);
        cap *= 2;
    }
    return NULL;
}

void pg_lb_export_free(char *buf) {
    free(buf);
}

int pg_lb_sha256_selftest(void) {
    uint8_t out[32];
    static const char *hex = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    char got[65];
    int i;
    pg_sha256((const uint8_t *)"", 0, out);
    for (i = 0; i < 32; i++) snprintf(got + i * 2, 3, "%02x", out[i]);
    return strcmp(got, hex) == 0;
}
