#include "pg_nibbles.h"
#include "pg_nibbles_guides.h"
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

    /* Guides : colonne / rangée de la tête, direction, cible. */
    {
        PgNibGuideBox boxes[PG_NIB_GUIDE_MAX];
        int nbox, i, head_col = 0, head_row = 0, direc = 0, tgt = 0, grid = 0;
        pg_nibbles_start(&n, 7);
        n.phase = PG_NIB_PLAY;
        nbox = pg_nibbles_guides(&n, 12.f, 20.f, 6.f, boxes, PG_NIB_GUIDE_MAX);
        CHECK(nbox > 40);
        for (i = 0; i < nbox; i++) {
            if (boxes[i].kind == PG_NIB_GUIDE_HEAD_COL) head_col++;
            if (boxes[i].kind == PG_NIB_GUIDE_HEAD_ROW) head_row++;
            if (boxes[i].kind == PG_NIB_GUIDE_DIR) direc++;
            if (boxes[i].kind == PG_NIB_GUIDE_TARGET_COL || boxes[i].kind == PG_NIB_GUIDE_TARGET_ROW) tgt++;
            if (boxes[i].kind == PG_NIB_GUIDE_GRID) grid++;
        }
        CHECK(head_col >= 1);
        CHECK(head_row >= 1);
        CHECK(direc >= 1);
        CHECK(tgt >= 2);
        CHECK(grid >= 20);
        pg_nibbles_stop(&n);
    }

    if (g_fail == 0) printf("OK test_nibbles\n");
    return g_fail ? 1 : 0;
}
