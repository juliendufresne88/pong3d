#define _POSIX_C_SOURCE 200809L
/* Visages uniques de la foule.
 * Un spectateur = (salle, siège), le même ordre que FouleStand.seats (Swift) :
 * 12 rangées × 2 files, pas de 0,35 sur z ∈ [-D·0,42, D·0,42], D = 36.
 * La clé structurelle est une bijection : deux spectateurs diffèrent d'au moins
 * deux traits (parité), chacun d'un cran entier. Sel 0 partout sur le jeu complet ;
 * une clé déjà prise est refusée et le visage est régénéré (pg_face_audit / probe). */
#include "pong3d.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(PgFaceGPU) == 160, "PgFaceGPU : 40 flottants, tampon GPU");

enum {
    PG_FACE_ROWS = 12,
    PG_FACE_FILES = 2,
    PG_FACE_SPACE = 12 * 12 * 10 * 8 * 6, /* 69120 > spectateurs */
    PG_FACE_TAB = 262144
};

static const float kSkin[8][3] = {
    {0.96f, 0.84f, 0.74f}, {0.90f, 0.74f, 0.60f}, {0.83f, 0.64f, 0.48f}, {0.72f, 0.52f, 0.38f},
    {0.58f, 0.40f, 0.28f}, {0.45f, 0.30f, 0.20f}, {0.33f, 0.21f, 0.14f}, {0.22f, 0.14f, 0.10f}
};
static const float kHair[8][3] = {
    {0.07f, 0.05f, 0.04f}, {0.16f, 0.09f, 0.05f}, {0.33f, 0.18f, 0.09f}, {0.52f, 0.34f, 0.16f},
    {0.74f, 0.58f, 0.30f}, {0.52f, 0.20f, 0.10f}, {0.48f, 0.12f, 0.07f}, {0.78f, 0.76f, 0.72f}
};
static const float kIris[6][3] = {
    {0.28f, 0.16f, 0.08f}, {0.45f, 0.26f, 0.10f}, {0.22f, 0.42f, 0.24f},
    {0.25f, 0.42f, 0.62f}, {0.45f, 0.48f, 0.50f}, {0.36f, 0.28f, 0.12f}
};

/* Miroir de FouleCulture.skinWeights (clair → profond, somme 100). */
static const unsigned char kSkinW[PG_ARENA_COUNT][8] = {
    {10, 14, 16, 16, 14, 12, 10, 8}, {6, 12, 16, 16, 16, 14, 12, 8},
    {8, 14, 16, 16, 14, 12, 12, 8},  {6, 12, 16, 16, 16, 14, 12, 8},
    {8, 14, 16, 16, 14, 12, 12, 8},  {10, 14, 16, 16, 14, 12, 10, 8},
    {12, 16, 16, 16, 14, 12, 8, 6},  {8, 14, 16, 16, 16, 12, 10, 8},
    {2, 6, 12, 18, 22, 20, 14, 6},   {3, 8, 14, 18, 20, 18, 12, 7},
    {3, 8, 14, 18, 20, 18, 12, 7},   {4, 10, 16, 20, 20, 16, 10, 4},
    {2, 6, 12, 16, 22, 20, 14, 8},   {18, 26, 22, 14, 8, 6, 4, 2},
    {14, 22, 22, 16, 10, 8, 5, 3},   {16, 24, 22, 16, 10, 6, 4, 2},
    {8, 16, 20, 18, 14, 12, 8, 4},   {14, 22, 22, 16, 12, 8, 4, 2},
    {12, 18, 18, 16, 14, 10, 8, 4},  {8, 14, 16, 16, 14, 12, 12, 8},
    {8, 14, 16, 16, 14, 12, 12, 8},  {10, 16, 16, 16, 14, 12, 10, 6},
    {10, 16, 18, 16, 14, 12, 8, 6},  {12, 18, 18, 16, 14, 10, 8, 4},
    {12, 18, 18, 16, 14, 10, 8, 4},  {10, 16, 18, 16, 14, 12, 8, 6},
    {14, 20, 18, 16, 12, 10, 6, 4}
};
static const unsigned char kHairW[PG_ARENA_COUNT][8] = {
    {18, 18, 16, 12, 12, 8, 6, 10}, {22, 20, 16, 12, 12, 6, 4, 8},
    {16, 16, 14, 12, 18, 8, 6, 10}, {20, 18, 16, 12, 14, 8, 4, 8},
    {16, 16, 14, 12, 16, 8, 6, 12}, {18, 18, 16, 14, 10, 8, 6, 10},
    {12, 16, 16, 14, 14, 12, 8, 8}, {16, 18, 16, 14, 16, 8, 4, 8},
    {42, 28, 14, 6, 2, 2, 1, 5},    {38, 28, 16, 8, 2, 2, 1, 5},
    {36, 26, 16, 8, 3, 3, 2, 6},    {34, 26, 18, 10, 4, 2, 1, 5},
    {44, 28, 12, 6, 2, 2, 1, 5},    {8, 14, 18, 16, 22, 8, 6, 8},
    {14, 18, 18, 14, 14, 8, 6, 8},  {10, 16, 18, 16, 18, 8, 6, 8},
    {28, 24, 18, 10, 6, 4, 4, 6},   {16, 20, 18, 14, 12, 6, 4, 10},
    {14, 18, 18, 14, 10, 12, 8, 6}, {16, 16, 14, 12, 16, 8, 6, 12},
    {16, 18, 16, 12, 12, 8, 6, 12}, {12, 16, 16, 14, 20, 8, 6, 8},
    {14, 18, 16, 14, 16, 8, 6, 8},  {12, 16, 16, 14, 14, 12, 8, 8},
    {12, 16, 16, 14, 14, 12, 8, 8}, {14, 16, 16, 14, 18, 8, 6, 8},
    {16, 18, 16, 14, 12, 10, 6, 8}
};
static const unsigned char kTexW[PG_ARENA_COUNT][5] = {
    {28, 24, 22, 16, 10}, {30, 24, 20, 16, 10}, {26, 24, 22, 16, 12}, {30, 26, 20, 14, 10},
    {26, 24, 22, 16, 12}, {28, 24, 22, 16, 10}, {30, 26, 20, 14, 10}, {28, 26, 20, 14, 12},
    {48, 32, 12, 4, 4},   {46, 32, 14, 4, 4},   {42, 30, 16, 6, 6},   {44, 32, 14, 5, 5},
    {50, 30, 12, 4, 4},   {52, 30, 10, 2, 6},   {46, 32, 12, 4, 6},   {48, 32, 12, 3, 5},
    {40, 32, 16, 6, 6},   {48, 30, 12, 4, 6},   {34, 28, 18, 12, 8},  {28, 24, 22, 16, 10},
    {28, 24, 22, 16, 10}, {32, 26, 20, 12, 10}, {32, 26, 20, 12, 10}, {34, 28, 18, 12, 8},
    {34, 28, 18, 12, 8},  {32, 28, 18, 12, 10}, {36, 28, 16, 10, 10}
};
/* Brun, ambre, vert, bleu, gris, noisette. US, MX, RU, CA. */
static const unsigned char kIrisW[4][6] = {
    {40, 12, 14, 18, 8, 8},
    {72, 14, 4, 2, 2, 6},
    {22, 8, 16, 28, 16, 10},
    {38, 12, 14, 18, 8, 10}
};

static uint32_t *g_codes;
static int g_tab_on;

static uint32_t fh(uint32_t a, uint32_t b) {
    uint32_t x = a + b * 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float sat(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static float sqf(float v) { return v * v; }
static float u01(uint32_t h) { return (float)(h & 0x00FFFFFFu) / (float)0x01000000u; }

static int nation_of(int arena) {
    if (arena < 8) return 0;
    if (arena < 13) return 1;
    if (arena < 18) return 2;
    return 3;
}

static int pick_w(uint32_t h, const unsigned char *w, int n) {
    int r = (int)(h % 100u), acc = 0, i;
    for (i = 0; i < n; i++) {
        acc += w[i];
        if (r < acc) return i;
    }
    return n - 1;
}

int pg_face_slots_per_file(void) {
    const float D = 36.0f;
    const float step = 0.35f;
    float z0 = -D * 0.42f;
    float z1 = D * 0.42f;
    float z = z0 + step * 0.5f;
    int n = 0;
    while (z < z1) {
        n++;
        z += step;
    }
    return n;
}

int pg_face_seats_per_arena(void) {
    return pg_face_slots_per_file() * PG_FACE_ROWS * PG_FACE_FILES;
}
int pg_face_max_simultaneous(void) { return pg_face_seats_per_arena(); }
int pg_face_spectator_count(void) { return pg_face_seats_per_arena() * PG_ARENA_COUNT; }

static uint32_t permute(uint32_t id, int salt) {
    uint64_t x = (uint64_t)id + (uint64_t)(unsigned)salt * 0x9E3779B9ull;
    return (uint32_t)((x * 10007ull + 17ull) % (uint64_t)PG_FACE_SPACE);
}

static void decode_free(uint32_t code, int d[5]) {
    d[0] = (int)(code % 12u); code /= 12u;
    d[1] = (int)(code % 12u); code /= 12u;
    d[2] = (int)(code % 10u); code /= 10u;
    d[3] = (int)(code % 8u); code /= 8u;
    d[4] = (int)(code % 6u);
}

static int parity_of(const int d[5]) {
    return (d[0] + d[1] + d[2] + d[3] + d[4]) & 1;
}

static uint32_t pack_free(const int d[5]) {
    return (uint32_t)((((d[0] * 12 + d[1]) * 10 + d[2]) * 8 + d[3]) * 6 + d[4]);
}

static int code_slot(uint32_t code) {
    uint32_t i = code * 0x9E3779B1u;
    return (int)(i & (PG_FACE_TAB - 1));
}

static int code_has(uint32_t code) {
    int i, n;
    if (!g_codes) return 0;
    i = code_slot(code);
    for (n = 0; n < 64; n++) {
        uint32_t v = g_codes[i];
        if (v == 0xFFFFFFFFu) return 0;
        if (v == code) return 1;
        i = (i + 1) & (PG_FACE_TAB - 1);
    }
    return 1;
}

static void code_put(uint32_t code) {
    int i = code_slot(code);
    for (;;) {
        if (g_codes[i] == 0xFFFFFFFFu || g_codes[i] == code) {
            g_codes[i] = code;
            return;
        }
        i = (i + 1) & (PG_FACE_TAB - 1);
    }
}

static float jitter(float step, float u) {
    return (u - 0.5f) * step * 0.55f;
}

static void mix3(float *o, const float *a, const float *b, float t) {
    int i;
    for (i = 0; i < 3; i++) o[i] = a[i] + (b[i] - a[i]) * t;
}

static void fill(uint32_t id, int salt, PgFace *out) {
    int d[5], browBit, arena, seat, seats, nation, skinI, hairI, texI, irisI;
    uint32_t code, h0, h1, h2, h3;
    float step, u, skin[3], hair[3];
    const float gray[3] = {0.75f, 0.73f, 0.70f};
    PgFaceGPU *g;

    memset(out, 0, sizeof *out);
    code = permute(id, salt);
    decode_free(code, d);
    browBit = parity_of(d);
    seats = pg_face_seats_per_arena();
    arena = (int)(id / (uint32_t)seats);
    seat = (int)(id % (uint32_t)seats);
    if (arena < 0 || arena >= PG_ARENA_COUNT) arena = 0;
    nation = nation_of(arena);
    h0 = fh(id, 0xF00Du ^ (uint32_t)salt * 0x51u);
    h1 = fh(h0, 0xA11u + (uint32_t)seat);
    h2 = fh(h0, 0xBEEFu);
    h3 = fh(h1, 0xC0FFu ^ (uint32_t)arena * 17u);

    out->code = code;
    out->q[0] = (uint8_t)(d[0] * 2);
    out->q[1] = (uint8_t)(d[1] * 2);
    out->q[2] = (uint8_t)(d[2] * 2);
    out->q[3] = (uint8_t)(d[3] * 2);
    out->q[4] = (uint8_t)(d[4] * 2);
    out->q[5] = (uint8_t)(browBit * 2);
    out->key = (uint64_t)code
        | ((uint64_t)out->q[5] << 32)
        | ((uint64_t)(h2 & 255u) << 40)
        | ((uint64_t)(h3 & 255u) << 48)
        | ((uint64_t)(unsigned)salt << 56);

    g = &out->gpu;
    step = 1.f / 11.f;
    g->face_w = sat(d[0] * step + jitter(step, u01(h0)));
    step = 1.f / 11.f;
    g->jaw = sat(d[1] * step + jitter(step, u01(h0 >> 3)));
    step = 1.f / 9.f;
    g->cheek = sat(d[2] * step + jitter(step, u01(h1)));
    g->ear = sat(0.15f + u01(h1 >> 4) * 0.8f);
    step = 1.f / 7.f;
    g->nose_w = sat(d[3] * step + jitter(step, u01(h1 >> 8)));
    g->nose_h = sat((7 - d[3]) * step + jitter(step, u01(h2)));
    g->nose_bridge = sat(u01(h2 >> 5) * 0.85f + g->nose_h * 0.15f);
    g->nostril = sat(0.25f + g->nose_w * 0.6f + (u01(h2 >> 9) - 0.5f) * 0.1f);
    step = 1.f / 5.f;
    g->eye_size = sat(d[4] * step + jitter(step, u01(h2 >> 11)));
    g->eye_gap = sat(u01(h3) * 0.75f + (float)(d[4] & 1) * 0.2f);
    g->eye_tilt = sat((u01(h3 >> 4) - 0.35f) * 0.9f + 0.35f);
    g->pupil = sat(0.25f + u01(h3 >> 8) * 0.6f);

    /* Deux familles de sourcils, séparées, plus une variation interne. */
    g->brow_shape = sat(browBit * 0.58f + u01(fh(h0, 3u)) * 0.34f);
    g->brow_thick = sat(0.15f + u01(fh(h0, 4u)) * 0.85f);
    g->brow_dense = sat(0.25f + u01(fh(h0, 5u)) * 0.75f);
    g->brow_shift = sat(u01(fh(h0, 6u)));

    g->mouth_w = sat(0.15f + u01(fh(h1, 7u)) * 0.8f);
    g->lip_full = sat(0.12f + u01(fh(h1, 8u)) * 0.82f);
    g->lip_gloss = sat(0.15f + u01(fh(h1, 9u)) * 0.8f);
    g->expression = (float)(fh(h1, 11u) % 8u);
    g->phase = u01(fh(h2, 12u)) * 6.2831853f;

    skinI = pick_w(fh(id, 21u), kSkinW[arena], 8);
    out->skin_bin = (uint8_t)skinI;
    u = u01(fh(id, 22u));
    mix3(skin, kSkin[skinI], kSkin[skinI < 7 ? skinI + 1 : skinI], u * 0.65f);
    g->skin_r = sat(skin[0]);
    g->skin_g = sat(skin[1]);
    g->skin_b = sat(skin[2]);
    g->age = sat(powf(u01(fh(id, 23u)), 1.35f));

    hairI = pick_w(fh(id, 24u), kHairW[arena], 8);
    u = u01(fh(id, 25u));
    mix3(hair, kHair[hairI], kHair[hairI < 7 ? hairI + 1 : hairI], u * 0.45f);
    if (g->age > 0.62f) {
        float t = sat((g->age - 0.62f) / 0.38f);
        hair[0] = hair[0] + (gray[0] - hair[0]) * t;
        hair[1] = hair[1] + (gray[1] - hair[1]) * t;
        hair[2] = hair[2] + (gray[2] - hair[2]) * t;
    }
    g->hair_r = sat(hair[0]);
    g->hair_g = sat(hair[1]);
    g->hair_b = sat(hair[2]);
    texI = pick_w(fh(id, 26u), kTexW[arena], 5);
    g->hair_style = (float)texI;
    g->hair_len = sat(texI >= 4 ? 0.08f + u01(h3) * 0.12f : 0.25f + u01(fh(id, 27u)) * 0.75f);

    {
        unsigned b = fh(id, 28u) % 100u;
        /* Rasé, barbe de trois jours, courte, pleine, moustache, bouc. */
        if (b < 48) g->beard = 0.f;
        else if (b < 62) g->beard = 1.f;
        else if (b < 76) g->beard = 2.f;
        else if (b < 86) g->beard = 3.f;
        else if (b < 94) g->beard = 4.f;
        else g->beard = 5.f;
    }
    {
        float lk = 0.22f + 0.40f * u01(fh(id, 29u));
        g->lip_r = sat(g->skin_r * (1.f - lk) + 0.55f * lk);
        g->lip_g = sat(g->skin_g * (1.f - lk) + 0.16f * lk);
        g->lip_b = sat(g->skin_b * (1.f - lk) + 0.18f * lk);
    }
    irisI = pick_w(fh(id, 30u), kIrisW[nation], 6);
    u = u01(fh(id, 31u));
    g->iris_r = sat(kIris[irisI][0] * (0.85f + 0.3f * u));
    g->iris_g = sat(kIris[irisI][1] * (0.85f + 0.3f * (1.f - u)));
    g->iris_b = sat(kIris[irisI][2]);
    {
        unsigned gz = fh(id, 32u) % 100u;
        if (gz < 78) g->glasses = 0.f;
        else if (gz < 88) g->glasses = 1.f;
        else if (gz < 96) g->glasses = 2.f;
        else g->glasses = 3.f;
    }
    {
        unsigned ac = fh(id, 33u) % 100u;
        g->accessory = ac < 88 ? 0.f : (ac < 96 ? 1.f : 2.f);
    }
    g->seed = u01(fh(id, 34u));
    out->salt = (uint8_t)salt;
}

void pg_face_make(int arena, int seat, PgFace *out) {
    int seats, salt;
    uint32_t id;
    if (!out) return;
    seats = pg_face_seats_per_arena();
    if (arena < 0 || arena >= PG_ARENA_COUNT || seat < 0 || seat >= seats) {
        memset(out, 0, sizeof *out);
        return;
    }
    id = (uint32_t)arena * (uint32_t)seats + (uint32_t)seat;
    for (salt = 0; salt < 8; salt++) {
        fill(id, salt, out);
        if (!g_tab_on || !code_has(out->code)) break;
    }
    out->salt = (uint8_t)salt;
}

uint64_t pg_face_key(const PgFace *f) { return f ? f->key : 0; }

int pg_face_distance(const PgFace *a, const PgFace *b) {
    int i, s = 0;
    if (!a || !b) return 0;
    for (i = 0; i < 6; i++) s += abs((int)a->q[i] - (int)b->q[i]);
    return s;
}

static int tab_begin(void) {
    int i;
    g_codes = (uint32_t *)malloc((size_t)PG_FACE_TAB * sizeof(uint32_t));
    if (!g_codes) return 0;
    for (i = 0; i < PG_FACE_TAB; i++) g_codes[i] = 0xFFFFFFFFu;
    g_tab_on = 1;
    return 1;
}

static void tab_end(void) {
    g_tab_on = 0;
    free(g_codes);
    g_codes = NULL;
}

int pg_face_audit(PgFaceStats *st) {
    int seats, total, i, min_d, collisions, salts, unique, ok;
#ifdef _WIN32
    clock_t t0 = clock(), t1;
#else
    struct timespec t0, t1;
#endif
    if (!st) return 0;
    memset(st, 0, sizeof *st);
    seats = pg_face_seats_per_arena();
    total = seats * PG_ARENA_COUNT;
    st->seats = seats;
    st->simultaneous = seats;
    st->spectators = total;
    if (!tab_begin()) return 0;
#ifndef _WIN32
    clock_gettime(CLOCK_MONOTONIC, &t0);
#endif
    unique = 0;
    collisions = 0;
    salts = 0;
    min_d = 99;
    ok = 1;
    for (i = 0; i < total; i++) {
        PgFace f;
        int arena = i / seats, seat = i % seats, dim, delta;
        int d0[5];
        pg_face_make(arena, seat, &f);
        if (f.salt > 0) salts++;
        if (g_tab_on && code_has(f.code)) {
            collisions++;
            ok = 0;
            continue;
        }
        if (f.gpu.skin_r < 0.f || f.gpu.skin_r > 1.f || f.gpu.skin_g < 0.f || f.gpu.skin_g > 1.f
            || f.gpu.skin_b < 0.f || f.gpu.skin_b > 1.f || f.gpu.age < 0.f || f.gpu.age > 1.f)
            ok = 0;
        decode_free(f.code, d0);
        for (dim = 0; dim < 5; dim++) {
            for (delta = -2; delta <= 2; delta++) {
                int d1[5], dist, p0, p1, k;
                uint32_t ncode;
                if (delta == 0) continue;
                for (k = 0; k < 5; k++) d1[k] = d0[k];
                d1[dim] += delta;
                if (d1[dim] < 0) continue;
                if (dim == 0 || dim == 1) { if (d1[dim] > 11) continue; }
                else if (dim == 2) { if (d1[dim] > 9) continue; }
                else if (dim == 3) { if (d1[dim] > 7) continue; }
                else if (d1[dim] > 5) continue;
                ncode = pack_free(d1);
                if (!code_has(ncode)) continue;
                p0 = parity_of(d0);
                p1 = parity_of(d1);
                dist = abs(delta) * 2 + abs(p1 - p0) * 2;
                if (dist > 0 && dist < min_d) min_d = dist;
            }
        }
        code_put(f.code);
        unique++;
    }
#ifdef _WIN32
    t1 = clock();
    tab_end();
    st->unique_faces = unique;
    st->collisions = collisions;
    st->salts = salts;
    st->min_distance = min_d;
    st->milliseconds = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;
#else
    clock_gettime(CLOCK_MONOTONIC, &t1);
    tab_end();
    st->unique_faces = unique;
    st->collisions = collisions;
    st->salts = salts;
    st->min_distance = min_d;
    st->milliseconds = (double)(t1.tv_sec - t0.tv_sec) * 1000.0
        + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
#endif
    if (unique != total || collisions != 0 || salts != 0 || min_d < 4) ok = 0;
    return ok;
}

int pg_face_rejection_probe(void) {
    PgFace a, b;
    int ok;
    pg_face_make(0, 0, &a);
    if (!tab_begin()) return 0;
    code_put(a.code);
    pg_face_make(0, 0, &b);
    ok = b.salt >= 1 && b.key != a.key && b.code != a.code;
    tab_end();
    pg_face_make(0, 0, &a);
    return ok && a.salt == 0;
}

float pg_face_mean_skin_luma(int arena) {
    int n = pg_face_seats_per_arena(), i;
    double s = 0.0;
    if (arena < 0 || arena >= PG_ARENA_COUNT) return 0.f;
    for (i = 0; i < n; i++) {
        PgFace f;
        pg_face_make(arena, i, &f);
        s += 0.2126 * f.gpu.skin_r + 0.7152 * f.gpu.skin_g + 0.0722 * f.gpu.skin_b;
    }
    return (float)(s / (double)n);
}

/* ---- planche de contact (PPM) ---- */

static float hash2(int x, int y, float seed) {
    unsigned h = (unsigned)(x * 374761393 + y * 668265263) ^ (unsigned)(seed * 4096.f);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)(h & 0xFFFFu) / 65535.f;
}

static void put_px(uint8_t *img, int W, int H, int x, int y, float r, float g, float b) {
    int i;
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    i = (y * W + x) * 3;
    img[i] = (uint8_t)(sat(r) * 255.f + 0.5f);
    img[i + 1] = (uint8_t)(sat(g) * 255.f + 0.5f);
    img[i + 2] = (uint8_t)(sat(b) * 255.f + 0.5f);
}

static void paint_face(uint8_t *img, int W, int H, int x0, int y0, int cell, const PgFace *face) {
    const PgFaceGPU *g = &face->gpu;
    int x, y;
    float expr = g->expression;
    float smile = (expr < 0.5f || (expr > 1.5f && expr < 2.5f) || (expr > 3.5f && expr < 4.5f)) ? 0.7f : 0.15f;
    float open = (expr < 2.5f || (expr > 5.5f && expr < 6.5f)) ? (expr < 1.5f ? 0.55f : 0.25f) : 0.05f;
    if (expr > 6.5f) { smile = 0.1f; open = 0.02f; }
    for (y = 1; y < cell - 5; y++) {
        for (x = 1; x < cell - 1; x++) {
            float u = ((x + 0.5f) / (float)cell - 0.5f) * 2.2f;
            float v = (0.52f - (y + 0.5f) / (float)cell) * 2.25f;
            float hw = 0.74f + (g->face_w - 0.5f) * 0.22f;
            float jawN = sat((-v - 0.02f) / 0.75f);
            float half = hw * (1.f - jawN * (0.32f - g->jaw * 0.22f));
            float cheekB = expf(-(v * v) * 14.f) * g->cheek * 0.06f;
            float hh = 0.98f;
            float e2, edge, pr, pg, pb, nd, pore;
            float eyeY, gap, eyeR, elx, ely, erx, ery;
            half += cheekB;
            e2 = (u * u) / (half * half) + (v * v) / (hh * hh);
            if (e2 > 1.02f) {
                float ear = expf(-sqf(fabsf(u) - (half + 0.08f)) / 0.01f - sqf(v - 0.02f) / 0.05f);
                if (ear < 0.25f) continue;
                pr = g->skin_r * 0.8f; pg = g->skin_g * 0.72f; pb = g->skin_b * 0.68f;
                put_px(img, W, H, x0 + x, y0 + y, pr, pg, pb);
                continue;
            }
            edge = sat((1.02f - e2) * 6.f);
            pore = hash2(x, y, g->seed);
            pr = g->skin_r * (0.90f + 0.10f * pore);
            pg = g->skin_g * (0.90f + 0.10f * pore);
            pb = g->skin_b * (0.90f + 0.10f * pore);
            if (g->age > 0.35f) {
                float fore = fabsf(sinf((v - 0.32f) * (24.f + g->age * 16.f)));
                fore *= (v > 0.28f && v < 0.55f && fabsf(u) < 0.4f) ? g->age : 0.f;
                pr *= 1.f - 0.22f * fore; pg *= 1.f - 0.22f * fore; pb *= 1.f - 0.22f * fore;
            }
            eyeY = 0.12f + (g->eye_tilt - 0.4f) * 0.08f;
            gap = 0.20f + g->eye_gap * 0.12f;
            eyeR = 0.055f + g->eye_size * 0.03f;
            elx = u + gap; ely = v - eyeY; erx = u - gap; ery = v - eyeY;
            {
                float socket = expf(-(elx * elx + ely * ely) / (eyeR * eyeR * 2.2f));
                socket = fmaxf(socket, expf(-(erx * erx + ery * ery) / (eyeR * eyeR * 2.2f)));
                pr *= 1.f - 0.45f * socket; pg *= 1.f - 0.5f * socket; pb *= 1.f - 0.55f * socket;
            }
            {
                float nsx = 0.05f + g->nose_w * 0.05f, nsy = 0.12f + g->nose_h * 0.06f;
                float nx = u, ny = v - 0.02f;
                float nose = expf(-(nx * nx) / (nsx * nsx) - (ny * ny) / (nsy * nsy));
                pr += nose * 0.05f; pg += nose * 0.03f; pb += nose * 0.02f;
                if (fabsf(u) < 0.015f + g->nose_w * 0.012f && v < 0.18f && v > -0.06f) {
                    pr *= 0.78f; pg *= 0.76f; pb *= 0.74f;
                }
                if (fabsf(u) > 0.02f && fabsf(u) < 0.07f + g->nostril * 0.03f && v < 0.0f && v > -0.08f) {
                    pr *= 0.55f; pg *= 0.5f; pb *= 0.48f;
                }
            }
            if (hypotf(elx, ely) < eyeR || hypotf(erx, ery) < eyeR) {
                float ir = eyeR * 0.55f, pu = ir * (0.4f + g->pupil * 0.15f);
                pr = 0.93f; pg = 0.91f; pb = 0.88f;
                if (hypotf(elx, ely) < ir || hypotf(erx, ery) < ir) {
                    pr = g->iris_r; pg = g->iris_g; pb = g->iris_b;
                }
                if (hypotf(elx, ely) < pu || hypotf(erx, ery) < pu) {
                    pr = 0.02f; pg = 0.015f; pb = 0.01f;
                }
                if (hypotf(elx - eyeR * 0.25f, ely - eyeR * 0.25f) < eyeR * 0.12f
                    || hypotf(erx - eyeR * 0.25f, ery - eyeR * 0.25f) < eyeR * 0.12f) {
                    pr = 1.f; pg = 1.f; pb = 1.f;
                }
            }
            {
                float browY = eyeY + 0.10f + g->brow_shape * 0.05f + fabsf(u) * (g->brow_shape - 0.4f) * 0.08f;
                float band = expf(-sqf(v - browY) / sqf(0.012f + g->brow_thick * 0.016f));
                if (fabsf(fabsf(u) - gap) < 0.12f && hash2(x / 2, y / 2, g->seed) < 0.35f + g->brow_dense * 0.6f) {
                    float k = sat(band);
                    pr = pr * (1 - k) + g->hair_r * 0.7f * k;
                    pg = pg * (1 - k) + g->hair_g * 0.7f * k;
                    pb = pb * (1 - k) + g->hair_b * 0.7f * k;
                }
            }
            {
                float mouthY = -0.30f - g->lip_full * 0.03f + smile * (u * u * 1.4f);
                float mw = 0.10f + g->mouth_w * 0.08f;
                float mh = 0.03f + g->lip_full * 0.02f + open * 0.04f;
                float mx = u / mw, my = (v - mouthY) / mh;
                if (mx * mx + my * my < 1.f) {
                    float k = 0.9f;
                    if (open > 0.2f && mx * mx / 0.5f + sqf(v - mouthY) / (0.01f + open * 0.02f) < 1.f) {
                        pr = 0.08f; pg = 0.03f; pb = 0.03f;
                    } else {
                        pr = pr * (1 - k) + g->lip_r * k;
                        pg = pg * (1 - k) + g->lip_g * k;
                        pb = pb * (1 - k) + g->lip_b * k;
                        pr += g->lip_gloss * 0.15f;
                        pg += g->lip_gloss * 0.08f;
                        pb += g->lip_gloss * 0.08f;
                    }
                }
            }
            if (g->beard >= 1.f && v < 0.05f) {
                float k = 0.f;
                if (g->beard < 1.5f) k = sat(-v * 2.f) * (0.35f + 0.25f * pore);
                else if (g->beard < 2.5f) k = sat(0.15f - v) * 0.8f;
                else if (g->beard < 3.5f) k = sat(0.2f - v) * 0.92f;
                else if (g->beard < 4.5f) k = expf(-sqf(v + 0.28f) / 0.008f) * sat(1.f - fabsf(u) / 0.2f);
                else k = fmaxf(expf(-sqf(v + 0.28f) / 0.006f) * sat(1.f - fabsf(u) / 0.12f),
                               expf(-sqf(v + 0.5f) / 0.02f) * sat(1.f - fabsf(u) / 0.14f));
                pr = pr * (1 - k) + g->hair_r * k;
                pg = pg * (1 - k) + g->hair_g * k;
                pb = pb * (1 - k) + g->hair_b * k;
            }
            if (v > 0.42f - g->hair_len * 0.08f && g->hair_style < 3.5f) {
                float k = sat((v - (0.42f - g->hair_len * 0.08f)) * 3.f);
                if (g->hair_style > 1.5f) k *= 0.65f + 0.35f * hash2(x / 3, y / 3, g->seed);
                pr = pr * (1 - k) + g->hair_r * k;
                pg = pg * (1 - k) + g->hair_g * k;
                pb = pb * (1 - k) + g->hair_b * k;
            }
            if (g->glasses > 0.5f) {
                float rad = eyeR * 1.7f;
                float ring = fabsf(hypotf(elx, ely) - rad);
                ring = fminf(ring, fabsf(hypotf(erx, ery) - rad));
                if (ring < 0.012f || (fabsf(v - eyeY) < 0.008f && fabsf(u) < gap)) {
                    pr = 0.05f; pg = 0.05f; pb = 0.06f;
                }
                if (g->glasses > 2.5f && (hypotf(elx, ely) < rad || hypotf(erx, ery) < rad)) {
                    pr *= 0.35f; pg *= 0.38f; pb *= 0.42f;
                }
            }
            nd = sat(0.42f + 0.38f * v + 0.12f * -u);
            {
                float sh = 1.f - nd;
                pr = pr * nd + pr * 1.05f * sh * 0.45f;
                pg = pg * nd + pg * 0.42f * sh * 0.45f;
                pb = pb * nd + pb * 0.30f * sh * 0.45f;
            }
            pr *= edge; pg *= edge; pb *= edge;
            put_px(img, W, H, x0 + x, y0 + y, pr, pg, pb);
        }
    }
}

int pg_face_write_sheet(const char *path, int cols, int rows, int cell, int variant) {
    int W, H, r, c, seats, n;
    uint8_t *img;
    FILE *fp;
    if (!path || cols < 1 || rows < 1 || cell < 16) return -1;
    seats = pg_face_seats_per_arena();
    W = cols * cell;
    H = rows * cell;
    img = (uint8_t *)malloc((size_t)W * (size_t)H * 3u);
    if (!img) return -1;
    for (n = 0; n < W * H * 3; n += 3) {
        img[n] = 18; img[n + 1] = 22; img[n + 2] = 32;
    }
    /* Gros plan : un exemplaire par type de barbe, plus lunettes et un visage âgé. */
    int exemplars[16];
    int nEx = 0;
    if (variant == 1) {
        int need = cols * rows;
        int gotBeard[6] = {0, 0, 0, 0, 0, 0};
        int gotGlass = 0, gotOld = 0;
        int arena, seat;
        if (need > 16) need = 16;
        for (arena = 0; arena < PG_ARENA_COUNT && nEx < need; arena++) {
            for (seat = 0; seat < seats && nEx < need; seat += 5) {
                PgFace probe;
                int b;
                pg_face_make(arena, seat, &probe);
                b = (int)(probe.gpu.beard + 0.5f);
                if (b >= 0 && b < 6 && !gotBeard[b]) {
                    gotBeard[b] = 1;
                    exemplars[nEx++] = arena * seats + seat;
                    continue;
                }
                if (!gotGlass && probe.gpu.glasses > 0.5f) {
                    gotGlass = 1;
                    exemplars[nEx++] = arena * seats + seat;
                    continue;
                }
                if (!gotOld && probe.gpu.age > 0.72f) {
                    gotOld = 1;
                    exemplars[nEx++] = arena * seats + seat;
                }
            }
        }
        while (nEx < need) {
            exemplars[nEx] = (nEx * 997) % (seats * PG_ARENA_COUNT);
            nEx++;
        }
    }
    for (r = 0; r < rows; r++) {
        for (c = 0; c < cols; c++) {
            PgFace f;
            int i = r * cols + c;
            int arena, seat;
            if (variant == 1) {
                int id = exemplars[i];
                arena = id / seats;
                seat = id % seats;
            } else {
                arena = i % PG_ARENA_COUNT;
                seat = (i * 7919) % seats;
            }
            pg_face_make(arena, seat, &f);
            paint_face(img, W, H, c * cell, r * cell, cell, &f);
        }
    }
    fp = fopen(path, "wb");
    if (!fp) { free(img); return -1; }
    fprintf(fp, "P6\n%d %d\n255\n", W, H);
    if (fwrite(img, 1, (size_t)W * (size_t)H * 3u, fp) != (size_t)W * (size_t)H * 3u) {
        fclose(fp); free(img); return -1;
    }
    fclose(fp);
    free(img);
    return 0;
}

#ifdef PG_FACE_SHEET
int main(int argc, char **argv) {
    const char *a = argc > 1 ? argv[1] : "faces-contact.ppm";
    const char *b = argc > 2 ? argv[2] : "faces-closeup.ppm";
    PgFaceStats st;
    int rc = 0;
    if (pg_face_write_sheet(a, 12, 8, 96, 0) != 0) rc = 1;
    if (pg_face_write_sheet(b, 4, 2, 320, 1) != 0) rc = 1;
    if (!pg_face_audit(&st)) rc = 1;
    printf("visages uniques : %d / %d spectateurs (max %d, distance %d)\n",
           st.unique_faces, st.spectators, st.simultaneous, st.min_distance);
    printf("planches : %s %s\n", a, b);
    return rc;
}
#endif
