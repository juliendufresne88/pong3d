/* Module réservé : Madame Proprette Kosinski — intro au lancement. */
#include "internal.h"

#include <math.h>

/* Même mécanisme que Bloc-Fugeur 3D : phase INTRO au lancement,
 * deux lignes chronométrées, saut par n'importe quelle touche.
 *
 * Textes figés :
 *   ligne 0 — "Krackhead Productions"
 *   lignes suivantes — "Pong 3D" (le spectacle détaillé est côté client)
 *
 * Durée : PG_INTRO_LINE_MS par acte, PG_INTRO_LINES actes, puis PG_PHASE_TITLE.
 * Zoom et rotation sont continus. Les deux courbes ont une dérivée
 * nulle au départ et à l'arrivée, et se posent sur la caméra du menu
 * (zoom = 1, spin = 0) pour qu'il n'y ait pas de saut au titre.
 *
 * Le spectacle (lumière, particules, cartouche) est dessiné par le
 * client à partir de ces courbes. Pas de média ici.
 */

#define PG_INTRO_PI        3.14159265358979323846f

const char *pg_intro_company(void) { return "Krackhead Productions"; }
const char *pg_intro_title(void) { return "Pong 3D"; }

static float pg_intro_clampf(float t, float lo, float hi) {
    if (t < lo) return lo;
    if (t > hi) return hi;
    return t;
}

static float pg_intro_smooth(float t) {
    t = pg_intro_clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* Temps écoulé depuis le début, borné à la durée totale. */
static int pg_intro_elapsed_ms(const PgGame *g) {
    int cap = PG_INTRO_LINE_MS * PG_INTRO_LINES;
    int ms = g->intro_line * PG_INTRO_LINE_MS + g->intro_ms;
    if (ms < 0) return 0;
    if (ms > cap) return cap;
    return ms;
}

float pg_intro_progress(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    return (float)pg_intro_elapsed_ms(g) / (float)(PG_INTRO_LINE_MS * PG_INTRO_LINES);
}

static void pg_intro_finish(PgGame *g) {
    g->intro_done = 1;
    g->intro_line = PG_INTRO_LINES - 1;
    g->intro_ms = PG_INTRO_LINE_MS;
    g->phase = PG_PHASE_TITLE;
}

void pg_intro_start(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_INTRO;
    g->intro_line = 0;
    g->intro_ms = 0;
    g->intro_done = 0;
    g->intro_nudges = 0;
}

/* 1er front : acte suivant. 2e front : on saute tout. */
int pg_intro_nudge(PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done) return 0;
    if (g->intro_nudges >= 1) {
        pg_intro_skip(g);
        return 1;
    }
    g->intro_nudges = 1;
    g->intro_line++;
    g->intro_ms = 0;
    if (g->intro_line >= PG_INTRO_LINES) pg_intro_finish(g);
    return 1;
}

void pg_intro_tick(PgGame *g, int dt_ms) {
    if (!g || g->intro_done) return;
    if (g->phase != PG_PHASE_INTRO) return;
    if (dt_ms < 0) dt_ms = 0;
    if (dt_ms > 5000) dt_ms = 5000;
    g->intro_ms += dt_ms;
    while (g->intro_ms >= PG_INTRO_LINE_MS) {
        g->intro_ms -= PG_INTRO_LINE_MS;
        g->intro_line++;
        if (g->intro_line >= PG_INTRO_LINES) {
            pg_intro_finish(g);
            return;
        }
    }
}

int pg_intro_done(const PgGame *g) { return g ? g->intro_done : 1; }

int pg_intro_skip(PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done) return 0;
    pg_intro_finish(g);
    return 1;
}

int pg_intro_line(const PgGame *g) { return g ? g->intro_line : 0; }

float pg_intro_zoom(const PgGame *g) {
    float t, rush;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    t = pg_intro_progress(g);
    /* Plan large, puis travelling qui se pose sur le cadre du menu (1)
     * avant la dernière seconde, pour que l'arrivée soit immobile. */
    rush = pg_intro_smooth(pg_intro_clampf(t * 1.15f, 0.0f, 1.0f));
    return 0.18f + 0.82f * rush;
}

float pg_intro_spin(const PgGame *g) {
    float t, s;
    if (!g || g->phase != PG_PHASE_INTRO) return 0.0f;
    t = pg_intro_clampf(pg_intro_progress(g), 0.0f, 1.0f);
    /* Un seul balayage. sin^2 : dérivée nulle au départ et à l'arrivée,
     * donc la caméra du titre reprend sans à-coup. Amplitude < 1,5. */
    s = sinf(PG_INTRO_PI * t);
    return 1.22f * s * s;
}

const char *pg_intro_text(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    if (g->intro_line <= 0) return pg_intro_company();
    return pg_intro_title();
}
