/* Drapeaux de table — port C de macos/Sources/Pong3D/SectionTables.swift.
 * Plateau : hampe côté caméra (z = +L/2), haut du drapeau à gauche (x < 0).
 * Couches entre y = -0,045 et -0,005 ; le plateau (boîte 0) est abaissé à -0,05. */
#include "table_flags.h"

#include <math.h>
#include <string.h>

enum { SH_RECT = 0, SH_BAR, SH_STAR, SH_DISC };
enum { MAX_SHAPES = 160 };

typedef struct {
    unsigned char kind;
    unsigned char layer;
    unsigned int color;
    float a, b, c, d, e;
} FlagShape;

typedef struct {
    const char *name;
    unsigned int base, line, rail_top, rail_low;
    int shape0, nshapes;
} FlagDef;

static const unsigned int WHT = 0xF4F4F4u;
static const unsigned int DARK = 0x1A1A2Au;

static FlagShape g_pool[27 * MAX_SHAPES];
static FlagDef g_flags[27];
static int g_ready;
static int g_build_n;

static FlagShape g_build[MAX_SHAPES];

static void hex_rgb(unsigned int h, float rgb[3]) {
    rgb[0] = (float)((h >> 16) & 0xFFu) / 255.0f;
    rgb[1] = (float)((h >> 8) & 0xFFu) / 255.0f;
    rgb[2] = (float)(h & 0xFFu) / 255.0f;
}

static void readable(unsigned int h, float rgb[3]) {
    float lum;
    hex_rgb(h, rgb);
    lum = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];
    if (lum > 0.7f) {
        float k = 0.68f / lum;
        rgb[0] *= k * 1.00f;
        rgb[1] *= k * 0.99f;
        rgb[2] *= k * 0.96f;
    } else {
        rgb[0] *= 0.9f;
        rgb[1] *= 0.9f;
        rgb[2] *= 0.9f;
    }
}

static void emit(int kind, float a, float b, float c, float d, float e, unsigned int col, int layer) {
    FlagShape *s;
    if (g_build_n >= MAX_SHAPES) return;
    s = &g_build[g_build_n++];
    s->kind = (unsigned char)kind;
    s->layer = (unsigned char)layer;
    s->color = col;
    s->a = a;
    s->b = b;
    s->c = c;
    s->d = d;
    s->e = e;
}

static void add_rect(float u0, float v0, float u1, float v1, unsigned int col, int layer) {
    emit(SH_RECT, u0, v0, u1, v1, 0, col, layer);
}

static void add_bar(float ua, float va, float ub, float vb, float th, unsigned int col, int layer) {
    emit(SH_BAR, ua, va, ub, vb, th, col, layer);
}

static void add_star(float u, float v, float r, unsigned int col, int layer) {
    emit(SH_STAR, u, v, r, 0, 0, col, layer);
}

static void add_disc(float u, float v, float r, unsigned int col, int layer) {
    emit(SH_DISC, u, v, r, 0, 0, col, layer);
}

static void vstripes(const unsigned int *cols, int n, int layer) {
    int i;
    for (i = 0; i < n; i++)
        add_rect((float)i / (float)n, 0, (float)(i + 1) / (float)n, 1, cols[i], layer);
}

static void hstripes(const unsigned int *cols, const float *cuts, int n, int layer) {
    int i;
    for (i = 0; i < n; i++) add_rect(0, cuts[i], 1, cuts[i + 1], cols[i], layer);
}

static void union_jack(float u0, float v0, float u1, float v1) {
    const unsigned int blue = 0x012169u, white = 0xF4F4F4u, red = 0xC8102Eu;
    float hv = v1 - v0, hu = u1 - u0, cu = (u0 + u1) * 0.5f, cv = (v0 + v1) * 0.5f;
    add_rect(u0, v0, u1, v1, blue, 0);
    add_bar(u0, v0, u1, v1, hv * 0.2f, white, 1);
    add_bar(u0, v1, u1, v0, hv * 0.2f, white, 1);
    add_bar(u0, v0, u1, v1, hv * 0.07f, red, 2);
    add_bar(u0, v1, u1, v0, hv * 0.07f, red, 2);
    add_rect(cu - hu * 0.1f, v0, cu + hu * 0.1f, v1, white, 3);
    add_rect(u0, cv - hv * 0.17f, u1, cv + hv * 0.17f, white, 3);
    add_rect(cu - hu * 0.06f, v0, cu + hu * 0.06f, v1, red, 4);
    add_rect(u0, cv - hv * 0.1f, u1, cv + hv * 0.1f, red, 4);
}

static void fleur(float u, float v, float s, unsigned int c, int layer) {
    float su = s * 0.6f;
    add_rect(u - su * 0.12f, v - s * 0.55f, u + su * 0.12f, v + s * 0.25f, c, layer);
    add_bar(u - su * 0.05f, v + s * 0.05f, u - su * 0.45f, v - s * 0.35f, s * 0.16f, c, layer);
    add_bar(u + su * 0.05f, v + s * 0.05f, u + su * 0.45f, v - s * 0.35f, s * 0.16f, c, layer);
    add_rect(u - su * 0.4f, v + s * 0.1f, u + su * 0.4f, v + s * 0.22f, c, layer);
    add_rect(u - su * 0.08f, v + s * 0.22f, u + su * 0.08f, v + s * 0.5f, c, layer);
    add_bar(u, v - s * 0.55f, u - su * 0.0001f, v - s * 0.72f, s * 0.12f, c, layer);
    add_disc(u - su * 0.47f, v - s * 0.36f, s * 0.07f, c, layer);
    add_disc(u + su * 0.47f, v - s * 0.36f, s * 0.07f, c, layer);
    add_rect(u - su * 0.25f, v + s * 0.42f, u + su * 0.25f, v + s * 0.5f, c, layer);
}

static void wedge(float uA, float uB, float topA, float botA, float topB, float botB, int steps,
                  unsigned int c, int layer) {
    int i;
    for (i = 0; i < steps; i++) {
        float t = ((float)i + 0.5f) / (float)steps;
        float ua = uA + (uB - uA) * (float)i / (float)steps;
        float ub = uA + (uB - uA) * (float)(i + 1) / (float)steps;
        float u0 = ua < ub ? ua : ub;
        float u1 = ua < ub ? ub : ua;
        add_rect(u0, topA + (topB - topA) * t, u1, botA + (botB - botA) * t, c, layer);
    }
}

static void mexico_shapes(void) {
    unsigned int cols[3] = {0x006847u, 0xF4F4F4u, 0xCE1126u};
    vstripes(cols, 3, 0);
    add_disc(0.5f, 0.48f, 0.1f, 0x8B5A2Bu, 1);
    add_rect(0.47f, 0.58f, 0.53f, 0.62f, 0x2E7D32u, 1);
    add_disc(0.5f, 0.47f, 0.04f, 0xC9A227u, 2);
}

static void russia_shapes(void) {
    unsigned int cols[3] = {0xF4F4F4u, 0x0039A6u, 0xD52B1Eu};
    float cuts[4] = {0, 1.0f / 3.0f, 2.0f / 3.0f, 1};
    hstripes(cols, cuts, 3, 0);
}

static void commit_flag(int i, const char *name, unsigned int base, unsigned int line, unsigned int rail_top,
                        unsigned int rail_low) {
    int n = g_build_n;
    if (n > MAX_SHAPES) n = MAX_SHAPES;
    memcpy(g_pool + i * MAX_SHAPES, g_build, (size_t)n * sizeof(FlagShape));
    g_flags[i].name = name;
    g_flags[i].base = base;
    g_flags[i].line = line;
    g_flags[i].rail_top = rail_top;
    g_flags[i].rail_low = rail_low;
    g_flags[i].shape0 = i * MAX_SHAPES;
    g_flags[i].nshapes = n;
    g_build_n = 0;
}

static void make_flags(void) {
    unsigned int nyc[3] = {0x003884u, 0xF4F4F4u, 0xFF6319u};
    float az_u[6] = {0.0f, 0.13f, 0.37f, 0.63f, 0.87f, 1.0f};
    float az_v[6] = {0.18f, 0.0f, 0.0f, 0.0f, 0.0f, 0.18f};
    float chi_u[4] = {0.2f, 0.4f, 0.6f, 0.8f};
    float yuc_v[5] = {0.14f, 0.32f, 0.5f, 0.68f, 0.86f};
    float bc_v[3] = {0.62f, 0.76f, 0.9f};
    float on_u[3] = {0.71f, 0.75f, 0.79f};
    float sk_u[3] = {0.13f, 0.16f, 0.19f};
    unsigned int col_top[1] = {0x002868u};
    unsigned int col_bot[1] = {0x002868u};
    float cut_top[2] = {0, 1.0f / 3.0f};
    float cut_bot[2] = {2.0f / 3.0f, 1};
    int i;

    /* 0 New York */
    vstripes(nyc, 3, 0);
    add_disc(0.5f, 0.5f, 0.12f, 0x003884u, 1);
    add_disc(0.5f, 0.5f, 0.06f, 0xF4F4F4u, 2);
    commit_flag(0, "Ville de New York", WHT, DARK, 0x003884u, 0xFF6319u);

    /* 1 Arizona */
    add_rect(0, 0.5f, 1, 1, 0x002868u, 0);
    for (i = 0; i < 6; i++) add_bar(0.5f, 0.5f, az_u[i], az_v[i], 0.085f, 0xBF0A30u, 1);
    add_star(0.5f, 0.5f, 0.15f, 0xCE5C17u, 2);
    commit_flag(1, "Arizona", 0xFED700u, WHT, 0xBF0A30u, 0x002868u);

    /* 2 Californie */
    add_rect(0, 0.88f, 1, 1, 0xB22234u, 0);
    add_star(0.1f, 0.13f, 0.07f, 0xB22234u, 1);
    add_rect(0.36f, 0.44f, 0.64f, 0.66f, 0x6B3E1Eu, 1);
    add_rect(0.6f, 0.38f, 0.71f, 0.52f, 0x6B3E1Eu, 1);
    add_rect(0.38f, 0.66f, 0.42f, 0.75f, 0x6B3E1Eu, 1);
    add_rect(0.58f, 0.66f, 0.62f, 0.75f, 0x6B3E1Eu, 1);
    add_rect(0.3f, 0.75f, 0.7f, 0.79f, 0x3C7A2Eu, 1);
    commit_flag(2, "Californie", WHT, DARK, 0xB22234u, 0x6B3E1Eu);

    /* 3 Texas */
    add_rect(0, 0, 1.0f / 3.0f, 1, 0x002868u, 0);
    add_rect(1.0f / 3.0f, 0.5f, 1, 1, 0xBF0A30u, 0);
    add_star(1.0f / 6.0f, 0.5f, 0.17f, WHT, 1);
    commit_flag(3, "Texas", WHT, DARK, 0x002868u, 0xBF0A30u);

    /* 4 Floride */
    add_bar(0, 0, 1, 1, 0.14f, 0xC8102Eu, 0);
    add_bar(0, 1, 1, 0, 0.14f, 0xC8102Eu, 0);
    add_disc(0.5f, 0.5f, 0.13f, 0x1E5AA8u, 1);
    add_disc(0.5f, 0.5f, 0.08f, 0xF2C230u, 2);
    commit_flag(4, "Floride", WHT, DARK, 0xC8102Eu, 0x1E5AA8u);

    /* 5 Chicago */
    add_rect(0, 1.0f / 6.0f, 1, 2.0f / 6.0f, 0x41B6E6u, 0);
    add_rect(0, 4.0f / 6.0f, 1, 5.0f / 6.0f, 0x41B6E6u, 0);
    for (i = 0; i < 4; i++) add_star(chi_u[i], 0.5f, 0.09f, 0xE4002Bu, 1);
    commit_flag(5, "Ville de Chicago", WHT, DARK, 0x41B6E6u, 0xE4002Bu);

    /* 6 Massachusetts */
    add_rect(0.4f, 0.22f, 0.6f, 0.7f, 0x14316Bu, 0);
    add_rect(0.44f, 0.7f, 0.56f, 0.8f, 0x14316Bu, 0);
    add_rect(0.485f, 0.3f, 0.515f, 0.64f, 0xF2C230u, 1);
    add_star(0.44f, 0.3f, 0.035f, WHT, 1);
    commit_flag(6, "Massachusetts", WHT, DARK, 0x14316Bu, 0xF2C230u);

    /* 7 Colorado */
    hstripes(col_top, cut_top, 1, 0);
    hstripes(col_bot, cut_bot, 1, 0);
    add_disc(0.42f, 0.5f, 0.25f, 0xBF0A30u, 1);
    add_disc(0.42f, 0.5f, 0.13f, 0xFFD700u, 2);
    add_rect(0.5f, 0.43f, 0.6f, 0.57f, WHT, 2);
    commit_flag(7, "Colorado", WHT, DARK, 0x002868u, 0xBF0A30u);

    /* 8 Yucatán */
    add_rect(0, 0, 1.0f / 3.0f, 1, 0x2E8B57u, 0);
    add_rect(1.0f / 3.0f, 0, 1, 1.0f / 3.0f, 0xC1272Du, 0);
    add_rect(1.0f / 3.0f, 2.0f / 3.0f, 1, 1, 0xC1272Du, 0);
    for (i = 0; i < 5; i++) add_star(1.0f / 6.0f, yuc_v[i], 0.06f, WHT, 1);
    commit_flag(8, "Yucatán (république de 1841)", WHT, DARK, 0x2E8B57u, 0xC1272Du);

    /* 9 Jalisco */
    add_rect(0, 0, 0.5f, 1, 0x1F3A93u, 0);
    add_rect(0.42f, 0.3f, 0.58f, 0.7f, 0xD4AF37u, 1);
    add_rect(0.45f, 0.36f, 0.55f, 0.62f, 0x1F3A93u, 2);
    add_disc(0.5f, 0.49f, 0.05f, 0xC8102Eu, 3);
    commit_flag(9, "Jalisco", 0xE8B10Du, WHT, 0x1F3A93u, 0xE8B10Du);

    /* 10-12 Mexique */
    mexico_shapes();
    commit_flag(10, "Mexique (CDMX)", WHT, DARK, 0x006847u, 0xCE1126u);
    mexico_shapes();
    commit_flag(11, "Mexique (Nuevo León)", WHT, DARK, 0x006847u, 0xCE1126u);
    mexico_shapes();
    commit_flag(12, "Mexique (Oaxaca)", WHT, DARK, 0x006847u, 0xCE1126u);

    /* 13 Sibérie */
    russia_shapes();
    commit_flag(13, "Russie (Sibérie)", WHT, 0xF2C230u, 0x0039A6u, 0xD52B1Eu);

    /* 14 Moscou */
    add_rect(0.42f, 0.42f, 0.6f, 0.6f, 0xE6E6E6u, 1);
    add_rect(0.47f, 0.28f, 0.53f, 0.43f, 0xE6E6E6u, 1);
    add_rect(0.5f, 0.3f, 0.56f, 0.38f, 0x2F6EBAu, 2);
    add_bar(0.38f, 0.7f, 0.6f, 0.3f, 0.02f, 0xE8C46Au, 2);
    add_rect(0.42f, 0.6f, 0.45f, 0.68f, 0xE6E6E6u, 1);
    add_rect(0.57f, 0.6f, 0.6f, 0.68f, 0xE6E6E6u, 1);
    commit_flag(14, "Ville de Moscou", 0x9B1B1Eu, WHT, 0xE8C46Au, 0x2F6EBAu);

    /* 15 Saint-Pétersbourg */
    add_bar(0.32f, 0.2f, 0.68f, 0.8f, 0.06f, WHT, 1);
    add_bar(0.68f, 0.2f, 0.32f, 0.8f, 0.06f, WHT, 1);
    add_rect(0.27f, 0.74f, 0.37f, 0.8f, WHT, 1);
    add_rect(0.63f, 0.74f, 0.73f, 0.8f, WHT, 1);
    add_rect(0.485f, 0.14f, 0.515f, 0.86f, 0xE8C33Au, 2);
    add_disc(0.5f, 0.14f, 0.05f, 0xE8C33Au, 2);
    commit_flag(15, "Ville de Saint-Pétersbourg", 0xD52B1Eu, WHT, 0xE8C33Au, WHT);

    /* 16 Tatarstan */
    add_rect(0, 0, 1, 0.45f, 0x00A651u, 0);
    add_rect(0, 0.55f, 1, 1, 0xE31E24u, 0);
    commit_flag(16, "Tatarstan", WHT, DARK, 0x00A651u, 0xE31E24u);

    /* 17 Oural */
    add_rect(0, 0.4f, 1, 0.6f, 0x0E5FA6u, 0);
    add_rect(0, 0.6f, 1, 1, 0x2E8B3Eu, 0);
    commit_flag(17, "Oblast de Sverdlovsk (Oural, stylisé)", WHT, DARK, 0x0E5FA6u, 0x2E8B3Eu);

    /* 18 Québec */
    add_rect(0.46f, 0, 0.54f, 1, WHT, 1);
    add_rect(0, 0.433f, 1, 0.567f, WHT, 1);
    fleur(0.23f, 0.22f, 0.26f, WHT, 1);
    fleur(0.77f, 0.22f, 0.26f, WHT, 1);
    fleur(0.23f, 0.76f, 0.26f, WHT, 1);
    fleur(0.77f, 0.76f, 0.26f, WHT, 1);
    commit_flag(18, "Québec (fleurdelisé)", 0x003DA5u, WHT, WHT, 0x003DA5u);

    /* 19 Colombie-Britannique */
    union_jack(0, 0, 1, 0.5f);
    add_disc(0.5f, 0.62f, 0.13f, 0xF2B33Du, 1);
    for (i = 0; i < 3; i++) add_rect(0, bc_v[i], 1, bc_v[i] + 0.07f, 0x1B4D8Cu, 2);
    commit_flag(19, "Colombie-Britannique", WHT, DARK, 0x1B4D8Cu, 0xF2B33Du);

    /* 20 Ontario */
    union_jack(0, 0, 0.5f, 0.5f);
    add_rect(0.68f, 0.3f, 0.82f, 0.68f, 0x1D7A3Au, 1);
    add_rect(0.68f, 0.3f, 0.82f, 0.4f, WHT, 2);
    add_rect(0.735f, 0.3f, 0.765f, 0.4f, 0xC8102Eu, 3);
    add_rect(0.68f, 0.335f, 0.82f, 0.365f, 0xC8102Eu, 3);
    for (i = 0; i < 3; i++) add_disc(on_u[i], 0.52f, 0.035f, 0xF2C230u, 2);
    commit_flag(20, "Ontario", 0xC8102Eu, WHT, 0x012169u, 0xF2C230u);

    /* 21 Alberta */
    add_rect(0.4f, 0.2f, 0.6f, 0.3f, WHT, 1);
    add_rect(0.49f, 0.2f, 0.51f, 0.3f, 0xC8102Eu, 2);
    add_rect(0.4f, 0.24f, 0.6f, 0.26f, 0xC8102Eu, 2);
    add_rect(0.4f, 0.3f, 0.6f, 0.48f, 0x5A9AD6u, 1);
    add_rect(0.4f, 0.44f, 0.6f, 0.52f, WHT, 2);
    add_rect(0.4f, 0.52f, 0.6f, 0.62f, 0x2F7D4Eu, 1);
    add_rect(0.4f, 0.62f, 0.6f, 0.8f, 0xF2C230u, 1);
    commit_flag(21, "Alberta", 0x1F3C88u, WHT, 0xF2C230u, WHT);

    /* 22 Manitoba */
    union_jack(0, 0, 0.5f, 0.5f);
    add_rect(0.68f, 0.3f, 0.82f, 0.7f, 0x1D7A3Au, 1);
    add_rect(0.68f, 0.3f, 0.82f, 0.4f, WHT, 2);
    add_rect(0.735f, 0.3f, 0.765f, 0.4f, 0xC8102Eu, 3);
    add_rect(0.68f, 0.335f, 0.82f, 0.365f, 0xC8102Eu, 3);
    add_rect(0.71f, 0.5f, 0.79f, 0.62f, 0x6B3E1Eu, 2);
    add_rect(0.785f, 0.52f, 0.81f, 0.6f, 0x6B3E1Eu, 2);
    commit_flag(22, "Manitoba", 0xC8102Eu, WHT, 0x012169u, 0x2F7D4Eu);

    /* 23 Nouvelle-Écosse */
    add_bar(0, 0, 1, 1, 0.16f, 0x005EB8u, 1);
    add_bar(0, 1, 1, 0, 0.16f, 0x005EB8u, 1);
    add_rect(0.42f, 0.3f, 0.58f, 0.7f, 0xF2C230u, 2);
    add_rect(0.46f, 0.4f, 0.54f, 0.62f, 0xC8102Eu, 3);
    add_rect(0.52f, 0.36f, 0.55f, 0.44f, 0xC8102Eu, 3);
    commit_flag(23, "Nouvelle-Écosse", WHT, DARK, 0x005EB8u, 0xF2C230u);

    /* 24 Nouveau-Brunswick */
    add_rect(0, 0, 1, 0.33f, 0xEF3340u, 0);
    add_rect(0.3f, 0.12f, 0.66f, 0.24f, 0xF2C230u, 1);
    add_rect(0.64f, 0.06f, 0.74f, 0.17f, 0xF2C230u, 1);
    add_rect(0.3f, 0.55f, 0.7f, 0.64f, 0x1A1A1Au, 1);
    add_rect(0.49f, 0.38f, 0.51f, 0.55f, 0x1A1A1Au, 1);
    add_rect(0.43f, 0.4f, 0.57f, 0.51f, 0x1A1A1Au, 1);
    add_rect(0, 0.7f, 1, 1, WHT, 0);
    add_rect(0, 0.75f, 1, 0.81f, 0x003DA5u, 1);
    add_rect(0, 0.87f, 1, 0.93f, 0x003DA5u, 1);
    commit_flag(24, "Nouveau-Brunswick", 0xF2C230u, DARK, 0xEF3340u, 0x003DA5u);

    /* 25 Saskatchewan */
    add_rect(0, 0, 1, 0.5f, 0x006A4Eu, 0);
    add_rect(0.1f, 0.1f, 0.22f, 0.18f, 0xC8102Eu, 1);
    add_rect(0.1f, 0.18f, 0.22f, 0.4f, 0x1D7A3Au, 1);
    for (i = 0; i < 3; i++) add_disc(sk_u[i], 0.3f, 0.03f, 0xFFC72Cu, 2);
    add_bar(0.82f, 0.95f, 0.82f, 0.58f, 0.02f, 0x2E7D32u, 1);
    add_disc(0.8f, 0.52f, 0.05f, 0xE4572Eu, 2);
    add_disc(0.84f, 0.52f, 0.05f, 0xE4572Eu, 2);
    add_disc(0.82f, 0.46f, 0.05f, 0xE4572Eu, 2);
    commit_flag(25, "Saskatchewan", 0xFFC72Cu, DARK, 0x006A4Eu, 0xFFC72Cu);

    /* 26 Terre-Neuve */
    wedge(0, 0.42f, 0, 0.45f, 0, 0.02f, 6, 0x1B4F9Cu, 0);
    wedge(0, 0.42f, 0.55f, 1, 0.98f, 1, 6, 0x1B4F9Cu, 0);
    wedge(0.55f, 1, 0.44f, 0.45f, 0.05f, 0.45f, 6, 0xC8102Eu, 0);
    wedge(0.55f, 1, 0.55f, 0.56f, 0.55f, 0.95f, 6, 0xC8102Eu, 0);
    add_bar(0.5f, 0.5f, 0.98f, 0.5f, 0.07f, 0xF2C230u, 1);
    add_disc(0.52f, 0.5f, 0.06f, 0xF2C230u, 1);
    commit_flag(26, "Terre-Neuve-et-Labrador", WHT, DARK, 0x1B4F9Cu, 0xC8102Eu);
}

static void ensure_flags(void) {
    if (g_ready) return;
    make_flags();
    g_ready = 1;
}

static float clampf(float v, float a, float b) {
    if (v < a) return a;
    if (v > b) return b;
    return v;
}

static float wx(float v, float W) { return -W * 0.5f + clampf(v, 0, 1) * W; }
static float wz(float u, float L) { return L * 0.5f - clampf(u, 0, 1) * L; }

static float layer_top(int layer) {
    static const float top[5] = {-0.045f, -0.035f, -0.025f, -0.015f, -0.005f};
    if (layer < 0) layer = 0;
    if (layer > 4) layer = 4;
    return top[layer];
}

static int add_box(PgTableFlagBox *out, int cap, int n, float x, float z, float sx, float sz, float ry,
                   unsigned int col, int layer) {
    float y0 = -0.07f, y1 = layer_top(layer);
    float rgb[3];
    if (n >= cap) return n;
    readable(col, rgb);
    out[n].pos[0] = x;
    out[n].pos[1] = (y0 + y1) * 0.5f;
    out[n].pos[2] = z;
    out[n].size[0] = sx;
    out[n].size[1] = y1 - y0;
    out[n].size[2] = sz;
    out[n].rot_y = ry;
    out[n].rgba[0] = rgb[0];
    out[n].rgba[1] = rgb[1];
    out[n].rgba[2] = rgb[2];
    out[n].rgba[3] = 1.0f;
    return n + 1;
}

void pg_table_recolor(PgSceneBox *boxes, int n, int arena) {
    const FlagDef *f;
    float rgb[3];
    int i;
    static const int lines[] = {1, 10, 11, 12, 13};
    if (!boxes || n < 14 || arena < 0 || arena >= 27) return;
    ensure_flags();
    f = &g_flags[arena];
    readable(f->base, rgb);
    boxes[0].rgba[0] = rgb[0];
    boxes[0].rgba[1] = rgb[1];
    boxes[0].rgba[2] = rgb[2];
    boxes[0].rgba[3] = 1.0f;
    boxes[0].pos[1] -= 0.05f;
    hex_rgb(f->line, rgb);
    for (i = 0; i < 5; i++) {
        int k = lines[i];
        if (k >= n) continue;
        boxes[k].rgba[0] = rgb[0];
        boxes[k].rgba[1] = rgb[1];
        boxes[k].rgba[2] = rgb[2];
    }
    hex_rgb(f->rail_top, rgb);
    for (i = 2; i <= 3; i++) {
        if (i >= n) continue;
        boxes[i].rgba[0] = rgb[0];
        boxes[i].rgba[1] = rgb[1];
        boxes[i].rgba[2] = rgb[2];
    }
    for (i = 6; i <= 7; i++) {
        if (i >= n) continue;
        boxes[i].rgba[0] = rgb[0];
        boxes[i].rgba[1] = rgb[1];
        boxes[i].rgba[2] = rgb[2];
    }
    hex_rgb(f->rail_low, rgb);
    for (i = 8; i <= 9; i++) {
        if (i >= n) continue;
        boxes[i].rgba[0] = rgb[0];
        boxes[i].rgba[1] = rgb[1];
        boxes[i].rgba[2] = rgb[2];
    }
}

int pg_table_flag_boxes(int arena, float court_w, float court_l, PgTableFlagBox *out, int cap) {
    const FlagDef *f;
    const FlagShape *shapes;
    int i, n = 0, s;
    float W = court_w, L = court_l;
    const float inset = 0.02f;
    const unsigned int fc = 0x14141Cu;
    const float e = 0.12f;
    if (!out || cap <= 0 || arena < 0 || arena >= 27) return 0;
    if (W < 1.0f) W = 12.0f;
    if (L < 1.0f) L = 20.0f;
    ensure_flags();
    f = &g_flags[arena];
    shapes = g_pool + f->shape0;
    for (s = 0; s < f->nshapes; s++) {
        const FlagShape *sh = &shapes[s];
        if (sh->kind == SH_RECT) {
            float u0 = sh->a, vv0 = sh->b, u1 = sh->c, vv1 = sh->d;
            float xa, xb, za, zb, sx, sz;
            float vmin = vv0 < vv1 ? vv0 : vv1;
            float vmax = vv0 < vv1 ? vv1 : vv0;
            float umin = u0 < u1 ? u0 : u1;
            float umax = u0 < u1 ? u1 : u0;
            xa = wx(vmin, W);
            xb = wx(vmax, W);
            za = wz(umax, L);
            zb = wz(umin, L);
            sx = xb - xa - inset;
            sz = zb - za - inset;
            if (sx < 0.01f) sx = 0.01f;
            if (sz < 0.01f) sz = 0.01f;
            n = add_box(out, cap, n, (xa + xb) * 0.5f, (za + zb) * 0.5f, sx, sz, 0, sh->color, sh->layer);
        } else if (sh->kind == SH_BAR) {
            float xa = wx(sh->b, W), xb = wx(sh->d, W);
            float za = wz(sh->a, L), zb = wz(sh->c, L);
            float dx = xb - xa, dz = zb - za;
            float len = sqrtf(dx * dx + dz * dz);
            float t = sh->e * W;
            float ln = len - t * 0.9f;
            if (ln < 0.05f) ln = 0.05f;
            n = add_box(out, cap, n, (xa + xb) * 0.5f, (za + zb) * 0.5f, t, ln, atan2f(dx, dz), sh->color,
                        sh->layer);
        } else if (sh->kind == SH_STAR) {
            float cx = wx(sh->b, W), cz = wz(sh->a, L), R = sh->c * W;
            int k, q;
            for (k = 0; k < 6; k++) {
                float a = (float)k * 3.14159265f / 3.0f;
                float dx = sinf(a), dz = cosf(a);
                n = add_box(out, cap, n, cx + dx * R * 0.3f, cz + dz * R * 0.3f, R * 0.34f, R * 0.6f, a,
                            sh->color, sh->layer);
                n = add_box(out, cap, n, cx + dx * R * 0.72f, cz + dz * R * 0.72f, R * 0.16f, R * 0.56f, a,
                            sh->color, sh->layer);
            }
            for (q = 0; q < 2; q++)
                n = add_box(out, cap, n, cx, cz, R * 0.5f, R * 0.5f, (float)q * 3.14159265f / 4.0f, sh->color,
                            sh->layer);
        } else if (sh->kind == SH_DISC) {
            float d = sh->c * W * 2.0f * 0.89f;
            int q;
            for (q = 0; q < 4; q++)
                n = add_box(out, cap, n, wx(sh->b, W), wz(sh->a, L), d, d, (float)q * 3.14159265f / 8.0f,
                            sh->color, sh->layer);
        }
    }
    n = add_box(out, cap, n, -W * 0.5f + e * 0.5f + 0.01f, 0, e, L - 0.04f, 0, fc, 4);
    n = add_box(out, cap, n, W * 0.5f - e * 0.5f - 0.01f, 0, e, L - 0.04f, 0, fc, 4);
    n = add_box(out, cap, n, 0, -L * 0.5f + e * 0.5f + 0.01f, W - 0.04f, e, 0, fc, 4);
    n = add_box(out, cap, n, 0, L * 0.5f - e * 0.5f - 0.01f, W - 0.04f, e, 0, fc, 4);
    for (i = 0; i < 4; i++) {
        float sx = (i & 1) ? 1.0f : -1.0f;
        float sz = (i & 2) ? 1.0f : -1.0f;
        n = add_box(out, cap, n, sx * (W * 0.5f - 0.5f), sz * (L * 0.5f - 0.5f), 0.5f, 0.5f,
                    3.14159265f / 4.0f, f->line, 4);
    }
    return n;
}
