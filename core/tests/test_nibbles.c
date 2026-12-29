#include "pg_nibbles.h"
#include "pg_nibbles_guides.h"
#include "pg_joual.h"
#include "pong3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static int nib_is_box(const uint8_t r[8]) {
    return r[0] == 0x1F && r[1] == 0x11 && r[6] == 0x1F;
}

static int nib_blank(const uint8_t r[8]) {
    int i;
    for (i = 0; i < 8; i++)
        if (r[i]) return 0;
    return 1;
}

static int nib_cells(const char *s) {
    int n = 0;
    const char *p = s ? s : "";
    uint32_t cp;
    while ((cp = pg_utf8_next(&p)) != 0) n++;
    return n;
}

static void nib_check_text(const char *s) {
    const char *p = s ? s : "";
    uint32_t cp;
    int cells = 0;
    CHECK(s != NULL);
    while ((cp = pg_utf8_next(&p)) != 0) {
        uint8_t rows[8];
        uint32_t fold = pg_glyph_fold(cp);
        CHECK(cp != 0xFFFD);
        CHECK(fold != 0);
        CHECK(fold < 0x80 || fold >= 0xA0);
        CHECK(pg_glyph_rows(cp, rows) == 1);
        CHECK(!nib_is_box(rows));
        if (cp != ' ') CHECK(!nib_blank(rows));
        CHECK(pg_glyph_rows(fold, rows) == 1);
        CHECK(!nib_is_box(rows));
        if (fold != ' ') CHECK(!nib_blank(rows));
        cells++;
    }
    CHECK(cells == nib_cells(s));
    CHECK(cells <= (int)strlen(s ? s : ""));
}

static void test_nibbles_glyphes(void) {
    PgNibbles n;
    char l1[96], l2[160], l3[160];
    int joual, phase, cause, seed;
    static const int phases[] = {
        PG_NIB_INTRO, PG_NIB_PLAY, PG_NIB_LEVEL_CLEAR, PG_NIB_DEAD, PG_NIB_GAME_OVER
    };
    static const int causes[] = { PG_NIB_DIE_MUR, PG_NIB_DIE_QUEUE, PG_NIB_DIE_OBSTACLE };

    pg_joual_reset();
    CHECK(strstr(pg_nibbles_controles(), "Flèches") != NULL);
    CHECK(strstr(pg_nibbles_controles(), "Entrée") != NULL);
    CHECK(strstr(pg_nibbles_controles(), "Échap") != NULL);
    CHECK(nib_cells(pg_nibbles_controles()) < (int)strlen(pg_nibbles_controles()));
    nib_check_text(pg_nibbles_titre());
    nib_check_text(pg_nibbles_slogan());
    nib_check_text(pg_nibbles_controles());
    nib_check_text("Score 0    Niveau 1    Vies 3    Chauves-souris 0/9");
    nib_check_text("Partie terminée");
    nib_check_text("Entrée : rejouer    Échap : Pong 3D");

    for (joual = 0; joual <= 1; joual++) {
        pg_joual_set(joual);
        nib_check_text(pg_nibbles_slogan());
        for (phase = 0; phase < 5; phase++) {
            for (cause = 0; cause < 3; cause++) {
                for (seed = 1; seed <= 8; seed++) {
                    pg_nibbles_start(&n, (uint32_t)(seed * 17 + joual * 3 + cause));
                    n.phase = phases[phase];
                    n.death_cause = causes[cause];
                    n.level = 1 + (seed % 5);
                    n.lives = 1 + (seed % 3);
                    n.score = seed * 40;
                    n.bats_eaten = seed % 9;
                    n.phase_sec = (seed & 1) ? 0.4f : 2.0f;
                    nib_check_text(pg_nibbles_replique(&n));
                    pg_nibbles_hud_lignes(&n, l1, (int)sizeof l1, l2, (int)sizeof l2, l3, (int)sizeof l3);
                    nib_check_text(l1);
                    nib_check_text(l2);
                    nib_check_text(l3);
                    pg_nibbles_stop(&n);
                }
            }
        }
    }
    pg_joual_set(1);
    {
        int seen_frappe = 0, seen_rince_mur = 0, seen_rince_obs = 0, seen_mange_lv = 0;
        int queue_sans_mort = 1;
        for (seed = 1; seed <= 32; seed++) {
            const char *r;
            pg_nibbles_start(&n, (uint32_t)seed);
            n.phase = PG_NIB_DEAD;
            n.death_cause = PG_NIB_DIE_MUR;
            r = pg_nibbles_replique(&n);
            if (strstr(r, "frappé")) seen_frappe = 1;
            if (strstr(r, "rincé")) seen_rince_mur = 1;
            n.death_cause = PG_NIB_DIE_QUEUE;
            r = pg_nibbles_replique(&n);
            if (strstr(r, "mangé") || strstr(r, "mordu") || strstr(r, "queue"))
                queue_sans_mort = 0;
            n.death_cause = PG_NIB_DIE_OBSTACLE;
            if (strstr(pg_nibbles_replique(&n), "rincé")) seen_rince_obs = 1;
            n.phase = PG_NIB_LEVEL_CLEAR;
            if (strstr(pg_nibbles_replique(&n), "mangé")) seen_mange_lv = 1;
            pg_nibbles_stop(&n);
        }
        CHECK(seen_frappe && seen_rince_mur && queue_sans_mort && seen_rince_obs && seen_mange_lv);
    }
    pg_joual_reset();
    {
        int seen_aie = 0;
        for (seed = 1; seed <= 32; seed++) {
            pg_nibbles_start(&n, (uint32_t)seed);
            n.phase = PG_NIB_DEAD;
            n.death_cause = PG_NIB_DIE_MUR;
            if (strstr(pg_nibbles_replique(&n), "aïe")) seen_aie = 1;
            pg_nibbles_stop(&n);
        }
        CHECK(seen_aie);
    }
    pg_nibbles_start(&n, 3);
    n.phase = PG_NIB_GAME_OVER;
    CHECK(strstr(pg_nibbles_replique(&n), "tanière") != NULL ||
          strstr(pg_nibbles_replique(&n), "Entrée") != NULL ||
          strstr(pg_nibbles_replique(&n), "Échap") != NULL);
    nib_check_text(pg_nibbles_replique(&n));
    CHECK(nib_cells("Entrée") == 6);
    CHECK((int)strlen("Entrée") == 7);
    CHECK(nib_cells("Échap") == 5);
    CHECK((int)strlen("Échap") == 6);
    CHECK(nib_cells("aïe") == 3);
    CHECK((int)strlen("aïe") == 4);
    pg_nibbles_stop(&n);
}

static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static void skip_intro(PgNibbles *n) {
    int guard = 0;
    while (n->phase == PG_NIB_INTRO && guard < 80) {
        pg_nibbles_tick(n, 0.1f);
        guard++;
    }
    n->step_accum = 0.0f;
}

/* Un pas de grille au niveau 1 dure 0,270 s. pg_nibbles_tick borne dt à 0,1 s. */
static void step_once(PgNibbles *n) {
    pg_nibbles_tick(n, 0.1f);
    pg_nibbles_tick(n, 0.1f);
    pg_nibbles_tick(n, 0.1f);
}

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

static void test_nib2_long_snake(void) {
    PgNibbles src, dst, before;
    uint8_t pkt[512];
    int n, i, first, chunk;
    int have_nib1 = 0;
    uint32_t snap_rng = 0;
    int snap_len = 0;

    CHECK(pg_nibbles_ext_max_count() == 122);

    pg_nibbles_start(&src, 0xC0FFEEu);
    src.phase = PG_NIB_PLAY;
    src.len = 200;
    for (i = 0; i < src.len; i++) {
        src.sx[i] = (int16_t)(i % 40);
        src.sy[i] = (int16_t)(i / 40);
    }

    n = pg_nibbles_pack_snap(pkt, (int)sizeof(pkt), &src);
    CHECK(n > 0);
    CHECK(pg_nibbles_is_snap(pkt, n));
    CHECK(!pg_nibbles_is_ext(pkt, n));
    CHECK(ru32(pkt + 8) == 0x3142494Eu);
    CHECK(ru32(pkt + 44) == 200); /* len réel */
    CHECK(ru32(pkt + 60) == (uint32_t)pg_nibbles_payload_max_len()); /* send dans ce paquet */

    pg_nibbles_init(&dst, 1);
    CHECK(pg_nibbles_unpack_snap(pkt, n, &dst));
    CHECK(dst.len == 200);
    first = pg_nibbles_payload_max_len();
    CHECK(dst.sx[0] == src.sx[0] && dst.sy[0] == src.sy[0]);
    CHECK(dst.sx[first - 1] == src.sx[first - 1]);
    have_nib1 = 1;
    snap_rng = dst.rng;
    snap_len = dst.len;

    i = first;
    while (i < src.len) {
        chunk = src.len - i;
        if (chunk > pg_nibbles_ext_max_count()) chunk = pg_nibbles_ext_max_count();
        n = pg_nibbles_pack_ext(pkt, (int)sizeof(pkt), &src, i, chunk);
        CHECK(n == 8 + 16 + chunk * 4);
        CHECK(n <= 512);
        CHECK(ru32(pkt) == 0x54334750u);
        CHECK(pkt[4] == 1);
        CHECK(pkt[5] == 4);
        CHECK(ru32(pkt + 8) == 0x3242494Eu); /* 'NIB2' */
        CHECK(pkt[8] == 'N' && pkt[9] == 'I' && pkt[10] == 'B' && pkt[11] == '2');
        CHECK(ru32(pkt + 12) == src.rng);
        CHECK(ru32(pkt + 16) == (uint32_t)i);
        CHECK(ru32(pkt + 20) == (uint32_t)chunk);
        CHECK(!pg_nibbles_is_snap(pkt, n));
        CHECK(pg_nibbles_is_ext(pkt, n));
        CHECK(pg_nibbles_unpack_ext(pkt, n, &dst, have_nib1, snap_rng, snap_len));
        i += chunk;
    }
    CHECK(dst.len == 200);
    for (i = 0; i < 200; i++) {
        CHECK(dst.sx[i] == src.sx[i]);
        CHECK(dst.sy[i] == src.sy[i]);
    }

    /* NIB2 avant NIB1 : le plateau reste intact. */
    pg_nibbles_start(&before, 7);
    before.phase = PG_NIB_PLAY;
    before.len = 5;
    before.sx[0] = 3; before.sy[0] = 4;
    dst = before;
    n = pg_nibbles_pack_ext(pkt, (int)sizeof(pkt), &src, first, 8);
    CHECK(n > 0);
    CHECK(!pg_nibbles_unpack_ext(pkt, n, &dst, 0, 0, 0));
    CHECK(dst.rng == before.rng);
    CHECK(dst.len == before.len);
    CHECK(dst.sx[0] == 3 && dst.sy[0] == 4);
    CHECK(dst.phase == before.phase);

    /* count > 122 : rejet à l'empaquetage. */
    CHECK(pg_nibbles_pack_ext(pkt, (int)sizeof(pkt), &src, first, 123) < 0);
}

/* Contrôle LAN : l'hôte avance au rythme du cœur, le client recopie le SNAP. */
static void test_lan_hote_client(void) {
    PgNibbles host, client;
    uint8_t pkt[512];
    int n, hx0;

    pg_nibbles_start(&host, 0xC0FFEEu);
    host.phase = PG_NIB_PLAY;
    host.step_accum = 0.0f;
    hx0 = host.sx[0];
    CHECK(host.step_period > 0.26f && host.step_period < 0.28f);

    pg_nibbles_tick(&host, 0.08f);
    pg_nibbles_tick(&host, 0.08f);
    CHECK(host.sx[0] == hx0);

    pg_nibbles_tick(&host, 0.08f);
    pg_nibbles_tick(&host, 0.08f);
    CHECK(host.sx[0] != hx0);

    n = pg_nibbles_pack_snap(pkt, (int)sizeof(pkt), &host);
    CHECK(n > 0);
    CHECK(pkt[0] == 'P' && pkt[1] == 'G' && pkt[2] == '3' && pkt[3] == 'T');
    CHECK(pkt[4] == 1);
    CHECK(pkt[5] == 4);
    CHECK(pkt[8] == 'N' && pkt[9] == 'I' && pkt[10] == 'B' && pkt[11] == '1');

    pg_nibbles_init(&client, 1);
    CHECK(pg_nibbles_unpack_snap(pkt, n, &client));
    CHECK(client.sx[0] == host.sx[0] && client.sy[0] == host.sy[0]);
    CHECK(client.len == host.len);
    CHECK(client.phase == host.phase);
    CHECK(client.score == host.score);
    CHECK(client.bat_x == host.bat_x && client.bat_y == host.bat_y);

    host.len = 6;
    host.grow = 0;
    host.sx[0] = 10; host.sy[0] = 8;
    host.sx[1] = 10; host.sy[1] = 9;
    host.sx[2] = 11; host.sy[2] = 9;
    host.sx[3] = 11; host.sy[3] = 8;
    host.sx[4] = 11; host.sy[4] = 7;
    host.sx[5] = 10; host.sy[5] = 7;
    host.dir = PG_NIB_DIR_RIGHT;
    host.next_dir = PG_NIB_DIR_RIGHT;
    host.step_accum = 0.0f;
    host.bat_x = 20;
    host.bat_y = 20;
    step_once(&host);
    CHECK(host.phase == PG_NIB_PLAY);
    CHECK(host.sx[0] == 11 && host.sy[0] == 8);

    n = pg_nibbles_pack_snap(pkt, (int)sizeof(pkt), &host);
    CHECK(n > 0);
    CHECK(pg_nibbles_unpack_snap(pkt, n, &client));
    CHECK(client.sx[0] == 11 && client.sy[0] == 8);
    CHECK(client.phase == PG_NIB_PLAY);
    CHECK(client.len == host.len);
}

static void test_nib_net_keys(void) {
    PgNibbles n;
    pg_nibbles_start(&n, 42);
    n.phase = PG_NIB_PLAY;
    n.phase_sec = 1.0f;
    n.dir = PG_NIB_DIR_RIGHT;
    n.next_dir = PG_NIB_DIR_RIGHT;
    pg_nibbles_apply_net_keys(&n, PG_NIB_NET_UP);
    CHECK(n.next_dir == PG_NIB_DIR_UP);
    pg_nibbles_apply_net_keys(&n, PG_NIB_NET_DOWN);
    CHECK(n.next_dir == PG_NIB_DIR_DOWN);
    n.phase = PG_NIB_GAME_OVER;
    pg_nibbles_apply_net_keys(&n, PG_NIB_NET_ACTION);
    CHECK(n.phase == PG_NIB_PLAY);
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
    n.step_accum = 0.0f;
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
        CHECK(n.death_cause != PG_NIB_DIE_QUEUE);
    }

    /* Plancher de rythme : 0,130 s/case. */
    {
        pg_nibbles_start(&n, 42);
        n.level = 12;
        n.phase = PG_NIB_DEAD;
        n.phase_sec = 1.15f;
        pg_nibbles_tick(&n, 0.01f);
        CHECK(n.phase == PG_NIB_PLAY);
        CHECK(n.step_period > 0.129f && n.step_period < 0.131f);
        skip_intro(&n);
        n.phase = PG_NIB_PLAY;
        n.step_accum = 0.0f;
    }

    /* Collision mur -> perte de vie */
    n.sx[0] = PG_NIBBLES_W - 2;
    n.sy[0] = 3;
    n.dir = PG_NIB_DIR_RIGHT;
    n.next_dir = PG_NIB_DIR_RIGHT;
    n.step_accum = 0.0f;
    n.lives = 3;
    step_once(&n);
    CHECK(n.lives == 2);
    CHECK(n.phase == PG_NIB_DEAD);
    CHECK(n.death_cause == PG_NIB_DIE_MUR);

    /* Arrêt propre */
    pg_nibbles_stop(&n);
    CHECK(n.phase == PG_NIB_OFF);

    test_nib1_roundtrip();
    test_nib2_long_snake();
    test_nib_net_keys();
    test_lan_hote_client();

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

    test_nibbles_glyphes();

    if (g_fail == 0) printf("OK test_nibbles\n");
    return g_fail ? 1 : 0;
}
