/* Adversaire ordinateur (v2 : 4 niveaux, l'un ou l'autre côté).
 *
 * L'ordinateur pilote la raquette opposée au joueur (option « Votre raquette »).
 * Trois limites le rendent battable, réglées par niveau :
 *   - délai de réaction : la cible n'est recalculée que toutes les react_ms ;
 *   - vitesse plafonnée : vmax (raquettes humaines : 9.0 u/s) ;
 *   - erreur de visée : décalage aléatoire (pg_rng, déterministe) à chaque nouvel aller.
 * Difficile et Expert prédisent le point d'arrivée de la balle (rebonds sur les
 * murs, le sol et le plafond) ; Expert tient aussi compte de l'effet (spin).
 * Quand la balle s'éloigne, la raquette revient au centre.
 * Les touches produites sont celles du côté piloté (PG_KEY_P1_* ou PG_KEY_P2_*). */
#include "internal.h"

#include <math.h>

typedef struct PgAiLevel { int react_ms; float vmax; float err; int predict; } PgAiLevel;

static const PgAiLevel kLevels[PG_AI_COUNT] = {
    {200, 4.2f, 1.4f, 0}, /* Facile : réaction un peu lente, visée imparfaite, tient l'échange */
    {140, 5.5f, 1.2f, 0}, /* Normal (réglage de la démo) */
    {90, 7.2f, 0.70f, 1}, /* Difficile */
    {45, 9.0f, 0.30f, 2}, /* Expert */
};

static const float PG_AI_DEADZONE_X = 0.30f;
static const float PG_AI_DEADZONE_Y = 0.22f;
static const float PG_AI_REST_Y = 1.4f;

static const PgAiLevel *pg_ai_lvl(const PgGame *g) {
    int l = pg_opt_get(g, PG_OPT_AI);
    if (l < 0 || l >= PG_AI_COUNT) l = PG_AI_NORMAL;
    return &kLevels[l];
}

void pg_ai_params(int level, int *react_ms, float *vmax, float *err, int *predict) {
    if (level < 0 || level >= PG_AI_COUNT) level = PG_AI_NORMAL;
    if (react_ms) *react_ms = kLevels[level].react_ms;
    if (vmax) *vmax = kLevels[level].vmax;
    if (err) *err = kLevels[level].err;
    if (predict) *predict = kLevels[level].predict;
}

int pg_players(const PgGame *g) { return g ? g->players : 1; }

void pg_set_players(PgGame *g, int players) { (void)pg_opt_set(g, PG_OPT_PLAYERS, players); }

int pg_ai_side(const PgGame *g) {
    if (!g || g->players != 1) return -1;
    return pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT;
}

static float *pg_ai_paddle(PgGame *g) { return pg_ai_side(g) == PG_SIDE_LEFT ? g->paddle_l : g->paddle_r; }
static float *pg_ai_vel(PgGame *g) { return pg_ai_side(g) == PG_SIDE_LEFT ? g->paddle_vel_l : g->paddle_vel_r; }

void pg_ai_reset(PgGame *g) {
    float *p;
    if (!g) return;
    p = pg_ai_side(g) == PG_SIDE_LEFT ? g->paddle_l : g->paddle_r;
    g->ai_ms = 0;
    g->ai_toward = 0;
    g->ai_tx = p[0];
    g->ai_ty = p[1];
    g->ai_ex = 0.0f;
    g->ai_ey = 0.0f;
}

static float pg_ai_rand_pm1(PgGame *g) { return (float)(pg_rng(g) % 2001u) / 1000.0f - 1.0f; }

/* Repli d'une coordonnée dans [lo, hi] comme une suite de rebonds élastiques. */
static float pg_ai_fold(float x, float lo, float hi) {
    float L = hi - lo, m;
    if (!(L > 1e-4f)) return lo;
    m = fmodf(x - lo, 2.0f * L);
    if (m < 0.0f) m += 2.0f * L;
    return lo + (m < L ? m : 2.0f * L - m);
}

uint32_t pg_ai_keys(PgGame *g, int dt_ms) {
    const PgAiLevel *lv;
    uint32_t keys = 0;
    float dx, dy, *p;
    int side;
    if (!g || g->players != 1) return 0;
    side = pg_ai_side(g);
    lv = pg_ai_lvl(g);
    p = pg_ai_paddle(g);
    if (dt_ms < 0) dt_ms = 0;
    if (dt_ms > 5000) dt_ms = 5000;
    g->ai_ms += dt_ms;
    if (g->ai_ms >= lv->react_ms) {
        float vz = g->ball_vel[2];
        int toward = side == PG_SIDE_RIGHT ? vz > 0.5f : vz < -0.5f;
        g->ai_ms %= lv->react_ms;
        if (toward && !g->ai_toward) {
            g->ai_ex = pg_ai_rand_pm1(g) * lv->err;
            g->ai_ey = pg_ai_rand_pm1(g) * lv->err * 0.75f;
        }
        g->ai_toward = toward;
        if (toward && isfinite(g->ball[0]) && isfinite(g->ball[1]) && isfinite(vz)) {
            float tx = g->ball[0], ty = g->ball[1];
            if (lv->predict && fabsf(vz) > 0.5f) {
                float t = (p[2] - g->ball[2]) / vz;
                float r = g->ball_radius;
                if (t < 0.0f) t = 0.0f;
                if (t > 4.0f) t = 4.0f;
                tx = g->ball[0] + g->ball_vel[0] * t;
                {
                    float py = g->ball[1], vy = g->ball_vel[1], left = t;
                    while (left > 0.0f) {
                        float step = left < 0.016f ? left : 0.016f;
                        int pingpong = pg_ball_pingpong(g);
                        float restitution = pingpong ? PG_BALL_RESTITUTION : 1.0f;
                        if (pingpong) {
                            vy -= PG_BALL_GRAVITY * step;
                            vy += -PG_BALL_MAGNUS * g->ball_spin[1] * g->ball_vel[2] * step;
                        }
                        py += vy * step;
                        if (py < r) { py = r; if (vy < 0.0f) vy = -vy * restitution; }
                        else if (py > g->court_ht - r) { py = g->court_ht - r; if (vy > 0.0f) vy = -vy * restitution; }
                        left -= step;
                    }
                    ty = py;
                }
                if (lv->predict >= 2 && pg_ball_pingpong(g)) {
                    tx += 0.5f * g->ball_spin[0] * t * t;
                    ty += 0.5f * g->ball_spin[1] * t * t;
                }
                tx = pg_ai_fold(tx, -g->court_wid * 0.5f + r, g->court_wid * 0.5f - r);
                ty = pg_ai_fold(ty, r, g->court_ht - r);
            }
            g->ai_tx = tx + g->ai_ex;
            g->ai_ty = ty + g->ai_ey;
        } else {
            g->ai_tx = 0.0f;
            g->ai_ty = PG_AI_REST_Y;
        }
    }
    dx = g->ai_tx - p[0];
    dy = g->ai_ty - p[1];
    if (side == PG_SIDE_RIGHT) {
        if (dx > PG_AI_DEADZONE_X) keys |= PG_KEY_P2_RIGHT;
        else if (dx < -PG_AI_DEADZONE_X) keys |= PG_KEY_P2_LEFT;
        if (dy > PG_AI_DEADZONE_Y) keys |= PG_KEY_P2_UP;
        else if (dy < -PG_AI_DEADZONE_Y) keys |= PG_KEY_P2_DOWN;
    } else {
        if (dx > PG_AI_DEADZONE_X) keys |= PG_KEY_P1_RIGHT;
        else if (dx < -PG_AI_DEADZONE_X) keys |= PG_KEY_P1_LEFT;
        if (dy > PG_AI_DEADZONE_Y) keys |= PG_KEY_P1_UP;
        else if (dy < -PG_AI_DEADZONE_Y) keys |= PG_KEY_P1_DOWN;
    }
    return keys;
}

void pg_ai_limit(PgGame *g) {
    int i;
    float *v, vmax;
    if (!g || g->players != 1) return;
    v = pg_ai_vel(g);
    vmax = pg_ai_lvl(g)->vmax;
    for (i = 0; i < 2; i++) {
        if (v[i] > vmax) v[i] = vmax;
        if (v[i] < -vmax) v[i] = -vmax;
    }
}
