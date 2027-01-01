#ifndef PG_VISUAL_PARITY_H
#define PG_VISUAL_PARITY_H
#include "pong3d.h"

/* Couleurs de CharacterDetail.ballStyles sur Mac, dans l'ordre des 27 salles. */
static inline void pg_vis_trail_rgb(int arena, int index, float out[3]) {
    static const float styles[27][4][3] = {
        {{1.0f, 0.55f, 0.15f}, {0.95f, 0.75f, 0.30f}, {0.75f, 0.72f, 0.68f}, {0.95f, 0.42f, 0.12f}},
        {{0.80f, 0.58f, 0.32f}, {0.90f, 0.70f, 0.40f}, {0.93f, 0.78f, 0.48f}, {0.85f, 0.55f, 0.28f}},
        {{0.55f, 0.85f, 0.90f}, {1.0f, 0.80f, 0.55f}, {0.95f, 0.90f, 0.80f}, {0.35f, 0.75f, 0.78f}},
        {{0.90f, 0.50f, 0.15f}, {0.95f, 0.78f, 0.35f}, {0.55f, 0.32f, 0.16f}, {0.85f, 0.62f, 0.22f}},
        {{0.95f, 0.40f, 0.70f}, {0.40f, 0.90f, 0.85f}, {0.98f, 0.90f, 0.55f}, {0.95f, 0.45f, 0.62f}},
        {{0.95f, 0.45f, 0.20f}, {1.0f, 0.60f, 0.25f}, {0.70f, 0.55f, 0.40f}, {0.25f, 0.25f, 0.28f}},
        {{0.55f, 0.70f, 0.35f}, {0.90f, 0.85f, 0.65f}, {0.85f, 0.82f, 0.70f}, {0.72f, 0.62f, 0.40f}},
        {{0.75f, 0.90f, 1.0f}, {0.90f, 0.95f, 1.0f}, {0.95f, 0.97f, 1.0f}, {0.25f, 0.40f, 0.28f}},
        {{0.40f, 0.75f, 0.55f}, {0.95f, 0.85f, 0.45f}, {0.55f, 0.75f, 0.45f}, {0.20f, 0.55f, 0.42f}},
        {{0.95f, 0.60f, 0.20f}, {0.98f, 0.82f, 0.35f}, {0.95f, 0.55f, 0.30f}, {0.90f, 0.72f, 0.25f}},
        {{0.95f, 0.20f, 0.70f}, {0.60f, 0.85f, 1.0f}, {0.70f, 0.70f, 0.72f}, {0.85f, 0.15f, 0.55f}},
        {{1.0f, 0.40f, 0.10f}, {1.0f, 0.55f, 0.15f}, {0.90f, 0.45f, 0.15f}, {0.70f, 0.32f, 0.12f}},
        {{0.95f, 0.70f, 0.30f}, {0.30f, 0.70f, 0.45f}, {0.25f, 0.55f, 0.35f}, {0.95f, 0.78f, 0.25f}},
        {{0.65f, 0.85f, 1.0f}, {0.85f, 0.95f, 1.0f}, {0.92f, 0.96f, 1.0f}, {0.35f, 0.55f, 0.75f}},
        {{0.90f, 0.75f, 0.40f}, {0.95f, 0.90f, 0.75f}, {0.90f, 0.88f, 0.82f}, {0.78f, 0.65f, 0.32f}},
        {{0.55f, 0.80f, 0.78f}, {0.92f, 0.84f, 0.55f}, {0.85f, 0.90f, 0.88f}, {0.78f, 0.66f, 0.35f}},
        {{0.30f, 0.75f, 0.45f}, {0.95f, 0.80f, 0.25f}, {0.95f, 0.85f, 0.30f}, {0.20f, 0.40f, 0.75f}},
        {{0.90f, 0.75f, 0.20f}, {1.0f, 0.55f, 0.15f}, {0.40f, 0.38f, 0.32f}, {0.75f, 0.62f, 0.15f}},
        {{0.80f, 0.90f, 1.0f}, {0.95f, 0.95f, 1.0f}, {0.85f, 0.92f, 1.0f}, {0.90f, 0.93f, 0.95f}},
        {{0.45f, 0.60f, 0.40f}, {0.70f, 0.75f, 0.65f}, {0.55f, 0.48f, 0.30f}, {0.25f, 0.40f, 0.22f}},
        {{0.70f, 0.85f, 0.55f}, {0.85f, 0.90f, 0.70f}, {0.55f, 0.58f, 0.52f}, {0.75f, 0.78f, 0.70f}},
        {{0.80f, 0.88f, 0.95f}, {0.95f, 0.95f, 1.0f}, {0.95f, 0.90f, 0.55f}, {0.85f, 0.92f, 0.95f}},
        {{0.65f, 0.50f, 0.30f}, {0.80f, 0.70f, 0.50f}, {0.70f, 0.58f, 0.40f}, {0.30f, 0.32f, 0.34f}},
        {{0.55f, 0.75f, 0.82f}, {0.80f, 0.90f, 0.92f}, {0.85f, 0.88f, 0.86f}, {0.70f, 0.78f, 0.80f}},
        {{0.20f, 0.40f, 0.80f}, {0.95f, 0.80f, 0.30f}, {0.95f, 0.85f, 0.40f}, {0.15f, 0.28f, 0.60f}},
        {{0.90f, 0.75f, 0.30f}, {0.95f, 0.85f, 0.45f}, {0.95f, 0.88f, 0.55f}, {0.85f, 0.72f, 0.35f}},
        {{0.70f, 0.78f, 0.80f}, {0.82f, 0.88f, 0.90f}, {0.75f, 0.78f, 0.76f}, {0.55f, 0.62f, 0.64f}},
    };
    static const unsigned char kinds[27] = {1, 2, 2, 0, 4, 1, 0, 3, 0, 4, 1, 5, 4, 3, 0, 0, 4, 5, 3, 2, 0, 3, 0, 2, 4, 2, 2};
    float fx[3], country[3];
    const float *style;
    int a, c;
    if (!out) return;
    a = arena < 0 ? 0 : (arena > 26 ? 26 : arena);
    style = styles[a][kinds[a] == 4 ? ((index % 4) + 4) % 4 : 0];
    pg_ball_fx_tint(arena, fx);
    pg_ball_country_tint(arena, country); /* sans code pays : rouge par défaut */
    for (c = 0; c < 3; c++) {
        float tint = fx[c] * 0.25f + country[c] * 0.75f;
        out[c] = style[c] * 0.40f + tint * 0.60f;
    }
}

/* Désactivée coupe aussi la foule pendant l'intro. */
static inline int pg_vis_crowd_cap(int gfx, int intro, int crowd_opt) {
    int cap;
    if (crowd_opt == PG_CROWD_OFF) return 0;
    if (intro) {
        /* Détail Hard pendant l'intro, mais budget du palier graphique courant. */
        cap = gfx <= PG_GFX_LIGHT ? 900 : (gfx == PG_GFX_MEDIUM ? 2500 : 65280);
        if (crowd_opt == PG_CROWD_REDUCED) {
            cap /= 2;
            if (cap < 240) cap = 240;
        }
        return cap;
    }
    cap = gfx <= PG_GFX_LIGHT ? 700 : (gfx == PG_GFX_MEDIUM ? 1400 : 12000);
    if (crowd_opt == PG_CROWD_REDUCED) cap /= 2;
    return cap;
}
#endif
