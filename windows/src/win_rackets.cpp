/* Six modèles de raquettes classiques, lus depuis PG_OPT_PADDLE_MODEL.
 * 0 stylo, 1 ping-pong classique (défaut), 2 tennis, 3 padel, 4 plage, 5 badminton. */
#include "win_parity.h"

#include <cmath>

namespace {

void draw_one(const WinSceneApi *api, const float *pp, float psx, float psy, float psz,
              int model, float nr, float ng, float nb, int face_pos_z) {
    float face = face_pos_z ? 0.f : 3.14159265f;
    float hx = pp[0], hy = pp[1], hz = pp[2];
    float zf = face_pos_z ? 1.f : -1.f;
    float woodR = 0.72f, woodG = 0.52f, woodB = 0.28f;
    float rubberR = nr, rubberG = ng, rubberB = nb;
    float blackR = 0.12f, blackG = 0.12f, blackB = 0.14f;

    if (model < 0 || model > 5) model = 1;

    if (model == 0) {
        /* Raquette stylo : bois au dos, caoutchouc devant, manche liège court. */
        w_disc_trs(api, hx, hy, hz - zf * 0.03f, 1.570796f, face, 0.f, psx, psz * 0.7f, psy,
                   woodR, woodG, woodB, 1.f, 0.05f, 0, WIN_MAT_FLAT);
        w_disc_trs(api, hx, hy, hz + zf * 0.04f, 1.570796f, face, 0.f, psx * 0.92f, psz * 0.35f, psy * 0.92f,
                   rubberR, rubberG, rubberB, 1.f, 0.22f, 0, WIN_MAT_FLAT);
        w_cyl_trs(api, hx, hy - psy * 0.62f, hz, 0.f, 0.f, 0.f, psx * 0.14f, psy * 0.38f, psz * 0.7f,
                  0.78f, 0.64f, 0.38f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
        return;
    }
    if (model == 1) {
        /* Ping-pong classique : caoutchouc des deux côtés, manche évasé. */
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.04f, psz * 0.55f, psy * 1.04f,
                   woodR * 0.7f, woodG * 0.7f, woodB * 0.7f, 1.f, 0.06f, 0, WIN_MAT_FLAT);
        w_disc_trs(api, hx, hy, hz + zf * 0.035f, 1.570796f, face, 0.f, psx * 0.96f, psz * 0.28f, psy * 0.96f,
                   rubberR, rubberG, rubberB, 1.f, 0.28f, 0, WIN_MAT_FLAT);
        w_disc_trs(api, hx, hy, hz - zf * 0.035f, 1.570796f, face, 0.f, psx * 0.96f, psz * 0.28f, psy * 0.96f,
                   blackR, blackG, blackB, 1.f, 0.08f, 0, WIN_MAT_FLAT);
        w_cyl_trs(api, hx, hy - psy * 0.68f, hz, 0.f, 0.f, 0.f, psx * 0.18f, psy * 0.52f, psz * 0.85f,
                  woodR, woodG, woodB, 1.f, 0.05f, 0, WIN_MAT_FLAT);
        w_cyl_trs(api, hx, hy - psy * 0.42f, hz, 0.f, 0.f, 0.f, psx * 0.22f, psy * 0.10f, psz * 0.95f,
                  0.18f, 0.18f, 0.20f, 1.f, 0.04f, 0, WIN_MAT_METAL);
        return;
    }
    if (model == 2) {
        /* Tennis : cadre ovale, cordage, gorge en Y, grip long. */
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.12f, psz * 0.42f, psy * 1.18f,
                   0.18f, 0.20f, 0.24f, 1.f, 0.12f, 0, WIN_MAT_METAL);
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 0.92f, psz * 0.12f, psy * 0.96f,
                   0.86f, 0.88f, 0.78f, 0.55f, 0.08f, 1, WIN_MAT_FLAT);
        for (int i = -3; i <= 3; i++) {
            float ox = (float)i * psx * 0.12f;
            w_box(api, hx + ox, hy, hz, 0.018f, psy * 0.88f, 0.018f, 0.92f, 0.93f, 0.86f, 0.85f, 0.05f, 1);
        }
        for (int j = -3; j <= 3; j++) {
            float oy = (float)j * psy * 0.12f;
            w_box(api, hx, hy + oy, hz, psx * 0.84f, 0.018f, 0.018f, 0.92f, 0.93f, 0.86f, 0.85f, 0.05f, 1);
        }
        w_cyl_trs(api, hx - psx * 0.18f, hy - psy * 0.72f, hz, 0.35f, 0.f, 0.4f, 0.07f, psy * 0.42f, 0.07f,
                  0.16f, 0.17f, 0.20f, 1.f, 0.08f, 0, WIN_MAT_METAL);
        w_cyl_trs(api, hx + psx * 0.18f, hy - psy * 0.72f, hz, 0.35f, 0.f, -0.4f, 0.07f, psy * 0.42f, 0.07f,
                  0.16f, 0.17f, 0.20f, 1.f, 0.08f, 0, WIN_MAT_METAL);
        w_cyl_trs(api, hx, hy - psy * 1.05f, hz, 0.f, 0.f, 0.f, psx * 0.14f, psy * 0.55f, psz * 0.7f,
                  0.22f, 0.16f, 0.12f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
        return;
    }
    if (model == 3) {
        /* Padel : cadre épais, face perforée, gorge pleine. */
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.10f, psz * 0.85f, psy * 1.08f,
                   0.14f, 0.15f, 0.18f, 1.f, 0.10f, 0, WIN_MAT_METAL);
        w_disc_trs(api, hx, hy, hz + zf * 0.02f, 1.570796f, face, 0.f, psx * 0.90f, psz * 0.45f, psy * 0.90f,
                   rubberR * 0.55f, rubberG * 0.55f, rubberB * 0.55f, 1.f, 0.12f, 0, WIN_MAT_FLAT);
        for (int iy = -2; iy <= 2; iy++) {
            for (int ix = -2; ix <= 2; ix++) {
                if (ix * ix + iy * iy > 6) continue;
                w_disc_trs(api, hx + (float)ix * psx * 0.16f, hy + (float)iy * psy * 0.16f, hz + zf * 0.05f,
                           1.570796f, face, 0.f, 0.07f, 0.02f, 0.07f, 0.05f, 0.05f, 0.06f, 1.f, 0.f, 0);
            }
        }
        w_box(api, hx, hy - psy * 0.62f, hz, psx * 0.42f, psy * 0.28f, psz * 0.7f, 0.16f, 0.17f, 0.20f, 1.f, 0.08f, 0, WIN_MAT_METAL);
        w_cyl_trs(api, hx, hy - psy * 1.00f, hz, 0.f, 0.f, 0.f, psx * 0.16f, psy * 0.50f, psz * 0.75f,
                  0.20f, 0.14f, 0.10f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
        return;
    }
    if (model == 4) {
        /* Plage : lame bois massif, disque peint, chant coloré. */
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.06f, psz * 0.95f, psy * 1.06f,
                   woodR, woodG, woodB, 1.f, 0.06f, 0, WIN_MAT_FLAT);
        w_disc_trs(api, hx + psx * 0.08f, hy, hz + zf * 0.04f, 1.570796f, face, 0.f, psx * 0.55f, psz * 0.2f, psy * 0.55f,
                   rubberR, rubberG, rubberB, 1.f, 0.18f, 0, WIN_MAT_FLAT);
        w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.10f, psz * 0.18f, psy * 1.10f,
                   rubberR, rubberG, rubberB, 1.f, 0.35f, 0, WIN_MAT_FLAT);
        w_cyl_trs(api, hx, hy - psy * 0.70f, hz, 0.f, 0.f, 0.f, psx * 0.16f, psy * 0.50f, psz * 0.8f,
                  0.28f, 0.28f, 0.30f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
        return;
    }
    /* Badminton : cadre métal fin, cordage dense, tige longue. */
    w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 1.08f, psz * 0.22f, psy * 1.16f,
               0.72f, 0.74f, 0.78f, 1.f, 0.22f, 0, WIN_MAT_METAL);
    w_disc_trs(api, hx, hy, hz, 1.570796f, face, 0.f, psx * 0.94f, psz * 0.08f, psy * 1.00f,
               0.90f, 0.92f, 0.95f, 0.40f, 0.10f, 1, WIN_MAT_FLAT);
    for (int i = -4; i <= 4; i++) {
        w_box(api, hx + (float)i * psx * 0.10f, hy, hz, 0.012f, psy * 0.92f, 0.012f, 0.95f, 0.96f, 0.98f, 0.7f, 0.04f, 1);
        w_box(api, hx, hy + (float)i * psy * 0.10f, hz, psx * 0.86f, 0.012f, 0.012f, 0.95f, 0.96f, 0.98f, 0.7f, 0.04f, 1);
    }
    w_cyl_trs(api, hx, hy - psy * 0.85f, hz, 0.f, 0.f, 0.f, 0.045f, psy * 0.70f, 0.045f,
              0.18f, 0.19f, 0.22f, 1.f, 0.10f, 0, WIN_MAT_METAL);
    w_cyl_trs(api, hx, hy - psy * 1.28f, hz, 0.f, 0.f, 0.f, psx * 0.12f, psy * 0.38f, psz * 0.55f,
              0.24f, 0.16f, 0.12f, 1.f, 0.04f, 0, WIN_MAT_FLAT);
}

}  // namespace

extern "C" void win_draw_rackets(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    if (!api || !game || !view || !pal) return;
    if (win_nibbles_active()) return;
    int model = pg_opt_get(game, PG_OPT_PADDLE_MODEL);
    float psx = view->paddle_size[0], psy = view->paddle_size[1], psz = view->paddle_size[2];
    if (psx < 0.05f) {
        psx = PG_PADDLE_W;
        psy = PG_PADDLE_H;
        psz = PG_PADDLE_T;
    }
    float lr, lg, lb, rr, rg, rb;
    lr = pal->paddle_l[0]; lg = pal->paddle_l[1]; lb = pal->paddle_l[2];
    rr = pal->paddle_r[0]; rg = pal->paddle_r[1]; rb = pal->paddle_r[2];
    draw_one(api, view->paddle_l, psx, psy, psz, model, lr, lg, lb, 1);
    draw_one(api, view->paddle_r, psx, psy, psz, model, rr, rg, rb, 0);
}
