#ifndef PONG3D_WIN_RENDER_INTERNAL_H
#define PONG3D_WIN_RENDER_INTERNAL_H

#include "pong3d.h"
#include "win_rink.h"
#include <cmath>

enum WinMatKind {
    WIN_MAT_FLAT   = 0,
    WIN_MAT_COURT  = 1,
    WIN_MAT_METAL  = 2,
    WIN_MAT_GLASS  = 3,
    WIN_MAT_SKY    = 4,
    WIN_MAT_PLANET = 5
};

struct WinSceneApi {
    void *r;
    void (*box_trs)(void *r, float x, float y, float z,
                    float rx, float ry, float rz,
                    float sx, float sy, float sz,
                    float cr, float cg, float cb, float ca,
                    float glow, int alpha, int matKind);
    void (*sphere_trs)(void *r, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       float cr, float cg, float cb, float ca,
                       float glow, int alpha, int matKind);
    void (*cyl_trs)(void *r, float x, float y, float z,
                    float rx, float ry, float rz,
                    float sx, float sy, float sz,
                    float cr, float cg, float cb, float ca,
                    float glow, int alpha, int matKind);
    void (*cone_trs)(void *r, float x, float y, float z,
                     float rx, float ry, float rz,
                     float sx, float sy, float sz,
                     float cr, float cg, float cb, float ca,
                     float glow, int alpha, int matKind);
    void (*disc_trs)(void *r, float x, float y, float z,
                     float rx, float ry, float rz,
                     float sx, float sy, float sz,
                     float cr, float cg, float cb, float ca,
                     float glow, int alpha, int matKind);
    /* Quad texturé de l'atlas pg_flag_*. 1 si le drapeau a été dessiné. */
    int (*flag_quad)(void *r, float x, float y, float z,
                     float sx, float sy, float sz, float yaw, int noc);
};

inline float w_clamp(float v, float a, float b) {
    return (v < a) ? a : ((v > b) ? b : v);
}

inline void w_box(const WinSceneApi *api, float x, float y, float z,
                  float sx, float sy, float sz,
                  float cr, float cg, float cb, float ca = 1.f,
                  float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->box_trs(api->r, x, y, z, 0.f, 0.f, 0.f, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_box_trs(const WinSceneApi *api, float x, float y, float z,
                      float rx, float ry, float rz,
                      float sx, float sy, float sz,
                      float cr, float cg, float cb, float ca = 1.f,
                      float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->box_trs(api->r, x, y, z, rx, ry, rz, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_sphere(const WinSceneApi *api, float x, float y, float z, float rad,
                     float cr, float cg, float cb, float ca = 1.f,
                     float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    float d = rad * 2.f;
    api->sphere_trs(api->r, x, y, z, 0.f, 0.f, 0.f, d, d, d, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_sphere_trs(const WinSceneApi *api, float x, float y, float z,
                         float rx, float ry, float rz,
                         float sx, float sy, float sz,
                         float cr, float cg, float cb, float ca = 1.f,
                         float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->sphere_trs(api->r, x, y, z, rx, ry, rz, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_cyl(const WinSceneApi *api, float x, float y, float z,
                  float diam, float height,
                  float cr, float cg, float cb, float ca = 1.f,
                  float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->cyl_trs(api->r, x, y, z, 0.f, 0.f, 0.f, diam, height, diam, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_cyl_trs(const WinSceneApi *api, float x, float y, float z,
                      float rx, float ry, float rz,
                      float sx, float sy, float sz,
                      float cr, float cg, float cb, float ca = 1.f,
                      float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->cyl_trs(api->r, x, y, z, rx, ry, rz, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_cone_trs(const WinSceneApi *api, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       float cr, float cg, float cb, float ca = 1.f,
                       float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->cone_trs(api->r, x, y, z, rx, ry, rz, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline int w_flag(const WinSceneApi *api, float x, float y, float z,
                  float sx, float sy, float sz, float yaw, int noc) {
    if (!api || !api->flag_quad) return 0;
    return api->flag_quad(api->r, x, y, z, sx, sy, sz, yaw, noc);
}

inline void w_disc_trs(const WinSceneApi *api, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       float cr, float cg, float cb, float ca = 1.f,
                       float glow = 0.f, int alpha = 0, int matKind = WIN_MAT_FLAT) {
    api->disc_trs(api->r, x, y, z, rx, ry, rz, sx, sy, sz, cr, cg, cb, ca, glow, alpha, matKind);
}

inline void w_hex_rgb(unsigned int hex, float *r, float *g, float *b) {
    *r = ((hex >> 16) & 255u) / 255.f;
    *g = ((hex >> 8) & 255u) / 255.f;
    *b = (hex & 255u) / 255.f;
}

void win_draw_arenas(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal);
void win_draw_chars_and_crowd(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal);
void win_draw_fx_and_cinema(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal);

#endif
