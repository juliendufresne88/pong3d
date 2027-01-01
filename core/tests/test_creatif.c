/* Tests du commentateur, des textes Nibbles, des succès et de l'easter egg. */
#include "../src/internal.h"
#include "pg_commentateur.h"
#include "pg_hud_layout.h"
#include "pg_joual.h"
#include "pg_nibbles.h"
#include "pg_succes.h"

#include <math.h>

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

static int cells_of(const char *s) {
    int n = 0;
    const char *p = s ? s : "";
    while (pg_utf8_next(&p) != 0) n++;
    return n;
}

static void texte_court(const char *s, int max_cells) {
    utf8_ok(s);
    CHECK(s && s[0]);
    CHECK(cells_of(s) <= max_cells);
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
    CHECK(strcmp(pg_joual_bandeau(), "JOUAL EN FEU : commentateur de taverne") == 0);
    CHECK(strstr(pg_joual_bandeau(), "—") == NULL);
    CHECK(pg_succes_debloque(PG_SUC_JOUAL));
    CHECK(pg_joual_feed('J') == 0);
    CHECK(pg_joual_feed('O') == 0);
    CHECK(pg_joual_feed('U') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('L') == 1);
    CHECK(pg_joual_actif() == 0);
    CHECK(pg_joual_feed('1') == 0);
    utf8_ok(pg_joual_bandeau());

    /* Lot 2 : CABANE et OZZY, sans toucher au mode joual. */
    pg_joual_reset();
    CHECK(pg_joual_feed('C') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('B') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('N') == 0);
    CHECK(pg_joual_feed('E') == 1);
    CHECK(pg_joual_actif() == 0);
    CHECK(strstr(pg_joual_bandeau(), "CABANE") != NULL);
    texte_court(pg_joual_bandeau(), 52);
    CHECK(pg_joual_feed('O') == 0);
    CHECK(pg_joual_feed('Z') == 0);
    CHECK(pg_joual_feed('Z') == 0);
    CHECK(pg_joual_feed('Y') == 1);
    CHECK(strstr(pg_joual_bandeau(), "OZZY") != NULL);
    texte_court(pg_joual_bandeau(), 52);
    CHECK(pg_joual_feed('O') == 0);
    CHECK(pg_joual_feed('Z') == 0);
    CHECK(pg_joual_feed('Z') == 0);
    CHECK(pg_joual_feed('Y') == 1);
    CHECK(pg_joual_bandeau()[0] == 0);

    /* Durée : le bandeau tient comme un toast, puis s'éteint. */
    CHECK(pg_joual_feed('C') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('B') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('N') == 0);
    CHECK(pg_joual_feed('E') == 1);
    CHECK(strstr(pg_joual_bandeau(), "CABANE") != NULL);
    pg_joual_tick(2.0f);
    CHECK(strstr(pg_joual_bandeau(), "CABANE") != NULL);
    pg_joual_tick(2.0f);
    CHECK(pg_joual_bandeau()[0] == 0);

    /* JOUAL actif : CABANE passe devant, puis JOUAL revient. */
    pg_joual_set(1);
    CHECK(strstr(pg_joual_bandeau(), "JOUAL") != NULL);
    CHECK(pg_joual_feed('C') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('B') == 0);
    CHECK(pg_joual_feed('A') == 0);
    CHECK(pg_joual_feed('N') == 0);
    CHECK(pg_joual_feed('E') == 1);
    CHECK(strstr(pg_joual_bandeau(), "CABANE") != NULL);
    CHECK(pg_joual_actif() == 1);
    pg_joual_tick(4.0f);
    CHECK(strstr(pg_joual_bandeau(), "JOUAL") != NULL);
    pg_joual_reset();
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
    CHECK(n >= 7);
    CHECK(pg_commentateur_variante_n(PG_COM_WIN_CPU, 0) >= 7);
    a = pg_commentateur_variante(PG_COM_WIN_YOU, 0, 0);
    b = pg_commentateur_variante(PG_COM_WIN_YOU, 1, 0);
    CHECK(strcmp(a, b) != 0);
    for (i = 0; i < PG_COM_KIND_COUNT; i++) {
        int k;
        CHECK(pg_commentateur_variante_n(i, 0) >= 1);
        CHECK(pg_commentateur_variante_n(i, 1) >= 1);
        for (k = 0; k < pg_commentateur_variante_n(i, 0); k++)
            texte_court(pg_commentateur_variante(i, k, 0), 64);
        for (k = 0; k < pg_commentateur_variante_n(i, 1); k++)
            texte_court(pg_commentateur_variante(i, k, 1), 64);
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
    const char *r, *a;
    pg_joual_reset();
    pg_nibbles_start(&n, 42);
    CHECK(strcmp(pg_nibbles_titre(), "Nibbles 3D") == 0);
    utf8_ok(pg_nibbles_slogan());
    texte_court(pg_nibbles_slogan(), 52);
    utf8_ok(pg_nibbles_controles());
    CHECK(strstr(pg_nibbles_controles(), "Flèches") != NULL);
    CHECK(strstr(pg_nibbles_controles(), "Entrée") != NULL);
    CHECK(strstr(pg_nibbles_controles(), "Échap") != NULL);
    r = pg_nibbles_replique(&n);
    CHECK(r[0] != 0);
    texte_court(r, 62);
    pg_nibbles_hud_lignes(&n, l1, (int)sizeof l1, l2, (int)sizeof l2, l3, (int)sizeof l3);
    CHECK(strstr(l1, "Nibbles") != NULL);
    CHECK(strstr(l2, "Score") != NULL);
    CHECK(l3[0] != 0);
    utf8_ok(l1); utf8_ok(l2); utf8_ok(l3);
    CHECK(cells_of(l1) <= 80);
    CHECK(cells_of(l3) <= 78);

    n.phase = PG_NIB_DEAD;
    n.death_cause = PG_NIB_DIE_QUEUE;
    r = pg_nibbles_replique(&n);
    /* Plus de HUD de mort par la queue : repli sur le texte de mur. */
    CHECK(strstr(r, "queue") == NULL && strstr(r, "Queue") == NULL &&
          strstr(r, "mordu") == NULL && strstr(r, "Mordu") == NULL);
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

    /* Lot 2 : serpent qui grandit, presque mort, record. */
    pg_nibbles_start(&n, 42);
    n.phase = PG_NIB_PLAY;
    n.phase_sec = 2.0f;
    n.lives = 3;
    n.grow = 4;
    n.score = 100;
    n.level = 1;
    r = pg_nibbles_replique(&n);
    CHECK(strstr(r, "allonge") != NULL || strstr(r, "bouchée") != NULL ||
          strstr(r, "queue") != NULL || strstr(r, "corps") != NULL ||
          strstr(r, "espace") != NULL);
    texte_court(r, 62);

    n.grow = 0;
    n.lives = 1;
    r = pg_nibbles_replique(&n);
    CHECK(strstr(r, "vie") != NULL || strstr(r, "mort") != NULL ||
          strstr(r, "chance") != NULL || strstr(r, "virage") != NULL);
    texte_court(r, 62);

    n.lives = 3;
    n.score = 500;
    n.level = 3;
    r = pg_nibbles_replique(&n);
    CHECK(strstr(r, "record") != NULL || strstr(r, "score") != NULL ||
          strstr(r, "Score") != NULL || strstr(r, "quartier") != NULL);
    texte_court(r, 62);

    n.phase = PG_NIB_GAME_OVER;
    utf8_ok(pg_nibbles_replique(&n));
    texte_court(pg_nibbles_replique(&n), 62);

    /* Slogan : stable sous 10 s, rotation ensuite, sans répéter le titre. */
    pg_nibbles_start(&n, 7);
    n.level = 1;
    n.time_sec = 0.0f;
    pg_nibbles_hud_rafraichir(&n);
    a = pg_nibbles_slogan();
    CHECK(strstr(a, "Nibbles 3D") == NULL);
    n.time_sec = 0.33f;
    pg_nibbles_hud_rafraichir(&n);
    CHECK(strcmp(a, pg_nibbles_slogan()) == 0);
    n.time_sec = 9.9f;
    pg_nibbles_hud_rafraichir(&n);
    CHECK(strcmp(a, pg_nibbles_slogan()) == 0);
    n.time_sec = 10.0f;
    pg_nibbles_hud_rafraichir(&n);
    CHECK(strcmp(a, pg_nibbles_slogan()) != 0);
    CHECK(strstr(pg_nibbles_hud_l1(), "Nibbles 3D  ·  Nibbles 3D") == NULL);
}

static void test_succes(void) {
    PgGame *g = pg_game_create(11);
    PgNibbles n;
    char buf[128], buf2[128];
    int i;
    pg_succes_reset();
    pg_joual_reset();
    CHECK(pg_succes_count() >= 26 && pg_succes_count() <= 32);
    CHECK(PG_SUC_COUNT == pg_succes_count());
    /* Indices stables : les sauvegardes succes=%u restent compatibles. */
    CHECK(PG_SUC_CABANE == 0);
    CHECK(PG_SUC_QUEUE == 4);
    CHECK(PG_SUC_SURVIE == 13);
    CHECK(PG_SUC_RALLY20 == 14);
    CHECK(PG_SUC_PRESQUE == 25);
    CHECK(PG_SUC_COUNT == 26);
    CHECK(pg_succes_total() == 0);
    for (i = 0; i < pg_succes_count(); i++) {
        CHECK(pg_succes_nom(i)[0] != 0);
        CHECK(pg_succes_desc(i)[0] != 0);
        texte_court(pg_succes_nom(i), 36);
        texte_court(pg_succes_desc(i), 56);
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

    /* Ancienne sauvegarde : bits 0..13, dont l'ancien trophée de queue (bit 4). */
    pg_succes_reset();
    CHECK(pg_succes_load("succes=16;joual=0;") >= 1); /* 1 << 4 */
    CHECK(pg_succes_debloque(PG_SUC_QUEUE));
    CHECK(!pg_succes_debloque(PG_SUC_RALLY20));
    pg_succes_reset();
    CHECK(pg_succes_load("succes=16383;joual=0;") >= 1); /* bits 0..13 */
    CHECK(pg_succes_debloque(PG_SUC_CABANE));
    CHECK(pg_succes_debloque(PG_SUC_SURVIE));
    CHECK(!pg_succes_debloque(PG_SUC_RALLY20));
    CHECK(!pg_succes_debloque(PG_SUC_PRESQUE));
    pg_game_destroy(g);
}

static void test_lot2_succes(void) {
    PgGame *g = pg_game_create(21);
    PgNibbles n;
    pg_succes_reset();
    pg_joual_reset();
    CHECK(g != NULL);

    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_opt_set(g, PG_OPT_POINTS, 7);
    pg_opt_set(g, PG_OPT_SERIES, 3);
    pg_match_start(g, 1);
    pg_succes_observe_pong(g); /* transition PLAY : remet les compteurs */

    g->rally = 20;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_RALLY20));

    g->score_l = 0;
    g->score_r = 5;
    pg_succes_observe_pong(g);
    g->score_l = 6;
    g->score_r = 6;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_REMONT5) == 0); /* égalité : pas encore une victoire */
    g->score_l = 7;
    g->score_r = 6;
    g->phase = PG_PHASE_OVER;
    g->series_done = 1;
    g->games_l = 2;
    g->games_r = 0;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_SERRE));
    CHECK(pg_succes_debloque(PG_SUC_EGALITE));
    CHECK(pg_succes_debloque(PG_SUC_REMONT5));
    CHECK(pg_succes_debloque(PG_SUC_BLANC_SERIE));

    /* Mode 2 joueurs : la remontée de cinq points reste un succès solo. */
    pg_succes_reset();
    pg_set_players(g, 2);
    pg_match_start(g, 1);
    pg_succes_observe_pong(g);
    g->score_l = 0;
    g->score_r = 5;
    pg_succes_observe_pong(g);
    g->score_l = 7;
    g->score_r = 5;
    g->phase = PG_PHASE_OVER;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_REMONT5) == 0);
    pg_set_players(g, 1);

    pg_succes_reset();
    pg_match_start(g, 1);
    pg_succes_observe_pong(g);
    g->score_l = 11;
    g->score_r = 9;
    g->phase = PG_PHASE_OVER;
    pg_succes_observe_pong(g);
    CHECK(pg_succes_debloque(PG_SUC_MARATHON));

    pg_nibbles_start(&n, 5);
    n.phase = PG_NIB_PLAY;
    n.score = 500;
    n.len = 20;
    n.lives = 1;
    n.level = 3;
    n.time_sec = 60.0f;
    n.bats_eaten = 8;
    pg_succes_observe_nibbles(&n);
    CHECK(pg_succes_debloque(PG_SUC_GROS_SCORE));
    CHECK(pg_succes_debloque(PG_SUC_LONG));
    CHECK(pg_succes_debloque(PG_SUC_DERNIERE));
    CHECK(pg_succes_debloque(PG_SUC_PALIER3));
    CHECK(pg_succes_debloque(PG_SUC_MINUTE));
    CHECK(pg_succes_debloque(PG_SUC_PRESQUE));

    pg_game_destroy(g);
}

static void sauter_ralenti(PgGame *g) {
    int i;
    for (i = 0; i < 400 && g->replay_on; i++)
        pg_game_tick(g, i == 20 ? PG_KEY_OK : 0, 16);
}

/* Point réel : balle vers le but, raquettes écartées, puis ticks. */
static int marquer_par_tick_ex(PgGame *g, int side, int *vu_ralenti, int garder_ralenti) {
    float pos[3], vel[3];
    int i, sl = g->score_l, sr = g->score_r;
    if (!garder_ralenti) sauter_ralenti(g);
    for (i = 0; i < 200 && g->serve_ms > 0 && !g->replay_on; i++)
        pg_game_tick(g, 0, 16);
    g->paddle_l[0] = -5.2f;
    g->paddle_r[0] = 5.2f;
    pos[0] = 0.0f;
    pos[1] = 1.2f;
    /* Près du but et rapide : l'ordinateur n'a pas le temps de revenir. */
    pos[2] = side == PG_SIDE_RIGHT ? -8.6f : 8.6f;
    vel[0] = 0.0f;
    vel[1] = 0.0f;
    vel[2] = side == PG_SIDE_RIGHT ? -22.0f : 22.0f;
    pg_ball_set(g, pos, vel);
    g->serve_ms = 0;
    for (i = 0; i < 240; i++) {
        pg_game_tick(g, 0, 16);
        if (g->replay_on && vu_ralenti) *vu_ralenti = 1;
        if (g->score_l != sl || g->score_r != sr) return 1;
    }
    return 0;
}

static int marquer_par_tick(PgGame *g, int side, int *vu_ralenti) {
    return marquer_par_tick_ex(g, side, vu_ralenti, 0);
}

static void jouer_remontee_cinq(int avec_ralenti) {
    PgGame *g = pg_game_create(avec_ralenti ? 33 : 34);
    int i, vu = 0;
    CHECK(g != NULL);
    pg_succes_reset();
    pg_joual_reset();
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_opt_set(g, PG_OPT_POINTS, 7);
    pg_opt_set(g, PG_OPT_SERIES, 1);
    pg_set_players(g, 1);
    pg_match_start(g, 1);
    pg_debug_begin_play(g);
    pg_succes_observe_pong(g);

    for (i = 0; i < 5; i++)
        CHECK(marquer_par_tick(g, PG_SIDE_RIGHT, NULL));
    CHECK(g->score_l == 0 && g->score_r == 5);
    CHECK(pg_succes_debloque(PG_SUC_REMONT5) == 0);

    for (i = 0; i < 6; i++)
        CHECK(marquer_par_tick(g, PG_SIDE_LEFT, NULL));
    CHECK(g->score_l == 6 && g->score_r == 5);
    CHECK(pg_succes_debloque(PG_SUC_REMONT5) == 0);

    if (avec_ralenti) {
        float pos[3] = {0.0f, 1.2f, 5.0f};
        float vel[3] = {0.0f, 0.0f, 16.0f};
        int sl = g->score_l;
        sauter_ralenti(g);
        for (i = 0; i < 200 && g->serve_ms > 0; i++)
            pg_game_tick(g, 0, 16);
        /* Un seul envoi, sans téléport ensuite : le trajet jusqu'au but
         * enregistre assez d'images pour lancer le ralenti du point gagnant. */
        g->paddle_l[0] = -5.2f;
        g->paddle_r[0] = 5.2f;
        pg_ball_set(g, pos, vel);
        g->serve_ms = 0;
        for (i = 0; i < 240 && g->score_l == sl; i++) {
            pg_game_tick(g, 0, 16);
            if (g->replay_on) vu = 1;
        }
        CHECK(g->score_l == sl + 1);
    } else {
        CHECK(marquer_par_tick(g, PG_SIDE_LEFT, &vu));
    }
    CHECK(g->score_l == 7 && g->score_r == 5);
    if (avec_ralenti) CHECK(vu);
    else CHECK(!vu);
    CHECK(pg_succes_debloque(PG_SUC_REMONT5));
    pg_game_destroy(g);
}

static void test_remontee_ralenti(void) {
    jouer_remontee_cinq(1);
    jouer_remontee_cinq(0);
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

static int proche(float a, float b) {
    return fabsf(a - b) <= 0.05f;
}

static const char *trophee_le_plus_long(char *buf, int cap) {
    int i, best = -1, bestn = -1;
    buf[0] = 0;
    for (i = 0; i < pg_succes_count(); i++) {
        char t[160];
        int n;
        snprintf(t, sizeof t, "Trophée : %s", pg_succes_nom(i));
        n = (int)strlen(t);
        if (n > bestn) {
            bestn = n;
            best = i;
            snprintf(buf, (size_t)cap, "%s", t);
        }
    }
    (void)best;
    return buf;
}

static void test_play_hud_un(float W, float H, int joual_on, const char *toast) {
    PgPlayHudLayout lay;
    float u;
    pg_play_hud_layout(W, H, joual_on, toast, &lay);
    u = H / 900.0f;
    if (u < 0.35f) u = 0.35f;
    CHECK(proche(lay.u, u));
    CHECK(lay.score.w > 1.0f && lay.score.h > 1.0f);
    CHECK(lay.joual_on == (joual_on ? 1 : 0));
    CHECK(lay.toast_on == ((toast && toast[0]) ? 1 : 0));
    if (!joual_on) {
        CHECK(proche(lay.joual.w, 0.0f) && proche(lay.joual.h, 0.0f));
    } else {
        CHECK(lay.joual.w > 1.0f && lay.joual.h > 1.0f);
        CHECK(!pg_hud_rect_overlap(&lay.score, &lay.joual, 0.05f));
    }
    if (!(toast && toast[0])) {
        CHECK(proche(lay.toast.w, 0.0f) && proche(lay.toast.h, 0.0f));
    } else {
        CHECK(lay.toast.w > 1.0f && lay.toast.h > 1.0f);
        CHECK(!pg_hud_rect_overlap(&lay.score, &lay.toast, 0.05f));
        /* Le panneau Mac tient le trophée le plus long, éventuellement réduit. */
        CHECK(lay.toast.w + 0.05f >= fminf(W - 40.0f * u, 640.0f * u) - 1.0f ||
              lay.toast.w + 0.05f >= W - 16.0f);
    }
    if (joual_on && toast && toast[0])
        CHECK(!pg_hud_rect_overlap(&lay.toast, &lay.joual, 0.05f));
    if (!joual_on && !(toast && toast[0]))
        CHECK(proche(lay.score.y, 18.0f * u));
}

static void test_play_hud_layout(void) {
    static const float sizes[][2] = {
        {960.0f, 640.0f},
        {1280.0f, 800.0f},
        {1440.0f, 900.0f},
        {1920.0f, 1080.0f},
        {2560.0f, 1440.0f},
        {640.0f, 900.0f},
    };
    char toast[160];
    int i, joual_on;
    trophee_le_plus_long(toast, (int)sizeof toast);
    CHECK(toast[0] != 0);
    CHECK(strstr(toast, "Trophée :") == toast);
    for (i = 0; i < 6; i++) {
        for (joual_on = 0; joual_on <= 1; joual_on++) {
            test_play_hud_un(sizes[i][0], sizes[i][1], joual_on, toast);
            test_play_hud_un(sizes[i][0], sizes[i][1], joual_on, "");
        }
    }
}

int main(void) {
    test_joual();
    test_commentateur();
    test_nibbles_textes();
    test_succes();
    test_lot2_succes();
    test_remontee_ralenti();
    test_nibbles_mort();
    test_play_hud_layout();
    if (g_fail) {
        fprintf(stderr, "%d verification(s) creatives en echec\n", g_fail);
        return 1;
    }
    printf("OK test_creatif\n");
    return 0;
}
