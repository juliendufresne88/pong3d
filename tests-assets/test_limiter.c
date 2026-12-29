/* Limiteur maître : transparence, plafond, continuité, 8 voix SFX. */
#include "pg_limiter.h"
#include "pg_sfx.h"
#include "pong3d.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_fails;

static void fail(const char *msg) {
    fprintf(stderr, "échec : %s\n", msg);
    g_fails++;
}

static int in_unit(float x) { return x >= -1.0f && x <= 1.0f; }

static void test_transparent(void) {
    float xs[] = {0.0f, 0.12f, -0.12f, 0.45f, -0.70f, 0.89f, -0.90f, 0.90f};
    int i;
    for (i = 0; i < (int)(sizeof(xs) / sizeof(xs[0])); i++) {
        float y = pg_limiter_sample(xs[i]);
        if (y != xs[i]) {
            fprintf(stderr, "échec : transparence à %g (sortie %g)\n", xs[i], y);
            g_fails++;
        }
    }
}

static void test_ceiling(void) {
    float xs[] = {0.91f, -0.91f, 1.0f, -1.0f, 2.5f, -4.0f, 8.0f, -8.0f, 32.0f};
    int i;
    for (i = 0; i < (int)(sizeof(xs) / sizeof(xs[0])); i++) {
        float y = pg_limiter_sample(xs[i]);
        if (!in_unit(y) || fabsf(y) > PG_LIMITER_CEIL + 1.0e-6f) {
            fprintf(stderr, "échec : plafond à %g (sortie %g)\n", xs[i], y);
            g_fails++;
        }
        if ((xs[i] > 0.0f && y <= 0.0f) || (xs[i] < 0.0f && y >= 0.0f)) {
            fprintf(stderr, "échec : signe inversé à %g (sortie %g)\n", xs[i], y);
            g_fails++;
        }
    }
}

static void test_continuity(void) {
    const float step = 1.0e-4f;
    float x, prev, y, d, maxd = 0.0f;
    prev = pg_limiter_sample(-8.0f);
    for (x = -8.0f + step; x <= 8.0f; x += step) {
        y = pg_limiter_sample(x);
        d = fabsf(y - prev);
        if (d > maxd) maxd = d;
        if (d > 2.0e-4f) {
            fprintf(stderr, "échec : saut de %g à x=%g\n", d, x);
            g_fails++;
            return;
        }
        if (y + 1.0e-7f < prev) {
            fprintf(stderr, "échec : limiteur non monotone à x=%g\n", x);
            g_fails++;
            return;
        }
        prev = y;
    }
    y = pg_limiter_sample(PG_LIMITER_KNEE);
    if (y != PG_LIMITER_KNEE) fail("genou non transparent");
    y = pg_limiter_sample(PG_LIMITER_KNEE + step);
    if (fabsf(y - PG_LIMITER_KNEE) > 2.0e-4f) fail("saut au genou");
    (void)maxd;
}

static void test_eight_voices(void) {
    float raw[2048 * 2];
    float limited[2048 * 2];
    int i, v, frames = 2048;
    float peak_raw = 0.0f, peak_lim = 0.0f;
    PgGame *g;

    if (pg_sfx_boot() <= 0) {
        fail("aucun clip SFX chargé");
        return;
    }
    g = pg_game_create(11);
    if (!g) {
        fail("pg_game_create");
        pg_sfx_shutdown();
        return;
    }
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);

    memset(raw, 0, sizeof(raw));
    for (v = 0; v < 8; v++) pg_sfx_play("pong3d/frappe_raquette", 1.0f);
    pg_sfx_mix(raw, frames, 48000, g);

    for (i = 0; i < frames * 2; i++) {
        float a = fabsf(raw[i]);
        if (a > peak_raw) peak_raw = a;
    }
    if (peak_raw <= 1.0f) {
        fprintf(stderr, "échec : 8 voix n'ont pas saturé (pic brut %g)\n", peak_raw);
        g_fails++;
    }

    memcpy(limited, raw, sizeof(raw));
    pg_limiter_mix(limited, frames);
    for (i = 0; i < frames * 2; i++) {
        float a = fabsf(limited[i]);
        if (a > peak_lim) peak_lim = a;
        if (!in_unit(limited[i]) || a > PG_LIMITER_CEIL + 1.0e-6f) {
            fprintf(stderr, "échec : échantillon limité hors bornes (%g)\n", limited[i]);
            g_fails++;
            break;
        }
    }

    pg_game_destroy(g);
    pg_sfx_shutdown();
    if (!g_fails)
        printf("limiteur 8 voix : pic brut %g, pic limité %g\n", peak_raw, peak_lim);
}

int main(void) {
    test_transparent();
    test_ceiling();
    test_continuity();
    test_eight_voices();
    if (g_fails) return 1;
    printf("limiteur : OK\n");
    return 0;
}
