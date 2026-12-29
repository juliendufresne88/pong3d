/* Rasterisation Audiowide / Exo 2 pour le HUD Windows (stb_truetype).
 * Module séparé de core/src/font.c : le repli 5×7 du cœur reste inchangé. */
#ifndef PONG3D_WIN_FONT_TTF_H
#define PONG3D_WIN_FONT_TTF_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { WIN_FONT_TITLE = 0, WIN_FONT_BODY = 1 };
enum { WIN_FONT_PX = 64 };
enum { WIN_FONT_ATLAS = 2048 };

typedef struct WinGlyph {
    float u0, v0, u1, v1;
    float w, h, bx, top, adv;
} WinGlyph;

int win_font_init(void);
void win_font_shutdown(void);
int win_font_ready(void);
const unsigned char *win_font_pixels(void);
int win_font_atlas_size(void);
int win_font_dirty(void);
void win_font_clear_dirty(void);
float win_font_ascent(int kind);
int win_font_glyph(int kind, uint32_t cp, WinGlyph *out);
float win_font_measure(int kind, float size, const char *s);

#ifdef __cplusplus
}
#endif

#endif
