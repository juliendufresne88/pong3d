/* Atlas Audiowide (titre) et Exo 2 (corps), comme FontAtlas sur Mac. */
#ifndef PONG3D_LINUX_FONT_ATLAS_H
#define PONG3D_LINUX_FONT_ATLAS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { PG_FONT_TITLE = 0, PG_FONT_BODY = 1 };
enum { PG_FONT_PX = 64 };

typedef struct PgGlyph {
    float u0, v0, u1, v1;
    float w, h, bx, top, adv;
} PgGlyph;

int pg_font_init(void);
void pg_font_shutdown(void);
int pg_font_ready(void);
unsigned pg_font_tex(int kind);
float pg_font_ascent(int kind);
int pg_font_glyph(int kind, uint32_t cp, PgGlyph *out);
float pg_font_measure(int kind, float size, const char *s);

#ifdef __cplusplus
}
#endif

#endif
