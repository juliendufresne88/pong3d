#include "win_render_internal.h"
#include <cmath>

void win_draw_arenas(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float t = (float)view->time_sec;
    int kit = pg_arena_current(game);
    float hw = view->court_wid * 0.5f;
    float hl = view->court_len * 0.5f;

    /* 1. Structure sous la table et piliers métal PBR (SectionTables) */
    w_box(api, 0.f, -0.34f, 0.f, view->court_wid + 0.3f, 0.24f, view->court_len + 0.3f,
          0.10f, 0.11f, 0.14f, 1.f, 0.f, 0, WIN_MAT_METAL);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            w_cyl(api, sx * (hw - 0.55f), -1.35f, sz * (hl - 0.75f),
                  0.38f, 2.0f, 0.28f, 0.30f, 0.35f, 1.f, 0.04f, 0, WIN_MAT_METAL);
        }
    }
    /* Filet central détaillé avec poteaux cylindriques */
    for (int s = -1; s <= 1; s += 2) {
        w_cyl(api, s * (hw + 0.16f), 0.38f, 0.f, 0.11f, 0.76f,
              0.70f, 0.74f, 0.80f, 1.f, 0.10f, 0, WIN_MAT_METAL);
    }
    w_box(api, 0.f, 0.62f, 0.f, view->court_wid + 0.18f, 0.04f, 0.04f,
          0.95f, 0.96f, 0.98f, 1.f, 0.20f, 0, WIN_MAT_FLAT);

    /* 2. Bandes de patinoire + drapeaux officiels + vitres (RinkBoards Mac).
     * Face intérieure des côtés sur le plan de rebond ±half_w.
     * Fonds : face intérieure à half_l + 0,34. Drapeau : dalle 1,2 cm, saillie 1,6 cm. */
    {
        const float kickH = PG_RINK_KICK_H;
        const float boardH = PG_RINK_BOARD_H;
        const float capH = PG_RINK_CAP_H;
        const float boardT = PG_RINK_BOARD_T;
        const float kickT = PG_RINK_KICK_T;
        const float capT = PG_RINK_CAP_T;
        const float glassT = PG_RINK_GLASS_T;
        const float postW = PG_RINK_POST_W;
        const float postT = PG_RINK_POST_T;
        const float gap = PG_RINK_POST_GAP;
        const float len = view->court_len;
        const float wid = view->court_wid;
        const float ht = view->court_ht > 1.f ? view->court_ht : 6.f;
        const float yellow[3] = {0.95f, 0.74f, 0.08f};
        const float rubber[3] = {0.07f, 0.07f, 0.08f};
        const float white[3] = {0.93f, 0.94f, 0.95f};
        const float alum[3] = {0.66f, 0.68f, 0.72f};
        const float alumHi[3] = {0.88f, 0.90f, 0.93f};
        const float frame[3] = {0.15f, 0.16f, 0.18f};
        const float glassC[3] = {0.72f, 0.86f, 0.98f};
        unsigned seed = pg_arena_seed(pg_arena_current(game));
        int panel = 0;

        auto mount = [&](float x, float y, float z, int wide_on_x, float max_w, float max_h) {
            int noc = pg_flag_index_for_slot(seed, panel++);
            float aspect = pg_flag_aspect(noc);
            float fh, fw, yaw;
            if (aspect < 0.05f) aspect = 0.05f;
            fh = max_h;
            fw = fh * aspect;
            if (fw > max_w) {
                fw = max_w;
                fh = fw / aspect;
            }
            if (fw <= 0.05f || fh <= 0.05f) return;
            if (wide_on_x) {
                yaw = (z >= 0.f) ? 3.14159265f : 0.f;
                w_flag(api, x, y, z, fw, fh, WIN_RINK_FLAG_T, yaw, noc);
            } else {
                yaw = (x >= 0.f) ? -1.57079633f : 1.57079633f;
                w_flag(api, x, y, z, fw, fh, WIN_RINK_FLAG_T, yaw, noc);
            }
        };

        if (ht > capH + 0.25f) {
            for (int s = -1; s <= 1; s += 2) {
                float sign = (float)s;
                float kickX = win_rink_along(sign, hw, kickT, 0.f);
                float boardX = win_rink_along(sign, hw, boardT, 0.f);
                float capX = win_rink_along(sign, hw, capT, 0.f);
                float glassX = win_rink_along(sign, hw, glassT, 0.f);
                w_box(api, kickX, 0.025f, 0.f, kickT, 0.05f, len,
                      rubber[0], rubber[1], rubber[2], 1.f, 0.f, 0, WIN_MAT_FLAT);
                w_box(api, kickX, kickH * 0.5f + 0.01f, 0.f, kickT, kickH - 0.04f, len,
                      yellow[0], yellow[1], yellow[2], 1.f, 0.04f, 0, WIN_MAT_FLAT);
                w_box(api, win_rink_along(sign, hw, kickT, 0.004f), kickH - 0.012f, 0.f,
                      kickT, 0.022f, len, white[0], white[1], white[2], 1.f, 0.f, 0, WIN_MAT_FLAT);
                w_box(api, boardX, (kickH + boardH) * 0.5f, 0.f, boardT, boardH - kickH, len,
                      frame[0], frame[1], frame[2], 1.f, 0.02f, 0, WIN_MAT_FLAT);
                w_box(api, capX, (boardH + capH) * 0.5f, 0.f, capT, capH - boardH, len,
                      alum[0], alum[1], alum[2], 1.f, 0.18f, 0, WIN_MAT_METAL);
                w_box(api, win_rink_along(sign, hw, capT * 0.72f, 0.f), capH - 0.018f, 0.f,
                      capT * 0.72f, 0.028f, len, alumHi[0], alumHi[1], alumHi[2], 1.f, 0.28f, 0, WIN_MAT_METAL);
                w_box(api, win_rink_outside(sign, hw, glassT, 0.028f), ht - 0.02f, 0.f,
                      0.028f, 0.045f, len, alumHi[0], alumHi[1], alumHi[2], 1.f, 0.16f, 0, WIN_MAT_METAL);

                /* Usure de partie : taches derrière le drapeau, face côté jeu sur son dos. */
                {
                    int wall = (s < 0) ? PG_WALL_SIDE_L : PG_WALL_SIDE_R;
                    float lv = pg_wall_wear_level(game, wall);
                    int marks = lv <= 0.02f ? 0 : 1 + (int)(lv * 7.f);
                    for (int m = 0; m < marks; m++) {
                        float z = ((float)((m * 37 + wall * 11) % 100) / 100.f - 0.5f) * len * 0.86f;
                        float y = 0.18f + (float)((m * 13 + wall) % 5) * 0.16f;
                        w_box(api, win_rink_wear_x(sign, hw), y, z, WIN_RINK_WEAR_T,
                              0.10f + lv * 0.18f, 0.22f + lv * 0.3f,
                              0.12f, 0.09f, 0.07f, 0.25f + 0.55f * lv, 0.f, 0, WIN_MAT_FLAT);
                    }
                }

                float z0 = -hl;
                while (z0 < hl - 0.02f) {
                    float z1 = (hl < z0 + gap) ? hl : (z0 + gap);
                    float face_z0 = z0 + postW * 0.5f + 0.025f;
                    float face_z1 = z1 - postW * 0.5f - 0.025f;
                    if (face_z1 - face_z0 > 0.12f) {
                        float zc = (face_z0 + face_z1) * 0.5f;
                        float zs = face_z1 - face_z0;
                        float face_y0 = kickH + 0.045f;
                        float face_y1 = boardH - 0.035f;
                        float yc = (face_y0 + face_y1) * 0.5f;
                        mount(win_rink_along(sign, hw, WIN_RINK_FLAG_T, WIN_RINK_FLAG_PROUD),
                              yc, zc, 0, zs * 0.90f, (face_y1 - face_y0) * 0.90f);
                    }
                    float gz0 = z0 + postW * 0.5f + 0.01f;
                    float gz1 = z1 - postW * 0.5f - 0.01f;
                    if (gz1 - gz0 > 0.08f) {
                        float y0 = capH + 0.005f;
                        w_box(api, glassX, (y0 + ht) * 0.5f, (gz0 + gz1) * 0.5f,
                              glassT, ht - y0, gz1 - gz0,
                              glassC[0], glassC[1], glassC[2], 0.22f, 0.05f, 1, WIN_MAT_GLASS);
                    }
                    z0 = z1;
                }
                float z = -hl;
                while (z <= hl + 0.001f) {
                    float px = win_rink_outside(sign, hw, glassT, postT);
                    w_box(api, px, (capH + ht) * 0.5f, z, postT, ht - capH, postW,
                          alum[0], alum[1], alum[2], 1.f, 0.14f, 0, WIN_MAT_METAL);
                    w_box(api, px + sign * 0.008f, capH + 0.02f, z, postT + 0.012f, 0.045f, postW + 0.02f,
                          alumHi[0], alumHi[1], alumHi[2], 1.f, 0.20f, 0, WIN_MAT_METAL);
                    z += gap;
                }
            }

            for (int s = -1; s <= 1; s += 2) {
                float sign = (float)s;
                float plane = hl + WIN_RINK_END_OFF;
                float kickZ = win_rink_along(sign, plane, kickT, 0.f);
                float boardZ = win_rink_along(sign, plane, boardT, 0.f);
                float capZ = win_rink_along(sign, plane, capT, 0.f);
                w_box(api, 0.f, 0.025f, kickZ, wid, 0.05f, kickT,
                      rubber[0], rubber[1], rubber[2], 1.f, 0.f, 0, WIN_MAT_FLAT);
                w_box(api, 0.f, kickH * 0.5f + 0.01f, kickZ, wid, kickH - 0.04f, kickT,
                      yellow[0], yellow[1], yellow[2], 1.f, 0.04f, 0, WIN_MAT_FLAT);
                w_box(api, 0.f, (kickH + boardH) * 0.5f, boardZ, wid, boardH - kickH, boardT,
                      frame[0], frame[1], frame[2], 1.f, 0.02f, 0, WIN_MAT_FLAT);
                w_box(api, 0.f, (boardH + capH) * 0.5f, capZ, wid, capH - boardH, capT,
                      alum[0], alum[1], alum[2], 1.f, 0.18f, 0, WIN_MAT_METAL);
                w_box(api, 0.f, capH - 0.018f, win_rink_along(sign, plane, capT * 0.72f, 0.f),
                      wid, 0.028f, capT * 0.72f, alumHi[0], alumHi[1], alumHi[2], 1.f, 0.28f, 0, WIN_MAT_METAL);

                float x0 = -hw;
                while (x0 < hw - 0.02f) {
                    float x1 = (hw < x0 + gap) ? hw : (x0 + gap);
                    float a = x0 + postW * 0.5f + 0.025f;
                    float d = x1 - postW * 0.5f - 0.025f;
                    if (d - a > 0.12f) {
                        float xc = (a + d) * 0.5f;
                        float xs = d - a;
                        float y0 = kickH + 0.045f;
                        float y1 = boardH - 0.035f;
                        float yc = (y0 + y1) * 0.5f;
                        mount(xc, yc, win_rink_along(sign, plane, WIN_RINK_FLAG_T, WIN_RINK_FLAG_PROUD),
                              1, xs * 0.90f, (y1 - y0) * 0.90f);
                    }
                    float gz0 = x0 + postW * 0.5f + 0.01f;
                    float gz1 = x1 - postW * 0.5f - 0.01f;
                    if (gz1 - gz0 > 0.08f) {
                        float y0 = capH + 0.005f;
                        float zc = win_rink_outside(sign, plane, 0.f, glassT);
                        w_box(api, (gz0 + gz1) * 0.5f, (y0 + ht) * 0.5f, zc,
                              gz1 - gz0, ht - y0, glassT,
                              glassC[0], glassC[1], glassC[2], 0.22f, 0.05f, 1, WIN_MAT_GLASS);
                    }
                    x0 = x1;
                }
                float x = -hw;
                while (x <= hw + 0.001f) {
                    float pz = win_rink_outside(sign, plane, glassT, postT);
                    w_box(api, x, (capH + ht) * 0.5f, pz, postW, ht - capH, postT,
                          alum[0], alum[1], alum[2], 1.f, 0.14f, 0, WIN_MAT_METAL);
                    x += gap;
                }
            }

            for (int sx = -1; sx <= 1; sx += 2) {
                for (int sz = -1; sz <= 1; sz += 2) {
                    float px = (float)sx * (hw + boardT + 0.06f);
                    float pz = (float)sz * (hl + 0.14f);
                    w_box(api, px, ht * 0.5f, pz, 0.12f, ht, 0.28f,
                          alum[0], alum[1], alum[2], 1.f, 0.12f, 0, WIN_MAT_METAL);
                }
            }
        }
    }

    /* 3. Portiques et projecteurs d'arène (SectionArenes) */
    for (int s = -1; s <= 1; s += 2) {
        for (int k = -1; k <= 1; k += 2) {
            float px = s * (hw + 5.8f);
            float pz = k * (hl + 2.5f);
            w_cyl(api, px, 4.2f, pz, 0.44f, 8.6f,
                  0.22f, 0.24f, 0.30f, 1.f, 0.05f, 0, WIN_MAT_METAL);
            w_cone_trs(api, px - s * 0.35f, 8.2f, pz, 0.f, 0.f, s * 0.65f, 0.85f, 0.65f, 0.85f,
                       1.f, 0.95f, 0.85f, 1.f, 0.95f, 0, WIN_MAT_FLAT);
        }
        w_box(api, s * (hw + 5.8f), 8.5f, 0.f, 0.36f, 0.36f, view->court_len + 5.6f,
              0.24f, 0.26f, 0.32f, 1.f, 0.05f, 0, WIN_MAT_METAL);
    }

    /* Entretien selon le pays : fissures plus nombreuses si l'arène est moins entretenue. */
    {
        float wear = pg_arena_wear(pg_arena_current(game));
        int n = wear < 0.2f ? 2 : (int)(wear * 14.f);
        for (int i = 0; i < n; i++) {
            float x = ((i * 37) % 100) / 100.f * view->court_wid - view->court_wid * 0.5f;
            float z = ((i * 53) % 100) / 100.f * view->court_len - view->court_len * 0.5f;
            w_box(api, x, 0.03f, z, 0.35f + wear * 0.8f, 0.012f, 0.05f,
                  0.10f, 0.08f, 0.07f, 0.75f, 0.f, 0, WIN_MAT_FLAT);
        }
    }
    {
        float floor_lv = pg_wall_wear_level(game, PG_WALL_FLOOR);
        float ceil_lv = pg_wall_wear_level(game, PG_WALL_CEIL);
        int marks, m;
        marks = floor_lv <= 0.02f ? 0 : 1 + (int)(floor_lv * 7.f);
        for (m = 0; m < marks; m++) {
            float x = ((float)((m * 29) % 100) / 100.f - 0.5f) * view->court_wid * 0.7f;
            float z = ((float)((m * 37 + PG_WALL_FLOOR * 11) % 100) / 100.f - 0.5f) * view->court_len * 0.86f;
            w_box(api, x, 0.04f, z, 0.28f + floor_lv * 0.4f, 0.02f, 0.08f,
                  0.12f, 0.09f, 0.07f, 0.25f + 0.55f * floor_lv, 0.f, 0, WIN_MAT_FLAT);
        }
        marks = ceil_lv <= 0.02f ? 0 : 1 + (int)(ceil_lv * 7.f);
        for (m = 0; m < marks; m++) {
            float x = ((float)((m * 29) % 100) / 100.f - 0.5f) * view->court_wid * 0.7f;
            float z = ((float)((m * 37 + PG_WALL_CEIL * 11) % 100) / 100.f - 0.5f) * view->court_len * 0.86f;
            w_box(api, x, view->court_ht - 0.04f, z, 0.28f + ceil_lv * 0.4f, 0.02f, 0.08f,
                  0.12f, 0.09f, 0.07f, 0.25f + 0.55f * ceil_lv, 0.f, 0, WIN_MAT_FLAT);
        }
    }

    /* 4. Décors régionaux (Étoiles / Ville / Phare / Espace) */
    for (int i = 0; i < 42; i++) {
        float ang = (float)i * 0.1496f + (float)kit * 0.7f;
        float dist = 36.f + (float)((i * 17) % 24);
        float sy = 12.f + (float)((i * 11) % 20);
        float tw = 0.55f + 0.45f * sinf(t * 2.4f + (float)i);
        w_sphere(api, cosf(ang) * dist, sy, sinf(ang) * dist, 0.14f + 0.08f * tw,
                 0.95f, 0.96f, 1.f, 1.f, 0.85f * tw, 0, WIN_MAT_FLAT);
    }

    if (kit % 4 == 0 || kit % 4 == 1) {
        /* Ville en arrière-plan (SectionVille) */
        for (int b = 0; b < 14; b++) {
            float ang = -2.4f + (float)b * 0.36f;
            float bx = cosf(ang) * 28.f;
            float bz = sinf(ang) * 28.f - 4.f;
            if (bz > -6.f && fabsf(bx) < 12.f) continue;
            float bh = 7.f + (float)((b * 7 + kit * 3) % 12);
            w_box(api, bx, bh * 0.5f - 1.f, bz, 2.6f, bh, 2.6f,
                  0.10f, 0.12f, 0.18f, 1.f, 0.05f, 0, WIN_MAT_FLAT);
            w_box(api, bx, bh - 0.8f, bz, 2.2f, 0.22f, 2.2f,
                  pal->accent[0], pal->accent[1], pal->accent[2], 1.f, 0.75f, 0, WIN_MAT_FLAT);
        }
    } else if (kit % 4 == 2) {
        /* Phare côtier cylindrique avec faisceau rotatif (SectionPhare) */
        float lx = -16.f, lz = -19.f;
        for (int seg = 0; seg < 6; seg++) {
            float r0 = 1.15f - (float)seg * 0.09f;
            int red = (seg & 1) == 0;
            w_cyl(api, lx, 1.0f + (float)seg * 1.6f, lz, r0 * 2.f, 1.6f,
                  red ? 0.92f : 0.95f, red ? 0.18f : 0.95f, red ? 0.16f : 0.95f, 1.f, 0.08f, 0, WIN_MAT_FLAT);
        }
        w_sphere(api, lx, 10.9f, lz, 0.75f, 1.f, 0.94f, 0.65f, 1.f, 0.95f, 0, WIN_MAT_FLAT);
        w_cone_trs(api, lx, 10.9f, lz, 0.f, t * 1.4f, 1.570796f, 1.8f, 18.f, 1.8f,
                   1.f, 0.95f, 0.70f, 0.20f, 0.9f, 1, WIN_MAT_FLAT);
    } else {
        /* Anneau spatial (SectionCielEspace) */
        for (int p = 0; p < 12; p++) {
            float a = t * 0.22f + (float)p * 0.523598f;
            w_sphere(api, cosf(a) * 24.f, 11.f + sinf(a * 2.f) * 1.8f, -18.f + sinf(a) * 4.f,
                     0.45f, pal->accent[0], pal->accent[1], pal->accent[2], 1.f, 0.70f, 0, WIN_MAT_FLAT);
        }
    }
}
