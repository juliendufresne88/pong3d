/* Module réservé : Madame Proprette Kosinski — cinématique d'ouverture.
 *
 * 114 s, 20 plans (p01–p20). Textes et durées : assets/text/intro_timeline.json.
 * Le cœur ne joue aucun son pendant PG_PHASE_INTRO (silence exact). La bande
 * sonore de l'intro est du côté client (AudioDirector.swift).
 *
 * Plan p01, t = 0 : logo Krackhead Productions en roches blanches de cire
 * concassée. Chaque plan p01–p20 a un décor (pg_intro_mode, arène, personnages).
 * La ville de nuit n'est là qu'en p07 et au fondu du menu (p20). Les voitures
 * volantes restent éteintes. La caméra se pose sur le menu (zoom 1, spin 0,
 * delta nul) à la fin de p20. N'importe quelle touche saute après 4 s.
 * Le menu peut relancer avec « Revoir l'intro ».
 */
#include "internal.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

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

/* Décors 3D des 20 plans. Indices d'arène et de personnage : 0 = première
 * entrée de arenas.c / characters.c (Québec = 18, id 19, kit hockey ;
 * Wyatt = 0). Ozzy n'est pas un 31e joueur. */
typedef struct PgIntroScene {
    const char *id;
    int mode;
    int arenas[8];
    int arena_n;
    int cycle_arenas;
    int satellites;
    int chars[8];
    int char_n;
    int roster_all;
    int pinned_arena;
    float lock_after;
    int lock_arena;
    int night_city;
    int flying_cars;
    int lighthouse;
    int globe;
    int crowd;
    int shell;
    int trails;
    int sparks;
    int wax;
    int logo;
    int menu_settle;
    int ozzy;
    int nation_lights;
    int arena_markers;
    int decor_cap;
    float light_r, light_g, light_b, light_w, amb;
} PgIntroScene;

static const PgIntroScene kScenes[PG_INTRO_SHOTS] = {
    { .id = "p01", .mode = PG_INTRO_MODE_LOGO, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1, .logo = 1, .decor_cap = 220 },
    { .id = "p02", .mode = PG_INTRO_MODE_GYM, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1, .ozzy = 1, .shell = 1, .decor_cap = 40,
      .light_r = 1.00f, .light_g = 0.90f, .light_b = 0.74f, .light_w = 1.f, .amb = 0.66f },
    { .id = "p03", .mode = PG_INTRO_MODE_CRANE, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1, .satellites = 1, .arena_n = 4,
      .arenas = {20, 21, 2, 9}, .shell = 1, .decor_cap = 40,
      .light_r = 0.92f, .light_g = 0.78f, .light_b = 0.55f, .light_w = 1.f, .amb = 0.28f },
    { .id = "p04", .mode = PG_INTRO_MODE_GLOBE, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .globe = 1, .nation_lights = 109, .arena_markers = 27,
      .shell = 1, .decor_cap = 0,
      .light_r = 0.62f, .light_g = 0.74f, .light_b = 0.95f, .light_w = 1.f, .amb = 0.16f },
    { .id = "p05", .mode = PG_INTRO_MODE_QUEBEC, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1, .ozzy = 1, .shell = 1, .crowd = 1, .decor_cap = 40,
      .light_r = 1.00f, .light_g = 0.90f, .light_b = 0.74f, .light_w = 1.f, .amb = 0.66f },
    { .id = "p06", .mode = PG_INTRO_MODE_COASTS, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 2, .arenas = {23, 26}, .ozzy = 1, .shell = 1, .lighthouse = 1, .decor_cap = 12,
      .light_r = 0.92f, .light_g = 0.94f, .light_b = 0.90f, .light_w = 1.f, .amb = 0.52f },
    { .id = "p07", .mode = PG_INTRO_MODE_AMERICA, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 4, .arenas = {0, 5, 2, 4}, .ozzy = 1, .shell = 1, .crowd = 1,
      .night_city = PG_INTRO_CITY_URBAN, .decor_cap = 8,
      .light_r = 0.95f, .light_g = 0.88f, .light_b = 0.72f, .light_w = 1.f, .amb = 0.42f },
    { .id = "p08", .mode = PG_INTRO_MODE_MEXICO, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 5, .arenas = {8, 9, 10, 11, 12}, .ozzy = 1, .shell = 1, .decor_cap = 8,
      .light_r = 1.00f, .light_g = 0.86f, .light_b = 0.58f, .light_w = 1.f, .amb = 0.62f },
    { .id = "p09", .mode = PG_INTRO_MODE_RUSSIA, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 5, .arenas = {13, 14, 15, 16, 17}, .ozzy = 1, .shell = 1, .decor_cap = 8,
      .light_r = 0.96f, .light_g = 0.94f, .light_b = 0.88f, .light_w = 1.f, .amb = 0.60f },
    { .id = "p10", .mode = PG_INTRO_MODE_SOUTH, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 4, .arenas = {1, 3, 7, 6}, .ozzy = 1, .shell = 1, .decor_cap = 8,
      .light_r = 1.00f, .light_g = 0.82f, .light_b = 0.58f, .light_w = 1.f, .amb = 0.56f },
    { .id = "p11", .mode = PG_INTRO_MODE_CANADA, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .arena_n = 7, .arenas = {19, 20, 21, 22, 23, 24, 25}, .ozzy = 1, .shell = 1, .crowd = 1,
      .decor_cap = 8,
      .light_r = 0.94f, .light_g = 0.95f, .light_b = 0.90f, .light_w = 1.f, .amb = 0.54f },
    { .id = "p12", .mode = PG_INTRO_MODE_WYATT, .pinned_arena = 1,
      .lock_after = -1.f, .lock_arena = -1,
      .char_n = 1, .chars = {0}, .shell = 1, .decor_cap = 8,
      .light_r = 1.00f, .light_g = 0.72f, .light_b = 0.35f, .light_w = 1.f, .amb = 0.16f },
    { .id = "p13", .mode = PG_INTRO_MODE_QC4, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .char_n = 4, .chars = {22, 23, 24, 25},
      .ozzy = 1, .shell = 1, .crowd = 1, .decor_cap = 40,
      .light_r = 1.00f, .light_g = 0.90f, .light_b = 0.74f, .light_w = 1.f, .amb = 0.66f },
    { .id = "p14", .mode = PG_INTRO_MODE_ROSTER, .pinned_arena = -1,
      .roster_all = 1, .cycle_arenas = 27, .lock_after = 0.78f, .lock_arena = 18,
      .ozzy = 1, .shell = 1, .decor_cap = 16,
      .light_r = 1.00f, .light_g = 0.94f, .light_b = 0.84f, .light_w = 1.f, .amb = 0.58f },
    { .id = "p15", .mode = PG_INTRO_MODE_OZZY, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .ozzy = 1, .shell = 1, .decor_cap = 12,
      .light_r = 1.00f, .light_g = 0.90f, .light_b = 0.70f, .light_w = 1.f, .amb = 0.08f },
    { .id = "p16", .mode = PG_INTRO_MODE_RALLY, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .char_n = 2, .chars = {0, 22},
      .shell = 1, .trails = 1, .decor_cap = 8,
      .light_r = 0.95f, .light_g = 0.90f, .light_b = 0.80f, .light_w = 1.f, .amb = 0.18f },
    { .id = "p17", .mode = PG_INTRO_MODE_CROWD, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .crowd = 1, .ozzy = 1,
      .char_n = 5, .chars = {3, 23, 8, 16, 29},
      .shell = 1, .decor_cap = 8,
      .light_r = 0.95f, .light_g = 0.70f, .light_b = 0.55f, .light_w = 1.f, .amb = 0.20f },
    { .id = "p18", .mode = PG_INTRO_MODE_BALL, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .shell = 1, .trails = 1, .sparks = 1, .decor_cap = 8,
      .light_r = 0.80f, .light_g = 0.90f, .light_b = 1.00f, .light_w = 1.f, .amb = 0.12f },
    { .id = "p19", .mode = PG_INTRO_MODE_TITLE, .pinned_arena = 18,
      .lock_after = -1.f, .lock_arena = -1,
      .shell = 1, .wax = 1, .decor_cap = 64,
      .light_r = 1.00f, .light_g = 0.94f, .light_b = 0.82f, .light_w = 1.f, .amb = 0.28f },
    { .id = "p20", .mode = PG_INTRO_MODE_MENU, .pinned_arena = -1,
      .lock_after = -1.f, .lock_arena = -1,
      .shell = 1, .logo = 1, .menu_settle = 1,
      .night_city = PG_INTRO_CITY_MENU, .decor_cap = 28,
      .light_w = 0.f, .amb = 0.18f },
};

static const PgIntroScene *pg_intro_scene_at(int line) {
    if (line < 0 || line >= PG_INTRO_SHOTS) return NULL;
    return &kScenes[line];
}

static int pg_intro_globe_cover(const PgIntroScene *s, float unit) {
    return s && s->globe && unit > 0.18f && unit < 0.86f;
}

const char *pg_intro_scene_id(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s && s->id ? s->id : "";
}

int pg_intro_mode(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->mode : -1;
}
int pg_intro_night_city(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->night_city : PG_INTRO_CITY_OFF;
}
int pg_intro_flying_cars(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->flying_cars : 0;
}
int pg_intro_lighthouse(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->lighthouse : 0;
}
int pg_intro_globe(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->globe : 0;
}
int pg_intro_crowd(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->crowd : 0;
}
int pg_intro_ozzy(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->ozzy : 0;
}
int pg_intro_logo(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->logo : 0;
}
int pg_intro_menu_settle(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->menu_settle : 0;
}
int pg_intro_trails(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->trails : 0;
}
int pg_intro_sparks(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->sparks : 0;
}
int pg_intro_wax(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->wax : 0;
}
int pg_intro_nation_lights(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->nation_lights : 0;
}
int pg_intro_arena_markers(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->arena_markers : 0;
}
int pg_intro_decor_cap(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    return s ? s->decor_cap : 0;
}

int pg_intro_shell_on(int line, float unit) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    if (!s) return 1;
    if (pg_intro_globe_cover(s, unit)) return 0;
    return s->shell;
}

int pg_intro_section_enabled(int line, float unit, const char *id) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    int cover;
    if (!s || !id) return 1;
    cover = pg_intro_globe_cover(s, unit);
    if (strcmp(id, "05-ville") == 0)
        return !cover && s->night_city != PG_INTRO_CITY_OFF;
    if (strcmp(id, "06-phare") == 0)
        return !cover && s->lighthouse;
    if (strcmp(id, "03-foule") == 0)
        return !cover && s->crowd;
    if (strcmp(id, "02-arenes") == 0 || strcmp(id, "08-tables") == 0 || strcmp(id, "rink-lnh") == 0)
        return !cover && s->shell;
    if (strcmp(id, "A5-ciel-espace") == 0)
        return !cover;
    return 1;
}

int pg_intro_arena_at(int line, float unit, int fallback) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    float t;
    if (!s) return fallback;
    if (unit < 0.f) unit = 0.f;
    if (unit > 1.f) unit = 1.f;
    if (s->lock_after >= 0.f && unit >= s->lock_after) return s->lock_arena;
    if (s->pinned_arena >= 0) return s->pinned_arena;
    if (s->cycle_arenas > 0) {
        float span = s->lock_after > 0.f ? s->lock_after : 1.f;
        t = unit / span;
        if (t < 0.f) t = 0.f;
        if (t > 0.999f) t = 0.999f;
        return (int)(t * (float)s->cycle_arenas);
    }
    if (s->arena_n <= 0) return fallback;
    if (s->arena_n == 1) return s->arenas[0];
    t = unit > 0.999f ? 0.999f : unit;
    return s->arenas[(int)(t * (float)s->arena_n)];
}

int pg_intro_satellite_count(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    if (!s || !s->satellites) return 0;
    return s->arena_n;
}

int pg_intro_satellite(int line, int index) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    if (!s || !s->satellites || index < 0 || index >= s->arena_n) return -1;
    return s->arenas[index];
}

static int pg_intro_copy_ids(int *out, int cap, const int *ids, int n) {
    int i, w;
    if (!out || !ids || cap <= 0 || n <= 0) return 0;
    w = n < cap ? n : cap;
    for (i = 0; i < w; i++) out[i] = ids[i];
    return w;
}

static int pg_intro_range_ids(int *out, int cap, int first, int count) {
    int i, w;
    if (!out || cap <= 0 || count <= 0) return 0;
    w = count < cap ? count : cap;
    for (i = 0; i < w; i++) out[i] = first + i;
    return w;
}

int pg_intro_cast(int line, float unit, int *out, int cap) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    static const int qc[] = {22, 23, 24, 25};
    static const int coasts[] = {18, 19, 20, 21, 26, 27, 28, 29};
    int i, n;
    (void)unit;
    if (!s || !out || cap <= 0) return 0;
    switch (s->mode) {
    case PG_INTRO_MODE_GYM:
    case PG_INTRO_MODE_QUEBEC:
        return pg_intro_copy_ids(out, cap, qc, 4);
    case PG_INTRO_MODE_COASTS:
        return pg_intro_copy_ids(out, cap, coasts, 8);
    case PG_INTRO_MODE_AMERICA:
    case PG_INTRO_MODE_SOUTH:
        return pg_intro_range_ids(out, cap, 0, 8);
    case PG_INTRO_MODE_MEXICO:
        return pg_intro_range_ids(out, cap, 8, 5);
    case PG_INTRO_MODE_RUSSIA:
        return pg_intro_range_ids(out, cap, 13, 5);
    case PG_INTRO_MODE_CANADA:
        return pg_intro_range_ids(out, cap, 18, 12);
    case PG_INTRO_MODE_QC4:
    case PG_INTRO_MODE_ROSTER:
        /* Les trente, en même temps : demi-cercle, pas un seul figurant. */
        n = 30 < cap ? 30 : cap;
        for (i = 0; i < n; i++) out[i] = i;
        return n;
    default:
        n = s->char_n;
        if (n > cap) n = cap;
        for (i = 0; i < n; i++) out[i] = s->chars[i];
        return n;
    }
}

int pg_intro_racket_model(int index) {
    const PgCharInfo *c = pg_char_get(index);
    if (!c) return 1;
    /* Stylo pour les gauchers. Les autres : shakehand, bois et picots. */
    return c->left_handed ? 0 : 1;
}

int pg_intro_ozzy_racket(void) { return 1; }

static void pg_intro_set3(float *d, float x, float y, float z) {
    if (!d) return;
    d[0] = x;
    d[1] = y;
    d[2] = z;
}

void pg_intro_camera_delta(int line, float unit, float eye[3], float target[3], float *fov) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    float u, rise, raw, beat, a, w, k, sng;
    pg_intro_set3(eye, 0, 0, 0);
    pg_intro_set3(target, 0, 0, 0);
    if (fov) *fov = 0.f;
    if (!s || !eye || !target) return;
    if (unit < 0.f) unit = 0.f;
    if (unit > 1.f) unit = 1.f;
    u = pg_intro_smooth(unit);
    switch (s->mode) {
    case PG_INTRO_MODE_LOGO:
    case PG_INTRO_MODE_GLOBE:
    case PG_INTRO_MODE_MENU:
        return;
    case PG_INTRO_MODE_GYM:
        pg_intro_set3(eye, -2.2f, -3.2f, 1.2f);
        pg_intro_set3(target, 0.f, -0.35f, 0.f);
        if (fov) *fov = -6.f;
        return;
    case PG_INTRO_MODE_CRANE:
        rise = sinf(u * PG_INTRO_PI);
        pg_intro_set3(eye, 0.f, 16.f * rise, 8.f * rise);
        pg_intro_set3(target, 0.f, 1.6f * rise, 0.f);
        if (fov) *fov = 12.f * rise;
        return;
    case PG_INTRO_MODE_QUEBEC:
        pg_intro_set3(eye, (u - 0.5f) * 8.f, -1.1f, -2.f);
        pg_intro_set3(target, (u - 0.5f) * 2.f, 0.f, 0.f);
        if (fov) *fov = -4.f;
        return;
    case PG_INTRO_MODE_COASTS:
        pg_intro_set3(eye, (u - 0.5f) * 10.f, 0.4f, -1.f);
        if (fov) *fov = 2.f;
        return;
    case PG_INTRO_MODE_AMERICA:
        pg_intro_set3(eye, 1.6f, -1.6f, -4.5f);
        pg_intro_set3(target, 0.f, 0.3f, 0.f);
        if (fov) *fov = 6.f;
        return;
    case PG_INTRO_MODE_MEXICO:
        pg_intro_set3(eye, 0.f, 3.2f, 4.5f);
        pg_intro_set3(target, 0.f, 0.4f, 0.f);
        if (fov) *fov = 8.f;
        return;
    case PG_INTRO_MODE_RUSSIA:
        raw = pg_intro_smooth((unit - 0.55f) / 0.45f);
        pg_intro_set3(eye, raw * 2.2f, 2.f - raw * 3.f, -raw * 3.f);
        if (fov) *fov = -2.f + raw * 6.f;
        return;
    case PG_INTRO_MODE_SOUTH:
        beat = floorf(unit * 4.f) / 4.f;
        pg_intro_set3(eye, (beat - 0.5f) * 4.f, 0.6f, 0.f);
        return;
    case PG_INTRO_MODE_CANADA:
        pg_intro_set3(eye, (u - 0.5f) * 6.f, 1.1f, 2.f);
        if (fov) *fov = 4.f;
        return;
    case PG_INTRO_MODE_WYATT:
        pg_intro_set3(eye, -1.1f, -4.0f, -6.5f);
        pg_intro_set3(target, 0.f, 0.85f, 0.f);
        if (fov) *fov = -8.f - 4.f * u;
        return;
    case PG_INTRO_MODE_QC4:
        a = u * 1.2f;
        pg_intro_set3(eye, sinf(a) * 6.f, -0.8f, cosf(a) * 3.f);
        pg_intro_set3(target, 0.f, 0.55f, 0.f);
        if (fov) *fov = -2.f;
        return;
    case PG_INTRO_MODE_ROSTER:
        if (unit > 0.78f) {
            k = (unit - 0.78f) / 0.22f;
            pg_intro_set3(eye, 0.f, -2.4f * k, -11.f * k);
            pg_intro_set3(target, 0.f, 0.15f * k, 0.f);
            if (fov) *fov = -10.f * k;
            return;
        }
        /* Assez près pour lire les trente, assez large pour le demi-cercle et Ozzy devant. */
        pg_intro_set3(eye, sinf(unit * 2.2f) * 3.2f, -6.8f, -12.f);
        pg_intro_set3(target, 0.f, 1.2f, 1.2f);
        if (fov) *fov = -3.f;
        return;
    case PG_INTRO_MODE_OZZY:
        k = pg_intro_smooth(unit / 0.25f);
        pg_intro_set3(eye, 2.4f * k, -1.4f * k, -3.2f * k);
        pg_intro_set3(target, 1.1f * k, 0.35f * k, 0.f);
        if (fov) *fov = -4.f * k;
        return;
    case PG_INTRO_MODE_RALLY:
        sng = sinf(u * PG_INTRO_PI * 3.f);
        pg_intro_set3(eye, 0.f, -0.6f, sng * 12.f);
        pg_intro_set3(target, 0.f, 0.15f, sng * 3.5f);
        if (fov) *fov = 4.f;
        return;
    case PG_INTRO_MODE_CROWD:
        sng = sinf(u * PG_INTRO_PI * 4.f);
        pg_intro_set3(eye, sng * 6.f, 1.4f, -2.f);
        pg_intro_set3(target, 0.f, 1.1f, 0.f);
        if (fov) *fov = 2.f;
        return;
    case PG_INTRO_MODE_BALL:
        pg_intro_set3(eye, 0.f, -2.0f, -5.5f);
        pg_intro_set3(target, 0.f, 0.35f, 0.f);
        if (fov) *fov = 8.f;
        return;
    case PG_INTRO_MODE_TITLE:
        w = 1.f - u;
        a = unit * 0.8f;
        pg_intro_set3(eye, sinf(a) * 4.f * w, 1.4f * w, 0.f);
        if (fov) *fov = 6.f * w;
        return;
    default:
        return;
    }
}

int pg_intro_script_ball(int line, float unit, float out[3]) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    float u, tt;
    if (!s || !out) return 0;
    if (unit < 0.f) unit = 0.f;
    if (unit > 1.f) unit = 1.f;
    switch (s->mode) {
    case PG_INTRO_MODE_RALLY:
        tt = unit * 8.f;
        pg_intro_set3(out, sinf(tt * 2.2f) * 2.2f,
                      1.05f + fabsf(sinf(tt * PG_INTRO_PI)) * 0.85f,
                      sinf(tt * PG_INTRO_PI) * 8.f);
        return 1;
    case PG_INTRO_MODE_BALL:
        tt = unit * 14.f;
        pg_intro_set3(out, sinf(tt * 3.f) * 3.f,
                      1.1f + fabsf(sinf(tt * PG_INTRO_PI * 2.f)) * 0.4f,
                      sinf(tt * PG_INTRO_PI) * 8.5f);
        return 1;
    case PG_INTRO_MODE_OZZY:
        u = (unit - 0.35f) / 0.5f;
        if (u < 0.f) u = 0.f;
        if (u > 1.f) u = 1.f;
        pg_intro_set3(out, 2.2f - u * 0.4f, 1.3f + sinf(u * PG_INTRO_PI) * 1.55f, 0.15f);
        return 1;
    case PG_INTRO_MODE_MENU:
        if (unit >= 0.72f) return 0;
        u = unit / 0.72f;
        pg_intro_set3(out, -1.2f + u * 2.4f, 0.45f + sinf(u * PG_INTRO_PI) * 0.35f, 1.1f);
        return 1;
    default:
        return 0;
    }
}

int pg_intro_toss(int line, float unit, float *u) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    float t;
    if (!s || s->mode != PG_INTRO_MODE_OZZY || !u) return 0;
    if (unit < 0.f) unit = 0.f;
    if (unit > 1.f) unit = 1.f;
    t = (unit - 0.28f) / 0.45f;
    if (t < 0.f) t = 0.f;
    if (t > 1.f) t = 1.f;
    *u = t;
    return unit > 0.28f && unit < 0.80f;
}

float pg_intro_light_weight(int line, float unit) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    if (!s) return 0.f;
    if (unit < 0.f) unit = 0.f;
    if (unit > 1.f) unit = 1.f;
    if (s->menu_settle || s->logo) return 0.f;
    if (s->mode == PG_INTRO_MODE_TITLE) return 1.f - pg_intro_smooth(unit);
    return s->light_w;
}

static void pg_intro_grade_set(int mode, float bg_top[3], float bg_bottom[3],
                               float accent[3], float accent2[3], float fog[3], float light[3],
                               float *fog_density, float *ambient) {
    switch (mode) {
    case PG_INTRO_MODE_GYM:
    case PG_INTRO_MODE_QUEBEC:
    case PG_INTRO_MODE_QC4:
        /* Gymnase : ~4200 K, clé haute. Érable doré, bancs rouges. Pas de magenta. */
        pg_intro_set3(bg_top, 0.98f, 0.93f, 0.80f);
        pg_intro_set3(bg_bottom, 0.78f, 0.55f, 0.30f);
        pg_intro_set3(accent, 0.98f, 0.74f, 0.34f);
        pg_intro_set3(accent2, 0.82f, 0.12f, 0.11f);
        pg_intro_set3(fog, 0.90f, 0.78f, 0.58f);
        pg_intro_set3(light, 1.00f, 0.90f, 0.74f);
        if (fog_density) *fog_density = 0.006f;
        if (ambient) *ambient = 0.66f;
        return;
    case PG_INTRO_MODE_COASTS:
        pg_intro_set3(bg_top, 0.78f, 0.88f, 0.96f);
        pg_intro_set3(bg_bottom, 0.42f, 0.55f, 0.62f);
        pg_intro_set3(accent, 0.98f, 0.94f, 0.78f);
        pg_intro_set3(accent2, 0.18f, 0.48f, 0.72f);
        pg_intro_set3(fog, 0.78f, 0.86f, 0.92f);
        pg_intro_set3(light, 0.92f, 0.94f, 0.90f);
        if (fog_density) *fog_density = 0.010f;
        if (ambient) *ambient = 0.52f;
        return;
    case PG_INTRO_MODE_AMERICA:
        pg_intro_set3(bg_top, 0.22f, 0.26f, 0.38f);
        pg_intro_set3(bg_bottom, 0.12f, 0.12f, 0.16f);
        pg_intro_set3(accent, 1.00f, 0.62f, 0.28f);
        pg_intro_set3(accent2, 0.25f, 0.82f, 1.00f);
        pg_intro_set3(fog, 0.28f, 0.30f, 0.38f);
        pg_intro_set3(light, 0.95f, 0.88f, 0.72f);
        if (fog_density) *fog_density = 0.012f;
        if (ambient) *ambient = 0.42f;
        return;
    case PG_INTRO_MODE_MEXICO:
        pg_intro_set3(bg_top, 0.98f, 0.82f, 0.52f);
        pg_intro_set3(bg_bottom, 0.72f, 0.42f, 0.24f);
        pg_intro_set3(accent, 0.95f, 0.62f, 0.22f);
        pg_intro_set3(accent2, 0.15f, 0.55f, 0.32f);
        pg_intro_set3(fog, 0.92f, 0.72f, 0.46f);
        pg_intro_set3(light, 1.00f, 0.86f, 0.58f);
        if (fog_density) *fog_density = 0.008f;
        if (ambient) *ambient = 0.62f;
        return;
    case PG_INTRO_MODE_RUSSIA:
        /* Intérieur clair : lustres chauds, air froid, gradins rouges lisibles. */
        pg_intro_set3(bg_top, 0.86f, 0.90f, 0.96f);
        pg_intro_set3(bg_bottom, 0.55f, 0.58f, 0.66f);
        pg_intro_set3(accent, 1.00f, 0.88f, 0.62f);
        pg_intro_set3(accent2, 0.78f, 0.16f, 0.18f);
        pg_intro_set3(fog, 0.78f, 0.84f, 0.92f);
        pg_intro_set3(light, 0.96f, 0.94f, 0.88f);
        if (fog_density) *fog_density = 0.008f;
        if (ambient) *ambient = 0.60f;
        return;
    case PG_INTRO_MODE_SOUTH:
        pg_intro_set3(bg_top, 0.98f, 0.72f, 0.42f);
        pg_intro_set3(bg_bottom, 0.62f, 0.38f, 0.22f);
        pg_intro_set3(accent, 0.95f, 0.55f, 0.22f);
        pg_intro_set3(accent2, 0.55f, 0.72f, 0.38f);
        pg_intro_set3(fog, 0.90f, 0.62f, 0.40f);
        pg_intro_set3(light, 1.00f, 0.82f, 0.58f);
        if (fog_density) *fog_density = 0.008f;
        if (ambient) *ambient = 0.56f;
        return;
    case PG_INTRO_MODE_CANADA:
        pg_intro_set3(bg_top, 0.88f, 0.92f, 0.96f);
        pg_intro_set3(bg_bottom, 0.48f, 0.54f, 0.58f);
        pg_intro_set3(accent, 0.95f, 0.92f, 0.78f);
        pg_intro_set3(accent2, 0.75f, 0.14f, 0.16f);
        pg_intro_set3(fog, 0.80f, 0.86f, 0.90f);
        pg_intro_set3(light, 0.94f, 0.95f, 0.90f);
        if (fog_density) *fog_density = 0.009f;
        if (ambient) *ambient = 0.54f;
        return;
    case PG_INTRO_MODE_ROSTER:
        pg_intro_set3(bg_top, 0.92f, 0.90f, 0.84f);
        pg_intro_set3(bg_bottom, 0.48f, 0.40f, 0.32f);
        pg_intro_set3(accent, 1.00f, 0.86f, 0.55f);
        pg_intro_set3(accent2, 0.30f, 0.72f, 0.95f);
        pg_intro_set3(fog, 0.82f, 0.78f, 0.70f);
        pg_intro_set3(light, 1.00f, 0.94f, 0.84f);
        if (fog_density) *fog_density = 0.008f;
        if (ambient) *ambient = 0.58f;
        return;
    default:
        pg_intro_set3(bg_top, 0, 0, 0);
        pg_intro_set3(bg_bottom, 0, 0, 0);
        pg_intro_set3(accent, 0, 0, 0);
        pg_intro_set3(accent2, 0, 0, 0);
        pg_intro_set3(fog, 0, 0, 0);
        pg_intro_set3(light, 0, 0, 0);
        if (fog_density) *fog_density = 0.f;
        if (ambient) *ambient = 0.f;
        return;
    }
}

int pg_intro_grade_on(int line) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    if (!s) return 0;
    switch (s->mode) {
    case PG_INTRO_MODE_GYM:
    case PG_INTRO_MODE_QUEBEC:
    case PG_INTRO_MODE_QC4:
    case PG_INTRO_MODE_COASTS:
    case PG_INTRO_MODE_AMERICA:
    case PG_INTRO_MODE_MEXICO:
    case PG_INTRO_MODE_RUSSIA:
    case PG_INTRO_MODE_SOUTH:
    case PG_INTRO_MODE_CANADA:
    case PG_INTRO_MODE_ROSTER:
        return 1;
    default:
        return 0;
    }
}

void pg_intro_grade_colors(int line, float bg_top[3], float bg_bottom[3],
                           float accent[3], float accent2[3], float fog[3], float light[3],
                           float *fog_density, float *ambient) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    int mode = s ? s->mode : -1;
    pg_intro_grade_set(mode, bg_top, bg_bottom, accent, accent2, fog, light, fog_density, ambient);
}

void pg_intro_light_tint(int line, float rgb[3], float *ambient) {
    const PgIntroScene *s = pg_intro_scene_at(line);
    float top[3], bot[3], ac[3], ac2[3], fog[3], light[3], dens, amb;
    if (pg_intro_grade_on(line)) {
        pg_intro_grade_colors(line, top, bot, ac, ac2, fog, light, &dens, &amb);
        if (rgb) pg_intro_set3(rgb, light[0], light[1], light[2]);
        if (ambient) *ambient = amb;
        return;
    }
    if (rgb) {
        if (!s) pg_intro_set3(rgb, 1.f, 1.f, 1.f);
        else pg_intro_set3(rgb, s->light_r, s->light_g, s->light_b);
    }
    if (ambient) *ambient = s ? s->amb : 0.18f;
}

void pg_intro_trail_rgb(int index, float rgb[3]) {
    if (!rgb) return;
    if (index < 0) index = 0;
    switch (index % 3) {
    case 0: pg_intro_set3(rgb, 0.15f, 0.90f, 1.00f); break; /* cyan */
    case 1: pg_intro_set3(rgb, 1.00f, 0.20f, 0.75f); break; /* magenta */
    default: pg_intro_set3(rgb, 1.00f, 0.82f, 0.25f); break; /* or */
    }
}
