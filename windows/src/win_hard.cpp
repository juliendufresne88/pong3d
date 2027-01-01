/* Paliers graphiques Windows : Léger / Moyen / Hard as Fuck.
 * Hard as Fuck : éclairage, faisceaux, traînées, particules, ambiance d'arène. */
#include "win_parity.h"

#include <cmath>

extern "C" void win_draw_hard_fx(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    if (!api || !game || !view || !pal) return;
    int gfx = pg_opt_get(game, PG_OPT_GFX);
    float t = (float)view->time_sec;
    float hw = view->court_wid * 0.5f;
    float hl = view->court_len * 0.5f;
    float ht = view->court_ht > 1.f ? view->court_ht : 6.f;

    if (gfx <= PG_GFX_LIGHT) {
        /* Palier Léger : un liseré discret, pas de spectacle. */
        w_box(api, 0.f, ht + 0.02f, 0.f, view->court_wid + 0.2f, 0.03f, 0.03f,
              pal->accent[0], pal->accent[1], pal->accent[2], 0.35f, 0.25f, 1);
        return;
    }

    /* Moyen : rails d'accent et lampes de coin. */
    float pulseM = 0.55f + 0.25f * sinf(t * 2.2f);
    for (int s = -1; s <= 1; s += 2) {
        w_box(api, s * (hw + 0.35f), ht * 0.55f, 0.f, 0.06f, ht * 0.9f, view->court_len,
              pal->accent[0], pal->accent[1], pal->accent[2], 0.18f, 0.40f * pulseM, 1);
    }
    if (gfx < PG_GFX_HARD) return;

    /* Hard as Fuck : faisceaux, halos, sol saturé, particules d'ambiance. */
    float pulse = 0.72f + 0.28f * sinf(t * 3.4f);
    float yLamp = ht + 3.4f;
    const float spots[6][2] = {
        {-hw * 0.84f, -hl * 0.70f}, {hw * 0.84f, -hl * 0.70f},
        {-hw * 0.84f, hl * 0.70f}, {hw * 0.84f, hl * 0.70f},
        {0.f, -hl * 0.30f}, {0.f, hl * 0.30f}};
    for (int i = 0; i < 6; i++) {
        const float *tint = (i & 1) ? pal->accent2 : pal->accent;
        float wob = sinf(t * 0.6f + (float)i) * 0.18f;
        float cr = tint[0] * (1.15f + 0.35f * pulse);
        float cg = tint[1] * (1.15f + 0.35f * pulse);
        float cb = tint[2] * (1.15f + 0.35f * pulse);
        if (i >= 4) {
            cr = (i == 4) ? 1.f : 0.72f;
            cg = (i == 4) ? 0.92f : 0.86f;
            cb = (i == 4) ? 0.72f : 1.f;
        }
        w_cyl(api, spots[i][0] + wob, ht * 0.55f + 1.1f, spots[i][1], 0.42f, ht * 0.92f,
              cr, cg, cb, 0.20f, 0.95f, 1);
        w_sphere(api, spots[i][0], yLamp, spots[i][1], 0.55f, cr, cg, cb, 0.55f, 1.1f, 1);
        w_sphere(api, spots[i][0], yLamp, spots[i][1], 0.16f, 1.f, 0.98f, 0.92f, 0.95f, 1.3f, 1);
        w_cone_trs(api, spots[i][0], yLamp - 0.4f, spots[i][1], 3.14159f, 0.f, 0.f,
                   1.6f, 2.4f, 1.6f, cr, cg, cb, 0.18f, 0.8f, 1);
    }

    /* Piliers laser déjà amorcés : on les densifie et on ajoute un anneau au sol. */
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            w_box(api, sx * (hw + 0.65f), 2.6f, sz * (hl + 0.65f),
                  0.16f, 5.2f, 0.16f, pal->accent[0], pal->accent[1], pal->accent[2],
                  0.35f + 0.30f * pulse, 1.05f, 1);
        }
    }
    w_disc_trs(api, 0.f, 0.04f, 0.f, 0.f, t * 0.15f, 0.f, view->court_wid * 0.92f, 0.02f, view->court_len * 0.92f,
               pal->accent[0], pal->accent[1], pal->accent[2], 0.12f, 0.55f, 1);

    /* Traînée renforcée derrière la balle. */
    float spd = sqrtf(view->ball_vel[0] * view->ball_vel[0] + view->ball_vel[1] * view->ball_vel[1] +
                          view->ball_vel[2] * view->ball_vel[2]);
    if (spd > 0.4f && view->phase == PG_PHASE_PLAY) {
        float dx = view->ball_vel[0] / spd, dy = view->ball_vel[1] / spd, dz = view->ball_vel[2] / spd;
        float rad = view->ball_radius > 0.05f ? view->ball_radius : 0.28f;
        for (int k = 1; k <= 10; k++) {
            float f = (float)k;
            float dist = rad * (1.2f + f * 1.15f);
            float a = 0.42f - f * 0.035f;
            if (a < 0.05f) a = 0.05f;
            w_sphere(api, view->ball[0] - dx * dist, view->ball[1] - dy * dist, view->ball[2] - dz * dist,
                     rad * (0.85f - f * 0.05f), pal->ball[0], pal->ball[1], pal->ball[2], a, 0.95f, 1);
        }
    }

    /* Particules d'ambiance qui montent dans l'arène. */
    int nDust = 28;
    for (int i = 0; i < nDust; i++) {
        float seed = (float)i * 1.618f;
        float px = sinf(seed * 2.1f + t * 0.35f) * hw * 0.9f;
        float pz = cosf(seed * 1.7f + t * 0.28f) * hl * 0.9f;
        float py = 0.4f + fmodf(t * (0.35f + 0.04f * (float)(i % 5)) + seed, ht + 1.2f);
        const float *c = (i % 3 == 0) ? pal->accent : ((i % 3 == 1) ? pal->accent2 : pal->ball);
        w_sphere(api, px, py, pz, 0.045f + 0.02f * (float)(i % 3), c[0], c[1], c[2], 0.45f, 0.8f, 1);
    }
}

extern "C" void win_draw_plexiglas(const WinSceneApi *api, PgGame *game, const PgView *view, int nibbles_on) {
    if (!api || !game || !view) return;
    if (view->court_wid < 1.f || view->court_len < 1.f) return;
    float cw = view->court_wid, cl = view->court_len;
    float topY = view->court_ht > 2.8f ? view->court_ht : 2.8f;
    int cam = pg_opt_get(game, PG_OPT_CAMERA);
    int topDownPong = (!nibbles_on && cam == PG_CAM_DESSUS &&
                       (view->phase == PG_PHASE_PLAY || view->phase == PG_PHASE_PAUSE || view->phase == PG_PHASE_OVER));

    /* Surface de jeu translucide, toujours lisible. */
    w_box(api, 0.f, 0.035f, 0.f, cw, 0.015f, cl, 0.82f, 0.92f, 1.f, 0.14f, 0.05f, 1, WIN_MAT_GLASS);

    if (topDownPong) {
        /* Vue du dessus : le toit ne doit pas masquer raquettes, balle et lignes. */
        w_box(api, 0.f, topY, 0.f, cw + 0.3f, 0.02f, cl + 0.3f, 0.78f, 0.90f, 1.f, 0.035f, 0.02f, 1, WIN_MAT_GLASS);
        return;
    }

    float alpha = nibbles_on ? 0.28f : 0.18f;
    w_box(api, 0.f, topY, 0.f, cw + 0.3f, 0.04f, cl + 0.3f, 0.78f, 0.90f, 1.f, alpha, 0.08f, 1, WIN_MAT_GLASS);
    for (int ui = 0; ui < 5; ui++) {
        float ux = ((float)ui - 2.f) * (cw * 0.22f);
        float uz = sinf((float)ui * 1.7f) * (cl * 0.28f);
        w_box_trs(api, ux, topY + 0.025f, uz, 0.f, 0.42f, 0.f, 1.35f, 0.008f, 0.06f,
                  0.92f, 0.96f, 1.f, nibbles_on ? 0.30f : 0.22f, 0.12f, 1, WIN_MAT_GLASS);
    }
}

extern "C" void win_draw_ozzy_cameo(const WinSceneApi *api, PgGame *game, const PgView *view) {
    if (!api || !game || !view) return;
    int show = 0;
    int closeUp = 0;
    float ox = view->court_wid * 0.5f + 2.0f, oy = 1.2f, oz = 0.f;
    float fx = -1.f, fz = 0.f;
    PgOzzy ozst;
    int haveOz = pg_ozzy_state(game, &ozst);
    if (haveOz) {
        ox = ozst.pos[0];
        oy = ozst.pos[1];
        oz = ozst.pos[2];
        fx = ozst.face[0];
        fz = ozst.face[1];
    }
    if (view->phase == PG_PHASE_PLAY && view->serve_ms > 0) show = 1;
    if (haveOz || pg_opt_get(game, PG_OPT_CAMEO_OZZY)) show = 1;
    if (view->phase == PG_PHASE_INTRO && pg_intro_ozzy(view->intro_line)) {
        show = 1;
        closeUp = 1;
        ox = view->court_wid * 0.5f + 1.5f;
        oy = 0.f;
        oz = 0.2f;
        fx = -1.f;
        fz = 0.f;
    }
    if (!show) return;
    /* Le clic Nibbles suit la même pose que le dessin. */
    win_nibbles_register_ozzy(ox, oy, oz, closeUp);
    if (view->phase == PG_PHASE_PLAY && view->serve_ms > 0) {
        /* La mise au jeu dessine déjà Ozzy dans win_scene_fx. */
        return;
    }
    float t = (float)view->time_sec;
    float bob = sinf(t * 1.6f) * 0.04f;
    w_box(api, ox, oy + 0.72f + bob, oz, 0.64f, 0.92f, 0.36f, 0.08f, 0.08f, 0.10f);
    w_sphere(api, ox, oy + 1.42f + bob, oz, 0.20f, 0.82f, 0.66f, 0.54f);
    w_box(api, ox + fx * 0.25f, oy + 1.31f + bob, oz + fz * 0.25f, 0.18f, 0.03f, 0.03f, 0.10f, 0.07f, 0.05f);
    w_sphere(api, ox + fx * 0.35f, oy + 1.39f + bob, oz + fz * 0.35f, 0.04f, 0.95f, 0.35f, 0.05f, 1.f, 0.8f);
    if (haveOz && pg_ozzy_whistle_on(&ozst, view->phase))
        w_box(api, ox + fx * 0.42f, oy + 1.28f + bob, oz + fz * 0.42f, 0.10f, 0.04f, 0.04f, 0.85f, 0.85f, 0.90f, 1.f, 0.55f);
}
