/* Module réservé : Mardàmanger — état et service de la balle.
 *
 * Interface publique (pong3d.h), inchangée :
 *   pg_ball_init, pg_ball_reset, pg_ball_get, pg_ball_set
 *
 * Ce module possède l'état (position, vitesse, rayon). Le déplacement
 * réel, les collisions, la sortie de but et le pointage sont dans
 * physics.c (Priorités du jour), qui lit et écrit via pg_ball_get /
 * pg_ball_set et rappelle pg_ball_reset après un but.
 *
 * Service (pg_ball_reset) :
 *   position (0, REST_Y, 0) — centre du terrain, même hauteur que
 *   les raquettes au repos (1.4).
 *   vitesse (0, 0, ±SERVE_SPEED) — 8.0 unités / s le long de Z,
 *   signe négatif vers la gauche (PG_SIDE_LEFT), positif vers la
 *   droite (toute autre valeur, y compris PG_SIDE_RIGHT).
 *   Première balle d'une partie : pg_match_start arme le compte à
 *   rebours vers la droite ; pg_debug_begin_play sert tout de suite.
 *   Après un but, l'appelant (physique) choisit toward_side (vers le
 *   joueur qui a encaissé). Ce module n'a pas de champ pour mémoriser
 *   le dernier service.
 */
#include "internal.h"

static const float PG_BALL_SERVE_SPEED = 8.0f;
static const float PG_BALL_REST_Y = 1.4f;

void pg_ball_init(PgGame *g) {
    if (!g) return;
    g->ball_radius = PG_BALL_RADIUS;
    pg_ball_reset(g, PG_SIDE_RIGHT);
}

void pg_ball_reset(PgGame *g, int toward_side) {
    float dir;
    if (!g) return;
    g->ball[0] = 0.0f;
    g->ball[1] = PG_BALL_REST_Y;
    g->ball[2] = 0.0f;
    dir = (toward_side == PG_SIDE_LEFT) ? -1.0f : 1.0f;
    g->ball_vel[0] = 0.0f;
    g->ball_vel[1] = 0.0f;
    g->ball_vel[2] = dir * PG_BALL_SERVE_SPEED;
}

void pg_ball_get(const PgGame *g, float pos[3], float vel[3], float *radius) {
    if (pos) {
        pos[0] = g ? g->ball[0] : 0.0f;
        pos[1] = g ? g->ball[1] : PG_BALL_REST_Y;
        pos[2] = g ? g->ball[2] : 0.0f;
    }
    if (vel) {
        vel[0] = g ? g->ball_vel[0] : 0.0f;
        vel[1] = g ? g->ball_vel[1] : 0.0f;
        vel[2] = g ? g->ball_vel[2] : 0.0f;
    }
    if (radius) *radius = g ? g->ball_radius : PG_BALL_RADIUS;
}

void pg_ball_set(PgGame *g, const float pos[3], const float vel[3]) {
    if (!g) return;
    if (pos) {
        g->ball[0] = pos[0];
        g->ball[1] = pos[1];
        g->ball[2] = pos[2];
    }
    if (vel) {
        g->ball_vel[0] = vel[0];
        g->ball_vel[1] = vel[1];
        g->ball_vel[2] = vel[2];
    }
}
