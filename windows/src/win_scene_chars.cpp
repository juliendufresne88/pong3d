#include "win_render_internal.h"
#include "pg_player_rig.h"
#include <cmath>

/* Cache des visages : un PgFaceGPU par siège, recalculé seulement au changement de salle. */
static PgFaceGPU g_faceCache[PG_STAND_ROWS * PG_STAND_FILES * PG_STAND_SLOTS];
static int g_faceArena = -999;
static int g_faceN = 0;

static void crowd_ensure_faces(int arena) {
    int n = pg_stand_seat_count();
    int cap = (int)(sizeof(g_faceCache) / sizeof(g_faceCache[0]));
    if (n > cap) n = cap;
    if (arena == g_faceArena && g_faceN == n) return;
    for (int i = 0; i < n; i++) {
        PgFace f = {};
        pg_face_make(arena, i, &f);
        g_faceCache[i] = f.gpu;
    }
    g_faceN = n;
    g_faceArena = arena;
}

void win_draw_chars_and_crowd(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float tNow = (float)view->time_sec;
    int arenaIdx = pg_arena_current(game);
    int gfx = pg_opt_get(game, PG_OPT_GFX);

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

    crowd_ensure_faces(arenaIdx);

    PgCrowdIn cin = {};
    cin.host_arena = arenaIdx;
    cin.arena_l = pg_arena_for_char(pg_char_id(game, 0));
    cin.arena_r = pg_arena_for_char(pg_char_id(game, 1));
    cin.discipline = pg_crowd_discipline_for_model(pg_opt_get(game, PG_OPT_PADDLE_MODEL));
    cin.score_l = view->score_l;
    cin.score_r = view->score_r;
    cin.series_l = view->games_l;
    cin.series_r = view->games_r;
    cin.wins_needed = (view->series > 0) ? ((view->series / 2) + 1) : 1;
    PgCrowdOut crowd = {};
    pg_crowd_compute(&cin, &crowd);
    unsigned seed = pg_arena_seed(arenaIdx);

    int seatN = pg_stand_seat_count();
    /* Budget puce intégrée : un pas régulier, moins de pièces au palier Léger. */
    int stride = (gfx >= PG_GFX_HARD) ? 7 : ((gfx == PG_GFX_MEDIUM) ? 11 : 16);
    int drawCap = (gfx >= PG_GFX_HARD) ? 280 : ((gfx == PG_GFX_MEDIUM) ? 180 : 120);
    int drawn = 0;
    for (int si = 0; si < seatN && drawn < drawCap; si += stride) {
        PgStandSeat seat = {};
        if (!pg_stand_seat(si, &seat)) continue;
        const PgFaceGPU *face = (si < g_faceN) ? &g_faceCache[si] : nullptr;
        int fanL = pg_crowd_fan_side(seed, si, crowd.base_l);
        const float *shirt = fanL ? pal->paddle_l : pal->paddle_r;
        float agit = pg_crowd_local_agitation(arenaIdx, cin.arena_l, cin.arena_r, fanL ? PG_SIDE_LEFT : PG_SIDE_RIGHT);
        float wave = sinf(tNow * (2.2f + 0.6f * crowd.intensity) * agit - seat.foot_z * 0.38f + (float)si * 0.13f);
        float bob = (wave > 0.f ? wave * wave * 0.09f * agit : 0.f);
        float nod = sinf(tNow * 3.8f * agit + (float)si * 0.71f) * 0.12f;
        float sx = seat.foot_x, sy = seat.foot_y, sz = seat.foot_z;
        float skinR = face ? face->skin_r : 0.82f;
        float skinG = face ? face->skin_g : 0.65f;
        float skinB = face ? face->skin_b : 0.52f;
        float hairR = face ? face->hair_r : 0.12f;
        float hairG = face ? face->hair_g : 0.09f;
        float hairB = face ? face->hair_b : 0.07f;
        float pantsR = shirt[0] * 0.28f + 0.08f;
        float pantsG = shirt[1] * 0.28f + 0.08f;
        float pantsB = shirt[2] * 0.28f + 0.10f;
        int farLod = seat.lod >= 3 || gfx <= PG_GFX_LIGHT;

        /* Volume : jambes, torse, tête, cheveux. Les rangs lointains restent torse + tête. */
        if (!farLod) {
            w_cyl(api, sx - 0.07f, sy + 0.22f + bob, sz, 0.09f, 0.36f, pantsR, pantsG, pantsB);
            w_cyl(api, sx + 0.07f, sy + 0.22f + bob, sz, 0.09f, 0.36f, pantsR, pantsG, pantsB);
        }
        w_cyl(api, sx, sy + 0.54f + bob, sz, 0.26f, 0.40f, shirt[0], shirt[1], shirt[2], 1.f, 0.04f, 0);
        w_sphere_trs(api, sx, sy + 0.86f + bob, sz, nod, 0.f, 0.f, 0.20f, 0.20f, 0.20f,
                     skinR, skinG, skinB, 1.f, 0.f, 0);
        if (!farLod) {
            float hairH = 0.08f + (face ? face->hair_len * 0.06f : 0.04f);
            w_sphere_trs(api, sx, sy + 0.94f + bob, sz, nod, 0.f, 0.f, 0.21f, hairH + 0.08f, 0.21f,
                         hairR, hairG, hairB, 1.f, 0.f, 0);
            float clap = 0.06f + 0.05f * sinf(tNow * 6.5f * agit + (float)si);
            w_cyl(api, sx - 0.16f, sy + 0.58f + bob + clap, sz + 0.10f, 0.08f, 0.22f,
                  shirt[0], shirt[1], shirt[2]);
            w_cyl(api, sx + 0.16f, sy + 0.58f + bob + clap * 0.7f, sz + 0.12f, 0.08f, 0.22f,
                  shirt[0], shirt[1], shirt[2]);
            if (face && face->glasses > 0.55f) {
                w_box(api, sx, sy + 0.87f + bob, sz + 0.10f, 0.16f, 0.03f, 0.02f, 0.08f, 0.08f, 0.10f);
            }
        }

        if (!farLod && seat.lod <= 1 && (si % (stride * 2) == 0)) {
            PgCrowdDrink dr = {};
            pg_crowd_drink(seed, seat.global_row, 0, seat.slot, 0, &dr);
            if (dr.kind != PG_DRINK_NONE) {
                PgDrinkRest rest = {};
                float dh = pg_crowd_drink_height(dr.kind);
                float dx = sx + 0.16f, dy = sy + 0.62f + bob, dz = sz + 0.08f;
                if (pg_crowd_drink_rest(&dr, seat.global_row, 0, seat.slot, &rest) && rest.visible) {
                    dx = rest.x; dy = rest.y; dz = rest.z;
                    if (dh < 0.04f) dh = rest.height;
                }
                float drR = (dr.brand == PG_DRINK_GATORADE) ? 0.98f : 0.96f;
                float drG = (dr.brand == PG_DRINK_GATORADE) ? 0.48f : 0.78f;
                float drB = (dr.brand == PG_DRINK_GATORADE) ? 0.06f : 0.18f;
                if (dr.kind == PG_DRINK_BOTTLE)
                    w_cyl(api, dx, dy, dz, 0.05f, dh > 0.04f ? dh : 0.16f, drR, drG, drB, 1.f, 0.10f);
                else
                    w_box(api, dx, dy, dz, 0.06f, dh > 0.04f ? dh : 0.14f, 0.06f, drR, drG, drB, 1.f, 0.10f);
            }
        }
        drawn++;
    }

    /* Mêmes sièges porte-drapeaux que le Mac, y compris au palier Léger. */
    {
        float eye[3], tgt[3], up[3], fov = 50.f;
        pg_scene_camera(game, eye, tgt, up, &fov);
        for (int si = 0; si < seatN; si++) {
            PgStandSeat seat = {};
            int noc = -1;
            float bob, aspect, fh, fw, fx, fy, fz, yaw;
            if (!pg_stand_seat(si, &seat)) continue;
            if (!pg_crowd_seat_flag(seed, seat.index, &noc)) continue;
            bob = 0.04f * sinf(tNow * 6.2831853f + (float)si * 0.37f);
            aspect = pg_flag_aspect(noc);
            if (aspect < 0.05f) aspect = 1.5f;
            fh = 0.18f;
            fw = fh * aspect;
            w_cyl(api, seat.foot_x + 0.20f, seat.foot_y + 0.78f + bob, seat.foot_z + 0.04f, 0.025f, 0.42f, 0.55f, 0.55f, 0.58f);
            fx = seat.foot_x + 0.22f + fw * 0.5f;
            fy = seat.foot_y + 0.94f + bob;
            fz = seat.foot_z + 0.04f;
            yaw = atan2f(eye[0] - fx, eye[2] - fz);
            if (!w_flag(api, fx, fy, fz, fw, fh, 0.012f, yaw, noc)) {
                w_box(api, seat.foot_x + 0.30f, seat.foot_y + 0.94f + bob, seat.foot_z + 0.04f, 0.18f, 0.11f, 0.02f,
                      0.85f, 0.85f, 0.88f, 1.f, 0.12f);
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
