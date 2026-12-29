/* Rasterisation Audiowide (titres) et Exo 2 (texte) pour le client Windows. */
#include "win_font_ttf.h"

#include "pong3d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#define ATLAS WIN_FONT_ATLAS
#define MAX_GLYPH 768

typedef struct {
    stbtt_fontinfo info;
    unsigned char *ttf;
    float ascent, scale;
    WinGlyph glyphs[MAX_GLYPH];
    uint32_t cps[MAX_GLYPH];
    int nglyph;
    int ok;
} Face;

static Face g_face[2];
static unsigned char *g_pix;
static int g_pack_x, g_pack_y, g_row_h;
static int g_ready, g_dirty;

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

static int try_font(const char *dir, const char *file, unsigned char **ttf) {
    char path[768];
    int len = 0;
    if (!dir || !dir[0]) return 0;
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    if (read_file(path, ttf, &len)) return 1;
    snprintf(path, sizeof(path), "%s\\%s", dir, file);
    return read_file(path, ttf, &len);
}

static void exe_dir(char *out, int cap) {
    out[0] = 0;
#ifdef _WIN32
    {
        wchar_t wpath[MAX_PATH];
        char utf8[MAX_PATH * 3];
        DWORD n = GetModuleFileNameW(NULL, wpath, MAX_PATH);
        char *slash;
        if (n == 0 || n >= MAX_PATH) return;
        if (!WideCharToMultiByte(CP_UTF8, 0, wpath, -1, utf8, (int)sizeof(utf8), NULL, NULL)) return;
        slash = strrchr(utf8, '\\');
        if (!slash) slash = strrchr(utf8, '/');
        if (!slash) return;
        *slash = 0;
        snprintf(out, (size_t)cap, "%s", utf8);
    }
#else
    (void)cap;
#endif
}

static int load_ttf(const char *file, unsigned char **ttf) {
    char exe[512];
    exe_dir(exe, (int)sizeof(exe));
    if (exe[0]) {
        char dir[576];
        snprintf(dir, sizeof(dir), "%s/assets/fonts", exe);
        if (try_font(dir, file, ttf)) return 1;
        snprintf(dir, sizeof(dir), "%s\\assets\\fonts", exe);
        if (try_font(dir, file, ttf)) return 1;
        snprintf(dir, sizeof(dir), "%s/../../assets/fonts", exe);
        if (try_font(dir, file, ttf)) return 1;
        snprintf(dir, sizeof(dir), "%s\\..\\..\\assets\\fonts", exe);
        if (try_font(dir, file, ttf)) return 1;
        snprintf(dir, sizeof(dir), "%s/../../../assets/fonts", exe);
        if (try_font(dir, file, ttf)) return 1;
    }
    if (try_font("assets/fonts", file, ttf)) return 1;
    if (try_font("../assets/fonts", file, ttf)) return 1;
    if (try_font("../../assets/fonts", file, ttf)) return 1;
    return 0;
}

static int bake_glyph(Face *f, uint32_t cp) {
    int x0, y0, x1, y1, gw, gh, adv, lsb, i, pad = 3;
    unsigned char *bmp;
    WinGlyph *g;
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
    if (g_pack_x + gw + pad * 2 > ATLAS) {
        g_pack_x = 0;
        g_pack_y += g_row_h;
        g_row_h = 0;
    }
    if (g_pack_y + gh + pad * 2 > ATLAS - 2) return 0;
    bmp = stbtt_GetCodepointBitmap(&f->info, f->scale, f->scale, (int)cp, &gw, &gh, 0, 0);
    if (!bmp) return 0;
    for (i = 0; i < gh; i++) {
        memcpy(g_pix + (g_pack_y + pad + i) * ATLAS + g_pack_x + pad, bmp + i * gw, (size_t)gw);
    }
    stbtt_FreeBitmap(bmp, NULL);
    g = &f->glyphs[f->nglyph];
    g->u0 = (float)g_pack_x / (float)ATLAS;
    g->v0 = (float)g_pack_y / (float)ATLAS;
    g->u1 = (float)(g_pack_x + gw + pad * 2) / (float)ATLAS;
    g->v1 = (float)(g_pack_y + gh + pad * 2) / (float)ATLAS;
    g->w = (float)(gw + pad * 2);
    g->h = (float)(gh + pad * 2);
    g->bx = (float)x0 - (float)pad;
    g->top = (float)(-y0) + (float)pad;
    g->adv = adv * f->scale;
    f->cps[f->nglyph++] = cp;
    g_pack_x += gw + pad * 2;
    if (gh + pad * 2 > g_row_h) g_row_h = gh + pad * 2;
    g_pix[(ATLAS - 1) * ATLAS + (ATLAS - 1)] = 255;
    g_dirty = 1;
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
    f->scale = stbtt_ScaleForPixelHeight(&f->info, (float)WIN_FONT_PX);
    stbtt_GetFontVMetrics(&f->info, &ascent, &descent, &lineGap);
    f->ascent = (float)ascent * f->scale;
    f->ok = 1;
    return 1;
}

int win_font_init(void) {
    if (g_ready) return g_face[0].ok && g_face[1].ok;
    g_ready = 1;
    g_pix = (unsigned char *)calloc(ATLAS * ATLAS, 1);
    if (!g_pix) return 0;
    g_pix[(ATLAS - 1) * ATLAS + (ATLAS - 1)] = 255;
    g_dirty = 1;
    if (!init_face(&g_face[0], "Audiowide-Regular.ttf")) return 0;
    if (!init_face(&g_face[1], "Exo2.ttf")) return 0;
    return 1;
}

void win_font_shutdown(void) {
    int i;
    for (i = 0; i < 2; i++) {
        free(g_face[i].ttf);
        memset(&g_face[i], 0, sizeof(g_face[i]));
    }
    free(g_pix);
    g_pix = NULL;
    g_ready = 0;
    g_dirty = 0;
    g_pack_x = g_pack_y = g_row_h = 0;
}

int win_font_ready(void) { return g_face[0].ok && g_face[1].ok; }

const unsigned char *win_font_pixels(void) { return g_pix; }

int win_font_atlas_size(void) { return ATLAS; }

int win_font_dirty(void) { return g_dirty; }

void win_font_clear_dirty(void) { g_dirty = 0; }

float win_font_ascent(int kind) {
    if (kind < 0 || kind > 1) kind = 0;
    return g_face[kind].ascent;
}

int win_font_glyph(int kind, uint32_t cp, WinGlyph *out) {
    Face *f;
    int i;
    if (kind < 0 || kind > 1) kind = WIN_FONT_BODY;
    f = &g_face[kind];
    if (!f->ok || !out) return 0;
    for (i = 0; i < f->nglyph; i++) {
        if (f->cps[i] == cp) {
            *out = f->glyphs[i];
            return 1;
        }
    }
    if (!bake_glyph(f, cp)) return 0;
    *out = f->glyphs[f->nglyph - 1];
    return 1;
}

float win_font_measure(int kind, float size, const char *s) {
    const char *p = s ? s : "";
    float k = size / (float)WIN_FONT_PX;
    float w = 0;
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        WinGlyph g;
        if (cp == 0) break;
        if (cp == '\n') continue;
        if (win_font_glyph(kind, cp, &g)) {
            if (g.w < 0.5f && cp != ' ' && kind != WIN_FONT_BODY) {
                WinGlyph b;
                if (win_font_glyph(WIN_FONT_BODY, cp, &b) && (b.w > 0.5f || b.adv > 0)) {
                    w += b.adv * k;
                    continue;
                }
            }
            if (g.w < 0.5f && cp != ' ') w += size * 0.62f;
            else w += g.adv * k;
        }
    }
    return w;
}
