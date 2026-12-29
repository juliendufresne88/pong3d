/* Logo 3D « Krackhead Productions » pour l'intro D3D11.
 * Nom officiel unique. Lettres extrudées à partir des glyphes 5x7 du cœur. */
#include "win_parity.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

void draw_glyph_3d(const WinSceneApi *api, uint32_t cp, float ox, float oy, float oz,
                   float cell, float depth, float yaw,
                   float cr, float cg, float cb, float glow) {
    uint8_t rows[8] = {};
    /* pg_glyph_rows distingue minuscules et capitales, sans repli de casse. */
    if (!pg_glyph_rows(cp, rows)) return;
    float cy = cosf(yaw), sy = sinf(yaw);
    for (int ry = 0; ry < 7; ry++) {
        uint8_t bits = rows[ry];
        for (int rx = 0; rx < 5; rx++) {
            if (((bits >> rx) & 1u) == 0) continue;
            float lx = ((float)rx - 2.f) * cell;
            float ly = (3.f - (float)ry) * cell;
            float wx = ox + lx * cy;
            float wz = oz + lx * sy;
            w_box_trs(api, wx, oy + ly, wz, 0.f, yaw, 0.f, cell * 0.92f, cell * 0.92f, depth,
                      cr, cg, cb, 1.f, glow, 0, WIN_MAT_METAL);
        }
    }
}

void draw_word(const WinSceneApi *api, const char *word, float cx, float cy, float cz,
               float cell, float depth, float yaw, float cr, float cg, float cb, float glow) {
    int n = 0;
    while (word[n]) n++;
    float advance = cell * 6.2f;
    float total = (float)n * advance;
    float cyaw = cosf(yaw), syaw = sinf(yaw);
    for (int i = 0; i < n; i++) {
        float lx = -total * 0.5f + ((float)i + 0.5f) * advance;
        float wx = cx + lx * cyaw;
        float wz = cz + lx * syaw;
        unsigned char ch = (unsigned char)word[i];
        if (ch == ' ') continue;
        draw_glyph_3d(api, (uint32_t)ch, wx, cy, wz, cell, depth, yaw, cr, cg, cb, glow);
    }
}

}  // namespace

extern "C" void win_draw_krackhead_logo(const WinSceneApi *api, const PgView *view, const PgPalette *pal) {
    if (!api || !view) return;
    float t = (float)view->time_sec;
    float yaw = 0.18f * sinf(t * 0.55f);
    float bob = 0.10f * sinf(t * 1.15f);
    float baseY = 3.15f + bob;
    int logoShot = (view->phase == PG_PHASE_INTRO) ? pg_intro_logo(view->intro_line) : 0;
    float glow = logoShot ? 0.55f : 0.38f;
    float cr = 0.96f, cg = 0.90f, cb = 0.72f;
    if (pal) {
        cr = 0.55f * cr + 0.45f * pal->accent[0];
        cg = 0.55f * cg + 0.45f * pal->accent[1];
        cb = 0.55f * cb + 0.45f * pal->accent[2];
    }

    /* Socle et halo : le logo occupe le volume, plus de cube placeholder. */
    w_cyl(api, 0.f, 1.55f, 0.f, 3.4f, 0.12f, 0.18f, 0.16f, 0.14f, 1.f, 0.12f, 0, WIN_MAT_METAL);
    w_disc_trs(api, 0.f, 1.62f, 0.f, 0.f, 0.f, 0.f, 3.2f, 0.04f, 3.2f, cr, cg, cb, 0.35f, 0.45f, 1);

    draw_word(api, "KRACKHEAD", 0.f, baseY + 0.55f, 0.f, 0.22f, 0.38f, yaw, cr, cg, cb, glow);
    draw_word(api, "PRODUCTIONS", 0.f, baseY - 0.85f, 0.f, 0.16f, 0.30f, yaw,
              0.92f, 0.86f, 0.70f, glow * 0.85f);

    /* Poussière / éclats autour du lettrage, sans second nom. */
    for (int i = 0; i < 18; i++) {
        float a = t * 0.7f + (float)i * 0.3490658f;
        float rad = 2.4f + 0.35f * sinf(t * 1.4f + (float)i);
        float px = cosf(a) * rad;
        float pz = sinf(a) * rad * 0.55f;
        float py = baseY + sinf(t * 1.8f + (float)i) * 0.45f;
        w_sphere(api, px, py, pz, 0.045f, cr, cg, cb, 0.55f, 0.7f, 1);
    }
}
