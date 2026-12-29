/* Stress : mix concurrent, g_booted, et aucun chargement dans pg_clip_mix. */
#define _POSIX_C_SOURCE 200809L
#include "pg_clip.h"
#include "pg_sfx.h"
#include "pong3d.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static atomic_int g_mix_run;
static atomic_int g_mix_iters;
static PgGame *g_game;

static void *mix_thread(void *arg) {
    float buf[512];
    (void)arg;
    while (atomic_load(&g_mix_run)) {
        memset(buf, 0, sizeof(buf));
        pg_clip_mix(buf, 256, 48000, g_game);
        pg_sfx_mix(buf, 256, 48000, g_game);
        atomic_fetch_add(&g_mix_iters, 1);
    }
    return NULL;
}

static int wait_mix(int n) {
    int spins = 0;
    while (atomic_load(&g_mix_iters) < n) {
        if (++spins > 10000000) return 0;
    }
    return 1;
}

int main(void) {
    pthread_t mix;
    int i, cycle;
    g_game = pg_game_create(11);
    if (!g_game) {
        fprintf(stderr, "échec : pg_game_create\n");
        return 1;
    }
    pg_intro_start(g_game);
    for (cycle = 0; cycle < 4; cycle++) {
        atomic_store(&g_mix_iters, 0);
        atomic_store(&g_mix_run, 1);
        if (pthread_create(&mix, NULL, mix_thread, NULL) != 0) {
            fprintf(stderr, "échec : pthread_create\n");
            pg_game_destroy(g_game);
            return 1;
        }
        if (!wait_mix(8)) {
            fprintf(stderr, "échec : mix sans boot trop lent\n");
            atomic_store(&g_mix_run, 0);
            pthread_join(mix, NULL);
            pg_game_destroy(g_game);
            return 1;
        }
        if (pg_clip_count() != 0 || pg_sfx_count() != 0 || pg_clip_intro_playing()) {
            fprintf(stderr, "échec : pg_clip_mix a chargé des fichiers avant boot\n");
            atomic_store(&g_mix_run, 0);
            pthread_join(mix, NULL);
            pg_game_destroy(g_game);
            return 1;
        }
        pg_clip_boot();
        pg_sfx_attach(g_game);
        pg_sfx_boot();
        for (i = 0; i < 200; i++) {
            pg_sfx_play("pong3d/frappe_raquette", 0.4f);
            pg_sfx_tick(g_game);
            pg_clip_intro_rewind();
        }
        atomic_store(&g_mix_run, 0);
        pthread_join(mix, NULL);
        pg_sfx_shutdown();
        pg_clip_shutdown();
    }
    pg_game_destroy(g_game);
    printf("sfx stress : OK\n");
    return 0;
}
