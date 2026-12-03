/* Module réservé : Madame Proprette Kosinski — cinématique d'ouverture.
 *
 * 114 s, 20 plans (p01–p20). Textes et durées : assets/text/intro_timeline.json.
 * Le cœur ne joue aucun son pendant PG_PHASE_INTRO (silence exact). La bande
 * sonore de l'intro est du côté client (AudioDirector.swift).
 *
 * Plan p01, t = 0 : logo Krackhead Productions en roches blanches de cire
 * concassée. La caméra se pose sur le menu (zoom 1, spin 0) à la fin de p20.
 * N'importe quelle touche saute. Le menu peut relancer avec « Revoir l'intro ».
 */
#include "internal.h"

#include <math.h>
#include <stddef.h>

#define PG_INTRO_PI 3.14159265358979323846f

typedef struct PgIntroShot {
    const char *id;
    const char *act;
    const char *title;
    const char *sub;
    int start_ms;
    int end_ms;
    float zoom0, zoom1;
    float spin0, spin1;
} PgIntroShot;

/* Enchaînement continu : la pose de fin d'un plan est le début du suivant.
 * p20 arrive à zoom 1 et spin 0, dérivée nulle (lissage), pour le menu. */
static const PgIntroShot kShots[] = {
    {"p01", "Plan 1 — Logo",
     "Krackhead Productions", "",
     0, 10000, 0.92f, 0.58f, 0.00f, 0.15f},
    {"p02", "Acte I — L'étincelle du Tournoi mondial",
     "Ça part d'un gymnase.", "Parquet de bois. Une table. Une balle.",
     10000, 17000, 0.58f, 0.46f, 0.15f, 0.35f},
    {"p03", "Acte I — L'étincelle du Tournoi mondial",
     "Les tables chauffent.", "Plus un jeu de sous-sol.",
     17000, 24000, 0.46f, 0.32f, 0.35f, 0.55f},
    {"p04", "Acte I — L'étincelle du Tournoi mondial",
     "Le Tournoi mondial.", "109 nations. 27 arènes.",
     24000, 30000, 0.32f, 0.40f, 0.55f, -0.20f},
    {"p05", "Acte II — Tour du monde des arènes",
     "Québec", "Gymnase de bois. Bancs rouges.",
     30000, 34000, 0.40f, 0.62f, -0.20f, 0.10f},
    {"p06", "Acte II — Tour du monde des arènes",
     "Phares et côtes", "L'Atlantique veille encore.",
     34000, 38000, 0.62f, 0.48f, 0.10f, 0.70f},
    {"p07", "Acte II — Tour du monde des arènes",
     "Nuits d'Amérique", "Toits, briques, néons.",
     38000, 42000, 0.48f, 0.55f, 0.70f, -0.40f},
    {"p08", "Acte II — Tour du monde des arènes",
     "Mexique", "De la pierre maya au béton de la CDMX.",
     42000, 46000, 0.55f, 0.44f, -0.40f, 0.50f},
    {"p09", "Acte II — Tour du monde des arènes",
     "Russie", "Du givre aux lustres de la Néva.",
     46000, 50000, 0.44f, 0.50f, 0.50f, -0.25f},
    {"p10", "Acte II — Tour du monde des arènes",
     "Routes du Sud et des cimes", "Adobe, orage, air mince, lierre.",
     50000, 54000, 0.50f, 0.58f, -0.25f, 0.30f},
    {"p11", "Acte II — Tour du monde des arènes",
     "D'un océan à l'autre", "Neuf salles canadiennes. Une même table.",
     54000, 58000, 0.58f, 0.70f, 0.30f, 0.05f},
    {"p12", "Acte III — Les personnages cultes",
     "Wyatt Calloway", "Le premier de la liste. L'Ouest dans le sang.",
     58000, 64000, 0.70f, 0.78f, 0.05f, 0.40f},
    {"p13", "Acte III — Les personnages cultes",
     "Le Québec entre dans la place.", "Lavoie, Bouchard, Desrosiers, Fortin.",
     64000, 70000, 0.78f, 0.52f, 0.40f, -0.35f},
    {"p14", "Acte III — Les personnages cultes",
     "Trente légendes. Une table.", "Des États-Unis au Mexique, de la Russie au Canada.",
     70000, 76000, 0.52f, 0.45f, -0.35f, 0.80f},
    {"p15", "Acte III — Les personnages cultes",
     "Ozzy", "L'arbitre. Le dernier mot. Le show.",
     76000, 84000, 0.45f, 0.66f, 0.80f, 0.20f},
    {"p16", "Acte IV — La montée de tension",
     "Ça s'emballe.", "Plus personne ne respire trop fort.",
     84000, 90000, 0.66f, 0.50f, 0.20f, -0.55f},
    {"p17", "Acte IV — La montée de tension",
     "Les cris du cœur.", "La foule n'est plus dans les sièges.",
     90000, 96000, 0.50f, 0.42f, -0.55f, 0.60f},
    {"p18", "Acte IV — La montée de tension",
     "Plus que le point.", "La balle laisse des feux. Le cœur suit.",
     96000, 102000, 0.42f, 0.74f, 0.60f, 0.25f},
    {"p19", "Acte V — L'esprit Hard as Fuck et le titre final",
     "PONG 3D", "Édition Hard as Fuck",
     102000, 108000, 0.74f, 0.62f, 0.25f, 0.18f},
    {"p20", "Acte V — L'esprit Hard as Fuck et le titre final",
     "PONG 3D — Édition Hard as Fuck", "Krackhead Productions",
     108000, 114000, 0.62f, 1.00f, 0.18f, 0.00f},
};

#define PG_INTRO_SHOTS ((int)(sizeof(kShots) / sizeof(kShots[0])))
#define PG_INTRO_TOTAL_MS 114000

const char *pg_intro_company(void) { return "Krackhead Productions"; }
const char *pg_intro_title(void) { return "Pong 3D"; }

int pg_intro_duration_ms(void) { return PG_INTRO_TOTAL_MS; }
int pg_intro_shot_count(void) { return PG_INTRO_SHOTS; }

static float pg_intro_clampf(float t, float lo, float hi) {
    if (t < lo) return lo;
    if (t > hi) return hi;
    return t;
}

static float pg_intro_smooth(float t) {
    t = pg_intro_clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static const PgIntroShot *pg_intro_shot_of(const PgGame *g) {
    int i;
    if (!g) return NULL;
    i = g->intro_line;
    if (i < 0 || i >= PG_INTRO_SHOTS) return NULL;
    return &kShots[i];
}

static int pg_intro_elapsed_raw(const PgGame *g) {
    const PgIntroShot *s;
    int ms;
    if (!g) return 0;
    s = pg_intro_shot_of(g);
    if (!s) return PG_INTRO_TOTAL_MS;
    ms = s->start_ms + g->intro_ms;
    if (ms < 0) return 0;
    if (ms > PG_INTRO_TOTAL_MS) return PG_INTRO_TOTAL_MS;
    return ms;
}

int pg_intro_elapsed_ms(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return g ? PG_INTRO_TOTAL_MS : 0;
    return pg_intro_elapsed_raw(g);
}

float pg_intro_progress(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    return (float)pg_intro_elapsed_raw(g) / (float)PG_INTRO_TOTAL_MS;
}

float pg_intro_shot_unit(const PgGame *g) {
    const PgIntroShot *s;
    int dur;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    s = pg_intro_shot_of(g);
    if (!s) return 1.0f;
    dur = s->end_ms - s->start_ms;
    if (dur <= 0) return 1.0f;
    return pg_intro_clampf((float)g->intro_ms / (float)dur, 0.0f, 1.0f);
}

static void pg_intro_pose(const PgGame *g, float *zoom, float *spin) {
    const PgIntroShot *s;
    float u, z, sp;
    s = pg_intro_shot_of(g);
    if (!s) {
        *zoom = 1.0f;
        *spin = 0.0f;
        return;
    }
    /* Lissage dans le plan : dérivée nulle aux coupes, donc pas de saccade. */
    u = pg_intro_smooth(pg_intro_shot_unit(g));
    z = s->zoom0 + (s->zoom1 - s->zoom0) * u;
    sp = s->spin0 + (s->spin1 - s->spin0) * u;
    *zoom = pg_intro_clampf(z, 0.15f, 1.0f);
    *spin = pg_intro_clampf(sp, -1.45f, 1.45f);
}

static void pg_intro_finish(PgGame *g, int jumped) {
    if (jumped && g->phase == PG_PHASE_INTRO) {
        float z, s;
        pg_intro_pose(g, &z, &s);
        g->intro_settle_zoom = z;
        g->intro_settle_spin = s;
        g->intro_settle_total = PG_INTRO_SETTLE_MS;
        g->intro_settle_ms = PG_INTRO_SETTLE_MS;
    }
    g->intro_done = 1;
    g->intro_line = PG_INTRO_SHOTS - 1;
    g->intro_ms = kShots[PG_INTRO_SHOTS - 1].end_ms - kShots[PG_INTRO_SHOTS - 1].start_ms;
    g->phase = PG_PHASE_TITLE;
}

void pg_intro_start(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_INTRO;
    g->intro_line = 0;
    g->intro_ms = 0;
    g->intro_done = 0;
    g->intro_settle_ms = 0;
    g->intro_settle_total = 0;
    g->intro_settle_zoom = 1.0f;
    g->intro_settle_spin = 0.0f;
}

void pg_intro_settle_tick(PgGame *g, int dt_ms) {
    if (!g || g->phase == PG_PHASE_INTRO || g->intro_settle_ms <= 0) return;
    if (dt_ms < 0) dt_ms = 0;
    g->intro_settle_ms -= dt_ms;
    if (g->intro_settle_ms < 0) g->intro_settle_ms = 0;
}

void pg_intro_tick(PgGame *g, int dt_ms) {
    if (!g || g->intro_done) return;
    if (g->phase != PG_PHASE_INTRO) return;
    if (dt_ms < 0) dt_ms = 0;
    if (dt_ms > 5000) dt_ms = 5000;
    g->intro_ms += dt_ms;
    while (g->intro_line < PG_INTRO_SHOTS) {
        const PgIntroShot *s = &kShots[g->intro_line];
        int dur = s->end_ms - s->start_ms;
        if (g->intro_ms < dur) return;
        g->intro_ms -= dur;
        g->intro_line++;
        if (g->intro_line >= PG_INTRO_SHOTS) {
            pg_intro_finish(g, 0);
            return;
        }
    }
}

int pg_intro_done(const PgGame *g) { return g ? g->intro_done : 1; }

int pg_intro_skip(PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done) return 0;
    pg_intro_finish(g, 1);
    return 1;
}

int pg_intro_line(const PgGame *g) { return g ? g->intro_line : 0; }

float pg_intro_zoom(const PgGame *g) {
    float z, s;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    pg_intro_pose(g, &z, &s);
    return z;
}

float pg_intro_spin(const PgGame *g) {
    float z, s;
    if (!g || g->phase != PG_PHASE_INTRO) return 0.0f;
    pg_intro_pose(g, &z, &s);
    return s;
}

const char *pg_intro_text(const PgGame *g) {
    const PgIntroShot *s;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    s = pg_intro_shot_of(g);
    return s && s->title ? s->title : "";
}

const char *pg_intro_subtitle(const PgGame *g) {
    const PgIntroShot *s;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    s = pg_intro_shot_of(g);
    return s && s->sub ? s->sub : "";
}

const char *pg_intro_act(const PgGame *g) {
    const PgIntroShot *s;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    s = pg_intro_shot_of(g);
    return s && s->act ? s->act : "";
}

const char *pg_intro_shot_id(const PgGame *g) {
    const PgIntroShot *s;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    s = pg_intro_shot_of(g);
    return s && s->id ? s->id : "";
}
