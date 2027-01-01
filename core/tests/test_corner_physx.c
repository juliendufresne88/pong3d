/* Parité coin : le chemin PhysX doit compter les deux parois, comme le chemin C. */
#include "../src/internal.h"

#include <stdio.h>

static int g_fail;

static void corner(PgGame *g, int wear[4], int *events) {
    int i, ev = 0;
    pg_wall_wear_reset(g);
    while (pg_poll_event(g)) {}
    {
        float p[3] = {PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.10f, PG_BALL_RADIUS + 0.08f, 0.0f};
        float v[3] = {22.0f, -16.0f, 0.0f};
        pg_ball_set(g, p, v);
    }
    for (i = 0; i < 12; i++) pg_physics_tick(g, 8);
    while (pg_poll_event(g)) ev++;
    for (i = 0; i < 4; i++) wear[i] = pg_wall_wear(g, i);
    *events = ev;
}

int main(void) {
    PgGame *g = pg_game_create(14);
    int wear[4], events = 0, i;
    if (!g) return 1;
    if (!pg_physx_boot() || !pg_physx_active()) {
        fprintf(stderr, "PhysX indisponible\n");
        pg_game_destroy(g);
        return 1;
    }
    pg_debug_begin_play(g);
    g->serve_ms = 0;
    corner(g, wear, &events);
    printf("physx coin usure L=%d R=%d sol=%d plafond=%d evenements=%d\n",
           wear[0], wear[1], wear[2], wear[3], events);
    if (wear[PG_WALL_SIDE_R] <= 0 || wear[PG_WALL_FLOOR] <= 0) {
        fprintf(stderr, "ECHEC coin PhysX : les deux parois doivent compter\n");
        g_fail++;
    }
    if (events <= 0) {
        fprintf(stderr, "ECHEC coin PhysX : aucun evenement\n");
        g_fail++;
    }
    for (i = 0; i < 4; i++) {
        if (wear[i] < 0) g_fail++;
    }
    pg_game_destroy(g);
    if (g_fail) return 1;
    printf("parite coin PhysX verte\n");
    return 0;
}
