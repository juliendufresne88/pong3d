#include "pg_nibbles.h"
#include <stdio.h>
#include <stdlib.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static void skip_intro(PgNibbles *n) {
    int guard = 0;
    while (n->phase == PG_NIB_INTRO && guard < 80) {
        pg_nibbles_tick(n, 0.1f);
        guard++;
    }
    n->step_accum = 0.0f;
}

/* Un pas de grille au niveau 1 dure 0,270 s (moitié moins vite qu'avant).
 * pg_nibbles_tick borne dt à 0,1 s, donc trois ticks suffisent. */
static void step_once(PgNibbles *n) {
    pg_nibbles_tick(n, 0.1f);
    pg_nibbles_tick(n, 0.1f);
    pg_nibbles_tick(n, 0.1f);
}

int main(void) {
    PgNibbles n;
    pg_nibbles_start(&n, 42);
    CHECK(n.phase == PG_NIB_INTRO);
    CHECK(n.level == 1);
    CHECK(n.lives == 3);
    CHECK(n.len == 5);
    CHECK(n.step_period > 0.26f && n.step_period < 0.28f);
    CHECK(!pg_nibbles_wall_at(n.level, n.bat_x, n.bat_y));

    /* Cinématique intro -> jeu */
    skip_intro(&n);
    CHECK(n.phase == PG_NIB_PLAY);
    CHECK(n.possessed >= 0.99f);

    /* Interdiction du demi-tour immédiat */
    pg_nibbles_set_dir(&n, PG_NIB_DIR_LEFT);
    CHECK(n.next_dir == PG_NIB_DIR_RIGHT);

    /* À 0,16 s le serpent n'a pas encore avancé (période 0,270 s). */
    {
        int x0 = n.sx[0];
        pg_nibbles_tick(&n, 0.08f);
        pg_nibbles_tick(&n, 0.08f);
        CHECK(n.sx[0] == x0);
        CHECK(n.phase == PG_NIB_PLAY);
    }

    /* Manger une chauve-souris fait grandir la queue et monte le score */
    int prev_len = n.len;
    n.bat_x = n.sx[0] + 1;
    n.bat_y = n.sy[0];
    step_once(&n);
    CHECK(n.score == 100);
    CHECK(n.bats_eaten == 1);
    CHECK(n.grow == 4);
    for (int i = 0; i < 4; i++) step_once(&n);
    CHECK(n.len == prev_len + 4);

    /* Auto-collision désactivée : croiser son corps ne tue pas. */
    {
        int lives_before = n.lives;
        n.len = 6;
        n.grow = 0;
        n.sx[0] = 10; n.sy[0] = 8;
        n.sx[1] = 10; n.sy[1] = 9;
        n.sx[2] = 11; n.sy[2] = 9;
        n.sx[3] = 11; n.sy[3] = 8;
        n.sx[4] = 11; n.sy[4] = 7;
        n.sx[5] = 10; n.sy[5] = 7;
        n.dir = PG_NIB_DIR_RIGHT;
        n.next_dir = PG_NIB_DIR_RIGHT;
        n.step_accum = 0.0f;
        n.bat_x = 20;
        n.bat_y = 20;
        step_once(&n);
        CHECK(n.lives == lives_before);
        CHECK(n.phase == PG_NIB_PLAY);
        CHECK(n.sx[0] == 11);
        CHECK(n.sy[0] == 8);
    }

    /* Collision mur -> perte de vie */
    n.sx[0] = PG_NIBBLES_W - 2;
    n.sy[0] = 3;
    n.dir = PG_NIB_DIR_RIGHT;
    n.next_dir = PG_NIB_DIR_RIGHT;
    n.step_accum = 0.0f;
    step_once(&n);
    CHECK(n.lives == 2);
    CHECK(n.phase == PG_NIB_DEAD);

    /* Arrêt propre */
    pg_nibbles_stop(&n);
    CHECK(n.phase == PG_NIB_OFF);

    if (g_fail == 0) printf("OK test_nibbles\n");
    return g_fail ? 1 : 0;
}
