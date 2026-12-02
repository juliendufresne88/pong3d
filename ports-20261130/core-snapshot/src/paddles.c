/* Module réservé : Mousse de nombril — les deux raquettes.
 *
 * Déplacement déterministe, bornes du volume de jeu, sans dépassement.
 * L'interface publique de pong3d.h est inchangée. Les vitesses vivent dans
 * PgGame : paddle_vel_l[2], paddle_vel_r[2] (ajout Master-Bait, internal.h).
 *
 * Sensation (unités du terrain / seconde) :
 *   VMAX     = 9.0    vitesse de croisière dès qu'une direction est tenue
 *   Coast    = pg_paddle_coast_tau()  (~30 ms) : à la relâche, décroissance
 *             exponentielle ; typiquement < 5 % de la vitesse en ~0,1 s,
 *             puis arrêt net sous un petit seuil. Même constante pour le
 *             clavier, la souris et la manette. Pas de longue inertie.
 *   Souris   : la pose suit le pointeur (1:1, bornée) ; à l'arrêt du
 *             pointeur, le même frein s'applique. La vitesse (effet) est
 *             mesurée d'une image à l'autre.
 *
 * Bornes : la raquette reste entièrement dans le volume
 *   x in [-(wid/2 - w/2), +(wid/2 - w/2)]
 *   y in [h/2, ht - h/2]   (sol y = 0 ; l'ancien ymin fixe 0.4 laissait
 *                           dépasser le sol de ~0.3)
 *   z figé à la pose de reset (bouts du terrain)
 * dt_ms <= 0 : no-op. dt_ms > 5000 : même plafond que pg_game_tick.
 * Gros dt découpé en sous-pas de 16 ms.
 */
#include "internal.h"

#include <math.h>
#include <stddef.h>

enum {
    PG_PADDLE_DT_CAP_MS = 5000,
    PG_PADDLE_SUBSTEP_MS = 16
};

static const float PG_PADDLE_VMAX = 9.0f;
static const float PG_PADDLE_COAST_EPS = 0.08f; /* u/s : en dessous, arrêt net */
/* Écart d'origine entre le centre de la raquette et le bout du terrain. */
static const float PG_PADDLE_END_GAP = 0.6f;
static const float PG_PADDLE_REST_Y = 1.4f;

static float pg_clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static int pg_axis_dir(uint32_t keys, uint32_t neg, uint32_t posk) {
    int d = 0;
    if (keys & neg) d -= 1;
    if (keys & posk) d += 1;
    return d;
}

static void pg_paddle_bounds(const PgGame *g,
                             float *xmin, float *xmax,
                             float *ymin, float *ymax) {
    float half_w = g->paddle_size[0] * 0.5f;
    float half_h = g->paddle_size[1] * 0.5f;
    float xspan = g->court_wid * 0.5f - half_w;
    if (xspan < 0.0f) xspan = 0.0f;
    *xmin = -xspan;
    *xmax = xspan;
    float lo = half_h;
    float hi = g->court_ht - half_h;
    if (lo > hi) {
        lo = hi = g->court_ht * 0.5f;
    }
    *ymin = lo;
    *ymax = hi;
}

/* Intégration d'un axe : accélération ou friction, puis clamp de position.
 * Au contact d'une borne, la composante de vitesse qui pousse vers l'extérieur
 * est annulée (pas d'accumulation contre le mur). */
static void pg_axis_coast(float *vel, float dt) {
    float tau = pg_paddle_coast_tau();
    float v = *vel;
    if (tau < 1e-4f) tau = 1e-4f;
    if (dt < 0.0f) dt = 0.0f;
    v *= expf(-dt / tau);
    if (fabsf(v) < PG_PADDLE_COAST_EPS) v = 0.0f;
    *vel = v;
}

/* Intégration d'un axe : à l'appui, vitesse de croisière tout de suite ;
 * à la relâche, frein exponentiel (pg_paddle_coast_tau). Puis clamp. */
static void pg_axis_step(float *pos, float *vel, int input, float dt, float lo, float hi) {
    float v = *vel;
    float p;
    if (input != 0) {
        v = (float)input * PG_PADDLE_VMAX;
    } else {
        pg_axis_coast(&v, dt);
    }
    v = pg_clampf(v, -PG_PADDLE_VMAX, PG_PADDLE_VMAX);
    p = *pos + v * dt;
    if (p <= lo) {
        p = lo;
        if (v < 0.0f) v = 0.0f;
    } else if (p >= hi) {
        p = hi;
        if (v > 0.0f) v = 0.0f;
    }
    *pos = p;
    *vel = v;
}

void pg_paddles_init(PgGame *g) {
    if (!g) return;
    g->paddle_size[0] = PG_PADDLE_W;
    g->paddle_size[1] = PG_PADDLE_H;
    g->paddle_size[2] = PG_PADDLE_T;
    pg_paddles_reset(g);
}

void pg_paddles_reset(PgGame *g) {
    float z, xmin, xmax, ymin, ymax;
    if (!g) return;
    z = g->court_len * 0.5f - PG_PADDLE_END_GAP;
    g->paddle_l[0] = 0.0f;
    g->paddle_l[1] = PG_PADDLE_REST_Y;
    g->paddle_l[2] = -z;
    g->paddle_r[0] = 0.0f;
    g->paddle_r[1] = PG_PADDLE_REST_Y;
    g->paddle_r[2] = z;
    pg_paddle_bounds(g, &xmin, &xmax, &ymin, &ymax);
    g->paddle_l[0] = pg_clampf(g->paddle_l[0], xmin, xmax);
    g->paddle_l[1] = pg_clampf(g->paddle_l[1], ymin, ymax);
    g->paddle_r[0] = pg_clampf(g->paddle_r[0], xmin, xmax);
    g->paddle_r[1] = pg_clampf(g->paddle_r[1], ymin, ymax);
    g->paddle_vel_l[0] = 0.0f;
    g->paddle_vel_l[1] = 0.0f;
    g->paddle_vel_r[0] = 0.0f;
    g->paddle_vel_r[1] = 0.0f;
}

void pg_paddles_tick(PgGame *g, uint32_t keys, int dt_ms) {
    float xmin, xmax, ymin, ymax;
    int remain;
    int dir_lx, dir_ly, dir_rx, dir_ry;
    if (!g || dt_ms <= 0) return;
    if (dt_ms > PG_PADDLE_DT_CAP_MS) dt_ms = PG_PADDLE_DT_CAP_MS;
    pg_paddle_bounds(g, &xmin, &xmax, &ymin, &ymax);
    /* Si une pose a été forcée hors bornes, on rentre sans à-coup. */
    g->paddle_l[0] = pg_clampf(g->paddle_l[0], xmin, xmax);
    g->paddle_l[1] = pg_clampf(g->paddle_l[1], ymin, ymax);
    g->paddle_r[0] = pg_clampf(g->paddle_r[0], xmin, xmax);
    g->paddle_r[1] = pg_clampf(g->paddle_r[1], ymin, ymax);
    dir_lx = pg_axis_dir(keys, PG_KEY_P1_LEFT, PG_KEY_P1_RIGHT);
    dir_ly = pg_axis_dir(keys, PG_KEY_P1_DOWN, PG_KEY_P1_UP);
    dir_rx = pg_axis_dir(keys, PG_KEY_P2_LEFT, PG_KEY_P2_RIGHT);
    dir_ry = pg_axis_dir(keys, PG_KEY_P2_DOWN, PG_KEY_P2_UP);
    remain = dt_ms;
    while (remain > 0) {
        int step = remain;
        float dt;
        if (step > PG_PADDLE_SUBSTEP_MS) step = PG_PADDLE_SUBSTEP_MS;
        dt = (float)step / 1000.0f;
        pg_axis_step(&g->paddle_l[0], &g->paddle_vel_l[0], dir_lx, dt, xmin, xmax);
        pg_axis_step(&g->paddle_l[1], &g->paddle_vel_l[1], dir_ly, dt, ymin, ymax);
        pg_axis_step(&g->paddle_r[0], &g->paddle_vel_r[0], dir_rx, dt, xmin, xmax);
        pg_axis_step(&g->paddle_r[1], &g->paddle_vel_r[1], dir_ry, dt, ymin, ymax);
        remain -= step;
    }
}


/* Suit le pointeur en 1:1 (posé bornée). Si le pointeur est déjà atteint,
 * on applique le même frein que le clavier / la manette. La vitesse est
 * le déplacement réel de l'image, pour l'effet (spin). */
void pg_paddles_follow(PgGame *g, int side, float x, float y, int dt_ms) {
    float xmin, xmax, ymin, ymax, dt, *p, *v, ox, oy;
    if (!g || dt_ms <= 0) return;
    if (dt_ms > PG_PADDLE_DT_CAP_MS) dt_ms = PG_PADDLE_DT_CAP_MS;
    dt = (float)dt_ms / 1000.0f;
    if (dt < 1e-4f) dt = 1e-4f;
    pg_paddle_bounds(g, &xmin, &xmax, &ymin, &ymax);
    x = pg_clampf(x, xmin, xmax);
    y = pg_clampf(y, ymin, ymax);
    p = side == PG_SIDE_RIGHT ? g->paddle_r : g->paddle_l;
    v = side == PG_SIDE_RIGHT ? g->paddle_vel_r : g->paddle_vel_l;
    ox = p[0];
    oy = p[1];
    if (fabsf(x - ox) > 1e-4f || fabsf(y - oy) > 1e-4f) {
        p[0] = x;
        p[1] = y;
        v[0] = (p[0] - ox) / dt;
        v[1] = (p[1] - oy) / dt;
    } else {
        /* Après un suivi 1:1, la vitesse mesurée peut dépasser VMAX le temps d'une
         * image (effet) ; le frein, lui, part au plus de la vitesse clavier. */
        if (fabsf(v[0]) > PG_PADDLE_VMAX) v[0] = v[0] > 0.0f ? PG_PADDLE_VMAX : -PG_PADDLE_VMAX;
        if (fabsf(v[1]) > PG_PADDLE_VMAX) v[1] = v[1] > 0.0f ? PG_PADDLE_VMAX : -PG_PADDLE_VMAX;
        pg_axis_coast(&v[0], dt);
        pg_axis_coast(&v[1], dt);
        /* Position collée au pointeur (suivi 1:1) ; seul l'effet (vitesse) décroît. */
    }
}

void pg_paddle_get(const PgGame *g, int side, float pos[3], float size[3]) {
    if (!pos && !size) return;
    const float *p = NULL;
    if (g) p = (side == PG_SIDE_RIGHT) ? g->paddle_r : g->paddle_l;
    if (pos) {
        pos[0] = p ? p[0] : 0.0f;
        pos[1] = p ? p[1] : 1.4f;
        pos[2] = p ? p[2] : 0.0f;
    }
    if (size) {
        size[0] = g ? g->paddle_size[0] : PG_PADDLE_W;
        size[1] = g ? g->paddle_size[1] : PG_PADDLE_H;
        size[2] = g ? g->paddle_size[2] : PG_PADDLE_T;
    }
}
