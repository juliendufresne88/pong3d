/* Module réservé : Madame Proprette Kosinski — intro au lancement. */
#include "internal.h"

#include <math.h>

/* Même mécanisme que Bloc Fugère 3D : phase INTRO au lancement,
 * deux lignes chronométrées, saut par Entrée / Espace (via
 * pg_menu_handle : PG_KEY_OK, que le client relie à Entrée et Espace).
 *
 * Textes figés :
 *   ligne 0 — "Krackhead Productions"
 *   ligne 1 — "Pong 3D"
 *
 * Durée : 2500 ms par ligne (5000 ms au total), puis PG_PHASE_TITLE.
 * Zoom et rotation sont continus sur toute l'intro et se raccordent
 * à la caméra du menu titre (zoom → 1, spin → 0) pour éviter un saut.
 *
 * Logo 2D HD et note de guitare : non branchés ici — pas d'accroche
 * média / audio dans l'interface de ce module (voir rapport).
 */

#define PG_INTRO_LINE_MS 2500
#define PG_INTRO_LINES     2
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
    float t;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    t = (float)pg_intro_elapsed_ms(g) / (float)(PG_INTRO_LINE_MS * PG_INTRO_LINES);
    /* De loin (0.35) vers le cadre (1.0), en douceur, sans discontinuité. */
    return 0.35f + 0.65f * pg_intro_smooth(t);
}

float pg_intro_spin(const PgGame *g) {
    float t;
    if (!g || g->phase != PG_PHASE_INTRO) return 0.0f;
    t = (float)pg_intro_elapsed_ms(g) / (float)(PG_INTRO_LINE_MS * PG_INTRO_LINES);
    t = pg_intro_clampf(t, 0.0f, 1.0f);
    /* Départ et arrivée à 0 : raccord avec la caméra du titre. */
    return 0.85f * sinf(PG_INTRO_PI * t);
}

const char *pg_intro_text(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    if (g->intro_line <= 0) return pg_intro_company();
    return pg_intro_title();
}
