#include "pg_nibbles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static void test_nib1_roundtrip(void) {
    PgNibbles src, dst;
    uint8_t pkt[512];
    uint8_t longpkt[540];
    int n, i;
    const uint8_t *q;

    pg_nibbles_start(&src, 0xC0FFEEu);
    src.phase = PG_NIB_PLAY;
    src.level = 3;
    src.lives = 2;
    src.score = 400;
    src.bats_eaten = 4;
    src.dir = PG_NIB_DIR_UP;
    src.next_dir = PG_NIB_DIR_LEFT;
    src.len = 5;
    src.grow = 2;
    src.bat_x = 25;
    src.bat_y = 4;
    src.sx[0] = 10; src.sy[0] = 3;
    src.sx[1] = 9;  src.sy[1] = 3;
    src.sx[2] = 8;  src.sy[2] = 3;
    src.sx[3] = 7;  src.sy[3] = 3;
    src.sx[4] = 6;  src.sy[4] = 3;

    CHECK(pg_nibbles_payload_max_len() == (512 - 8 - 4 - 48 - 4) / 4);

    n = pg_nibbles_pack_snap(pkt, (int)sizeof(pkt), &src);
    CHECK(n == 8 + 4 + 48 + 4 + 5 * 4);
    CHECK(n <= 512);
    CHECK(ru32(pkt) == 0x54334750u);          /* 'PG3T' */
    CHECK(pkt[4] == 1);                       /* version 1 */
    CHECK(pkt[5] == 4);                       /* SNAP */
    CHECK(ru16(pkt + 6) == (uint16_t)n);
    CHECK(ru32(pkt + 8) == 0x3142494Eu);      /* 'NIB1' */
    CHECK(pkt[8] == 'N' && pkt[9] == 'I' && pkt[10] == 'B' && pkt[11] == '1');

    q = pkt + 12;
    CHECK(ru32(q) == src.rng); q += 4;
    CHECK(ru32(q) == (uint32_t)src.phase); q += 4;
    CHECK(ru32(q) == (uint32_t)src.level); q += 4;
    CHECK(ru32(q) == (uint32_t)src.lives); q += 4;
    CHECK(ru32(q) == (uint32_t)src.score); q += 4;
    CHECK(ru32(q) == (uint32_t)src.bats_eaten); q += 4;
    CHECK(ru32(q) == (uint32_t)src.dir); q += 4;
    CHECK(ru32(q) == (uint32_t)src.next_dir); q += 4;
    CHECK(ru32(q) == (uint32_t)src.len); q += 4;
    CHECK(ru32(q) == (uint32_t)src.grow); q += 4;
    CHECK(ru32(q) == (uint32_t)src.bat_x); q += 4;
    CHECK(ru32(q) == (uint32_t)src.bat_y); q += 4;
    CHECK(ru32(q) == 5); q += 4;
    for (i = 0; i < 5; i++) {
        CHECK(ru16(q) == (uint16_t)src.sx[i]); q += 2;
        CHECK(ru16(q) == (uint16_t)src.sy[i]); q += 2;
    }

    CHECK(pg_nibbles_is_snap(pkt, n));
    pg_nibbles_init(&dst, 1);
    dst.time_sec = 12.5f;
    dst.bat_wing_phase = 1.25f;
    CHECK(pg_nibbles_unpack_snap(pkt, n, &dst));
    CHECK(dst.rng == src.rng);
    CHECK(dst.phase == src.phase);
    CHECK(dst.level == src.level);
    CHECK(dst.lives == src.lives);
    CHECK(dst.score == src.score);
    CHECK(dst.bats_eaten == src.bats_eaten);
    CHECK(dst.dir == src.dir);
    CHECK(dst.next_dir == src.next_dir);
    CHECK(dst.len == src.len);
    CHECK(dst.grow == src.grow);
    CHECK(dst.bat_x == src.bat_x);
    CHECK(dst.bat_y == src.bat_y);
    for (i = 0; i < 5; i++) {
        CHECK(dst.sx[i] == src.sx[i]);
        CHECK(dst.sy[i] == src.sy[i]);
    }
    /* Les champs hors charge restent ceux du plateau local. */
    CHECK(dst.time_sec == 12.5f);
    CHECK(dst.bat_wing_phase == 1.25f);

    /* Octets supplémentaires après les send segments : le lecteur accepte. */
    memcpy(longpkt, pkt, (size_t)n);
    for (i = 0; i < 16; i++) longpkt[n + i] = (uint8_t)(0xA0 + i);
    longpkt[6] = (uint8_t)(n + 16);
    longpkt[7] = 0;
    CHECK(pg_nibbles_is_snap(longpkt, n + 16));
    pg_nibbles_init(&dst, 1);
    CHECK(pg_nibbles_unpack_snap(longpkt, n + 16, &dst));
    CHECK(dst.phase == src.phase);
    CHECK(dst.score == src.score);
    CHECK(dst.sx[0] == 10 && dst.sy[0] == 3);
    CHECK(dst.bat_x == 25 && dst.bat_y == 4);

    /* Paquet trop court : rejet. */
    CHECK(!pg_nibbles_unpack_snap(pkt, 20, &dst));
    CHECK(!pg_nibbles_is_snap(pkt, 8));

    /* Un SNAP Pong (tick à l'octet 8) n'est pas NIB1. */
    pkt[8] = 1; pkt[9] = 0; pkt[10] = 0; pkt[11] = 0;
    CHECK(!pg_nibbles_is_snap(pkt, n));
}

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

    test_nib1_roundtrip();

    if (g_fail == 0) printf("OK test_nibbles\n");
    return g_fail ? 1 : 0;
}
