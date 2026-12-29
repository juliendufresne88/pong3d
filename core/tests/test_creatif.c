/* Tests du commentateur, des textes Nibbles, des succès et de l'easter egg. */
#include "../src/internal.h"
#include "pg_commentateur.h"
#include "pg_joual.h"
#include "pg_nibbles.h"
#include "pg_succes.h"

#include <stdio.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); g_fail++; } } while (0)

static void utf8_ok(const char *s) {
    const char *p = s;
    uint32_t cp;
    CHECK(s != NULL);
    if (!s) return;
    while ((cp = pg_utf8_next(&p)) != 0) CHECK(cp != 0xFFFD);
}

static void test_joual(void) {
    pg_joual_reset();
    pg_succes_reset();
    CHECK(pg_joual_actif() == 0);
    CHECK(pg_joual_bandeau()[0] == 0);
    CHECK(pg_joual_feed('s') == 0);
    CHECK(pg_joual_feed('e') == 0);
    CHECK(pg_joual_feed('r') == 0);
    CHECK(pg_joual_feed('p') == 0);
    CHECK(pg_joual_feed('e') == 0);
    CHECK(pg_joual_feed('n') == 0);
    CHECK(pg_joual_feed('t') == 1);
    CHECK(pg_joual_actif() == 1);
    CHECK(pg_joual_bandeau()[0] != 0);
    CHECK(pg_succes_debloque(PG_SUC_JOUAL));
    CHECK(pg_joual_feed('J') == 0);
    CHECK(pg_joual_feed('O') == 0);
    CHECK(pg_joual_feed('U') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('L') == 1);
    CHECK(pg_joual_actif() == 0);
    CHECK(pg_joual_feed('1') == 0);
    utf8_ok(pg_joual_bandeau());
}

static void test_commentateur(void) {
    PgGame *g = pg_game_create(7);
    int i, n, seen = 0;
    const char *a, *b;
    CHECK(g != NULL);
    pg_joual_reset();
    pg_commentateur_reset();
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_match_start(g, 1);
    CHECK(pg_commentateur_bandeau()[0] != 0);
    utf8_ok(pg_commentateur_bandeau());

    /* Cooldown : un rallye court ne doit pas spammer à chaque tick. */
    g->rally = 8;
    pg_commentateur_tick(g, 16);
    a = pg_commentateur_bandeau();
    CHECK(a[0] != 0);
    g->rally = 12;
    pg_commentateur_tick(g, 16);
    b = pg_commentateur_bandeau();
    CHECK(strcmp(a, b) == 0); /* cooldown anti-spam */

    /* Phrases de fin : rotation, UTF-8, familles distinctes. */
    n = pg_commentateur_variante_n(PG_COM_WIN_YOU, 0);
    CHECK(n >= 3);
    a = pg_commentateur_variante(PG_COM_WIN_YOU, 0, 0);
    b = pg_commentateur_variante(PG_COM_WIN_YOU, 1, 0);
    CHECK(strcmp(a, b) != 0);
    for (i = 0; i < PG_COM_KIND_COUNT; i++) {
        int k;
        CHECK(pg_commentateur_variante_n(i, 0) >= 1);
        CHECK(pg_commentateur_variante_n(i, 1) >= 1);
        for (k = 0; k < pg_commentateur_variante_n(i, 0); k++)
            utf8_ok(pg_commentateur_variante(i, k, 0));
        for (k = 0; k < pg_commentateur_variante_n(i, 1); k++)
            utf8_ok(pg_commentateur_variante(i, k, 1));
    }
    CHECK(strcmp(pg_commentateur_variante(PG_COM_WIN_YOU, 0, 0),
                 pg_commentateur_variante(PG_COM_WIN_CPU, 0, 0)) != 0);

    g->phase = PG_PHASE_OVER;
    g->score_l = 7;
    g->score_r = 2;
    a = pg_commentateur_resultat(g, PG_SIDE_LEFT);
    CHECK(pg_commentateur_resultat_connu(PG_COM_WIN_YOU, a));
    utf8_ok(a);
    g->score_l = 3;
    a = pg_commentateur_resultat(g, PG_SIDE_LEFT);
    b = pg_commentateur_resultat(g, PG_SIDE_LEFT);
    CHECK(strcmp(a, b) == 0); /* stable pour un même état */

    /* Variété : plusieurs scores donnent plus d'une phrase. */
    for (i = 0; i < 12; i++) {
        g->score_l = 5 + i;
        a = pg_commentateur_resultat(g, PG_SIDE_LEFT);
        if (strcmp(a, pg_commentateur_variante(PG_COM_WIN_YOU, 0, 0)) != 0) seen = 1;
    }
    CHECK(seen);

    pg_joual_set(1);
    a = pg_commentateur_resultat(g, PG_SIDE_LEFT);
    CHECK(pg_commentateur_resultat_connu(PG_COM_WIN_YOU, a));
    pg_joual_reset();
    pg_game_destroy(g);
}

static void test_nibbles_textes(void) {
    PgNibbles n;
    char l1[96], l2[160], l3[160];
    const char *r;
    pg_joual_reset();
    pg_nibbles_start(&n, 42);
    CHECK(strcmp(pg_nibbles_titre(), "Nibbles 3D") == 0);
    utf8_ok(pg_nibbles_slogan());
    utf8_ok(pg_nibbles_controles());
    r = pg_nibbles_replique(&n);
    CHECK(r[0] != 0);
    utf8_ok(r);
    pg_nibbles_hud_lignes(&n, l1, (int)sizeof l1, l2, (int)sizeof l2, l3, (int)sizeof l3);
    CHECK(strstr(l1, "Nibbles") != NULL);
    CHECK(strstr(l2, "Score") != NULL);
    CHECK(l3[0] != 0);
    utf8_ok(l1); utf8_ok(l2); utf8_ok(l3);

    n.phase = PG_NIB_DEAD;
    n.death_cause = PG_NIB_DIE_QUEUE;
    r = pg_nibbles_replique(&n);
    /* Plus de HUD de mort par la queue : repli sur le texte de mur. */
    CHECK(strstr(r, "queue") == NULL && strstr(r, "Queue") == NULL && strstr(r, "mordu") == NULL);
    utf8_ok(r);
    pg_nibbles_hud_lignes(&n, l1, (int)sizeof l1, l2, (int)sizeof l2, l3, (int)sizeof l3);
    CHECK(strstr(l3, "queue") == NULL && strstr(l3, "mordu") == NULL);
    n.death_cause = PG_NIB_DIE_MUR;
    utf8_ok(pg_nibbles_replique(&n));
    n.death_cause = PG_NIB_DIE_OBSTACLE;
    utf8_ok(pg_nibbles_replique(&n));
    n.phase = PG_NIB_LEVEL_CLEAR;
    r = pg_nibbles_replique(&n);
    CHECK(strstr(r, "Niveau") != NULL || strstr(r, "niveau") != NULL || strstr(r, "feu") != NULL);
    n.phase = PG_NIB_GAME_OVER;
    utf8_ok(pg_nibbles_replique(&n));
    pg_nibbles_hud_rafraichir(&n);
    CHECK(pg_nibbles_hud_l1()[0] != 0);
    CHECK(pg_nibbles_replique(NULL)[0] == 0);

    pg_joual_set(1);
    n.phase = PG_NIB_INTRO;
    utf8_ok(pg_nibbles_replique(&n));
    CHECK(strstr(pg_nibbles_slogan(), "joual") != NULL || strstr(pg_nibbles_slogan(), "taverne") != NULL);
    pg_joual_reset();
}

static void test_succes(void) {
    PgGame *g = pg_game_create(11);
    PgNibbles n;
    char buf[128], buf2[128];
    int i;
    pg_succes_reset();
    pg_joual_reset();
    CHECK(pg_succes_count() >= 12 && pg_succes_count() <= 15);
    CHECK(pg_succes_total() == 0);
    for (i = 0; i < pg_succes_count(); i++) {
        CHECK(pg_succes_nom(i)[0] != 0);
        CHECK(pg_succes_desc(i)[0] != 0);
        utf8_ok(pg_succes_nom(i));
        utf8_ok(pg_succes_desc(i));
        CHECK(pg_succes_debloque(i) == 0);
    }
    CHECK(pg_succes_unlock(PG_SUC_MUR) == 1);
    CHECK(pg_succes_unlock(PG_SUC_MUR) == 0);
    CHECK(pg_succes_debloque(PG_SUC_MUR));
    CHECK(pg_succes_toast()[0] != 0);
    utf8_ok(pg_succes_toast());
    pg_succes_toast_tick(4.0f);
    CHECK(pg_succes_toast()[0] == 0);

    pg_succes_note_ozzy();
    CHECK(pg_succes_debloque(PG_SUC_OZZY));

    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_opt_set(g, PG_OPT_POINTS, 7);
    pg_match_start(g, 1);
    g->rally = 16;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_MUR));

    g->score_l = 7;
    g->score_r = 0;
    g->phase = PG_PHASE_OVER;
    g->pt_match = 1;
    g->pt_speed = 30.0f;
    g->pt_rally = 1;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_CABANE));
    CHECK(pg_succes_debloque(PG_SUC_SMASH));
    CHECK(pg_succes_debloque(PG_SUC_ECLAIR));
    CHECK(pg_succes_debloque(PG_SUC_BALLE));

    pg_nibbles_start(&n, 3);
    n.phase = PG_NIB_DEAD;
    n.death_cause = PG_NIB_DIE_MUR;
    n.lives = 2;
    pg_succes_observe_nibbles(&n);
    CHECK(!pg_succes_debloque(PG_SUC_QUEUE));
    CHECK(pg_succes_debloque(PG_SUC_SURVIE));
    CHECK(strstr(pg_succes_nom(PG_SUC_QUEUE), "fantôme") != NULL ||
          strstr(pg_succes_nom(PG_SUC_QUEUE), "fantome") != NULL);
    /* Croiser son corps débloque le nouveau trophée, sans mourir. */
    pg_nibbles_start(&n, 3);
    n.phase = PG_NIB_PLAY;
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
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    CHECK(n.phase == PG_NIB_PLAY);
    CHECK(n.sx[0] == 11 && n.sy[0] == 8);
    CHECK(pg_succes_debloque(PG_SUC_QUEUE));
    n.phase = PG_NIB_PLAY;
    pg_succes_observe_nibbles(&n);
    n.phase = PG_NIB_DEAD;
    n.death_cause = PG_NIB_DIE_MUR;
    pg_succes_observe_nibbles(&n);
    CHECK(pg_succes_debloque(PG_SUC_PLEXI));
    n.phase = PG_NIB_LEVEL_CLEAR;
    pg_succes_observe_nibbles(&n);
    CHECK(pg_succes_debloque(PG_SUC_NIVEAU));
    CHECK(pg_succes_debloque(PG_SUC_GLOUTON));

    CHECK(pg_succes_save(buf, (int)sizeof buf) > 0);
    pg_succes_reset();
    CHECK(pg_succes_total() == 0);
    CHECK(pg_succes_load(buf) >= 1);
    CHECK(pg_succes_debloque(PG_SUC_OZZY));
    CHECK(pg_succes_save(buf2, 4) == -1);
    CHECK(pg_succes_load(NULL) == 0);
    pg_game_destroy(g);
}

static void test_nibbles_mort(void) {
    PgNibbles n;
    pg_nibbles_start(&n, 9);
    n.phase = PG_NIB_PLAY;
    n.intro_u = 1.0f;
    n.sx[0] = PG_NIBBLES_W - 2;
    n.sy[0] = 3;
    n.dir = PG_NIB_DIR_RIGHT;
    n.next_dir = PG_NIB_DIR_RIGHT;
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    CHECK(n.phase == PG_NIB_DEAD);
    CHECK(n.death_cause == PG_NIB_DIE_MUR);

    /* Auto-collision retirée : croiser son corps ne tue plus. */
    pg_nibbles_start(&n, 9);
    n.phase = PG_NIB_PLAY;
    n.len = 6;
    n.sx[0] = 10; n.sy[0] = 10;
    n.sx[1] = 10; n.sy[1] = 11;
    n.sx[2] = 9;  n.sy[2] = 11;
    n.sx[3] = 9;  n.sy[3] = 10;
    n.sx[4] = 9;  n.sy[4] = 9;
    n.sx[5] = 10; n.sy[5] = 9;
    n.dir = PG_NIB_DIR_DOWN;
    n.next_dir = PG_NIB_DIR_DOWN;
    n.grow = 0;
    n.step_accum = 0.0f;
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    pg_nibbles_tick(&n, 0.1f);
    CHECK(n.phase == PG_NIB_PLAY);
    CHECK(n.lives == 3);
    CHECK(n.sx[0] == 10 && n.sy[0] == 11);
}

int main(void) {
    test_joual();
    test_commentateur();
    test_nibbles_textes();
    test_succes();
    test_nibbles_mort();
    if (g_fail) {
        fprintf(stderr, "%d verification(s) creatives en echec\n", g_fail);
        return 1;
    }
    printf("OK test_creatif\n");
    return 0;
}
