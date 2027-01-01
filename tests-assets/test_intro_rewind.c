/* Rejeu d'intro : intro-bed doit repartir du début dans la même session. */
#include "pg_clip.h"
#include "pong3d.h"

#include <stdio.h>
#include <string.h>

static int fail(const char *msg) {
    fprintf(stderr, "échec : %s\n", msg);
    return 1;
}

static void mix_until_silent(PgGame *g) {
    float buf[2048];
    int i;
    for (i = 0; i < 4000 && pg_clip_intro_playing(); i++) {
        memset(buf, 0, sizeof(buf));
        pg_clip_mix(buf, 1024, 48000, g);
    }
}

int main(void) {
    PgGame *g;
    float buf[256];
    if (pg_clip_boot() <= 0) return fail("aucun clip chargé");
    g = pg_game_create(7);
    if (!g) return fail("pg_game_create");

    pg_intro_start(g);
    memset(buf, 0, sizeof(buf));
    pg_clip_mix(buf, 64, 48000, g);
    if (!pg_clip_intro_playing()) {
        pg_game_destroy(g);
        pg_clip_shutdown();
        return fail("intro-bed silencieux dès le premier mix");
    }

    mix_until_silent(g);
    if (pg_clip_intro_playing()) {
        pg_game_destroy(g);
        pg_clip_shutdown();
        return fail("intro-bed ne se termine pas");
    }

    pg_debug_set_phase(g, PG_PHASE_TITLE);
    memset(buf, 0, sizeof(buf));
    pg_clip_mix(buf, 64, 48000, g);

    pg_intro_start(g);
    memset(buf, 0, sizeof(buf));
    pg_clip_mix(buf, 64, 48000, g);
    if (!pg_clip_intro_playing()) {
        pg_game_destroy(g);
        pg_clip_shutdown();
        return fail("intro-bed ne repart pas au rejeu");
    }

    pg_game_destroy(g);
    pg_clip_shutdown();
    printf("intro rewind : OK\n");
    return 0;
}
