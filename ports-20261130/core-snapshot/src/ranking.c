/* Classement mondial : Elo des 30 pros + du joueur, rangs et points. */
#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PG_RANK_PLAYER_K 32
#define PG_RANK_PRO_K    16
#define PG_RANK_ELO0     1500
#define PG_RANK_PRO_HI   2850
#define PG_RANK_PRO_LO   2300

static int pg_rank_elo_seed(int rank1) {
    /* Rang 1 → ~2850, rang 30 → ~2300, paliers un peu irréguliers. */
    static const int kJitter[30] = {
        0, -6, 4, -3, 8, -5, 2, -7, 5, 0,
        -4, 6, -2, 3, -8, 1, 7, -1, 4, -6,
        2, -3, 5, -4, 1, 6, -2, 3, -5, 0
    };
    int i = rank1 - 1;
    int elo;
    if (i < 0) i = 0;
    if (i > 29) i = 29;
    elo = PG_RANK_PRO_HI - (int)((PG_RANK_PRO_HI - PG_RANK_PRO_LO) * (i / 29.0) + 0.5);
    return elo + kJitter[i];
}

static int pg_rank_points_seed(int elo) {
    int p = (elo - 2000) * 8;
    return p < 0 ? 0 : p;
}

void pg_rank_init(PgGame *g) {
    int i;
    if (!g) return;
    g->player_elo = PG_RANK_ELO0;
    g->player_points = 0;
    g->player_elo_delta = 0;
    g->opp_elo_delta = 0;
    for (i = 0; i < PG_CHAR_COUNT; i++) {
        g->char_elo[i] = pg_rank_elo_seed(i + 1);
        g->char_points[i] = pg_rank_points_seed(g->char_elo[i]);
    }
    pg_rank_sort(g);
}

int pg_rank_elo_expected_i(int elo, int opp) {
    /* 1000 * expected, pour les tests (arrondi). */
    double d = (double)(opp - elo) / 400.0;
    double expv = 1.0 / (1.0 + pow(10.0, d));
    return (int)(expv * 1000.0 + 0.5);
}

int pg_rank_apply_elo(int elo, int opp, int win, int k) {
    double d = (double)(opp - elo) / 400.0;
    double expv = 1.0 / (1.0 + pow(10.0, d));
    double score = win ? 1.0 : 0.0;
    double raw = (double)elo + (double)k * (score - expv);
    int neu = (int)lround(raw);
    if (neu < 100) neu = 100;
    if (neu > 4000) neu = 4000;
    return neu;
}

static int pg_rank_cmp_slot(const PgGame *g, int a, int b) {
    /* a,b : 0..29 persos, 30 = joueur. Plus haut Elo d'abord, puis points, puis id. */
    int ea = (a == 30) ? g->player_elo : g->char_elo[a];
    int eb = (b == 30) ? g->player_elo : g->char_elo[b];
    int pa = (a == 30) ? g->player_points : g->char_points[a];
    int pb = (b == 30) ? g->player_points : g->char_points[b];
    if (ea != eb) return (ea > eb) ? -1 : 1;
    if (pa != pb) return (pa > pb) ? -1 : 1;
    if (a == 30) return 1;
    if (b == 30) return -1;
    return (a < b) ? -1 : 1;
}

void pg_rank_sort(PgGame *g) {
    int i, j, tmp;
    int order[31];
    if (!g) return;
    for (i = 0; i < 31; i++) order[i] = i;
    for (i = 0; i < 30; i++) {
        for (j = i + 1; j < 31; j++) {
            if (pg_rank_cmp_slot(g, order[j], order[i]) < 0) {
                tmp = order[i]; order[i] = order[j]; order[j] = tmp;
            }
        }
    }
    for (i = 0; i < 31; i++) g->rank_order[i] = order[i];
}

int pg_rank_of_char(const PgGame *g, int index) {
    int i;
    if (!g || index < 0 || index >= PG_CHAR_COUNT) return 0;
    for (i = 0; i < 31; i++)
        if (g->rank_order[i] == index) return i + 1;
    return 0;
}

int pg_rank_of_player(const PgGame *g) {
    int i, elo30, extra;
    if (!g) return 0;
    for (i = 0; i < 31; i++)
        if (g->rank_order[i] == 30) {
            if (i < 30) return i + 1; /* dans le top 30 (le 31e slot est hors tableau affiché comme 31) */
            /* Hors top 30 : rang étendu à partir de l'Elo du 30e. */
            elo30 = (g->rank_order[29] == 30) ? g->player_elo : g->char_elo[g->rank_order[29]];
            if (g->player_elo >= elo30) return 31;
            extra = (int)((elo30 - g->player_elo) * 1.52 + 0.5);
            return 31 + extra;
        }
    return 0;
}

int pg_rank_player_elo(const PgGame *g) { return g ? g->player_elo : PG_RANK_ELO0; }
int pg_rank_player_points(const PgGame *g) { return g ? g->player_points : 0; }
int pg_rank_player_delta(const PgGame *g) { return g ? g->player_elo_delta : 0; }
int pg_rank_opp_delta(const PgGame *g) { return g ? g->opp_elo_delta : 0; }
int pg_rank_char_elo(const PgGame *g, int index) {
    if (!g || index < 0 || index >= PG_CHAR_COUNT) return 0;
    return g->char_elo[index];
}
int pg_rank_char_points(const PgGame *g, int index) {
    if (!g || index < 0 || index >= PG_CHAR_COUNT) return 0;
    return g->char_points[index];
}

int pg_rank_entry(const PgGame *g, int pos, int *is_player, int *char_index, int *elo, int *points) {
    int slot;
    if (!g || pos < 0 || pos > 30) return 0;
    slot = g->rank_order[pos];
    if (is_player) *is_player = (slot == 30);
    if (char_index) *char_index = (slot == 30) ? -1 : slot;
    if (elo) *elo = (slot == 30) ? g->player_elo : g->char_elo[slot];
    if (points) *points = (slot == 30) ? g->player_points : g->char_points[slot];
    return (slot == 30) ? pg_rank_of_player(g) : (pos + 1);
}

static void pg_rank_touch_points(int *pts, int win, int opp_elo) {
    int d = win ? (12 + opp_elo / 250) : -8;
    *pts += d;
    if (*pts < 0) *pts = 0;
}

void pg_rank_record_match(PgGame *g, int char_index, int player_won) {
    int old_p, old_c, neu_p, neu_c;
    if (!g || char_index < 0 || char_index >= PG_CHAR_COUNT) return;
    old_p = g->player_elo;
    old_c = g->char_elo[char_index];
    neu_p = pg_rank_apply_elo(old_p, old_c, player_won, PG_RANK_PLAYER_K);
    neu_c = pg_rank_apply_elo(old_c, old_p, player_won ? 0 : 1, PG_RANK_PRO_K);
    g->player_elo_delta = neu_p - old_p;
    g->opp_elo_delta = neu_c - old_c;
    g->player_elo = neu_p;
    g->char_elo[char_index] = neu_c;
    pg_rank_touch_points(&g->player_points, player_won, old_c);
    pg_rank_touch_points(&g->char_points[char_index], player_won ? 0 : 1, old_p);
    pg_rank_sort(g);
    g->prefs_dirty = 1;
}

void pg_rank_set_player_elo(PgGame *g, int elo) {
    if (!g) return;
    if (elo < 100) elo = 100;
    if (elo > 4000) elo = 4000;
    g->player_elo = elo;
    pg_rank_sort(g);
}

void pg_rank_set_char_elo(PgGame *g, int index, int elo) {
    if (!g || index < 0 || index >= PG_CHAR_COUNT) return;
    if (elo < 100) elo = 100;
    if (elo > 4000) elo = 4000;
    g->char_elo[index] = elo;
    pg_rank_sort(g);
}

void pg_rank_set_sort(PgGame *g, int mode) {
    if (!g) return;
    if (mode < 0) mode = 0;
    if (mode > PG_RANK_SORT_NAME) mode = PG_RANK_SORT_NAME;
    g->rank_sort = mode;
}
int pg_rank_sort_mode(const PgGame *g) { return g ? g->rank_sort : 0; }

int pg_rank_view_entry(const PgGame *g, int pos, int *is_player, int *char_index, int *elo, int *points) {
    int order[31], i, j, tmp, mode;
    if (!g || pos < 0 || pos > 30) return 0;
    mode = g->rank_sort;
    for (i = 0; i < 31; i++) order[i] = g->rank_order[i];
    if (mode == PG_RANK_SORT_POINTS || mode == PG_RANK_SORT_NAME) {
        for (i = 0; i < 30; i++) {
            for (j = i + 1; j < 31; j++) {
                int a = order[i], b = order[j], swap = 0;
                if (mode == PG_RANK_SORT_POINTS) {
                    int pa = (a == 30) ? g->player_points : g->char_points[a];
                    int pb = (b == 30) ? g->player_points : g->char_points[b];
                    if (pb > pa) swap = 1;
                } else {
                    const char *na = (a == 30) ? "Vous" : pg_char_name(a);
                    const char *nb = (b == 30) ? "Vous" : pg_char_name(b);
                    if (strcmp(nb, na) < 0) swap = 1;
                }
                if (swap) { tmp = order[i]; order[i] = order[j]; order[j] = tmp; }
            }
        }
    }
    /* ELO et RANG : order officiel (déjà par Elo, qui définit le rang). */
    {
        int slot = order[pos];
        if (is_player) *is_player = (slot == 30);
        if (char_index) *char_index = (slot == 30) ? -1 : slot;
        if (elo) *elo = (slot == 30) ? g->player_elo : g->char_elo[slot];
        if (points) *points = (slot == 30) ? g->player_points : g->char_points[slot];
        return (slot == 30) ? pg_rank_of_player(g) : pg_rank_of_char(g, slot);
    }
}
