/* Atlas des 109 drapeaux (même ordre que noc.c).
 * Le PNG est produit par tools/build_flag_atlas.py : SVG officiels, rendu 4×, réduction boîte.
 * Décodage PNG 8 bits RGBA non entrelacé, assez pour ce fichier-là. */
#include "pong3d.h"

#include <stdlib.h>
#include <string.h>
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
    uint32_t crc = 0xFFFFFFFFu;
    size_t i, n = (size_t)len + 4u;
    for (i = 0; i < n; i++) {
        int b;
        crc ^= type[i];
        for (b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return (~crc) == be32(crc_bytes);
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


/* Décompresseur zlib (RFC 1950) + DEFLATE (RFC 1951) pur C11, autonome (sans libz). */
typedef struct {
    const unsigned char *in;
    size_t len, pos;
    uint32_t bitbuf;
    int bitcnt;
} PgInflBits;

static int pg_ib_bits(PgInflBits *b, int n, uint32_t *out) {
    while (b->bitcnt < n) {
        if (b->pos >= b->len) return 0;
        b->bitbuf |= (uint32_t)b->in[b->pos++] << b->bitcnt;
        b->bitcnt += 8;
    }
    *out = b->bitbuf & ((1u << n) - 1u);
    b->bitbuf >>= n;
    b->bitcnt -= n;
    return 1;
}

typedef struct {
    uint16_t count[16];
    uint16_t sym[288];
} PgInflHuff;

static int pg_ih_build(PgInflHuff *h, const uint8_t *lens, int n) {
    uint16_t offs[16];
    int i, left = 1;
    memset(h->count, 0, sizeof h->count);
    for (i = 0; i < n; i++) {
        if (lens[i] > 15) return 0;
        h->count[lens[i]]++;
    }
    if (h->count[0] == (uint16_t)n) return 1;
    for (i = 1; i <= 15; i++) {
        left <<= 1;
        left -= h->count[i];
        if (left < 0) return 0;
    }
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = (uint16_t)(offs[i] + h->count[i]);
    for (i = 0; i < n; i++) {
        if (lens[i] != 0) h->sym[offs[lens[i]]++] = (uint16_t)i;
    }
    return 1;
}

static int pg_ih_dec(PgInflBits *b, const PgInflHuff *h, int *out) {
    int code = 0, first = 0, idx = 0, len;
    for (len = 1; len <= 15; len++) {
        uint32_t bit = 0;
        if (!pg_ib_bits(b, 1, &bit)) return 0;
        code |= (int)bit;
        if (code - h->count[len] < first) {
            *out = h->sym[idx + (code - first)];
            return 1;
        }
        idx += h->count[len];
        first = (first + h->count[len]) << 1;
        code <<= 1;
    }
    return 0;
}

static int pg_infl_codes(PgInflBits *b, const PgInflHuff *lit, const PgInflHuff *dist,
                         unsigned char *out, size_t out_cap, size_t *out_pos) {
    static const uint16_t lbase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t lext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t dbase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t dext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    for (;;) {
        int sym = 0;
        if (!pg_ih_dec(b, lit, &sym)) return 0;
        if (sym < 256) {
            if (*out_pos >= out_cap) return 0;
            out[(*out_pos)++] = (unsigned char)sym;
        } else if (sym == 256) {
            return 1;
        } else {
            int li = sym - 257, dsym = 0;
            uint32_t ex = 0, mlen, mdist;
            if (li < 0 || li >= 29) return 0;
            if (lext[li] && !pg_ib_bits(b, lext[li], &ex)) return 0;
            mlen = (uint32_t)lbase[li] + ex;
            if (!pg_ih_dec(b, dist, &dsym) || dsym < 0 || dsym >= 30) return 0;
            ex = 0;
            if (dext[dsym] && !pg_ib_bits(b, dext[dsym], &ex)) return 0;
            mdist = (uint32_t)dbase[dsym] + ex;
            if (mdist == 0 || mdist > *out_pos || *out_pos + mlen > out_cap) return 0;
            while (mlen--) {
                out[*out_pos] = out[*out_pos - mdist];
                (*out_pos)++;
            }
        }
    }
}

static int pg_zlib_inflate(const unsigned char *in, size_t in_len,
                           unsigned char *out, size_t out_len) {
    PgInflBits b;
    size_t out_pos = 0;
    uint32_t cmf, flg, bfinal = 0, btype = 0, s1 = 1, s2 = 0, want_adler;
    size_t i;
    if (!in || !out || in_len < 6) return 0;
    cmf = in[0]; flg = in[1];
    if ((cmf & 0x0Fu) != 8u || ((cmf >> 4) > 7u) || (((cmf << 8) + flg) % 31u != 0u) || (flg & 0x20u))
        return 0;
    b.in = in + 2;
    b.len = in_len - 6;
    b.pos = 0;
    b.bitbuf = 0;
    b.bitcnt = 0;
    do {
        if (!pg_ib_bits(&b, 1, &bfinal) || !pg_ib_bits(&b, 2, &btype)) return 0;
        if (btype == 0) {
            uint16_t len, nlen;
            b.bitbuf = 0; b.bitcnt = 0;
            if (b.pos + 4 > b.len) return 0;
            len = (uint16_t)(b.in[b.pos] | ((uint16_t)b.in[b.pos + 1] << 8));
            nlen = (uint16_t)(b.in[b.pos + 2] | ((uint16_t)b.in[b.pos + 3] << 8));
            b.pos += 4;
            if ((uint16_t)(~len) != nlen || b.pos + len > b.len || out_pos + len > out_len) return 0;
            memcpy(out + out_pos, b.in + b.pos, len);
            b.pos += len;
            out_pos += len;
        } else if (btype == 1) {
            uint8_t ll[288], dl[30];
            PgInflHuff lh, dh;
            for (i = 0; i <= 143; i++) ll[i] = 8;
            for (; i <= 255; i++) ll[i] = 9;
            for (; i <= 279; i++) ll[i] = 7;
            for (; i <= 287; i++) ll[i] = 8;
            for (i = 0; i < 30; i++) dl[i] = 5;
            if (!pg_ih_build(&lh, ll, 288) || !pg_ih_build(&dh, dl, 30)) return 0;
            if (!pg_infl_codes(&b, &lh, &dh, out, out_len, &out_pos)) return 0;
        } else if (btype == 2) {
            static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            uint32_t hlit = 0, hdist = 0, hclen = 0, v = 0;
            uint8_t cl[19], lens[288 + 32];
            PgInflHuff ch, lh, dh;
            int total, idx = 0;
            if (!pg_ib_bits(&b, 5, &hlit) || !pg_ib_bits(&b, 5, &hdist) || !pg_ib_bits(&b, 4, &hclen))
                return 0;
            hlit += 257; hdist += 1; hclen += 4;
            if (hlit > 286 || hdist > 30) return 0;
            memset(cl, 0, sizeof cl);
            for (i = 0; i < hclen; i++) {
                if (!pg_ib_bits(&b, 3, &v)) return 0;
                cl[order[i]] = (uint8_t)v;
            }
            if (!pg_ih_build(&ch, cl, 19)) return 0;
            total = (int)(hlit + hdist);
            while (idx < total) {
                int sym = 0, rep = 0;
                uint8_t val = 0;
                if (!pg_ih_dec(&b, &ch, &sym)) return 0;
                if (sym < 16) {
                    lens[idx++] = (uint8_t)sym;
                } else {
                    if (sym == 16) {
                        if (idx == 0 || !pg_ib_bits(&b, 2, &v)) return 0;
                        val = lens[idx - 1]; rep = (int)v + 3;
                    } else if (sym == 17) {
                        if (!pg_ib_bits(&b, 3, &v)) return 0;
                        val = 0; rep = (int)v + 3;
                    } else if (sym == 18) {
                        if (!pg_ib_bits(&b, 7, &v)) return 0;
                        val = 0; rep = (int)v + 11;
                    } else return 0;
                    if (idx + rep > total) return 0;
                    while (rep--) lens[idx++] = val;
                }
            }
            if (lens[256] == 0) return 0;
            if (!pg_ih_build(&lh, lens, (int)hlit) || !pg_ih_build(&dh, lens + hlit, (int)hdist)) return 0;
            if (!pg_infl_codes(&b, &lh, &dh, out, out_len, &out_pos)) return 0;
        } else {
            return 0;
        }
    } while (!bfinal);
    if (out_pos != out_len) return 0;
    for (i = 0; i < out_len; i++) {
        s1 = (s1 + out[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    want_adler = ((uint32_t)in[in_len - 4] << 24) | ((uint32_t)in[in_len - 3] << 16) |
                 ((uint32_t)in[in_len - 2] << 8) | (uint32_t)in[in_len - 1];
    return ((s2 << 16) | s1) == want_adler;
}

/* Décode un PNG RGBA8. N'écrit pas l'atlas global. 0 si CRC, format ou inflate refuse. */
static int decode_png(const unsigned char *png, unsigned png_len,
                      unsigned char **out_pixels, int *out_w, int *out_h) {
    const unsigned char *p, *end, *sig = (const unsigned char *)"\x89PNG\r\n\x1a\n";
    unsigned char *idat = NULL, *raw = NULL, *pixels = NULL;
    size_t idat_len = 0, idat_cap = 0, raw_len;
    int w = 0, h = 0, bit = 0, ctype = 0, inter = 0;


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
    if (!pg_zlib_inflate(idat, idat_len, raw, raw_len)) goto fail;
    if (!unfilter(pixels, raw, w, h)) goto fail;
    free(raw);
    free(idat);
    if (out_pixels) *out_pixels = pixels;
    else free(pixels);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return 1;
fail:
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
