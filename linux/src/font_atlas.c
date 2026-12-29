/* Rasterisation Audiowide / Exo 2 pour le HUD Linux. */
#define _POSIX_C_SOURCE 200809L
#include "font_atlas.h"

#include "pong3d.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <GL/gl.h>
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#define ATLAS 2048
#define MAX_GLYPH 512

typedef struct {
    stbtt_fontinfo info;
    unsigned char *ttf;
    unsigned tex;
    unsigned char *pix;
    int pack_x, pack_y, row_h;
    float ascent, scale;
    PgGlyph glyphs[MAX_GLYPH];
    uint32_t cps[MAX_GLYPH];
    int nglyph;
    int ok;
} Face;

static Face g_face[2];
static int g_ready;

static int read_file(const char *path, unsigned char **out, int *len) {
    FILE *f = fopen(path, "rb");
    long n;
    unsigned char *buf;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    n = ftell(f);
    if (n < 64 || n > 8 * 1024 * 1024) {
        fclose(f);
        return 0;
    }
    rewind(f);
    buf = (unsigned char *)malloc((size_t)n);
    if (!buf) {
        fclose(f);
        return 0;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return 0;
    }
    fclose(f);
    *out = buf;
    *len = (int)n;
    return 1;
}

static void exe_dir(char *out, int cap) {
    char link[512];
    ssize_t n = readlink("/proc/self/exe", link, sizeof(link) - 1);
    char *slash;
    out[0] = 0;
    if (n <= 0) return;
    link[n] = 0;
    slash = strrchr(link, '/');
    if (!slash) return;
    *slash = 0;
    snprintf(out, (size_t)cap, "%s", link);
}

static int try_font(const char *dir, const char *file, unsigned char **ttf) {
    char path[768];
    int len = 0;
    if (!dir || !dir[0]) return 0;
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    return read_file(path, ttf, &len);
}

static int load_ttf(const char *file, unsigned char **ttf) {
    char exe[512];
    const char *home = getenv("HOME");
    exe_dir(exe, (int)sizeof(exe));
    if (try_font(exe, file, ttf)) return 1;
    if (exe[0]) {
        char share[576];
        snprintf(share, sizeof(share), "%s/../share", exe);
        if (try_font(share, file, ttf)) return 1;
        snprintf(share, sizeof(share), "%s/../../assets/fonts", exe);
        if (try_font(share, file, ttf)) return 1;
    }
    if (exe[0]) {
        char share[576];
        snprintf(share, sizeof(share), "%s/assets/fonts", exe);
        if (try_font(share, file, ttf)) return 1;
    }
    if (try_font("assets/fonts", file, ttf)) return 1;
    if (try_font("../assets/fonts", file, ttf)) return 1;
    if (try_font("linux/build/assets/fonts", file, ttf)) return 1;
    if (try_font("linux/dist/share", file, ttf)) return 1;
    if (try_font("linux/dist/bin/assets/fonts", file, ttf)) return 1;
    if (home && home[0]) {
        char share[576];
        snprintf(share, sizeof(share), "%s/.local/share/krackhead-productions/share", home);
        if (try_font(share, file, ttf)) return 1;
    }
    return 0;
}

static int bake_glyph(Face *f, uint32_t cp) {
    int x0, y0, x1, y1, gw, gh, adv, lsb, i, pad = 3;
    unsigned char *bmp;
    PgGlyph *g;
    if (f->nglyph >= MAX_GLYPH) return 0;
    if (!stbtt_FindGlyphIndex(&f->info, (int)cp)) {
        g = &f->glyphs[f->nglyph];
        memset(g, 0, sizeof(*g));
        stbtt_GetCodepointHMetrics(&f->info, (int)cp, &adv, &lsb);
        g->adv = adv * f->scale;
        f->cps[f->nglyph++] = cp;
        return 1;
    }
    stbtt_GetCodepointBitmapBox(&f->info, (int)cp, f->scale, f->scale, &x0, &y0, &x1, &y1);
    stbtt_GetCodepointHMetrics(&f->info, (int)cp, &adv, &lsb);
    gw = x1 - x0;
    gh = y1 - y0;
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    if (f->pack_x + gw + pad * 2 > ATLAS) {
        f->pack_x = 0;
        f->pack_y += f->row_h;
        f->row_h = 0;
    }
    if (f->pack_y + gh + pad * 2 > ATLAS) return 0;
    bmp = stbtt_GetCodepointBitmap(&f->info, f->scale, f->scale, (int)cp, &gw, &gh, 0, 0);
    for (i = 0; i < gh; i++) {
        memcpy(f->pix + (f->pack_y + pad + i) * ATLAS + f->pack_x + pad, bmp + i * gw, (size_t)gw);
    }
    stbtt_FreeBitmap(bmp, NULL);
    g = &f->glyphs[f->nglyph];
    g->u0 = (float)f->pack_x / (float)ATLAS;
    g->v0 = (float)f->pack_y / (float)ATLAS;
    g->u1 = (float)(f->pack_x + gw + pad * 2) / (float)ATLAS;
    g->v1 = (float)(f->pack_y + gh + pad * 2) / (float)ATLAS;
    g->w = (float)(gw + pad * 2);
    g->h = (float)(gh + pad * 2);
    g->bx = (float)x0 - (float)pad;
    g->top = (float)(-y0) + (float)pad;
    g->adv = adv * f->scale;
    f->cps[f->nglyph++] = cp;
    f->pack_x += gw + pad * 2;
    if (gh + pad * 2 > f->row_h) f->row_h = gh + pad * 2;
    return 1;
}

static int init_face(Face *f, const char *file) {
    int ascent, descent, lineGap;
    memset(f, 0, sizeof(*f));
    if (!load_ttf(file, &f->ttf)) return 0;
    if (!stbtt_InitFont(&f->info, f->ttf, stbtt_GetFontOffsetForIndex(f->ttf, 0))) {
        free(f->ttf);
        f->ttf = NULL;
        return 0;
    }
    f->scale = stbtt_ScaleForPixelHeight(&f->info, (float)PG_FONT_PX);
    stbtt_GetFontVMetrics(&f->info, &ascent, &descent, &lineGap);
    f->ascent = ascent * f->scale;
    f->pix = (unsigned char *)calloc(ATLAS * ATLAS, 1);
    if (!f->pix) return 0;
    glGenTextures(1, &f->tex);
    glBindTexture(GL_TEXTURE_2D, f->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, ATLAS, ATLAS, 0, GL_RED, GL_UNSIGNED_BYTE, f->pix);
    f->ok = 1;
    return 1;
}

static void upload_face(Face *f) {
    if (!f->ok) return;
    glBindTexture(GL_TEXTURE_2D, f->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, ATLAS, ATLAS, 0, GL_RED, GL_UNSIGNED_BYTE, f->pix);
}

int pg_font_init(void) {
    if (g_ready) return g_face[0].ok && g_face[1].ok;
    g_ready = 1;
    if (!init_face(&g_face[0], "Audiowide-Regular.ttf")) return 0;
    if (!init_face(&g_face[1], "Exo2.ttf")) return 0;
    return 1;
}

void pg_font_shutdown(void) {
    int i;
    for (i = 0; i < 2; i++) {
        if (g_face[i].tex) glDeleteTextures(1, &g_face[i].tex);
        free(g_face[i].pix);
        free(g_face[i].ttf);
        memset(&g_face[i], 0, sizeof(g_face[i]));
    }
    g_ready = 0;
}

int pg_font_ready(void) { return g_face[0].ok && g_face[1].ok; }

unsigned pg_font_tex(int kind) {
    if (kind < 0 || kind > 1) kind = 0;
    return g_face[kind].tex;
}

float pg_font_ascent(int kind) {
    if (kind < 0 || kind > 1) kind = 0;
    return g_face[kind].ascent;
}

int pg_font_glyph(int kind, uint32_t cp, PgGlyph *out) {
    Face *f;
    int i, before;
    if (kind < 0 || kind > 1) kind = PG_FONT_BODY;
    f = &g_face[kind];
    if (!f->ok || !out) return 0;
    for (i = 0; i < f->nglyph; i++) {
        if (f->cps[i] == cp) {
            *out = f->glyphs[i];
            return 1;
        }
    }
    before = f->nglyph;
    if (!bake_glyph(f, cp)) return 0;
    if (f->nglyph != before) upload_face(f);
    *out = f->glyphs[f->nglyph - 1];
    return 1;
}

float pg_font_measure(int kind, float size, const char *s) {
    const char *p = s ? s : "";
    float k = size / (float)PG_FONT_PX;
    float w = 0;
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        PgGlyph g;
        if (cp == 0) break;
        if (pg_font_glyph(kind, cp, &g)) w += g.adv * k;
    }
    return w;
}
