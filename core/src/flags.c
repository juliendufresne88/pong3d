/* Atlas des 109 drapeaux (même ordre que noc.c).
 * Le PNG est produit par tools/build_flag_atlas.py : SVG officiels, rendu 4×, réduction boîte.
 * Décodage PNG 8 bits RGBA non entrelacé, assez pour ce fichier-là. */
#include "pong3d.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <stdint.h>

typedef struct { uint16_t x, y, w, h; float aspect; } PgFlagGeom;

extern const unsigned char pg_flag_png[];
extern const unsigned int pg_flag_png_len;
extern const PgFlagGeom pg_flag_geom[];
extern const int pg_flag_geom_count;

static unsigned char *atlas;
static int atlas_w, atlas_h;
static int atlas_state; /* 0 inconnu, 1 prêt, -1 échec */

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int paeth(int a, int b, int c) {
    int p = a + b - c;
    int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

static int unfilter(unsigned char *dst, const unsigned char *src, int w, int h) {
    int stride = w * 4;
    int x, y;
    for (y = 0; y < h; y++) {
        const unsigned char *row = src + (size_t)y * (size_t)(stride + 1);
        unsigned char filter = row[0];
        const unsigned char *in = row + 1;
        unsigned char *out = dst + (size_t)y * (size_t)stride;
        const unsigned char *prev = y ? dst + (size_t)(y - 1) * (size_t)stride : NULL;
        if (filter > 4) return 0;
        for (x = 0; x < stride; x++) {
            int a = x >= 4 ? out[x - 4] : 0;
            int b = prev ? prev[x] : 0;
            int c = (prev && x >= 4) ? prev[x - 4] : 0;
            int v = in[x];
            if (filter == 1) v += a;
            else if (filter == 2) v += b;
            else if (filter == 3) v += (a + b) / 2;
            else if (filter == 4) v += paeth(a, b, c);
            out[x] = (unsigned char)(v & 255);
        }
    }
    return 1;
}

static int decode(void) {
    const unsigned char *p, *end, *sig = (const unsigned char *)"\x89PNG\r\n\x1a\n";
    unsigned char *idat = NULL, *raw = NULL;
    size_t idat_len = 0, idat_cap = 0, raw_len;
    int w = 0, h = 0, bit = 0, ctype = 0, inter = 0;
    z_stream strm;
    int zinit = 0, rc;

    if (atlas_state == 1) return 1;
    if (atlas_state < 0) return 0;
    if (pg_flag_png_len < 8 || memcmp(pg_flag_png, sig, 8) != 0) goto fail;
    p = pg_flag_png + 8;
    end = pg_flag_png + pg_flag_png_len;
    while (p + 12 <= end) {
        uint32_t len = be32(p);
        const unsigned char *type = p + 4;
        const unsigned char *data;
        if (len > 48u * 1024u * 1024u) goto fail;
        if (p + 12 + len > end) goto fail;
        data = p + 8;
        if (memcmp(type, "IHDR", 4) == 0) {
            if (len < 13) goto fail;
            w = (int)be32(data);
            h = (int)be32(data + 4);
            bit = data[8];
            ctype = data[9];
            inter = data[12];
            if (w < 1 || h < 1 || w > 16384 || h > 16384) goto fail;
            if (bit != 8 || ctype != 6 || data[10] != 0 || data[11] != 0 || inter != 0) goto fail;
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (idat_len + len + 1 < idat_len) goto fail;
            if (idat_len + len > idat_cap) {
                size_t cap = idat_cap ? idat_cap * 2 : 65536;
                unsigned char *nbuf;
                while (cap < idat_len + len) {
                    if (cap > 64u * 1024u * 1024u) goto fail;
                    cap *= 2;
                }
                nbuf = (unsigned char *)realloc(idat, cap);
                if (!nbuf) goto fail;
                idat = nbuf;
                idat_cap = cap;
            }
            memcpy(idat + idat_len, data, len);
            idat_len += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        p += 12 + len;
    }
    if (w < 1 || h < 1 || !idat) goto fail;
    raw_len = (size_t)h * ((size_t)w * 4u + 1u);
    raw = (unsigned char *)malloc(raw_len);
    atlas = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
    if (!raw || !atlas) goto fail;
    memset(&strm, 0, sizeof strm);
    if (inflateInit(&strm) != Z_OK) goto fail;
    zinit = 1;
    strm.next_in = idat;
    strm.avail_in = (uInt)idat_len;
    strm.next_out = raw;
    strm.avail_out = (uInt)raw_len;
    rc = inflate(&strm, Z_FINISH);
    if (rc != Z_STREAM_END || strm.total_out != raw_len) goto fail;
    inflateEnd(&strm);
    zinit = 0;
    if (!unfilter(atlas, raw, w, h)) goto fail;
    free(raw);
    free(idat);
    atlas_w = w;
    atlas_h = h;
    atlas_state = 1;
    return 1;
fail:
    if (zinit) inflateEnd(&strm);
    free(raw);
    free(idat);
    free(atlas);
    atlas = NULL;
    atlas_state = -1;
    return 0;
}

int pg_flag_count(void) { return pg_flag_geom_count; }

float pg_flag_aspect(int i) {
    if (i < 0 || i >= pg_flag_geom_count) return 0.f;
    return pg_flag_geom[i].aspect;
}

int pg_flag_uv(int i, float uv[4]) {
    float u0, v0, u1, v1;
    if (!uv || i < 0 || i >= pg_flag_geom_count || !decode()) return 0;
    u0 = (float)pg_flag_geom[i].x / (float)atlas_w;
    v0 = (float)pg_flag_geom[i].y / (float)atlas_h;
    u1 = (float)(pg_flag_geom[i].x + pg_flag_geom[i].w) / (float)atlas_w;
    v1 = (float)(pg_flag_geom[i].y + pg_flag_geom[i].h) / (float)atlas_h;
    uv[0] = u0;
    uv[1] = v0;
    uv[2] = u1;
    uv[3] = v1;
    return 1;
}

int pg_flag_index_for_slot(unsigned seed, int slot) {
    int n = pg_flag_geom_count;
    unsigned u;
    if (n <= 0) return 0;
    if (slot < 0) slot = 0;
    u = seed + (unsigned)slot;
    return (int)(u % (unsigned)n);
}

int pg_flag_size(int i, int *w, int *h) {
    if (i < 0 || i >= pg_flag_geom_count) return 0;
    if (w) *w = pg_flag_geom[i].w;
    if (h) *h = pg_flag_geom[i].h;
    return pg_flag_geom[i].w > 0 && pg_flag_geom[i].h > 0;
}

int pg_flag_pixel(int i, int x, int y, unsigned char rgba[4]) {
    const PgFlagGeom *g;
    size_t off;
    if (!rgba || i < 0 || i >= pg_flag_geom_count || !decode()) return 0;
    g = &pg_flag_geom[i];
    if (x < 0 || y < 0 || x >= g->w || y >= g->h) return 0;
    off = ((size_t)(g->y + y) * (size_t)atlas_w + (size_t)(g->x + x)) * 4u;
    memcpy(rgba, atlas + off, 4);
    return 1;
}

int pg_flag_atlas(int *w, int *h, const unsigned char **rgba) {
    if (!decode()) return 0;
    if (w) *w = atlas_w;
    if (h) *h = atlas_h;
    if (rgba) *rgba = atlas;
    return 1;
}
