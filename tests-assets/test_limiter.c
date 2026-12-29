/* Limiteur maître : transparence bit à bit, NaN/Inf, plafond, blocs, continuité. */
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

static int same_bits(float a, float b) { return memcmp(&a, &b, sizeof(float)) == 0; }

static int in_unit(float x) { return x >= -1.0f && x <= 1.0f; }

static int over_ceiling(float x) { return fabsf(x) > PG_LIMITER_CEIL; }

static void test_transparent(void) {
    float xs[] = {0.0f, -0.0f, 0.12f, -0.12f, 0.45f, -0.70f, 0.89f, -0.90f, 0.90f};
    int i;
    for (i = 0; i < (int)(sizeof(xs) / sizeof(xs[0])); i++) {
        float y = pg_limiter_sample(xs[i]);
        if (!same_bits(y, xs[i])) {
            fprintf(stderr, "échec : transparence bit à bit à %g\n", xs[i]);
            g_fails++;
        }
    }
}

static void test_nonfinite(void) {
    float nanv = nanf("");
    float pinf = INFINITY;
    float ninf = -INFINITY;
    if (!same_bits(pg_limiter_sample(nanv), 0.0f)) fail("NaN doit donner 0");
    if (!same_bits(pg_limiter_sample(pinf), 0.0f)) fail("+Inf doit donner 0");
    if (!same_bits(pg_limiter_sample(ninf), 0.0f)) fail("-Inf doit donner 0");
}

static void test_ceiling(void) {
    float xs[] = {0.91f, -0.91f, 1.0f, -1.0f, 2.5f, -4.0f, 8.0f, -8.0f, 32.0f, 1.0e20f, -1.0e20f};
    int i;
    for (i = 0; i < (int)(sizeof(xs) / sizeof(xs[0])); i++) {
        float y = pg_limiter_sample(xs[i]);
        if (!isfinite(y) || !in_unit(y) || over_ceiling(y)) {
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
    float x, prev, y, d;
    prev = pg_limiter_sample(-8.0f);
    for (x = -8.0f + step; x <= 8.0f; x += step) {
        y = pg_limiter_sample(x);
        d = fabsf(y - prev);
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
    if (!same_bits(y, PG_LIMITER_KNEE)) fail("genou non transparent");
    y = pg_limiter_sample(PG_LIMITER_KNEE + step);
    if (fabsf(y - PG_LIMITER_KNEE) > 2.0e-4f) fail("saut au genou");
}

static void mix_chunks(float *stereo, int frames, int chunk) {
    int off = 0;
    if (chunk <= 0) chunk = 1;
    while (off < frames) {
        int n = frames - off;
        if (n > chunk) n = chunk;
        pg_limiter_mix(stereo + off * 2, n);
        off += n;
    }
}

static void test_block_vs_chunks(void) {
    enum { FRAMES = 2048 };
    float src[FRAMES * 2];
    float whole[FRAMES * 2];
    float parts[FRAMES * 2];
    int chunks[] = {1, 7, 64, 513, 1024};
    int i, c;
    for (i = 0; i < FRAMES * 2; i++) {
        float t = (float)(i - FRAMES) / 97.0f;
        src[i] = t;
    }
    src[0] = 8.0f;
    src[1] = -8.0f;
    src[2] = 0.90f;
    src[3] = -0.12f;
    src[4] = INFINITY;
    src[5] = -INFINITY;
    src[6] = nanf("");
    memcpy(whole, src, sizeof(src));
    pg_limiter_mix(whole, FRAMES);
    for (c = 0; c < (int)(sizeof(chunks) / sizeof(chunks[0])); c++) {
        memcpy(parts, src, sizeof(src));
        mix_chunks(parts, FRAMES, chunks[c]);
        if (memcmp(whole, parts, sizeof(whole)) != 0) {
            fprintf(stderr, "échec : découpage %d différent du bloc entier\n", chunks[c]);
            g_fails++;
        }
    }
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
        if (!isfinite(limited[i]) || !in_unit(limited[i]) || over_ceiling(limited[i])) {
            fprintf(stderr, "échec : échantillon limité hors plafond (%g)\n", limited[i]);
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
    test_nonfinite();
    test_ceiling();
    test_continuity();
    test_block_vs_chunks();
    test_eight_voices();
    if (g_fails) return 1;
    printf("limiteur : OK\n");
    return 0;
}
