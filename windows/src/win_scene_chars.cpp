#include "win_render_internal.h"
#include "pg_player_rig.h"
#include <cmath>

void win_draw_chars_and_crowd(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float tNow = (float)view->time_sec;
    int arenaIdx = pg_arena_current(game);

    /* 1. Gradins 25° + foule 3D animée (SectionFoule / FouleFaces / FouleNod / FouleDrinks) */
    int nStand = pg_stand_box_count();
    for (int i = 0; i < nStand; i++) {
        PgStandBox sb = {};
        if (!pg_stand_box(i, &sb)) continue;
        float r = 0.12f, g = 0.14f, b = 0.19f, a = 1.f, sg = 0.f;
        int sa = 0, mk = WIN_MAT_FLAT;
        if (sb.kind == PG_STAND_BOX_LIGHT) {
            r = pal->accent[0]; g = pal->accent[1]; b = pal->accent[2]; a = 0.9f; sg = 0.55f;
        } else if (sb.kind == PG_STAND_BOX_NOSING) {
            r = 0.42f; g = 0.44f; b = 0.50f; mk = WIN_MAT_METAL;
        } else if (sb.kind == PG_STAND_BOX_RAIL) {
            r = 0.35f; g = 0.38f; b = 0.44f; a = 0.85f; sa = 1; mk = WIN_MAT_METAL;
        }
        w_box(api, sb.x, sb.y, sb.z, sb.sx, sb.sy, sb.sz, r, g, b, a, sg, sa, mk);
    }

    int seatN = pg_stand_seat_count();
    int gfx = pg_opt_get(game, PG_OPT_GFX);
    int stride = (gfx >= PG_GFX_HARD) ? 6 : ((gfx == PG_GFX_MEDIUM) ? 12 : 18);
    for (int si = 0; si < seatN; si += stride) {
        PgStandSeat seat = {};
        if (!pg_stand_seat(si, &seat)) continue;
        float wave = sinf(tNow * 2.4f - seat.foot_z * 0.38f + (float)si * 0.13f);
        float bob = (wave > 0.f ? wave * wave * 0.09f : 0.f);
        float nod = sinf(tNow * 3.8f + (float)si * 0.71f) * 0.12f;
        const float *shirt = (si % 3 == 0) ? pal->paddle_l : (si % 3 == 1) ? pal->paddle_r : pal->accent;
        float sx = seat.foot_x, sy = seat.foot_y, sz = seat.foot_z;

        /* Torse cylindrique + tête sphérique animée + bras */
        w_cyl(api, sx, sy + 0.54f + bob, sz, 0.26f, 0.40f, shirt[0], shirt[1], shirt[2], 1.f, 0.04f, 0);
        w_sphere_trs(api, sx, sy + 0.86f + bob, sz, nod, 0.f, 0.f, 0.20f, 0.20f, 0.20f,
                     0.82f, 0.65f, 0.52f, 1.f, 0.f, 0);
        float clap = 0.06f + 0.05f * sinf(tNow * 6.5f + (float)si);
        w_cyl(api, sx, sy + 0.58f + bob + clap, sz + 0.14f, 0.09f, 0.22f, shirt[0], shirt[1], shirt[2]);

        if (seat.lod <= 1 && (si % (stride * 2) == 0)) {
            PgCrowdDrink dr = {};
            pg_crowd_drink((unsigned)(arenaIdx * 97 + 13), seat.global_row, 0, seat.slot, 0, &dr);
            if (dr.kind != PG_DRINK_NONE) {
                float drR = (dr.brand == PG_DRINK_GATORADE) ? 0.98f : 0.96f;
                float drG = (dr.brand == PG_DRINK_GATORADE) ? 0.48f : 0.78f;
                float drB = (dr.brand == PG_DRINK_GATORADE) ? 0.06f : 0.18f;
                w_box(api, sx + 0.16f, sy + 0.62f + bob, sz + 0.08f, 0.06f, 0.14f, 0.06f, drR, drG, drB, 1.f, 0.10f);
            }
        }
    }

    /* 2. Joueurs articulés : couleurs / matières du personnage, fil de fer translucide. */
    if (view->phase == PG_PHASE_PLAY || view->phase == PG_PHASE_PAUSE || view->phase == PG_PHASE_OVER ||
        view->phase == PG_PHASE_BRIEFING || view->phase == PG_PHASE_TRANSIT || view->phase == PG_PHASE_ARENA) {
        PgRigPart parts[PG_RIG_MAX];
        for (int side = 0; side < 2; side++) {
            int n = pg_player_rig(game, side, tNow, pg_char_hit(game, side), parts, PG_RIG_MAX);
            for (int i = 0; i < n; i++) {
                int alpha = parts[i].rgba[3] < 0.98f ? 1 : 0;
                w_box_trs(api, parts[i].pos[0], parts[i].pos[1], parts[i].pos[2],
                          parts[i].rot[0], parts[i].rot[1], parts[i].rot[2],
                          parts[i].size[0], parts[i].size[1], parts[i].size[2],
                          parts[i].rgba[0], parts[i].rgba[1], parts[i].rgba[2], parts[i].rgba[3],
                          parts[i].glow, alpha);
            }
        }
    }
}
