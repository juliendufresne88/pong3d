#include "pg_nibbles.h"
#include <stdio.h>
#include <stdlib.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

int main(void) {
    PgNibbles n;
    pg_nibbles_start(&n, 42);
    CHECK(n.phase == PG_NIB_INTRO);
    CHECK(n.level == 1);
    CHECK(n.lives == 3);
    CHECK(n.len == 5);
    CHECK(!pg_nibbles_wall_at(n.level, n.bat_x, n.bat_y));

    /* Cinématique intro -> jeu */
    for (int i = 0; i < 40; i++) pg_nibbles_tick(&n, 0.1f);
    CHECK(n.phase == PG_NIB_PLAY);
    CHECK(n.possessed >= 0.99f);

    /* Interdiction du demi-tour immédiat */
    pg_nibbles_set_dir(&n, PG_NIB_DIR_LEFT);
    CHECK(n.next_dir == PG_NIB_DIR_RIGHT);

    /* Manger une chauve-souris fait grandir la queue et monte le score */
    int prev_len = n.len;
    n.bat_x = n.sx[0] + 1;
    n.bat_y = n.sy[0];
    pg_nibbles_tick(&n, 0.08f);
    pg_nibbles_tick(&n, 0.08f);
    CHECK(n.score == 100);
    CHECK(n.bats_eaten == 1);
    CHECK(n.grow == 4);
    for (int i = 0; i < 4; i++) { pg_nibbles_tick(&n, 0.08f); pg_nibbles_tick(&n, 0.08f); }
    CHECK(n.len == prev_len + 4);

    /* Collision mur -> perte de vie */
    n.sx[0] = PG_NIBBLES_W - 2;
    n.sy[0] = 3;
    n.dir = PG_NIB_DIR_RIGHT;
    n.next_dir = PG_NIB_DIR_RIGHT;
    pg_nibbles_tick(&n, 0.08f);
    pg_nibbles_tick(&n, 0.08f);
    CHECK(n.lives == 2);
    CHECK(n.phase == PG_NIB_DEAD);

    /* Arrêt propre */
    pg_nibbles_stop(&n);
    CHECK(n.phase == PG_NIB_OFF);

    if (g_fail == 0) printf("OK test_nibbles\n");
    return g_fail ? 1 : 0;
}
