/* Module réservé : Madame Proprette Kosinski — intro narrative multi-actes au lancement. */
#include "internal.h"

#include <math.h>

#define PG_INTRO_SKIP_GRACE_MS   1600
#define PG_INTRO_SKIP_CONFIRM_MS 3500
#define PG_INTRO_PI              3.14159265358979323846f

static const int kActMs[PG_INTRO_ACT_COUNT] = {
    5200, /* Acte 0 : Studio Krackhead Productions (monument cire concassée) */
    6000, /* Acte 1 : An 2682 — La Cité cybernétique */
    6000, /* Acte 2 : Les 27 salles — Le Grand Service */
    6000, /* Acte 3 : La Ligue — 30 prodiges & Ozzy */
    5000, /* Acte 4 : Cinq mondes en résonance */
    4800  /* Acte 5 : Pong 3D — ouverture sur le menu */
};

static const float kActBpm[PG_INTRO_ACT_COUNT] = {
    84.0f, 108.0f, 118.0f, 126.0f, 134.0f, 112.0f
};

static const char *kActTitles[PG_INTRO_ACT_COUNT] = {
    "Krackhead Productions",
    "An 2682 — La Cité cybernétique",
    "Les 27 Salles — Le Grand Service",
    "La Ligue — 30 Prodiges & Ozzy",
    "Cinq Mondes en Résonance",
    "Pong 3D"
};

static const char *kActSubA[PG_INTRO_ACT_COUNT] = {
    "Sculpté dans la cire brute et la lumière rasante",
    "En l'an 2682, la Terre n'est qu'un quai dans un réseau de portails.",
    "Vingt-sept salles arrachées à la Terre par saut quantique — de Manhattan à Québec, du Yucatán à l'Oural.",
    "Trente maîtres mondiaux s'affrontent à grands coups d'effet lifté et de smashs fulgurants.",
    "Néon, Espace, Plage tropicale, Rétro arcade, Disco : chaque monde impose sa cadence.",
    "Une table. Un filet. Une balle. Deux mondes face à face."
};

static const char *kActSubB[PG_INTRO_ACT_COUNT] = {
    "Une odyssée multiverselle de ping-pong en trois dimensions",
    "Au centre s'élève la Cité cybernétique : capitale du ping-pong cosmique.",
    "Chacune garde ses murs, son public et son âme, suspendus devant l'abîme.",
    "Vous démarrez 31e à 1500 Elo. Sous l'œil de l'arbitre Ozzy, seul l'échange fait la loi.",
    "Cinq univers, vingt-sept arènes, un seul objectif : gravir le classement mondial.",
    "Bienvenue dans l'arène."
};

const char *pg_intro_company(void) { return "Krackhead Productions"; }
const char *pg_intro_title(void) { return "Pong 3D"; }
int pg_intro_act_count(void) { return PG_INTRO_ACT_COUNT; }

int pg_intro_duration_ms(void) {
    int i, sum = 0;
    for (i = 0; i < PG_INTRO_ACT_COUNT; i++) sum += kActMs[i];
    return sum;
}

static float pg_intro_clampf(float t, float lo, float hi) {
    if (t < lo) return lo;
    if (t > hi) return hi;
    return t;
}

static float pg_intro_smooth(float t) {
    t = pg_intro_clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static float pg_intro_smoother(float t) {
    t = pg_intro_clampf(t, 0.0f, 1.0f);
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

int pg_intro_elapsed_ms(const PgGame *g) {
    int i, ms = 0, cap = pg_intro_duration_ms();
    if (!g || g->phase != PG_PHASE_INTRO) return cap;
    for (i = 0; i < g->intro_line && i < PG_INTRO_ACT_COUNT; i++) ms += kActMs[i];
    ms += g->intro_ms;
    if (ms < 0) return 0;
    if (ms > cap) return cap;
    return ms;
}

float pg_intro_progress(const PgGame *g) {
    int cap = pg_intro_duration_ms();
    if (!g || g->phase != PG_PHASE_INTRO || cap <= 0) return 1.0f;
    return (float)pg_intro_elapsed_ms(g) / (float)cap;
}

int pg_intro_act(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO) return PG_INTRO_ACT_COUNT - 1;
    if (g->intro_line < 0) return 0;
    if (g->intro_line >= PG_INTRO_ACT_COUNT) return PG_INTRO_ACT_COUNT - 1;
    return g->intro_line;
}

float pg_intro_act_progress(const PgGame *g) {
    int act, dur;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    act = pg_intro_act(g);
    dur = kActMs[act];
    if (dur <= 0) return 1.0f;
    return pg_intro_clampf((float)g->intro_ms / (float)dur, 0.0f, 1.0f);
}

static void pg_intro_finish(PgGame *g) {
    g->intro_done = 1;
    g->intro_line = PG_INTRO_ACT_COUNT - 1;
    g->intro_ms = kActMs[PG_INTRO_ACT_COUNT - 1];
    g->intro_skip_ms = 0;
    g->phase = PG_PHASE_TITLE;
}

void pg_intro_start(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_INTRO;
    g->intro_line = 0;
    g->intro_ms = 0;
    g->intro_done = 0;
    g->intro_skip_ms = 0;
    g->intro_cue_act = -1;
}

void pg_intro_tick(PgGame *g, int dt_ms) {
    if (!g || g->intro_done) return;
    if (g->phase != PG_PHASE_INTRO) return;
    if (dt_ms < 0) dt_ms = 0;
    if (dt_ms > 5000) dt_ms = 5000;
    if (g->intro_skip_ms > 0) {
        g->intro_skip_ms -= dt_ms;
        if (g->intro_skip_ms < 0) g->intro_skip_ms = 0;
    }
    g->intro_ms += dt_ms;
    while (g->intro_line < PG_INTRO_ACT_COUNT && g->intro_ms >= kActMs[g->intro_line]) {
        g->intro_ms -= kActMs[g->intro_line];
        g->intro_line++;
        if (g->intro_line >= PG_INTRO_ACT_COUNT) {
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

int pg_intro_can_skip(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done) return 0;
    return pg_intro_elapsed_ms(g) >= PG_INTRO_SKIP_GRACE_MS;
}

int pg_intro_skip_armed(const PgGame *g) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done) return 0;
    return g->intro_skip_ms > 0 ? 1 : 0;
}

int pg_intro_handle_key(PgGame *g, uint32_t edges) {
    if (!g || g->phase != PG_PHASE_INTRO || g->intro_done || edges == 0) return 0;
    if (!pg_intro_can_skip(g)) return 0;
    if (g->intro_skip_ms > 0) {
        (void)pg_intro_skip(g);
        return 1;
    }
    g->intro_skip_ms = PG_INTRO_SKIP_CONFIRM_MS;
    return 0;
}

int pg_intro_line(const PgGame *g) { return g ? g->intro_line : 0; }

float pg_intro_zoom(const PgGame *g) {
    float t, s, dock;
    if (!g || g->phase != PG_PHASE_INTRO) return 1.0f;
    t = pg_intro_progress(g);
    /* Acte 0 (0..0.158) : cadrage stable sur le monument de cire.
     * Actes 1..4 (0.158..0.855) : travelling large sur la Cité et les salles.
     * Acte 5 (0.855..1.0) : arrivée lissée sur la caméra du menu (zoom = 1) avant t = 0.96. */
    if (t < 0.1575f) {
        s = pg_intro_smooth(t / 0.1575f);
        return 0.42f + 0.06f * s;
    }
    if (t < 0.8545f) {
        float u = (t - 0.1575f) / (0.8545f - 0.1575f);
        return 0.48f - 0.22f * sinf(PG_INTRO_PI * u) + 0.16f * pg_intro_smooth(u);
    }
    dock = pg_intro_smoother((t - 0.8545f) / (0.96f - 0.8545f));
    return 0.64f + 0.36f * dock;
}

float pg_intro_spin(const PgGame *g) {
    float t, s;
    if (!g || g->phase != PG_PHASE_INTRO) return 0.0f;
    t = pg_intro_clampf(pg_intro_progress(g), 0.0f, 1.0f);
    /* Dérivée nulle en t = 0 et arrivée douce sur 0 avant la fin (t = 0.96).
     * Amplitude toujours <= 1.25 (< 1.5). */
    if (t < 0.1575f) {
        s = sinf(PG_INTRO_PI * (t / 0.1575f));
        return 0.24f * s * s;
    }
    if (t < 0.96f) {
        float u = (t - 0.1575f) / (0.96f - 0.1575f);
        float env = sinf(PG_INTRO_PI * u);
        return 1.18f * env * env * cosf(PG_INTRO_PI * 1.15f * u);
    }
    return 0.0f;
}

const char *pg_intro_act_title(int act) {
    if (act < 0 || act >= PG_INTRO_ACT_COUNT) return "";
    return kActTitles[act];
}

const char *pg_intro_text(const PgGame *g) {
    int act;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    act = pg_intro_act(g);
    if (act == PG_INTRO_ACT_STUDIO) return pg_intro_company();
    if (act == PG_INTRO_ACT_TITLE) return pg_intro_title();
    return kActTitles[act];
}

const char *pg_intro_subtitle(const PgGame *g) {
    int act;
    float p;
    if (!g || g->phase != PG_PHASE_INTRO) return "";
    act = pg_intro_act(g);
    p = pg_intro_act_progress(g);
    return (p < 0.50f) ? kActSubA[act] : kActSubB[act];
}

float pg_intro_bpm(const PgGame *g) {
    int act = pg_intro_act(g);
    return kActBpm[act];
}
