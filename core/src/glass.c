/* Bandes LNH — carte d'usure de la vitre.
 *
 * La physique (physics.c) appelle pg_glass_note à chaque rebond sur une bande
 * latérale. Le point de contact est le plan x = ±demi-largeur. Si ce point
 * est sur la vitre (au-dessus du rebord), on tamponne un impact, une trace
 * et quelques micro-rayures dans une carte R8 de 1024×1024.
 *
 * La carte vit en mémoire partagée avec le client : une seule lecture UV
 * dans le nuanceur, aucun calcul GPU, et un téléversement limité au
 * rectangle sali. pg_glass_wear_reset (nouveau match, retour au menu)
 * remet tout à zéro.
 */
#include "internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <malloc.h>
static void *glass_alloc(size_t n) { return _aligned_malloc(n, 16384u); }
static void glass_free_mem(void *p) { _aligned_free(p); }
#else
static void *glass_alloc(size_t n) { return aligned_alloc(16384u, n); }
static void glass_free_mem(void *p) { free(p); }
#endif

static float glass_len(const PgGame *g) {
    return (g && g->court_len > 0.0f) ? g->court_len : PG_COURT_LEN;
}

static float glass_ht(const PgGame *g) {
    return (g && g->court_ht > 0.0f) ? g->court_ht : PG_COURT_HT;
}

static float glass_clampf(float v, float a, float b) {
    if (v < a) return a;
    if (v > b) return b;
    return v;
}

void pg_glass_init(PgGame *g) {
    void *p = NULL;
    size_t n;
    if (!g || g->glass_wear) return;
    n = (size_t)PG_GLASS_MAP * (size_t)PG_GLASS_MAP;
    /* Aligné : le client peut envelopper ce tampon sans copie. La taille est
     * un multiple de l'alignement, comme l'exige aligned_alloc. */
    p = glass_alloc(n);
    g->glass_wear = (uint8_t *)p;
    if (g->glass_wear) memset(g->glass_wear, 0, n);
    g->glass_dirty = 0;
    g->glass_n = 0;
}

void pg_glass_free(PgGame *g) {
    if (!g || !g->glass_wear) return;
    glass_free_mem(g->glass_wear);
    g->glass_wear = NULL;
}

int pg_glass_hit_count(const PgGame *g) {
    if (!g || g->glass_n < 0) return 0;
    return g->glass_n > PG_GLASS_CAP ? PG_GLASS_CAP : g->glass_n;
}

int pg_glass_hit_at(const PgGame *g, int index, PgGlassHit *out) {
    if (!g || !out || index < 0 || index >= g->glass_n || index >= PG_GLASS_CAP) return 0;
    *out = g->glass_hit[index];
    return 1;
}

int pg_glass_uv(const PgGame *g, float x, float y, float z, float *u, float *v) {
    float len = glass_len(g);
    float ht = glass_ht(g);
    float y0 = PG_RINK_CAP_H;
    float y1 = ht;
    float gutter = 2.0f / (float)PG_GLASS_MAP;
    float uu, vv, halfL;
    if (!(y1 > y0 + 0.05f) || !(len > 0.0f)) return 0;
    if (y < y0 || y > y1) return 0;
    /* Fonds de but et milieu de table : pas de vitre d'usure. */
    if (fabsf(x) < 1.0f) return 0;
    halfL = len * 0.5f;
    z = glass_clampf(z, -halfL, halfL);
    y = glass_clampf(y, y0, y1);
    uu = (z + halfL) / len;
    vv = (y - y0) / (y1 - y0);
    uu = gutter + uu * (1.0f - 2.0f * gutter);
    vv = (x >= 0.0f ? 0.5f : 0.0f) + gutter + vv * (0.5f - 2.0f * gutter);
    if (u) *u = uu;
    if (v) *v = vv;
    return 1;
}

const uint8_t *pg_glass_wear_map(const PgGame *g) {
    return g ? g->glass_wear : NULL;
}

int pg_glass_wear_dirty(const PgGame *g) {
    return (g && g->glass_dirty) ? 1 : 0;
}

void pg_glass_wear_dirty_rect(const PgGame *g, int *x, int *y, int *w, int *h) {
    if (!g || !g->glass_dirty) {
        if (x) *x = 0;
        if (y) *y = 0;
        if (w) *w = 0;
        if (h) *h = 0;
        return;
    }
    if (x) *x = g->glass_dx;
    if (y) *y = g->glass_dy;
    if (w) *w = g->glass_dw;
    if (h) *h = g->glass_dh;
}

void pg_glass_wear_clear_dirty(PgGame *g) {
    if (g) g->glass_dirty = 0;
}

void pg_glass_wear_reset(PgGame *g) {
    size_t n;
    if (!g) return;
    g->glass_n = 0;
    if (!g->glass_wear) return;
    n = (size_t)PG_GLASS_MAP * (size_t)PG_GLASS_MAP;
    memset(g->glass_wear, 0, n);
    g->glass_dirty = 1;
    g->glass_dx = 0;
    g->glass_dy = 0;
    g->glass_dw = PG_GLASS_MAP;
    g->glass_dh = PG_GLASS_MAP;
}

int pg_glass_wear_at(const PgGame *g, float x, float y, float z) {
    float u, v;
    int px, py;
    if (!g || !g->glass_wear) return -1;
    if (!pg_glass_uv(g, x, y, z, &u, &v)) return -1;
    px = (int)(u * (float)PG_GLASS_MAP);
    py = (int)(v * (float)PG_GLASS_MAP);
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px >= PG_GLASS_MAP) px = PG_GLASS_MAP - 1;
    if (py >= PG_GLASS_MAP) py = PG_GLASS_MAP - 1;
    return (int)g->glass_wear[py * PG_GLASS_MAP + px];
}

static void wear_dirty(PgGame *g, int x0, int y0, int x1, int y1) {
    int nx0, ny0, nx1, ny1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > PG_GLASS_MAP) x1 = PG_GLASS_MAP;
    if (y1 > PG_GLASS_MAP) y1 = PG_GLASS_MAP;
    if (x1 <= x0 || y1 <= y0) return;
    if (!g->glass_dirty) {
        g->glass_dx = x0;
        g->glass_dy = y0;
        g->glass_dw = x1 - x0;
        g->glass_dh = y1 - y0;
        g->glass_dirty = 1;
        return;
    }
    nx0 = g->glass_dx < x0 ? g->glass_dx : x0;
    ny0 = g->glass_dy < y0 ? g->glass_dy : y0;
    nx1 = (g->glass_dx + g->glass_dw) > x1 ? (g->glass_dx + g->glass_dw) : x1;
    ny1 = (g->glass_dy + g->glass_dh) > y1 ? (g->glass_dy + g->glass_dh) : y1;
    g->glass_dx = nx0;
    g->glass_dy = ny0;
    g->glass_dw = nx1 - nx0;
    g->glass_dh = ny1 - ny0;
}

static void wear_add(PgGame *g, int x, int y, int a) {
    uint8_t *p;
    int v;
    if (a <= 0 || !g->glass_wear) return;
    /* Bord d'un texel laissé à 0 : le filtrage linéaire ne déborde pas. */
    if (x < 1 || y < 1 || x >= PG_GLASS_MAP - 1 || y >= PG_GLASS_MAP - 1) return;
    p = g->glass_wear + (size_t)y * PG_GLASS_MAP + (size_t)x;
    v = (int)(*p) + a;
    if (v > 255) v = 255;
    *p = (uint8_t)v;
}

static void wear_disc(PgGame *g, float x, float y, float z, float radM, int add) {
    float u, v, len, span, px, py, rx, ry, cx, cy;
    int x0, y0, x1, y1, ix, iy;
    if (radM <= 0.0f || add <= 0) return;
    if (!pg_glass_uv(g, x, y, z, &u, &v)) return;
    len = glass_len(g);
    span = glass_ht(g) - PG_RINK_CAP_H;
    if (!(span > 0.05f)) return;
    px = (1.0f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / len;
    py = (0.5f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / span;
    rx = radM * px;
    ry = radM * py;
    if (rx < 0.8f) rx = 0.8f;
    if (ry < 0.8f) ry = 0.8f;
    cx = u * (float)PG_GLASS_MAP;
    cy = v * (float)PG_GLASS_MAP;
    x0 = (int)floorf(cx - rx - 1.0f);
    x1 = (int)ceilf(cx + rx + 1.0f);
    y0 = (int)floorf(cy - ry - 1.0f);
    y1 = (int)ceilf(cy + ry + 1.0f);
    for (iy = y0; iy <= y1; iy++) {
        for (ix = x0; ix <= x1; ix++) {
            float nx = ((float)ix + 0.5f - cx) / rx;
            float ny = ((float)iy + 0.5f - cy) / ry;
            float d2 = nx * nx + ny * ny;
            float w;
            if (d2 > 1.0f) continue;
            w = 1.0f - d2;
            w = w * w;
            wear_add(g, ix, iy, (int)((float)add * w));
        }
    }
    wear_dirty(g, x0, y0, x1 + 1, y1 + 1);
}

/* Anneau fin : la trace autour de l'impact, pas un second disque plein. */
static void wear_ring(PgGame *g, float x, float y, float z, float radM, int add) {
    float u, v, len, span, px, py, rx, ry, cx, cy;
    int x0, y0, x1, y1, ix, iy;
    if (radM <= 0.0f || add <= 0) return;
    if (!pg_glass_uv(g, x, y, z, &u, &v)) return;
    len = glass_len(g);
    span = glass_ht(g) - PG_RINK_CAP_H;
    if (!(span > 0.05f)) return;
    px = (1.0f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / len;
    py = (0.5f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / span;
    rx = radM * px;
    ry = radM * py;
    if (rx < 1.2f) rx = 1.2f;
    if (ry < 1.2f) ry = 1.2f;
    cx = u * (float)PG_GLASS_MAP;
    cy = v * (float)PG_GLASS_MAP;
    x0 = (int)floorf(cx - rx - 1.0f);
    x1 = (int)ceilf(cx + rx + 1.0f);
    y0 = (int)floorf(cy - ry - 1.0f);
    y1 = (int)ceilf(cy + ry + 1.0f);
    for (iy = y0; iy <= y1; iy++) {
        for (ix = x0; ix <= x1; ix++) {
            float nx = ((float)ix + 0.5f - cx) / rx;
            float ny = ((float)iy + 0.5f - cy) / ry;
            float d = sqrtf(nx * nx + ny * ny);
            float w;
            if (d < 0.62f || d > 1.0f) continue;
            w = 1.0f - fabsf(d - 0.82f) / 0.20f;
            if (w < 0.0f) continue;
            wear_add(g, ix, iy, (int)((float)add * w));
        }
    }
    wear_dirty(g, x0, y0, x1 + 1, y1 + 1);
}

static float wear_hash(float y, float z, int k) {
    float s = sinf(y * 12.9898f + z * 78.233f + (float)k * 39.425f) * 43758.5453f;
    return s - floorf(s);
}

/* Trait de quelques centimètres, centré sur l'impact, dans le plan de la vitre. */
static void wear_scratch(PgGame *g, float x, float y, float z,
                         float ty, float tz, float lenM, int add) {
    float len, span, px, py, du, dv;
    int steps, i;
    if (lenM <= 0.0f || add <= 0) return;
    len = glass_len(g);
    span = glass_ht(g) - PG_RINK_CAP_H;
    if (!(span > 0.05f)) return;
    px = (1.0f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / len;
    py = (0.5f - 4.0f / (float)PG_GLASS_MAP) * (float)PG_GLASS_MAP / span;
    du = tz * lenM * px;
    dv = ty * lenM * py;
    steps = (int)(fmaxf(fabsf(du), fabsf(dv)) * 2.0f) + 1;
    if (steps < 1) steps = 1;
    if (steps > 48) steps = 48;
    for (i = 0; i <= steps; i++) {
        float t = (float)i / (float)steps - 0.5f;
        float yy = y + ty * lenM * t;
        float zz = z + tz * lenM * t;
        float u, v;
        int ix, iy;
        if (!pg_glass_uv(g, x, yy, zz, &u, &v)) continue;
        ix = (int)(u * (float)PG_GLASS_MAP);
        iy = (int)(v * (float)PG_GLASS_MAP);
        wear_add(g, ix, iy, add);
        wear_add(g, ix + 1, iy, add / 2);
        wear_add(g, ix - 1, iy, add / 2);
        wear_add(g, ix, iy + 1, add / 3);
        wear_add(g, ix, iy - 1, add / 3);
        wear_dirty(g, ix - 1, iy - 1, ix + 3, iy + 3);
    }
}

static void glass_stamp(PgGame *g, const PgGlassHit *h) {
    float k, ang0;
    int core, halo, mark, i;
    if (!g->glass_wear) return;
    if (!pg_glass_uv(g, h->x, h->y, h->z, NULL, NULL)) return;
    k = h->speed / 30.0f;
    if (k < 0.0f) k = 0.0f;
    if (k > 1.0f) k = 1.0f;
    core = 34 + (int)(48.0f * k);
    halo = 12 + (int)(16.0f * k);
    mark = 8 + (int)(12.0f * k);
    wear_disc(g, h->x, h->y, h->z, 0.040f + 0.018f * k, core);
    wear_disc(g, h->x, h->y, h->z, 0.105f + 0.040f * k, halo);
    wear_ring(g, h->x, h->y, h->z, 0.125f + 0.035f * k, mark);
    ang0 = atan2f(h->ty, h->tz);
    for (i = 0; i < 4; i++) {
        float j = wear_hash(h->y, h->z, i);
        float ang = ang0 + (j - 0.5f) * 1.1f;
        float ty = sinf(ang);
        float tz = cosf(ang);
        float lenM = 0.045f + 0.16f * k * (0.35f + 0.65f * wear_hash(h->z, h->y, i + 3));
        wear_scratch(g, h->x, h->y, h->z, ty, tz, lenM, mark);
    }
}

void pg_glass_note(PgGame *g, int side, float y, float z, float vy, float vz) {
    PgGlassHit *h;
    float sp;
    if (!g || g->glass_n < 0) return;
    if (g->glass_n >= PG_GLASS_CAP) return;
    h = &g->glass_hit[g->glass_n++];
    h->x = (side < 0 ? -0.5f : 0.5f) * (g->court_wid > 0.0f ? g->court_wid : PG_COURT_WID);
    h->y = y;
    h->z = z;
    sp = sqrtf(vy * vy + vz * vz);
    h->speed = sp;
    if (sp < 0.05f) {
        h->ty = 0.0f;
        h->tz = 1.0f;
    } else {
        h->ty = vy / sp;
        h->tz = vz / sp;
    }
    glass_stamp(g, h);
}
