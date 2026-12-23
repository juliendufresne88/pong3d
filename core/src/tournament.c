/* Tournoi inter-pays façon séries éliminatoires de la LNH (30 nov. 2026).
 * Tableau fixe à 8 (ou 16) équipes classées, 1 c. 8, 4 c. 5, 3 c. 6, 2 c. 7 ;
 * séries au premier à N victoires (N = 1..4, 3 par défaut = meilleur de 5) ;
 * avantage de la glace au mieux classé (matchs 1, 2, 5, 7 ; l'autre reçoit 3, 4, 6) ;
 * séries IA contre IA simulées de façon déterministe (graine + ronde + série + match). */
#include "pong3d.h"
#include <stdio.h>
#include <string.h>

static unsigned tour_hash(unsigned x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

/* Ordre du tableau (indices de tête de série 0-based) : voisins = se croisent à la ronde suivante. */
static const int ORDER8[8] = {0, 7, 3, 4, 2, 5, 1, 6};
static const int ORDER16[16] = {0, 15, 7, 8, 4, 11, 3, 12, 2, 13, 5, 10, 6, 9, 1, 14};

static void set_pair(PgTour *t, int r, int k, int a, int b) {
    PgTourSeries *s = &t->s[r][k];
    memset(s, 0, sizeof(*s));
    if (a > b) { int x = a; a = b; b = x; }
    s->hi = a; /* mieux classé (plus petit numéro de tête de série) */
    s->lo = b;
    s->winner = -1;
}

void pg_tour_init(PgTour *t, int size, int wins_needed, const int *arenas, int player_seed, unsigned seed) {
    int i;
    if (!t) return;
    memset(t, 0, sizeof(*t));
    t->size = size == 16 ? 16 : 8;
    t->rounds = t->size == 16 ? 4 : 3;
    t->wins_needed = wins_needed < 1 ? 1 : (wins_needed > 4 ? 4 : wins_needed);
    t->player = (player_seed >= 0 && player_seed < t->size) ? player_seed : -1;
    t->seed = seed ? seed : 1u;
    t->champion = -1;
    for (i = 0; i < t->size; i++) t->team[i] = arenas ? arenas[i] : i;
    {
        const int *o = t->size == 16 ? ORDER16 : ORDER8;
        for (i = 0; i < t->size / 2; i++) set_pair(t, 0, i, o[i * 2], o[i * 2 + 1]);
    }
}

int pg_tour_series_count(const PgTour *t, int round) {
    if (!t || round < 0 || round >= t->rounds) return 0;
    return t->size >> (round + 1);
}

int pg_tour_game_host(const PgTour *t, int round, int k, int game_no) {
    const PgTourSeries *s;
    if (!t || k < 0 || k >= pg_tour_series_count(t, round)) return -1;
    s = &t->s[round][k];
    /* 2-2-1-1-1 : le mieux classé reçoit 1, 2, 5, 7 ; l'autre 3, 4, 6. */
    if (game_no == 3 || game_no == 4 || game_no == 6) return s->lo;
    return s->hi;
}

int pg_tour_next_host(const PgTour *t, int round, int k) {
    const PgTourSeries *s;
    if (!t || k < 0 || k >= pg_tour_series_count(t, round)) return -1;
    s = &t->s[round][k];
    return pg_tour_game_host(t, round, k, s->w_hi + s->w_lo + 1);
}

int pg_tour_player_series(const PgTour *t) {
    int k, n;
    if (!t || t->player < 0 || t->champion >= 0) return -1;
    n = pg_tour_series_count(t, t->round);
    for (k = 0; k < n; k++) {
        const PgTourSeries *s = &t->s[t->round][k];
        if (s->hi == t->player || s->lo == t->player) return s->done ? -1 : k;
    }
    return -1;
}

int pg_tour_player_alive(const PgTour *t) {
    int k, n;
    if (!t || t->player < 0) return 0;
    if (t->champion >= 0) return t->champion == t->player;
    n = pg_tour_series_count(t, t->round);
    for (k = 0; k < n; k++) {
        const PgTourSeries *s = &t->s[t->round][k];
        if (s->hi == t->player || s->lo == t->player) return !s->done || s->winner == t->player;
    }
    return 0;
}

/* Résultat d'un match (hi_won : 1 si le mieux classé gagne). Renvoie 1 si la série vient de se terminer. */
int pg_tour_record(PgTour *t, int round, int k, int hi_won) {
    PgTourSeries *s;
    if (!t || round != t->round || k < 0 || k >= pg_tour_series_count(t, round)) return 0;
    s = &t->s[round][k];
    if (s->done) return 0;
    if (hi_won) s->w_hi++; else s->w_lo++;
    if (s->w_hi >= t->wins_needed || s->w_lo >= t->wins_needed) {
        s->done = 1;
        s->winner = s->w_hi >= t->wins_needed ? s->hi : s->lo;
        return 1;
    }
    return 0;
}

/* Probabilité (sur 1000) que le mieux classé gagne un match : 50 % + 2,5 % par rang d'écart, plafonné à 75 %. */
static int hi_win_permille(int hi, int lo) {
    int p = 500 + (lo - hi) * 25;
    return p > 750 ? 750 : p;
}

int pg_tour_sim_game(const PgTour *t, int round, int k) {
    const PgTourSeries *s;
    unsigned h;
    if (!t || k < 0 || k >= pg_tour_series_count(t, round)) return 0;
    s = &t->s[round][k];
    h = tour_hash(t->seed ^ tour_hash((unsigned)(round * 977 + k * 131 + (s->w_hi + s->w_lo) * 17 + 1)));
    {
        int p = hi_win_permille(s->hi, s->lo);
        /* Avantage de la glace : +4 % au match à domicile. */
        if (pg_tour_next_host(t, round, k) == s->hi) p += 40; else p -= 40;
        return (int)(h % 1000u) < p;
    }
}

void pg_tour_sim_round(PgTour *t) {
    int k, n, guard;
    if (!t || t->champion >= 0) return;
    n = pg_tour_series_count(t, t->round);
    for (k = 0; k < n; k++) {
        PgTourSeries *s = &t->s[t->round][k];
        if (s->hi == t->player || s->lo == t->player) continue;
        guard = 0;
        while (!s->done && guard++ < 16) pg_tour_record(t, t->round, k, pg_tour_sim_game(t, t->round, k));
    }
}

int pg_tour_round_done(const PgTour *t) {
    int k, n;
    if (!t) return 0;
    n = pg_tour_series_count(t, t->round);
    for (k = 0; k < n; k++) if (!t->s[t->round][k].done) return 0;
    return n > 0;
}

/* Passe à la ronde suivante si toutes les séries sont finies. Renvoie 1 si on a avancé (ou couronné). */
int pg_tour_advance(PgTour *t) {
    int k, n;
    if (!t || t->champion >= 0 || !pg_tour_round_done(t)) return 0;
    n = pg_tour_series_count(t, t->round);
    if (n == 1) {
        t->champion = t->s[t->round][0].winner;
        return 1;
    }
    for (k = 0; k < n / 2; k++) set_pair(t, t->round + 1, k, t->s[t->round][k * 2].winner, t->s[t->round][k * 2 + 1].winner);
    t->round++;
    return 1;
}

/* Fait jouer tout le tournoi par simulation (joueur compris), pour les tests et l'aperçu. */
void pg_tour_sim_all(PgTour *t) {
    int guard = 0;
    int keep = t ? t->player : -1;
    if (!t) return;
    t->player = -1;
    while (t->champion < 0 && guard++ < 8) {
        pg_tour_sim_round(t);
        pg_tour_advance(t);
    }
    t->player = keep;
}

int pg_tour_save(const PgTour *t, char *buf, int cap) {
    int n, r, k, i;
    if (!t || !buf || cap < 32) return -1;
    n = snprintf(buf, (size_t)cap, "PGT1 %d %d %d %d %u %d %d",
                 t->size, t->rounds, t->wins_needed, t->player, t->seed, t->round, t->champion);
    if (n < 0 || n >= cap) return -1;
    for (i = 0; i < 16; i++) {
        int w = snprintf(buf + n, (size_t)(cap - n), " %d", t->team[i]);
        if (w < 0 || n + w >= cap) return -1;
        n += w;
    }
    for (r = 0; r < 4; r++) {
        for (k = 0; k < 8; k++) {
            const PgTourSeries *s = &t->s[r][k];
            int w = snprintf(buf + n, (size_t)(cap - n), " %d %d %d %d %d %d",
                             s->hi, s->lo, s->w_hi, s->w_lo, s->done, s->winner);
            if (w < 0 || n + w >= cap) return -1;
            n += w;
        }
    }
    if (n + 1 >= cap) return -1;
    buf[n++] = '\n';
    buf[n] = 0;
    return n;
}

static int tour_load_int(const char **p, int *out) {
    const char *s = *p;
    int sign = 1, v = 0, any = 0;
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++;
    if (*s == '-') { sign = -1; s++; }
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
        any = 1;
        if (v > 100000000) return 0;
    }
    if (!any) return 0;
    *out = v * sign;
    *p = s;
    return 1;
}

static int tour_load_uint(const char **p, unsigned *out) {
    const char *s = *p;
    unsigned v = 0;
    int any = 0;
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++;
    while (*s >= '0' && *s <= '9') {
        unsigned d = (unsigned)(*s - '0');
        if (v > 429496729u) return 0;
        v = v * 10u + d;
        s++;
        any = 1;
    }
    if (!any) return 0;
    *out = v;
    *p = s;
    return 1;
}

static int tour_series_empty(const PgTourSeries *s) {
    return s->hi == 0 && s->lo == 0 && s->w_hi == 0 && s->w_lo == 0 && s->done == 0 &&
           (s->winner == 0 || s->winner == -1);
}

static int tour_series_ok(const PgTour *t, int r, int k) {
    const PgTourSeries *s = &t->s[r][k];
    int n = pg_tour_series_count(t, r);
    /* Case encore vide : hors tableau, ou ronde pas encore appariée. */
    if (k >= n || r > t->round) return tour_series_empty(s);
    if (s->hi < 0 || s->lo < 0 || s->hi >= t->size || s->lo >= t->size || s->hi >= s->lo) return 0;
    if (s->w_hi < 0 || s->w_lo < 0 || s->w_hi > t->wins_needed || s->w_lo > t->wins_needed) return 0;
    if (s->done) {
        if (s->winner != s->hi && s->winner != s->lo) return 0;
        if (s->w_hi != t->wins_needed && s->w_lo != t->wins_needed) return 0;
        if ((s->winner == s->hi) != (s->w_hi == t->wins_needed)) return 0;
    } else if (s->winner != -1) {
        return 0;
    }
    return 1;
}

int pg_tour_load(PgTour *t, const char *text) {
    PgTour tmp;
    const char *p;
    int i, r, k;
    if (!t || !text) return 0;
    while (*text == ' ' || *text == '\n' || *text == '\r' || *text == '\t') text++;
    if (text[0] != 'P' || text[1] != 'G' || text[2] != 'T' || text[3] != '1') return 0;
    p = text + 4;
    memset(&tmp, 0, sizeof(tmp));
    if (!tour_load_int(&p, &tmp.size) || !tour_load_int(&p, &tmp.rounds) ||
        !tour_load_int(&p, &tmp.wins_needed) || !tour_load_int(&p, &tmp.player) ||
        !tour_load_uint(&p, &tmp.seed) || !tour_load_int(&p, &tmp.round) ||
        !tour_load_int(&p, &tmp.champion))
        return 0;
    if (tmp.size != 8 && tmp.size != 16) return 0;
    if (tmp.rounds != (tmp.size == 16 ? 4 : 3)) return 0;
    if (tmp.wins_needed < 1 || tmp.wins_needed > 4) return 0;
    if (tmp.player < -1 || tmp.player >= tmp.size) return 0;
    if (tmp.round < 0 || tmp.round >= tmp.rounds) return 0;
    if (tmp.champion < -1 || tmp.champion >= tmp.size) return 0;
    if (tmp.seed == 0) tmp.seed = 1u;
    for (i = 0; i < 16; i++) {
        if (!tour_load_int(&p, &tmp.team[i])) return 0;
        if (i < tmp.size && (tmp.team[i] < 0 || tmp.team[i] >= PG_ARENA_COUNT)) return 0;
    }
    for (r = 0; r < 4; r++) {
        for (k = 0; k < 8; k++) {
            PgTourSeries *s = &tmp.s[r][k];
            if (!tour_load_int(&p, &s->hi) || !tour_load_int(&p, &s->lo) ||
                !tour_load_int(&p, &s->w_hi) || !tour_load_int(&p, &s->w_lo) ||
                !tour_load_int(&p, &s->done) || !tour_load_int(&p, &s->winner))
                return 0;
            if (!tour_series_ok(&tmp, r, k)) return 0;
        }
    }
    if (tmp.champion >= 0) {
        if (tmp.round != tmp.rounds - 1) return 0;
        if (!tmp.s[tmp.round][0].done || tmp.s[tmp.round][0].winner != tmp.champion) return 0;
    }
    *t = tmp;
    return 1;
}
