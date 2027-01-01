/* Géométrie du HUD de partie : tableau des scores, trophée, indicateur joual.
 * Même échelle que le client Mac (u = H / 900). Les trois clients lisent
 * ces rectangles pour éviter le chevauchement en haut de l'écran. */
#ifndef PG_HUD_LAYOUT_H
#define PG_HUD_LAYOUT_H
#include "pg_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PgHudRect {
    float x, y, w, h;
} PgHudRect;

typedef struct PgPlayHudLayout {
    float u;
    PgHudRect score;
    PgHudRect toast;
    PgHudRect joual;
    float toast_text_y;
    float toast_text_size;
    float joual_text_y;
    float joual_text_size;
    int toast_on;
    int joual_on;
} PgPlayHudLayout;

/* toast : texte du trophée ("" ou NULL = absent). joual_on : bandeau joual visible. */
PG_API void pg_play_hud_layout(float W, float H, int joual_on, const char *toast,
                               PgPlayHudLayout *out);

/* 1 si les rectangles se recouvrent d'une aire > tolérance. */
PG_API int pg_hud_rect_overlap(const PgHudRect *a, const PgHudRect *b, float tol);

#ifdef __cplusplus
}
#endif

#endif /* PG_HUD_LAYOUT_H */
