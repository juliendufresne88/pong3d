#include "win_render_internal.h"
#include <cmath>

void win_draw_fx_and_cinema(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float tNow = (float)view->time_sec;

    /* 1. Intro 3D : logo Krackhead Productions en volume & balle scénarisée (IntroCinema / KrackheadLogo) */
    if (view->phase == PG_PHASE_INTRO) {
        float sp[3] = {};
        if (pg_intro_script_ball(view->intro_line, 0.5f, sp)) {
            w_sphere(api, sp[0], sp[1], sp[2], 0.22f, 0.96f, 0.96f, 0.96f, 1.f, 0.f, 0);
        }
        float spinY = tNow * 1.1f;
        float baseY = 3.4f + sinf(tNow * 1.6f) * 0.18f;
        w_box_trs(api, 0.f, baseY, 0.f, 0.22f, spinY, 0.12f, 1.25f, 1.25f, 1.25f,
                  pal->accent[0], pal->accent[1], pal->accent[2], 1.f, 0.45f, 0, WIN_MAT_METAL);
        for (int ki = 0; ki < 8; ki++) {
            float ka = spinY * 1.4f + (float)ki * 0.785398f;
            float kx = cosf(ka) * 1.65f, kz = sinf(ka) * 1.65f;
            float ky = baseY + sinf(tNow * 2.2f + (float)ki) * 0.28f;
            const float *kc = ((ki & 1) == 0) ? pal->paddle_l : pal->paddle_r;
            w_box_trs(api, kx, ky, kz, ka, spinY, 0.f, 0.34f, 0.34f, 0.34f,
                      kc[0], kc[1], kc[2], 1.f, 0.55f);
        }
    }

    /* 2. Voyage planétaire (PlanetTravel) pendant les transitions d'arène */
    if (view->phase == PG_PHASE_TRANSIT || view->phase == PG_PHASE_ARENA) {
        float py = 4.5f + sinf(tNow * 1.5f) * 0.25f;
        w_sphere_trs(api, 0.f, py, -11.f, 0.18f, tNow * 0.6f, 0.f, 2.8f, 2.8f, 2.8f,
                     pal->accent[0], pal->accent[1], pal->accent[2], 1.f, 0.45f);
        for (int ri = 0; ri < 10; ri++) {
            float ra = tNow * 1.2f + (float)ri * 0.628318f;
            w_sphere(api, cosf(ra) * 2.3f, py + sinf(ra * 2.f) * 0.22f, -11.f + sinf(ra) * 2.3f,
                     0.14f, pal->paddle_l[0], pal->paddle_l[1], pal->paddle_l[2], 1.f, 0.80f);
        }
    }

    /* 3. Mise au jeu avec Ozzy (pipe + boucane) + ventilateur 3D qui descend et souffle la balle */
    if (view->phase == PG_PHASE_PLAY && view->serve_ms > 0) {
        float uServe = 1.f - (float)view->serve_ms / (float)(PG_SERVE_HOLD_MS > 0 ? PG_SERVE_HOLD_MS : 1);
        float ox = view->court_wid * 0.5f + 2.0f, oy = 1.2f, oz = 0.f;
        w_box(api, ox, oy + 0.72f, oz, 0.64f, 0.92f, 0.36f, 0.08f, 0.08f, 0.10f);
        w_sphere(api, ox, oy + 1.42f, oz, 0.20f, 0.82f, 0.66f, 0.54f);
        w_box(api, ox - 0.25f, oy + 1.31f, oz - 0.05f, 0.18f, 0.03f, 0.03f, 0.10f, 0.07f, 0.05f);
        w_box(api, ox - 0.35f, oy + 1.34f, oz - 0.05f, 0.07f, 0.09f, 0.07f, 0.28f, 0.13f, 0.06f);
        w_box(api, ox - 0.35f, oy + 1.39f, oz - 0.05f, 0.045f, 0.02f, 0.045f, 0.95f, 0.35f, 0.05f, 1.f, 0.8f);
        for (int k = 0; k < 6; k++) {
            float ph = fmodf(tNow * 0.85f + (float)k * 0.167f, 1.f);
            w_sphere(api, ox - 0.35f - ph * 0.22f, oy + 1.42f + ph * 0.85f, oz - 0.05f,
                     0.07f + ph * 0.15f, 0.78f, 0.80f, 0.84f, (1.f - ph) * 0.38f, 0.1f, 1);
        }
        float flight = w_clamp((uServe - 0.12f) / 0.40f, 0.f, 1.f);
        if (flight < 1.f) {
            float hx = ox - 0.45f, hy = oy + 1.35f, hz = oz;
            float bx = hx + (0.f - hx) * flight;
            float by = hy + (view->ball[1] - hy) * flight + sinf(flight * 3.14159f) * 1.35f;
            float bz = hz + (0.f - hz) * flight;
            w_sphere(api, bx, by, bz, 0.16f, 0.85f, 0.75f, 0.58f);
        }
        if (uServe >= 0.40f) {
            float dropU = w_clamp((uServe - 0.40f) / 0.28f, 0.f, 1.f);
            float ease = 1.f - (1.f - dropU) * (1.f - dropU);
            float zDir = (view->serve_toward == PG_SIDE_LEFT) ? -1.f : 1.f;
            float fanY = 9.0f + (view->ball[1] + 0.38f - 9.0f) * ease;
            float fanZ = -zDir * 0.85f;
            float rodH = (9.6f - fanY > 0.2f) ? (9.6f - fanY) : 0.2f;
            w_box(api, 0.f, fanY + rodH * 0.5f, fanZ, 0.10f, rodH, 0.10f, 0.24f, 0.26f, 0.30f, 1.f, 0.f, 0, WIN_MAT_METAL);
            w_box(api, 0.f, fanY, fanZ - zDir * 0.16f, 0.28f, 0.28f, 0.34f, 0.18f, 0.20f, 0.24f, 1.f, 0.f, 0, WIN_MAT_METAL);
            w_box(api, 0.f, fanY, fanZ + zDir * 0.04f, 0.74f, 0.74f, 0.12f, 0.36f, 0.39f, 0.44f, 0.88f, 0.f, 1, WIN_MAT_GLASS);
            float blowU = w_clamp((uServe - 0.65f) / 0.35f, 0.f, 1.f);
            float spinA = tNow * (8.f + 28.f * blowU);
            for (int b = 0; b < 2; b++) {
                float a = spinA + (float)b * 1.570796f;
                w_box_trs(api, 0.f, fanY, fanZ + zDir * 0.06f, 0.f, 0.f, a, 0.62f, 0.11f, 0.03f,
                          0.85f, 0.52f, 0.14f);
            }
            if (blowU > 0.05f) {
                for (int w = 0; w < 6; w++) {
                    float wp = fmodf(uServe * 5.f + (float)w * 0.167f, 1.f);
                    w_box(api, ((float)(w % 3) - 1.f) * 0.16f, fanY - 0.16f - wp * 0.12f, fanZ + zDir * (0.14f + wp * 1.25f),
                          0.05f, 0.05f, 0.34f, 0.82f, 0.94f, 1.f, (1.f - wp) * 0.65f * blowU, 0.75f, 1);
                }
            }
        }
    }

    /* 4. Feux d'artifice (Fireworks) en fin de partie */
    if (view->phase == PG_PHASE_OVER) {
        for (int b = 0; b < 3; b++) {
            float cyc = fmodf(tNow * 0.75f + (float)b * 0.333f, 1.f);
            float cx = ((float)b - 1.f) * 6.5f;
            float cy = 5.5f + (float)(b % 2) * 1.8f;
            float cz = -8.5f;
            float rad = cyc * 3.4f;
            float alpha = 1.f - cyc;
            const float *fc = (b == 0) ? pal->paddle_l : (b == 1) ? pal->paddle_r : pal->accent;
            for (int p = 0; p < 12; p++) {
                float th = (float)p * 0.523598f + (float)b;
                float ph = ((p & 1) ? 0.45f : -0.45f) + sinf(th * 2.f) * 0.35f;
                float px = cx + cosf(th) * cosf(ph) * rad;
                float py = cy + sinf(ph) * rad - cyc * cyc * 1.2f;
                float pz = cz + sinf(th) * cosf(ph) * rad;
                w_sphere(api, px, py, pz, 0.11f * (0.4f + 0.6f * alpha), fc[0], fc[1], fc[2], alpha, 0.95f, 1);
            }
        }
    }

    /* 5. Mode HardSpectacle : piliers laser aux 4 coins quand GFX == HARD */
    if (pg_opt_get(game, PG_OPT_GFX) == PG_GFX_HARD && view->phase == PG_PHASE_PLAY) {
        float pulse = 0.5f + 0.5f * sinf(tNow * 5.f);
        for (int sx = -1; sx <= 1; sx += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                w_box(api, sx * (view->court_wid * 0.5f + 0.65f), 2.5f, sz * (view->court_len * 0.5f + 0.65f),
                      0.12f, 5.0f, 0.12f, pal->accent[0], pal->accent[1], pal->accent[2],
                      0.25f + 0.25f * pulse, 0.9f, 1);
            }
        }
    }
}
