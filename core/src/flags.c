/* Atlas des 109 drapeaux (même ordre que noc.c).
 * Le PNG est produit par tools/build_flag_atlas.py : SVG officiels, rendu 4×, réduction boîte.
 * Décodage PNG 8 bits RGBA non entrelacé, assez pour ce fichier-là. */
#include "pong3d.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <stdint.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct { uint16_t x, y, w, h; float aspect; } PgFlagGeom;

extern const unsigned char pg_flag_png[];
extern const unsigned int pg_flag_png_len;
extern const PgFlagGeom pg_flag_geom[];
extern const int pg_flag_geom_count;

static unsigned char *atlas;
static int atlas_w, atlas_h;
static int atlas_state; /* 0 vide ou libéré, 1 pixels prêts */

#ifdef _WIN32
static CRITICAL_SECTION flag_lock;
static INIT_ONCE flag_lock_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK flag_lock_init(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    InitializeCriticalSection(&flag_lock);
    return TRUE;
}

static void flag_mutex_lock(void) {
    InitOnceExecuteOnce(&flag_lock_once, flag_lock_init, NULL, NULL);
    EnterCriticalSection(&flag_lock);
}

static void flag_mutex_unlock(void) {
    LeaveCriticalSection(&flag_lock);
}
#else
static pthread_mutex_t flag_lock = PTHREAD_MUTEX_INITIALIZER;

static void flag_mutex_lock(void) {
    pthread_mutex_lock(&flag_lock);
}

static void flag_mutex_unlock(void) {
    pthread_mutex_unlock(&flag_lock);
}
#endif

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int chunk_crc_ok(const unsigned char *type, uint32_t len, const unsigned char *crc_bytes) {
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, type, (uInt)(4u + len));
    return (uint32_t)crc == be32(crc_bytes);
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

/* Décode un PNG RGBA8. N'écrit pas l'atlas global. 0 si CRC, format ou inflate refuse. */
static int decode_png(const unsigned char *png, unsigned png_len,
                      unsigned char **out_pixels, int *out_w, int *out_h) {
    const unsigned char *p, *end, *sig = (const unsigned char *)"\x89PNG\r\n\x1a\n";
    unsigned char *idat = NULL, *raw = NULL, *pixels = NULL;
    size_t idat_len = 0, idat_cap = 0, raw_len;
    int w = 0, h = 0, bit = 0, ctype = 0, inter = 0;
    z_stream strm;
    int zinit = 0, rc;

    if (out_pixels) *out_pixels = NULL;
    if (!png || png_len < 8 || memcmp(png, sig, 8) != 0) goto fail;
    p = png + 8;
    end = png + png_len;
    while (p + 12 <= end) {
        uint32_t len = be32(p);
        const unsigned char *type = p + 4;
        const unsigned char *data;
        if (len > 48u * 1024u * 1024u) goto fail;
        if (p + 12 + len > end) goto fail;
        if (!chunk_crc_ok(type, len, p + 8 + len)) goto fail;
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
    pixels = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
    if (!raw || !pixels) goto fail;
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
    if (!unfilter(pixels, raw, w, h)) goto fail;
    free(raw);
    free(idat);
    if (out_pixels) *out_pixels = pixels;
    else free(pixels);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return 1;
fail:
    if (zinit) inflateEnd(&strm);
    free(raw);
    free(idat);
    free(pixels);
    return 0;
}

/* Appelé sous le mutex. Un échec laisse l'état vide : l'appel suivant réessaie. */
static int decode_locked(void) {
    unsigned char *pixels = NULL;
    int w = 0, h = 0;
    if (atlas_state == 1 && atlas) return 1;
    if (!decode_png(pg_flag_png, pg_flag_png_len, &pixels, &w, &h)) {
        atlas_state = 0;
        return 0;
    }
    free(atlas);
    atlas = pixels;
    atlas_w = w;
    atlas_h = h;
    atlas_state = 1;
    return 1;
}

/* Réservé aux tests : 1 si le PNG passe CRC, format et inflate. */
int pg_flag_png_accepts(const unsigned char *png, unsigned len) {
    unsigned char *pixels = NULL;
    int w = 0, h = 0;
    if (!decode_png(png, len, &pixels, &w, &h)) return 0;
    free(pixels);
    return w > 0 && h > 0;
}

static int flag_rect_in_atlas(const PgFlagGeom *g) {
    if (!g || atlas_w < 1 || atlas_h < 1) return 0;
    if (g->w < 1 || g->h < 1) return 0;
    if ((int)g->x + (int)g->w > atlas_w) return 0;
    if ((int)g->y + (int)g->h > atlas_h) return 0;
    return 1;
}

int pg_flag_count(void) { return pg_flag_geom_count; }

float pg_flag_aspect(int i) {
    if (i < 0 || i >= pg_flag_geom_count) return 0.f;
    return pg_flag_geom[i].aspect;
}

int pg_flag_uv(int i, float uv[4]) {
    float u0, v0, u1, v1;
    int w, h;
    if (!uv || i < 0 || i >= pg_flag_geom_count) return 0;
    flag_mutex_lock();
    if (atlas_w < 1 || atlas_h < 1) {
        if (!decode_locked()) {
            flag_mutex_unlock();
            return 0;
        }
    }
    w = atlas_w;
    h = atlas_h;
    if (!flag_rect_in_atlas(&pg_flag_geom[i])) {
        flag_mutex_unlock();
        return 0;
    }
    flag_mutex_unlock();
    u0 = (float)pg_flag_geom[i].x / (float)w;
    v0 = (float)pg_flag_geom[i].y / (float)h;
    u1 = (float)(pg_flag_geom[i].x + pg_flag_geom[i].w) / (float)w;
    v1 = (float)(pg_flag_geom[i].y + pg_flag_geom[i].h) / (float)h;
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
    if (!rgba || i < 0 || i >= pg_flag_geom_count) return 0;
    flag_mutex_lock();
    if (!decode_locked()) {
        flag_mutex_unlock();
        return 0;
    }
    g = &pg_flag_geom[i];
    if (!flag_rect_in_atlas(g) || x < 0 || y < 0 || x >= g->w || y >= g->h) {
        flag_mutex_unlock();
        return 0;
    }
    off = ((size_t)(g->y + y) * (size_t)atlas_w + (size_t)(g->x + x)) * 4u;
    memcpy(rgba, atlas + off, 4);
    flag_mutex_unlock();
    return 1;
}

int pg_flag_atlas(int *w, int *h, const unsigned char **rgba) {
    unsigned char *copy = NULL;
    size_t nbytes;
    flag_mutex_lock();
    if (!decode_locked()) {
        flag_mutex_unlock();
        return 0;
    }
    if (w) *w = atlas_w;
    if (h) *h = atlas_h;
    if (rgba) {
        nbytes = (size_t)atlas_w * (size_t)atlas_h * 4u;
        copy = (unsigned char *)malloc(nbytes);
        if (!copy) {
            flag_mutex_unlock();
            return 0;
        }
        memcpy(copy, atlas, nbytes);
        *rgba = copy;
    }
    flag_mutex_unlock();
    return 1;
}

void pg_flag_copy_free(const unsigned char *copy) {
    free((void *)copy);
}

void pg_flag_atlas_release(void) {
    flag_mutex_lock();
    free(atlas);
    atlas = NULL;
    atlas_state = 0;
    flag_mutex_unlock();
}

/* Même hachage que SectionFoule sur Mac : le siège, pas un compteur de dessin. */
static uint32_t crowd_flag_hash(uint32_t a, uint32_t b) {
    uint32_t x = a + b * 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float crowd_flag_u(uint32_t h) {
    return (float)(h & 0x00FFFFFFu) / (float)0x01000000u;
}

int pg_crowd_seat_flag(unsigned seed, int seat_index, int *noc) {
    PgStandSeat seat;
    uint32_t h0, h2;
    float u0, u2;
    if (noc) *noc = -1;
    if (!pg_stand_seat(seat_index, &seat)) return 0;
    h0 = crowd_flag_hash(seed, (uint32_t)(seat.global_row * 4096 + seat.slot * 17 + seat.section * 257));
    h2 = crowd_flag_hash(h0, 0xEE11u);
    u0 = crowd_flag_u(h0);
    u2 = crowd_flag_u(h2);
    /* enfant u0 < 0,10 ; dormeur 0,42 ≤ u0 < 0,50 ; lod > 2 trop loin. */
    if (!(u2 > 0.78f && seat.lod <= 2 && !(u0 < 0.10f) && !(u0 >= 0.42f && u0 < 0.50f))) return 0;
    if (noc) *noc = pg_flag_index_for_slot(seed, seat.index);
    return 1;
}

/* Mêmes constantes que FouleNod.swift. */
enum {
    PG_FOULE_QUEBEC = 18,
    PG_FOULE_PASS_ROW = 1,
    PG_FOULE_PASS_FILE = 0,
    PG_FOULE_PASS_SLOT0 = 10,
    PG_FOULE_PASS_COUNT = 5,
    PG_FOULE_SIGN_ROW = 1,
    PG_FOULE_SIGN_FILE = 0,
    PG_FOULE_SIGN_SLOT = 18,
    PG_FOULE_POCKET_ROW = 0,
    PG_FOULE_POCKET_FILE = 1,
    PG_FOULE_POCKET_SLOT0 = 0,
    PG_FOULE_CANADA_ROW = 0,
    PG_FOULE_CANADA_FILE = 0,
    PG_FOULE_CANADA_SLOT0 = 22,
    PG_FOULE_CANADA_SHOWCASE = 4,
    PG_FOULE_FLAG_COUNT = 8,
    PG_FOULE_FLAG_CANADA = 4
};

static int noc_by_code(const char *code) {
    int i, n = pg_noc_count();
    if (!code) return -1;
    for (i = 0; i < n; i++) {
        const char *c = pg_noc_code(i);
        if (c && strcmp(c, code) == 0) return i;
    }
    return -1;
}

/* Uruguay, Géorgie et Malte ne sont pas dans l'atlas des 109 : le Mac les stylise. */
static int foule_flag_noc(int id) {
    switch (id) {
    case 3: return noc_by_code("RSA");
    case 4: return noc_by_code("CAN");
    case 6: return noc_by_code("LUX");
    case 7: return noc_by_code("GER");
    case 8: return noc_by_code("CZE");
    default: return -1;
    }
}

static int canada_arena(int arena) {
    return arena >= 18;
}

static int pocket_count(int arena) {
    return PG_FOULE_FLAG_COUNT - (canada_arena(arena) ? 1 : 0);
}

static int pocket_flag_id(int arena, int index) {
    int i = 0, flag;
    for (flag = 1; flag <= PG_FOULE_FLAG_COUNT; flag++) {
        if (canada_arena(arena) && flag == PG_FOULE_FLAG_CANADA) continue;
        if (i == index) return flag;
        i++;
    }
    return 0;
}

/* nod : 1 passage, 2 pancarte, 3 poche, 4 vitrine Canada. flag_id 0 si aucun. */
static void seat_role(int arena, int row, int file, int slot, int *nod, int *flag_id) {
    *nod = 0;
    *flag_id = 0;
    if (arena == PG_FOULE_QUEBEC && row == PG_FOULE_PASS_ROW && file == PG_FOULE_PASS_FILE
        && slot >= PG_FOULE_PASS_SLOT0 && slot < PG_FOULE_PASS_SLOT0 + PG_FOULE_PASS_COUNT) {
        *nod = 1;
        return;
    }
    if (arena == PG_FOULE_QUEBEC && row == PG_FOULE_SIGN_ROW && file == PG_FOULE_SIGN_FILE
        && slot == PG_FOULE_SIGN_SLOT) {
        *nod = 2;
        return;
    }
    if (row == PG_FOULE_POCKET_ROW && file == PG_FOULE_POCKET_FILE && slot >= PG_FOULE_POCKET_SLOT0) {
        int i = slot - PG_FOULE_POCKET_SLOT0;
        if (i < pocket_count(arena)) {
            *nod = 3;
            *flag_id = pocket_flag_id(arena, i);
            return;
        }
    }
    if (canada_arena(arena) && row == PG_FOULE_CANADA_ROW && file == PG_FOULE_CANADA_FILE
        && slot >= PG_FOULE_CANADA_SLOT0 && slot < PG_FOULE_CANADA_SLOT0 + PG_FOULE_CANADA_SHOWCASE) {
        *nod = 4;
        *flag_id = PG_FOULE_FLAG_CANADA;
    }
}

int pg_crowd_seat_drawn_flag(unsigned seed, int arena, int seat_index, int full_detail,
                             int *noc, int *foule_id, int *big, int *scale_one) {
    PgStandSeat seat;
    int row, file, slot, nod = 0, flag_id = 0, has, lod, atlas = -1;
    if (noc) *noc = -1;
    if (foule_id) *foule_id = 0;
    if (big) *big = 0;
    if (scale_one) *scale_one = 0;
    if (!pg_stand_seat(seat_index, &seat)) return 0;
    row = seat_index / (PG_STAND_FILES * PG_STAND_SLOTS);
    file = (seat_index / PG_STAND_SLOTS) % PG_STAND_FILES;
    slot = seat_index % PG_STAND_SLOTS;
    seat_role(arena, row, file, slot, &nod, &flag_id);
    if (scale_one && ((arena == PG_FOULE_QUEBEC && row == PG_FOULE_PASS_ROW) || nod != 0))
        *scale_one = 1;
    has = pg_crowd_seat_flag(seed, seat_index, &atlas);
    /* Passage et pancarte : le Mac retire le drapeau de foule. */
    if (nod == 1 || nod == 2) has = 0;
    lod = seat.lod;
    if (nod == 3 || nod == 4) lod = 0;
    if (full_detail && flag_id != 0) {
        if (noc) *noc = foule_flag_noc(flag_id);
        if (foule_id) *foule_id = flag_id;
        if (big) *big = 1;
        return 1;
    }
    if (has && lod <= 2 && full_detail && canada_arena(arena)) {
        if (noc) *noc = foule_flag_noc(PG_FOULE_FLAG_CANADA);
        if (foule_id) *foule_id = PG_FOULE_FLAG_CANADA;
        return 1;
    }
    if (has && lod <= 2) {
        if (noc) *noc = atlas;
        return 1;
    }
    return 0;
}
