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

    /* 2. Bandes de patinoire + panneaux + vitres PBR (RinkBoards) */
    for (int s = -1; s <= 1; s += 2) {
        float bx = s * (hw + 0.22f);
        w_box(api, bx, 0.42f, 0.f, 0.12f, 0.74f, view->court_len + 0.6f,
              0.92f, 0.93f, 0.96f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
        w_box(api, bx, 0.80f, 0.f, 0.16f, 0.08f, view->court_len + 0.6f,
              pal->accent[0], pal->accent[1], pal->accent[2], 1.f, 0.35f, 0, WIN_MAT_FLAT);
        w_box(api, bx, 1.48f, 0.f, 0.05f, 1.25f, view->court_len + 0.5f,
              0.72f, 0.86f, 0.98f, 0.22f, 0.05f, 1, WIN_MAT_GLASS);
        if (pg_flag_count() > 0) {
            int bays = 10;
            float zSpan = view->court_len * 0.92f;
            float bayLen = zSpan / (float)bays;
            for (int bay = 0; bay < bays; bay++) {
                int fi = pg_flag_index_for_slot((unsigned)(kit * 31 + (s < 0 ? 0 : 13) + 7), bay);
                float uv[4] = {};
                if (!pg_flag_uv(fi, uv)) continue;
                float aspect = pg_flag_aspect(fi);
                float fh = 0.56f;
                float fw = fh * (aspect > 0.2f ? aspect : 1.5f);
                float maxW = bayLen * 0.88f;
                if (fw > maxW) { fw = maxW; fh = fw / (aspect > 0.2f ? aspect : 1.5f); }
                float zc = -zSpan * 0.5f + ((float)bay + 0.5f) * bayLen;
                w_box(api, bx - s * 0.068f, 0.42f, zc, 0.012f, fh, fw,
                      uv[0], uv[1], uv[2], uv[3], 0.f, 0, WIN_MAT_FLAG);
            }
        }
        /* Usure de partie : mêmes taches que Mac et Linux, intensité pg_wall_wear_level. */
        {
            int wall = (s < 0) ? PG_WALL_SIDE_L : PG_WALL_SIDE_R;
            float lv = pg_wall_wear_level(game, wall);
            int marks = lv <= 0.02f ? 0 : 1 + (int)(lv * 7.f);
            for (int m = 0; m < marks; m++) {
                float z = ((float)((m * 37 + wall * 11) % 100) / 100.f - 0.5f) * view->court_len * 0.86f;
                float y = 0.18f + (float)((m * 13 + wall) % 5) * 0.16f;
                w_box(api, bx - s * 0.08f, y, z, 0.04f, 0.10f + lv * 0.18f, 0.22f + lv * 0.3f,
                      0.12f, 0.09f, 0.07f, 0.25f + 0.55f * lv, 0.f, 0, WIN_MAT_FLAT);
            }
        }
        /* Panneaux publicitaires / néons le long des bandes */
        for (int p = -2; p <= 2; p++) {
            float pz = (float)p * (hl * 0.36f);
            float *pc = ((p & 1) == 0) ? (float *)pal->paddle_l : (float *)pal->paddle_r;
            w_box(api, bx - s * 0.07f, 0.44f, pz, 0.03f, 0.46f, 1.65f,
                  pc[0], pc[1], pc[2], 1.f, 0.28f, 0, WIN_MAT_FLAT);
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
