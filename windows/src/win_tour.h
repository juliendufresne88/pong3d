/* Tournoi des nations — client Windows. Logique de tableau : core/src/tournament.c. */
#ifndef PONG3D_WIN_TOUR_H
#define PONG3D_WIN_TOUR_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WinTourUi {
    void *r;
    void (*solid)(void *r, float x, float y, float w, float h,
                  float cr, float cg, float cb, float ca);
    void (*frame)(void *r, float x, float y, float w, float h,
                  float fr, float fg, float fb, float fa,
                  float br, float bg, float bb, float ba, float t);
    void (*text_c)(void *r, float cx, float y, float size, const char *s,
                   float cr, float cg, float cb, float ca);
    void (*text_at)(void *r, float x, float y, float size, const char *s,
                    float cr, float cg, float cb, float ca);
    void (*text_r)(void *r, float rx, float y, float size, const char *s,
                   float cr, float cg, float cb, float ca);
    void (*hit)(void *r, int kind, int id, float x, float y, float w, float h);
} WinTourUi;

void win_tour_boot(void);
void win_tour_load(void);
void win_tour_save(void);
int  win_tour_open(void);
void win_tour_request_open(void);
/* 1 si la touche Windows (front montant) est consommée. */
int  win_tour_key(PgGame *g, int vk);
/* T au menu principal : ouvre le setup ou le tableau. 1 si consommé. */
int  win_tour_try_t(int vk, int title_main);
/* Manette : masque PG_KEY_* déjà traduit. */
void win_tour_pad(PgGame *g, uint32_t keys);
void win_tour_click(PgGame *g, int kind, int id);
void win_tour_after_tick(PgGame *g);
void win_tour_draw(const WinTourUi *ui, float W, float H, float u,
                   float ar, float ag, float ab, float a2r, float a2g, float a2b);

#ifdef __cplusplus
}
#endif

#endif
