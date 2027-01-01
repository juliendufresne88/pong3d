/* Module réservé : Priorités du jour — collisions et pointage.
 *
 * Modèle (unités du terrain, secondes) :
 *   Axes : z = longueur (raquette gauche à z<0, droite à z>0), x = largeur,
 *          y = hauteur (sol y=0, plafond y=court_ht).
 *   La balle est une sphère (rayon g->ball_radius). Le temps est découpé en
 *   sous-pas d'au plus 4 ms : à la vitesse max (24 u/s) la balle avance de
 *   moins de 0,1 u par sous-pas, donc pas de traversée de raquette (0,28).
 *
 *   Murs : les côtés x = ±wid/2, le sol et le plafond sont des rebonds
 *   parfaitement élastiques (la composante normale est inversée, la balle
 *   est replacée au contact). Les bouts du terrain (z = ±len/2) sont les buts.
 *
 *   Raquettes : boîte (size[0] × size[1] × size[2]) centrée sur la pose.
 *   Test sphère contre boîte ; touche seulement si la balle se dirige vers
 *   le but de la raquette et que son centre n'a pas dépassé le plan central
 *   de la raquette (pas de rebond par derrière). Au rebond :
 *     - la balle repart vers l'autre camp, replacée sur la face avant ;
 *     - vitesse totale x1,06 (plafond 24) ;
 *     - effet : le décalage du point d'impact par rapport au centre de la
 *       raquette dévie la balle en x et en y, et 25 % de la vitesse de la
 *       raquette s'y ajoute. La déviation latérale est plafonnée à 80 % de
 *       la vitesse, la vitesse totale est conservée.
 *
 *   But : centre de la balle au-delà de z = ±len/2. Le camp opposé marque.
 *   La balle est remise au centre, immobile, pendant PG_SERVE_HOLD_MS.
 *   pg_match_start arme aussi le premier service de la manche.
 *   Au bout du délai elle est servie vers le joueur qui a encaissé,
 *   avec une légère dérive latérale tirée de pg_rng (déterministe par graine).
 *   La pause gèle ce délai, parce que pg_game_tick n'appelle pas la physique.
 *   Premier à N points (pg_rules_is_win) : phase PG_PHASE_OVER, sans attente.
 *   Le client réseau ne sert pas lui-même : il tient la balle tant que
 *   l'hôte lui envoie un délai (octet déjà réservé du snapshot).
 *
 * Évènements :
 *   PG_EVT_HIT      a = côté de la raquette touchée (PG_SIDE_*),
 *                   a = 2 pour un mur / sol / plafond ; b = 0 bande ou plafond,
 *                   b = 1 table / sol. a reste 2 pour le protocole LAN PG3T v1.
 *                   (au plus un évènement mur par tick)
 *   PG_EVT_SCORE    a = côté qui marque, b = son nouveau score.
 *   PG_EVT_GAMEOVER a = côté gagnant, b = son score final.
 * v2 (intégration) :
 *   - vitesses de service / max / accélération par coup selon la règle
 *     « Vitesse de la balle » (pg_rules_*) ; par défaut 8 / 24 / x1,06 comme avant ;
 *   - effet (spin, option « Effets ») : au rebond, la vitesse de la raquette donne
 *     à la balle une accélération latérale (courbe) qui s'amortit en vol ;
 *   - angle : l'effet d'impact croît un peu plus vite près des bords (réponse
 *     plus franche) ;
 *   - anti-traversée : le sous-pas est réduit pour que la balle n'avance jamais de
 *     plus de 0,08 u par sous-pas, quelle que soit sa vitesse ;
 *   - victoire : pg_rules_is_win (points 5/7/11/21, écart de 2 en option).
 * Mode par défaut (PG_OPT_BALL_PHYSICS = 0) : Pong classique, trajectoire droite
 * à vitesse constante et rebonds parfaitement élastiques, identiques sur les 3 OS.
 * PG_OPT_BALL_PHYSICS = 1 : ping-pong, gravité 4,5, restitution 0,94 et Magnus
 * (PhysX sous Linux, cœur C sur Mac et Windows).
 * Garde-fous : dt_ms <= 0 : no-op ; dt_ms plafonné à 5000 ; état non fini
 * (NaN/inf) ou balle quasi immobile en z : remise en service.
 */
#include "internal.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

enum {
    PG_PHYS_DT_CAP_MS = 5000,
    PG_PHYS_WALL = 2,
    PG_PHYS_SURF_BAND = 0,
    PG_PHYS_SURF_TABLE = 1
};

static const float PG_PHYS_SUBSTEP_S = 0.004f;
static const float PG_PHYS_MAX_STEP_DIST = 0.08f; /* anti-traversée */
static const float PG_PHYS_SPIN_K = 0.75f;        /* u/s² par u/s de raquette */
static const float PG_PHYS_SPIN_MAX = 9.0f;
static const float PG_PHYS_SPIN_DECAY = 1.4f;     /* par seconde */
static const float PG_PHYS_GRAVITY = PG_BALL_GRAVITY;
static const float PG_PHYS_RESTITUTION = PG_BALL_RESTITUTION;
static const float PG_PHYS_MAX_LATERAL = 0.80f;   /* part de la vitesse */
static const float PG_PHYS_AIM = 0.65f;           /* effet d'impact */
static const float PG_PHYS_KEEP_LATERAL = 0.30f;  /* vitesse latérale gardée */
static const float PG_PHYS_PADDLE_DRAG = 0.25f;   /* vitesse raquette ajoutée */
static const float PG_PHYS_MIN_VZ = 1.0f;
static const float PG_PHYS_SERVE_DRIFT_X = 2.0f;
static const float PG_PHYS_SERVE_DRIFT_Y = 1.0f;

static float pg_phys_clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static int pg_phys_finite3(const float v[3]) {
    return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

/* Valeur aléatoire déterministe dans [-1, 1]. */
static float pg_phys_rand_pm1(PgGame *g) {
    return (float)(pg_rng(g) % 2001u) / 1000.0f - 1.0f;
}

/* Pose la balle au centre, vitesse nulle, et arme le compte à rebours. */
void pg_phys_arm_serve(PgGame *g, int toward_side) {
    if (!g) return;
    pg_ball_reset(g, toward_side);
    g->ball_vel[0] = g->ball_vel[1] = g->ball_vel[2] = 0.0f;
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    g->serve_toward = (toward_side == PG_SIDE_LEFT) ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
    g->serve_ms = PG_SERVE_HOLD_MS;
    /* « 3 » à l'armement. On ne rallonge pas PG_SERVE_HOLD_MS. */
    pg_audio_ui(g, PG_AUD_SERVE_3);
}

void pg_debug_arm_serve(PgGame *g, int toward) {
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) pg_debug_begin_play(g);
    pg_phys_arm_serve(g, toward);
}

/* Lancer d'Ozzy, en fraction du délai de service : bras levé à 38 %, balle en vol de 20 % à 92 %,
 * puis posée sur la balle de service jusqu'au GO. */
#define PG_OZZY_RAISE_END 0.38f
#define PG_OZZY_FLIGHT_A  0.20f
#define PG_OZZY_FLIGHT_B  0.92f

int pg_ozzy_state(const PgGame *g, PgOzzy *out) {
    float hand[3], dst[3], u, f, len, apex;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!g || !pg_opt_get(g, PG_OPT_CAMEO_OZZY)) return 0;
    out->pos[0] = g->court_wid * 0.5f + 2.0f;
    out->pos[1] = 1.2f;
    /* Caméra de côté (œil sur l'axe x, z = 0) : Ozzy recule vers le fond pour ne pas masquer le filet. */
    out->pos[2] = pg_opt_get(g, PG_OPT_CAMERA) == PG_CAM_COTE ? -g->court_len * 0.25f : 0.0f;
    out->face[0] = -out->pos[0];
    out->face[1] = -out->pos[2];
    len = sqrtf(out->face[0] * out->face[0] + out->face[1] * out->face[1]);
    if (len > 1e-4f) { out->face[0] /= len; out->face[1] /= len; } else { out->face[0] = -1.0f; out->face[1] = 0.0f; }
    if (g->phase != PG_PHASE_PLAY || g->serve_ms <= 0) return 1;
    u = 1.0f - (float)g->serve_ms / (float)PG_SERVE_HOLD_MS;
    out->raise = pg_ozzy_raise_at(u);
    /* Main du bras lanceur (côté droit d'Ozzy), devant l'épaule, qui monte avec le bras. */
    hand[0] = out->pos[0] + out->face[0] * 0.45f + out->face[1] * 0.30f;
    hand[1] = out->pos[1] + 1.05f + 0.62f * out->raise;
    hand[2] = out->pos[2] + out->face[1] * 0.45f - out->face[0] * 0.30f;
    dst[0] = g->ball[0];
    dst[1] = g->ball[1];
    dst[2] = g->ball[2];
    f = (u - PG_OZZY_FLIGHT_A) / (PG_OZZY_FLIGHT_B - PG_OZZY_FLIGHT_A);
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    apex = 1.6f;
    if (hand[1] + apex > g->court_ht - g->ball_radius) apex = g->court_ht - g->ball_radius - hand[1];
    if (apex < 0.0f) apex = 0.0f;
    out->toss[0] = hand[0] + (dst[0] - hand[0]) * f;
    out->toss[1] = hand[1] + (dst[1] - hand[1]) * f + sinf(f * 3.14159265f) * apex;
    out->toss[2] = hand[2] + (dst[2] - hand[2]) * f;
    out->tossing = 1;
    return 1;
}

float pg_ozzy_raise_at(float u) {
    float r;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    r = u / PG_OZZY_RAISE_END;
    if (r > 1.0f) r = 1.0f;
    return r;
}

int pg_ozzy_whistle_on(const PgOzzy *oz, int phase) {
    if (!oz) return 0;
    return (oz->tossing || phase == PG_PHASE_OVER) ? 1 : 0;
}

/* Remise en service vers toward_side, avec une petite dérive. */
static void pg_phys_serve(PgGame *g, int toward_side) {
    float pos[3], vel[3], rad;
    pg_ball_reset(g, toward_side);
    pg_ball_get(g, pos, vel, &rad);
    vel[0] = pg_phys_rand_pm1(g) * PG_PHYS_SERVE_DRIFT_X;
    vel[1] = pg_phys_rand_pm1(g) * PG_PHYS_SERVE_DRIFT_Y;
    if (pg_ball_pingpong(g)) vel[1] += 1.8f;
    vel[2] = (toward_side == PG_SIDE_LEFT) ? -pg_rules_serve_speed(g) : pg_rules_serve_speed(g);
    pg_ball_set(g, pos, vel);
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
}

/* Rebond sur une raquette. Renvoie 1 s'il y a eu contact. */
static int pg_phys_paddle_hit(const PgGame *g, int side, float pos[3], float vel[3], float rad, int record, int *smashed) {
    float pp[3], ps[3];
    float hx, hy, hz, cx, cy, cz, dx, dy, dz;
    float speed, nx, ny, lx, ly, lat, lat_max, vz2, pvx, pvy;
    int toward_left = (side == PG_SIDE_LEFT);
    if (smashed) *smashed = 0;

    if (toward_left ? !(vel[2] < 0.0f) : !(vel[2] > 0.0f)) return 0;
    pg_paddle_get(g, side, pp, ps);
    if (toward_left ? (pos[2] < pp[2]) : (pos[2] > pp[2])) return 0;

    hx = ps[0] * 0.5f;
    hy = ps[1] * 0.5f;
    hz = ps[2] * 0.5f;
    cx = pg_phys_clampf(pos[0], pp[0] - hx, pp[0] + hx);
    cy = pg_phys_clampf(pos[1], pp[1] - hy, pp[1] + hy);
    cz = pg_phys_clampf(pos[2], pp[2] - hz, pp[2] + hz);
    dx = pos[0] - cx;
    dy = pos[1] - cy;
    dz = pos[2] - cz;
    if (dx * dx + dy * dy + dz * dz > rad * rad) return 0;

    /* Replacer la balle sur la face avant. */
    pos[2] = toward_left ? (pp[2] + hz + rad) : (pp[2] - hz - rad);

    speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (speed < pg_rules_serve_speed(g)) speed = pg_rules_serve_speed(g);
    speed *= pg_rules_speedup(g);
    if (record && g->net_role != PG_NET_CLIENT &&
        ((g->net_role != PG_NET_HOST) || pg_net_smash_negotiated(g)) &&
        pg_opt_get(g, PG_OPT_SMASH) && g->smash_ms[side] > 0) {
        speed *= 1.18f;
        ((PgGame *)g)->smash_ms[side] = 0;
        ((PgGame *)g)->smash_fx = 1.0f;
        if (smashed) *smashed = 1;
    }
    if (speed > pg_rules_max_speed(g)) speed = pg_rules_max_speed(g);

    nx = (hx + rad > 0.0f) ? pg_phys_clampf((pos[0] - pp[0]) / (hx + rad), -1.0f, 1.0f) : 0.0f;
    ny = (hy + rad > 0.0f) ? pg_phys_clampf((pos[1] - pp[1]) / (hy + rad), -1.0f, 1.0f) : 0.0f;
    /* Réponse d'angle : un peu plus franche vers les bords (|n|^0.85). */
    nx = (nx < 0.0f ? -1.0f : 1.0f) * powf(fabsf(nx), 0.85f);
    ny = (ny < 0.0f ? -1.0f : 1.0f) * powf(fabsf(ny), 0.85f);
    pvx = toward_left ? g->paddle_vel_l[0] : g->paddle_vel_r[0];
    pvy = toward_left ? g->paddle_vel_l[1] : g->paddle_vel_r[1];

    lx = vel[0] * PG_PHYS_KEEP_LATERAL + nx * PG_PHYS_AIM * speed + pvx * PG_PHYS_PADDLE_DRAG;
    ly = vel[1] * PG_PHYS_KEEP_LATERAL + ny * PG_PHYS_AIM * speed + pvy * PG_PHYS_PADDLE_DRAG;
    lat = sqrtf(lx * lx + ly * ly);
    lat_max = PG_PHYS_MAX_LATERAL * speed;
    if (lat > lat_max && lat > 0.0f) {
        lx *= lat_max / lat;
        ly *= lat_max / lat;
        lat = lat_max;
    }
    vz2 = speed * speed - lat * lat;
    if (vz2 < 0.0f) vz2 = 0.0f;
    vel[0] = lx;
    vel[1] = ly;
    vel[2] = sqrtf(vz2) * (toward_left ? 1.0f : -1.0f);
    return 1;
}

/* Sous-pas partagé par le tick et l'aide de visée (même physique, état local). */
static float pg_phys_dt_for(const float vel[3]) {
    float step_s = PG_PHYS_SUBSTEP_S;
    float spd = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (spd * step_s > PG_PHYS_MAX_STEP_DIST && spd > 0.0f) step_s = PG_PHYS_MAX_STEP_DIST / spd;
    return step_s;
}

/* Magnus : a = k (ω × v). spin[0] = effet latéral, spin[1] = lift. */
static void pg_phys_spin_step(float vel[3], float spin[2], float dt) {
    if (spin[0] == 0.0f && spin[1] == 0.0f) return;
    {
        float k = 1.0f - PG_PHYS_SPIN_DECAY * dt;
        float mag = PG_BALL_MAGNUS;
        if (k < 0.0f) k = 0.0f;
        vel[0] += mag * spin[0] * vel[2] * dt;
        vel[1] += -mag * spin[1] * vel[2] * dt;
        vel[2] += mag * (spin[1] * vel[1] - spin[0] * vel[0]) * dt;
        spin[0] *= k;
        spin[1] *= k;
    }
}

static void pg_phys_limit_vel(const PgGame *g, float vel[3]) {
    float sp;
    if (fabsf(vel[2]) < PG_PHYS_MIN_VZ)
        vel[2] = (vel[2] < 0.0f ? -1.0f : 1.0f) * pg_rules_serve_speed(g);
    sp = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (sp > pg_rules_max_speed(g)) {
        float k = pg_rules_max_speed(g) / sp;
        vel[0] *= k;
        vel[1] *= k;
        vel[2] *= k;
    }
}

/* Rebonds élastiques murs / sol / plafond.
 * Renvoie 0 sans contact, 1 bande ou plafond, 2 table / sol seulement.
 * record : mémorise le contact de bande latérale (vitre). L'aide de visée
 * passe 0 pour ne pas user la vitre d'un coup qui n'a pas eu lieu. */
static int pg_phys_walls(const PgGame *g, float pos[3], float vel[3], float rad, int record) {
    float hw = g->court_wid * 0.5f, ht = g->court_ht;
    float vy = vel[1], vz = vel[2];
    int band = 0, table = 0, side = 0, bounce_side = 0, bounce_floor = 0, bounce_ceil = 0;
    float restitution = pg_ball_pingpong(g) ? PG_PHYS_RESTITUTION : 1.0f;
    if (pos[0] < -hw + rad) {
        pos[0] = -hw + rad;
        if (vel[0] < 0.0f) { vel[0] = -vel[0] * restitution; bounce_side = 1; }
        side = -1;
        band = 1;
    } else if (pos[0] > hw - rad) {
        pos[0] = hw - rad;
        if (vel[0] > 0.0f) { vel[0] = -vel[0] * restitution; bounce_side = 1; }
        side = 1;
        band = 1;
    }
    /* Le point noté est le centre au contact, avant le rabattement sol/plafond.
     * x est ramené au plan de la bande. g n'est écrit que si record != 0,
     * et seul pg_physics_tick le demande. */
    if (side && record) pg_glass_note((PgGame *)g, side, pos[1], pos[2], vy, vz);
    if (bounce_side && record) pg_wall_note((PgGame *)g, side < 0 ? PG_WALL_SIDE_L : PG_WALL_SIDE_R);
    if (pos[1] < rad) {
        pos[1] = rad;
        if (vel[1] < 0.0f) { vel[1] = -vel[1] * restitution; bounce_floor = 1; }
        table = 1;
        if (bounce_floor && record) pg_wall_note((PgGame *)g, PG_WALL_FLOOR);
    } else if (pos[1] > ht - rad) {
        pos[1] = ht - rad;
        if (vel[1] > 0.0f) { vel[1] = -vel[1] * restitution; bounce_ceil = 1; }
        band = 1;
        if (bounce_ceil && record) pg_wall_note((PgGame *)g, PG_WALL_CEIL);
    }
    if (band) return 1;
    if (table) return 2;
    return 0;
}

static void pg_phys_spin_from_paddle(const PgGame *g, int hit, float spin[2], int smashed) {
    const float *pv = hit == PG_SIDE_LEFT ? g->paddle_vel_l : g->paddle_vel_r;
    if (pg_ball_pingpong(g) && pg_opt_get(g, PG_OPT_SPIN)) {
        float k = PG_PHYS_SPIN_K * (smashed ? 1.35f : 1.0f);
        spin[0] = pg_phys_clampf(pv[0] * k, -PG_PHYS_SPIN_MAX, PG_PHYS_SPIN_MAX);
        spin[1] = pg_phys_clampf(pv[1] * k, -PG_PHYS_SPIN_MAX, PG_PHYS_SPIN_MAX);
    } else {
        spin[0] = spin[1] = 0.0f;
    }
}

/* Un sous-pas sur des copies locales. *paddle = côté ou -1, *scorer = côté ou -1, renvoie 1 si mur. */
static int pg_phys_substep(const PgGame *g, float pos[3], float vel[3], float spin[2],
                          float rad, float dt, int *paddle, int *scorer, int record, int *smashed) {
    int wall, hit = -1, sm = 0;
    float hl = g->court_len * 0.5f;
    if (pg_ball_pingpong(g)) {
        vel[1] -= PG_PHYS_GRAVITY * dt;
        pg_phys_spin_step(vel, spin, dt);
    } else {
        spin[0] = spin[1] = 0.0f;
    }
    pg_phys_limit_vel(g, vel);
    pos[0] += vel[0] * dt;
    pos[1] += vel[1] * dt;
    pos[2] += vel[2] * dt;
    wall = pg_phys_walls(g, pos, vel, rad, record);
    if (pg_phys_paddle_hit(g, PG_SIDE_LEFT, pos, vel, rad, record, &sm)) hit = PG_SIDE_LEFT;
    else if (pg_phys_paddle_hit(g, PG_SIDE_RIGHT, pos, vel, rad, record, &sm)) hit = PG_SIDE_RIGHT;
    if (hit >= 0) pg_phys_spin_from_paddle(g, hit, spin, sm);
    if (smashed) *smashed = sm;
    if (paddle) *paddle = hit;
    if (scorer) {
        if (pos[2] < -hl) *scorer = PG_SIDE_RIGHT;
        else if (pos[2] > hl) *scorer = PG_SIDE_LEFT;
        else *scorer = -1;
    }
    return wall;
}

#ifndef PG_HAS_PHYSX
int pg_physx_active(void) { return 0; }
int pg_physx_boot(void) { return 0; }
int pg_physx_step_ball(PgGame *g, float pos[3], float vel[3], float spin[2], float rad, float dt) {
    (void)g;
    (void)pos;
    (void)vel;
    (void)spin;
    (void)rad;
    (void)dt;
    return 0;
}
#endif

void pg_physics_init(PgGame *g) {
    (void)g;
    /* Aucun état propre : les constantes sont statiques et le pointage vit
     * dans PgGame (score_l, score_r, best). */
}

void pg_physics_tick(PgGame *g, int dt_ms) {
    float pos[3], vel[3], rad;
    float remain_s;
    int wall_event = 0;

    if (!g || dt_ms <= 0) return;
    if (dt_ms > PG_PHYS_DT_CAP_MS) dt_ms = PG_PHYS_DT_CAP_MS;
    g->glass_n = 0;

    /* Compte à rebours : on ne simule pas la balle. Le pas qui tombe à 0
     * la lance, sans la déplacer (le mouvement commence au pas suivant).
     * Le client attend la vitesse de l'hôte au lieu de tirer sa propre dérive. */
    if (g->serve_ms > 0) {
        int prev_ms = g->serve_ms;
        g->serve_ms -= dt_ms;
        if (g->serve_ms > 0) {
            pg_audio_serve_tick(g, prev_ms, g->serve_ms);
            return;
        }
        g->serve_ms = 0;
        /* Le client réseau tient la balle : pas de GO, l'hôte sert. */
        if (g->net_role == PG_NET_CLIENT) return;
        pg_phys_serve(g, g->serve_toward);
        pg_audio_serve_tick(g, prev_ms, 0);
        return;
    }

    pg_ball_get(g, pos, vel, &rad);
    if (!(rad > 0.0f) || !(g->court_wid * 0.5f > rad) || !(g->court_ht > 2.0f * rad) || !(g->court_len * 0.5f > 0.0f)) return;

    if (!pg_phys_finite3(pos) || !pg_phys_finite3(vel)) {
        g->serve_ms = 0;
        pg_phys_serve(g, PG_SIDE_RIGHT);
        return;
    }

    remain_s = (float)dt_ms / 1000.0f;
    while (remain_s > 0.0f) {
        int paddle = -1, scorer = -1, wall, smashed = 0;
        float dt = remain_s < pg_phys_dt_for(vel) ? remain_s : pg_phys_dt_for(vel);
        remain_s -= dt;
        {
        float prev_vx = vel[0], prev_vy = vel[1];
        float prev_x = pos[0], prev_y = pos[1];
        if (pg_ball_pingpong(g) && pg_physx_step_ball(g, pos, vel, g->ball_spin, rad, dt)) {
            int hit = -1;
            float hw = g->court_wid * 0.5f;
            /* Marge : après le pas PhysX la balle a déjà quitté le plan. */
            float near = 0.03f + (fabsf(prev_vx) + fabsf(prev_vy) + 8.0f) * dt;
            wall = 0;
            /* PhysX ne passe pas par pg_phys_walls : on reclasse le contact
             * pour garder a = 2 (LAN) et b = 1 seulement sur la table.
             * Le front de vitesse évite de rejouer le son tant que la balle reste au contact. */
            /* Un coin touche deux parois : compter chacune, comme pg_phys_walls.
             * Le code d'évènement LAN reste 1 bande/plafond ou 2 table. */
            if ((prev_y <= rad + near || pos[1] <= rad + 0.03f) && prev_vy < 0.0f && vel[1] > 0.0f) {
                wall = 2;
                pg_wall_note(g, PG_WALL_FLOOR);
            }
            if ((prev_x <= -hw + rad + near || pos[0] <= -hw + rad + 0.03f) && prev_vx < 0.0f && vel[0] > 0.0f) {
                if (wall != 2) wall = 1;
                pg_wall_note(g, PG_WALL_SIDE_L);
            }
            if ((prev_x >= hw - rad - near || pos[0] >= hw - rad - 0.03f) && prev_vx > 0.0f && vel[0] < 0.0f) {
                if (wall != 2) wall = 1;
                pg_wall_note(g, PG_WALL_SIDE_R);
            }
            if ((prev_y >= g->court_ht - rad - near || pos[1] >= g->court_ht - rad - 0.03f) && prev_vy > 0.0f && vel[1] < 0.0f) {
                wall = 1;
                pg_wall_note(g, PG_WALL_CEIL);
            }
            if (pg_phys_paddle_hit(g, PG_SIDE_LEFT, pos, vel, rad, 1, &smashed)) hit = PG_SIDE_LEFT;
            else if (pg_phys_paddle_hit(g, PG_SIDE_RIGHT, pos, vel, rad, 1, &smashed)) hit = PG_SIDE_RIGHT;
            if (hit >= 0) pg_phys_spin_from_paddle(g, hit, g->ball_spin, smashed);
            paddle = hit;
            if (pos[2] < -g->court_len * 0.5f) scorer = PG_SIDE_RIGHT;
            else if (pos[2] > g->court_len * 0.5f) scorer = PG_SIDE_LEFT;
            else scorer = -1;
        } else {
            wall = pg_phys_substep(g, pos, vel, g->ball_spin, rad, dt, &paddle, &scorer, 1, &smashed);
        }
        }
        if (wall && !wall_event) {
            pg_emit_event(g, PG_EVT_HIT, PG_PHYS_WALL, wall == 2 ? PG_PHYS_SURF_TABLE : PG_PHYS_SURF_BAND);
            wall_event = 1;
        }
        if (paddle >= 0) pg_emit_event(g, PG_EVT_HIT, paddle, smashed);
        if (scorer >= 0) {
            int score;
            if (scorer == PG_SIDE_LEFT) score = ++g->score_l;
            else score = ++g->score_r;
            if (score > g->best) g->best = score;
            /* La photo du point lit la vitesse encore en vol, pas le service suivant. */
            pg_ball_set(g, pos, vel);
            pg_emit_event(g, PG_EVT_SCORE, scorer, score);
            if (pg_rules_is_win(g, score, scorer == PG_SIDE_LEFT ? g->score_r : g->score_l)) {
                pg_emit_event(g, PG_EVT_GAMEOVER, scorer, score);
                g->phase = PG_PHASE_OVER;
                g->serve_ms = 0;
                pg_phys_serve(g, scorer == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT);
            } else {
                pg_phys_arm_serve(g, scorer == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT);
            }
            pg_replay_begin(g);
            return;
        }
    }
    pg_ball_set(g, pos, vel);
}

/* Aide de visée : simule le coup puis la trajectoire (murs, raquette adverse), sans toucher à l'état. */
int pg_aim_path(const PgGame *g, float out[][3], int cap) {
    float pos[3], vel[3], spin[2], rad, dist, last[3], t, max_dist;
    int human, other, n, walls, hit_ok, i;
    if (!g || !out || cap <= 0) return 0;
    if (g->phase != PG_PHASE_PLAY) return 0;
    if (!pg_opt_get(g, PG_OPT_AIM)) return 0;
    human = pg_human_side(g);
    other = human == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT;
    pg_ball_get(g, pos, vel, &rad);
    if (!pg_phys_finite3(pos) || !pg_phys_finite3(vel) || !(rad > 0.0f)) return 0;
    if (human == PG_SIDE_LEFT ? !(vel[2] < -0.4f) : !(vel[2] > 0.4f)) return 0;
    spin[0] = g->ball_spin[0];
    spin[1] = g->ball_spin[1];
    /* Jusqu'au coup du joueur (ou échec). */
    hit_ok = 0;
    for (t = 0.0f; t < 5.0f; ) {
        int paddle = -1, scorer = -1;
        float dt = pg_phys_dt_for(vel);
        if (t + dt > 5.0f) dt = 5.0f - t;
        t += dt;
        (void)pg_phys_substep(g, pos, vel, spin, rad, dt, &paddle, &scorer, 0, NULL);
        if (paddle == human) { hit_ok = 1; break; }
        if (paddle == other || scorer >= 0) return 0;
    }
    if (!hit_ok) return 0;
    n = 0;
    if (n < cap) { out[n][0] = pos[0]; out[n][1] = pos[1]; out[n][2] = pos[2]; n++; }
    for (i = 0; i < 3; i++) last[i] = pos[i];
    dist = 0.0f;
    walls = 0;
    max_dist = g->court_len * 1.35f;
    {
        float acc = 0.0f;
        for (t = 0.0f; t < 4.0f && n < cap && n < PG_AIM_MAX && dist < max_dist; ) {
            int paddle = -1, scorer = -1, wall;
            float dt = pg_phys_dt_for(vel), step;
            if (t + dt > 4.0f) dt = 4.0f - t;
            t += dt;
            wall = pg_phys_substep(g, pos, vel, spin, rad, dt, &paddle, &scorer, 0, NULL);
            step = sqrtf((pos[0] - last[0]) * (pos[0] - last[0]) + (pos[1] - last[1]) * (pos[1] - last[1]) + (pos[2] - last[2]) * (pos[2] - last[2]));
            dist += step;
            acc += step;
            if (scorer >= 0) break; /* indice : on s'arrête avant le but */
            if (paddle == other) {
                if (n < cap) { out[n][0] = pos[0]; out[n][1] = pos[1]; out[n][2] = pos[2]; n++; }
                break;
            }
            if (paddle == human) break;
            if (wall || acc >= 0.45f) {
                if (n < cap) { out[n][0] = pos[0]; out[n][1] = pos[1]; out[n][2] = pos[2]; n++; }
                last[0] = pos[0]; last[1] = pos[1]; last[2] = pos[2];
                acc = 0.0f;
                if (wall) {
                    walls++;
                    if (walls >= 2) break;
                }
            }
        }
    }
    return n;
}
