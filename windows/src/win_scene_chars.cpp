#include "win_render_internal.h"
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
    int stride = (pg_opt_get(game, PG_OPT_GFX) == PG_GFX_HARD) ? 2 : 4;
    for (int si = 0; si < seatN; si += stride) {
        PgStandSeat seat = {};
        if (!pg_stand_seat(si, &seat)) continue;
        float wave = sinf(tNow * 2.4f - seat.foot_z * 0.38f + (float)si * 0.13f);
        float bob = (wave > 0.f ? wave * wave * 0.09f : 0.f);
        float nod = sinf(tNow * 3.8f + (float)si * 0.71f) * 0.12f;
        const float *shirt = (si % 3 == 0) ? pal->paddle_l : (si % 3 == 1) ? pal->paddle_r : pal->accent;
        float sx = seat.foot_x, sy = seat.foot_y, sz = seat.foot_z;

        /* Torse + épaules */
        w_box(api, sx, sy + 0.54f + bob, sz, 0.25f, 0.40f, 0.18f, shirt[0], shirt[1], shirt[2], 1.f, 0.04f, 0);
        /* Tête sphérique + yeux/visage (FouleFaces) */
        w_sphere_trs(api, sx, sy + 0.86f + bob, sz, nod, 0.f, 0.f, 0.20f, 0.20f, 0.20f,
                     0.82f, 0.65f, 0.52f, 1.f, 0.f, 0);
        if (seat.lod <= 1) {
            float dirX = (sx > 0.f) ? -0.09f : 0.09f;
            w_box(api, sx + dirX, sy + 0.88f + bob, sz - 0.04f, 0.03f, 0.03f, 0.03f, 0.08f, 0.08f, 0.10f);
            w_box(api, sx + dirX, sy + 0.88f + bob, sz + 0.04f, 0.03f, 0.03f, 0.03f, 0.08f, 0.08f, 0.10f);
            if ((si % 4) == 0) {
                w_box(api, sx, sy + 0.98f + bob, sz, 0.22f, 0.06f, 0.22f, shirt[0], shirt[1], shirt[2]);
            }
        }
        /* Bras qui applaudissent */
        float clap = 0.06f + 0.05f * sinf(tNow * 6.5f + (float)si);
        w_box(api, sx, sy + 0.58f + bob + clap, sz + 0.13f, 0.08f, 0.22f, 0.08f, shirt[0], shirt[1], shirt[2]);
        w_box(api, sx, sy + 0.58f + bob + clap, sz - 0.13f, 0.08f, 0.22f, 0.08f, shirt[0], shirt[1], shirt[2]);

        if (seat.lod <= 1 && (si % 5 == 0)) {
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

    /* 2. Joueurs 3D détaillés + raquettes 3D (CharacterDetail / Rackets) */
    if (view->phase == PG_PHASE_PLAY || view->phase == PG_PHASE_PAUSE || view->phase == PG_PHASE_OVER ||
        view->phase == PG_PHASE_BRIEFING || view->phase == PG_PHASE_TRANSIT || view->phase == PG_PHASE_ARENA) {
        float sideOff = (pg_opt_get(game, PG_OPT_CAMERA) == PG_CAM_DERRIERE) ? 1.25f : 0.f;
        for (int side = 0; side < 2; side++) {
            int cid = pg_char_id(game, side);
            const auto *ch = pg_char_get(cid);
            if (!ch) continue;
            float px = (side == 0) ? view->paddle_l[0] : view->paddle_r[0];
            float pz = (side == 0) ? (view->court_len * 0.5f + 1.6f) : (-view->court_len * 0.5f - 1.6f);
            if (side == 0 && sideOff > 0.f) px += (px >= 0.f ? -sideOff : sideOff);
            float faceZ = (side == 0) ? -1.f : 1.f;
            float h = ch->body.height * 2.2f;
            float hit = pg_char_hit(game, side);
            float leg = sinf(tNow * 9.f + (float)cid) * 0.22f;
            float smash = hit * 0.65f;
            float arm = sinf(tNow * 5.f + (float)cid) * 0.22f + smash;

            float nr, ng, nb, ar, ag, ab;
            w_hex_rgb(ch->neon, &nr, &ng, &nb);
            w_hex_rgb(ch->accent, &ar, &ag, &ab);
            float y0 = 0.15f + smash * 0.35f;

            /* Torse + ceinture + épaules */
            w_box(api, px, y0 + h * 0.56f, pz, 0.46f, 0.50f * h, 0.24f, nr, ng, nb, 1.f, 0.14f);
            w_box(api, px, y0 + h * 0.42f, pz, 0.48f, 0.08f, 0.26f, ar, ag, ab, 1.f, 0.20f);
            /* Jambes + chaussures */
            w_box(api, px - 0.15f, y0 + h * 0.22f, pz + leg, 0.13f, 0.38f * h, 0.13f, nr * 0.85f, ng * 0.85f, nb * 0.85f, 1.f, 0.08f);
            w_box(api, px + 0.15f, y0 + h * 0.22f, pz - leg, 0.13f, 0.38f * h, 0.13f, nr * 0.85f, ng * 0.85f, nb * 0.85f, 1.f, 0.08f);
            w_box(api, px - 0.15f, y0 + 0.04f, pz + leg + faceZ * 0.05f, 0.15f, 0.08f, 0.22f, ar, ag, ab);
            w_box(api, px + 0.15f, y0 + 0.04f, pz - leg + faceZ * 0.05f, 0.15f, 0.08f, 0.22f, ar, ag, ab);

            /* Tête sphérique + yeux + coiffure/chapeau */
            w_sphere(api, px, y0 + h * 0.96f, pz, 0.19f, 0.86f, 0.70f, 0.56f, 1.f, 0.04f);
            w_box(api, px - 0.06f, y0 + h * 0.98f, pz + faceZ * 0.17f, 0.04f, 0.04f, 0.03f, 0.08f, 0.08f, 0.10f);
            w_box(api, px + 0.06f, y0 + h * 0.98f, pz + faceZ * 0.17f, 0.04f, 0.04f, 0.03f, 0.08f, 0.08f, 0.10f);
            w_box(api, px, y0 + h * 1.09f, pz, 0.28f, 0.09f, 0.28f, ar, ag, ab, 1.f, 0.16f);

            /* Bras + Raquette 3D (Rackets) */
            float rArmX = px - 0.35f;
            float rArmY = y0 + h * 0.58f + smash * 0.35f;
            float rArmZ = pz + arm;
            w_box(api, rArmX, rArmY, rArmZ, 0.11f, 0.40f * h, 0.11f, ar, ag, ab, 1.f, 0.12f);
            w_box(api, px + 0.35f, y0 + h * 0.56f, pz - arm * 0.6f, 0.11f, 0.40f * h, 0.11f, ar, ag, ab, 1.f, 0.12f);

            /* Manche + palette de raquette orientée vers le terrain */
            float rx = rArmX - 0.04f;
            float ry = rArmY + 0.18f + smash * 0.15f;
            float rz = rArmZ + faceZ * 0.24f;
            w_box_trs(api, rx, ry, rz, faceZ * (0.45f + smash * 0.5f), 0.f, 0.f,
                      0.05f, 0.24f, 0.05f, 0.32f, 0.20f, 0.10f, 1.f, 0.05f);
            w_sphere_trs(api, rx, ry + 0.22f, rz + faceZ * 0.12f, faceZ * (0.45f + smash * 0.5f), 0.f, 0.f,
                         0.28f, 0.32f, 0.04f, nr, ng, nb, 1.f, 0.35f);
        }
    }
}
