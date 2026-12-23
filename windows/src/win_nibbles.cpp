/* Nibbles 3D — client Windows. Même règles que le cœur C et le client Mac.
 * Plateau sur le plexiglas supérieur. Ne modifie pas la table de Pong 3D. */
#include "win_nibbles.h"

#include <cmath>
#include <cstdint>
#include <windows.h>

static PgNibbles g_nib;
static int g_ozzy_clicks = 0;
static double g_last_ozzy_click = 0.0;

static double now_sec(void) {
    static LARGE_INTEGER freq = {};
    LARGE_INTEGER t;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)freq.QuadPart;
}

void win_nibbles_init(void) {
    pg_nibbles_init(&g_nib, 0x02271948u);
    g_ozzy_clicks = 0;
}

int win_nibbles_active(void) {
    return g_nib.phase != PG_NIB_OFF;
}

void win_nibbles_tick(float dt) {
    if (!win_nibbles_active()) return;
    pg_nibbles_tick(&g_nib, dt);
}

void win_nibbles_stop(void) {
    pg_nibbles_stop(&g_nib);
}

int win_nibbles_key(int edge_vk) {
    if (!win_nibbles_active() || edge_vk < 0) return win_nibbles_active() ? 1 : 0;
    if (edge_vk == VK_ESCAPE) {
        win_nibbles_stop();
        return 1;
    }
    if (edge_vk == VK_UP || edge_vk == 'W') {
        pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_UP);
        return 1;
    }
    if (edge_vk == VK_DOWN || edge_vk == 'S') {
        pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_DOWN);
        return 1;
    }
    if (edge_vk == VK_LEFT || edge_vk == 'A') {
        pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_LEFT);
        return 1;
    }
    if (edge_vk == VK_RIGHT || edge_vk == 'D') {
        pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_RIGHT);
        return 1;
    }
    if (edge_vk == VK_RETURN || edge_vk == VK_SPACE) {
        pg_nibbles_action(&g_nib);
        return 1;
    }
    return 1;
}

static int project_point(const float vp[16], float x, float y, float z, int vw, int vh,
                         float *sx, float *sy) {
    float cx = vp[0] * x + vp[4] * y + vp[8] * z + vp[12];
    float cy = vp[1] * x + vp[5] * y + vp[9] * z + vp[13];
    float cw = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
    if (cw <= 0.01f) return 0;
    float ndcX = cx / cw;
    float ndcY = cy / cw;
    *sx = (ndcX * 0.5f + 0.5f) * (float)vw;
    *sy = (0.5f - ndcY * 0.5f) * (float)vh;
    return 1;
}

static int ozzy_visible(const PgView *view, PgGame *game) {
    if (!view) return 0;
    if (view->phase == PG_PHASE_INTRO) return 1;
    if (view->phase == PG_PHASE_PLAY && view->serve_ms > 0) return 1;
    if (game && pg_opt_get(game, PG_OPT_CAMEO_OZZY) != 0) return 1;
    return 0;
}

int win_nibbles_click(int mx, int my, int vw, int vh, const float viewProj[16],
                      const PgView *view, PgGame *game) {
    if (win_nibbles_active()) return 1;
    if (!ozzy_visible(view, game) || !viewProj || vw < 2 || vh < 2) return 0;

    float ox = view->court_wid * 0.5f + 2.0f;
    float oy = 1.2f + 1.0f;
    float oz = 0.0f;
    if (view->phase == PG_PHASE_INTRO) {
        ox = view->court_wid * 0.5f + 2.0f;
        oy = 1.2f + 1.38f;
        oz = 0.0f;
    }
    float sx = 0, sy = 0;
    int hit = 0;
    if (project_point(viewProj, ox, oy, oz, vw, vh, &sx, &sy)) {
        float dx = (float)mx - sx;
        float dy = (float)my - sy;
        float radius = 240.f;
        float minSide = (float)((vw < vh) ? vw : vh);
        if (minSide * 0.28f > radius) radius = minSide * 0.28f;
        hit = (dx * dx + dy * dy) <= radius * radius;
    }
    /* Plan rapproché d'intro : zone centrale large, comme sur Mac. */
    if (!hit && view->phase == PG_PHASE_INTRO) {
        float cx = (float)vw * 0.5f;
        float cy = (float)vh * 0.5f;
        float dx = (float)mx - cx;
        float dy = (float)my - cy;
        float lim = 0.55f * (float)((vw < vh) ? vw : vh);
        hit = (dx * dx + dy * dy) < lim * lim;
    }

    double now = now_sec();
    if (!hit) {
        if (now - g_last_ozzy_click > 2.5) g_ozzy_clicks = 0;
        return 0;
    }
    if (now - g_last_ozzy_click > 2.5) g_ozzy_clicks = 0;
    g_ozzy_clicks++;
    g_last_ozzy_click = now;
    if (g_ozzy_clicks >= 5) {
        uint32_t seed = (uint32_t)(now * 1000.0) ^ 0x02270227u;
        g_ozzy_clicks = 0;
        pg_nibbles_start(&g_nib, seed);
    }
    return 1;
}

void win_nibbles_camera(const PgView *view, float eye[3], float tgt[3], float *fov) {
    float cw = view->court_wid > 8.f ? view->court_wid : 8.f;
    float cl = view->court_len > 14.f ? view->court_len : 14.f;
    float topY = view->court_ht > 2.8f ? view->court_ht : 2.8f;
    if (g_nib.phase == PG_NIB_INTRO) {
        float u = g_nib.intro_u;
        float startPos[3] = {0.f, topY + 0.55f, cl * 0.22f};
        float endTarget[3] = {0.f, topY + 0.06f, 0.f};
        if (u < 0.45f) {
            float k = u / 0.45f;
            float shake = sinf(g_nib.time_sec * 48.f) * 0.03f * k;
            eye[0] = startPos[0] + shake;
            eye[1] = startPos[1] + 0.35f - 0.1f * k;
            eye[2] = startPos[2] + 1.45f - 0.25f * k;
            tgt[0] = startPos[0];
            tgt[1] = startPos[1] + 0.25f;
            tgt[2] = startPos[2];
        } else {
            float k = (u - 0.45f) / 0.55f;
            if (k > 1.f) k = 1.f;
            float s = k * k * (3.f - 2.f * k);
            float eyeA[3] = {startPos[0], startPos[1] + 0.25f, startPos[2] + 1.2f};
            float eyeB[3] = {0.f, topY + ((cw > cl) ? cw : cl) * 0.88f, cl * 0.46f};
            for (int i = 0; i < 3; i++) {
                eye[i] = eyeA[i] + (eyeB[i] - eyeA[i]) * s;
                tgt[i] = startPos[i] + (endTarget[i] - startPos[i]) * s;
            }
        }
        if (fov) *fov = 48.f;
        return;
    }
    eye[0] = 0.f;
    eye[1] = topY + ((cw > cl) ? cw : cl) * 0.88f;
    eye[2] = cl * 0.46f;
    tgt[0] = 0.f;
    tgt[1] = topY + 0.06f;
    tgt[2] = 0.f;
    if (fov) *fov = 48.f;
}

static void cell_pos(int gx, int gy, float yOff, float cw, float cl, float topY,
                     float cellW, float cellL, float *x, float *y, float *z) {
    *x = ((float)gx + 0.5f - (float)PG_NIBBLES_W * 0.5f) * cellW;
    *z = ((float)gy + 0.5f - (float)PG_NIBBLES_H * 0.5f) * cellL;
    *y = topY + yOff;
    (void)cw;
    (void)cl;
}

void win_nibbles_draw(const WinSceneApi *api, const PgView *view) {
    if (!api || !view || !win_nibbles_active()) return;
    float cw = view->court_wid > 8.f ? view->court_wid : 8.f;
    float cl = view->court_len > 14.f ? view->court_len : 14.f;
    float topY = (view->court_ht > 2.8f ? view->court_ht : 2.8f) + 0.05f;
    float cellW = cw / (float)PG_NIBBLES_W;
    float cellL = cl / (float)PG_NIBBLES_H;
    float cellS = cellW < cellL ? cellW : cellL;

    if (g_nib.phase == PG_NIB_INTRO) {
        float u = g_nib.intro_u;
        float ozx = 0.f, ozy = topY + 0.15f, ozz = cl * 0.22f;
        w_box(api, ozx, ozy, ozz, 0.55f, 0.65f, 0.34f, 0.08f, 0.08f, 0.10f);
        float launchK = (u - 0.40f) / 0.35f;
        if (launchK < 0.f) launchK = 0.f;
        if (launchK > 1.f) launchK = 1.f;
        float fleshK = (u - 0.62f) / 0.35f;
        if (fleshK < 0.f) fleshK = 0.f;
        if (fleshK > 1.f) fleshK = 1.f;
        float landX, landY, landZ;
        cell_pos(g_nib.sx[0], g_nib.sy[0], cellS * 0.55f, cw, cl, topY, cellW, cellL, &landX, &landY, &landZ);
        float startHead[3] = {ozx, ozy + 0.52f, ozz};
        float arcY = sinf(launchK * 3.14159265f) * 2.4f;
        float headX = startHead[0] + (landX - startHead[0]) * launchK;
        float headY = startHead[1] + (landY - startHead[1]) * launchK + arcY;
        float headZ = startHead[2] + (landZ - startHead[2]) * launchK;
        for (int i = 1; i <= 7; i++) {
            float frac = (float)i / 7.f;
            float trailK = launchK - frac * 0.22f;
            if (trailK < 0.f) trailK = 0.f;
            float segArc = sinf(trailK * 3.14159265f) * 2.1f;
            float sx = startHead[0] + (landX - startHead[0]) * trailK;
            float sy = startHead[1] + (landY - startHead[1]) * trailK + segArc - frac * 0.32f * (1.f - launchK);
            float sz = startHead[2] + (landZ - startHead[2]) * trailK;
            float boneR = 0.92f, boneG = 0.88f, boneB = 0.78f;
            float fleshR = 0.10f, fleshG = 0.42f, fleshB = 0.18f;
            float sc = cellS * (0.55f + 0.38f * fleshK) * (1.f - frac * 0.25f);
            w_box(api, sx, sy, sz, sc, sc * 0.85f, sc,
                  boneR * (1.f - fleshK) + fleshR * fleshK,
                  boneG * (1.f - fleshK) + fleshG * fleshK,
                  boneB * (1.f - fleshK) + fleshB * fleshK);
        }
        float morphK = u / 0.45f;
        if (morphK > 1.f) morphK = 1.f;
        float hScale = 0.34f * (1.f - launchK * 0.35f);
        w_box(api, headX, headY, headZ, hScale * 1.15f, hScale * 0.9f, hScale * 1.35f,
              0.85f * (1.f - morphK) + 0.12f * morphK,
              0.72f * (1.f - morphK) + 0.52f * morphK,
              0.62f * (1.f - morphK) + 0.20f * morphK);
        w_box(api, headX - hScale * 0.32f, headY + hScale * 0.2f, headZ + hScale * 0.5f,
              hScale * 0.22f, hScale * 0.16f, hScale * 0.16f, 1.8f, 0.15f, 0.15f, 1.f, 0.9f);
        w_box(api, headX + hScale * 0.32f, headY + hScale * 0.2f, headZ + hScale * 0.5f,
              hScale * 0.22f, hScale * 0.16f, hScale * 0.16f, 1.8f, 0.15f, 0.15f, 1.f, 0.9f);
        return;
    }

    /* Vitre de jeu bien visible */
    w_box(api, 0.f, topY - 0.02f, 0.f, cw + 0.18f, 0.035f, cl + 0.18f,
          0.62f, 0.86f, 1.0f, 0.46f, 0.08f, 1, WIN_MAT_GLASS);
    w_box(api, 0.f, topY + 0.04f, -cl * 0.5f - 0.08f, cw + 0.42f, 0.07f, 0.10f, 0.78f, 0.94f, 1.f, 0.72f);
    w_box(api, 0.f, topY + 0.04f,  cl * 0.5f + 0.08f, cw + 0.42f, 0.07f, 0.10f, 0.78f, 0.94f, 1.f, 0.72f);
    w_box(api, -cw * 0.5f - 0.08f, topY + 0.04f, 0.f, 0.10f, 0.07f, cl + 0.42f, 0.78f, 0.94f, 1.f, 0.72f);
    w_box(api,  cw * 0.5f + 0.08f, topY + 0.04f, 0.f, 0.10f, 0.07f, cl + 0.42f, 0.78f, 0.94f, 1.f, 0.72f);

    /* Grille et poteaux cardinaux */
    for (int gx = 0; gx <= PG_NIBBLES_W; gx += 5) {
        float x = ((float)gx - (float)PG_NIBBLES_W * 0.5f) * cellW;
        w_box(api, x, topY + 0.012f, 0.f, 0.018f, 0.012f, cl * 0.96f, 0.55f, 0.78f, 0.92f, 0.55f);
    }
    for (int gy = 0; gy <= PG_NIBBLES_H; gy += 4) {
        float z = ((float)gy - (float)PG_NIBBLES_H * 0.5f) * cellL;
        w_box(api, 0.f, topY + 0.012f, z, cw * 0.96f, 0.012f, 0.018f, 0.55f, 0.78f, 0.92f, 0.55f);
    }
    float stx, sty, stz;
    cell_pos(8, 3, 0.02f, cw, cl, topY, cellW, cellL, &stx, &sty, &stz);
    w_box(api, stx, sty, stz, cellW * 1.6f, 0.02f, cellL * 1.6f, 0.95f, 0.82f, 0.28f, 0.70f);

    const int posts[4][2] = {{1, 1}, {PG_NIBBLES_W - 2, 1}, {1, PG_NIBBLES_H - 2}, {PG_NIBBLES_W - 2, PG_NIBBLES_H - 2}};
    const float pcol[4][3] = {{0.20f, 0.85f, 1.00f}, {1.00f, 0.35f, 0.85f}, {1.00f, 0.82f, 0.18f}, {0.95f, 0.95f, 0.98f}};
    for (int i = 0; i < 4; i++) {
        float px, py, pz;
        cell_pos(posts[i][0], posts[i][1], cellS * 1.15f, cw, cl, topY, cellW, cellL, &px, &py, &pz);
        w_box(api, px, py, pz, cellS * 0.42f, cellS * 2.1f, cellS * 0.42f, pcol[i][0], pcol[i][1], pcol[i][2]);
        w_box(api, px, py + cellS * 1.15f, pz, cellS * 0.55f, cellS * 0.22f, cellS * 0.55f,
              pcol[i][0] * 1.4f, pcol[i][1] * 1.4f, pcol[i][2] * 1.4f, 0.85f, 0.7f);
    }

    for (int y = 0; y < PG_NIBBLES_H; y++) {
        for (int x = 0; x < PG_NIBBLES_W; x++) {
            if (!pg_nibbles_wall_at(g_nib.level, x, y)) continue;
            float px, py, pz;
            cell_pos(x, y, cellS * 0.42f, cw, cl, topY, cellW, cellL, &px, &py, &pz);
            w_box(api, px, py, pz, cellW * 0.94f, cellS * 0.85f, cellL * 0.94f, 0.82f, 0.18f, 0.24f);
        }
    }

    float pulse = 0.5f + 0.5f * sinf(g_nib.time_sec * 12.f);
    float voxel = cellS * 0.30f;
    int nLen = g_nib.len;
    if (nLen < 0) nLen = 0;
    if (nLen > PG_NIBBLES_MAX_LEN) nLen = PG_NIBBLES_MAX_LEN;
    for (int i = 0; i < nLen; i++) {
        float px, py, pz;
        cell_pos(g_nib.sx[i], g_nib.sy[i], cellS * 0.48f, cw, cl, topY, cellW, cellL, &px, &py, &pz);
        float t = (float)i / (float)(nLen > 1 ? nLen : 1);
        float sc = (i == 0) ? 1.08f : (1.0f - t * 0.32f);
        if (sc < 0.62f) sc = 0.62f;
        float cr = (i == 0) ? 0.42f : (0.28f + 0.10f * pulse);
        float cg = (i == 0) ? 0.78f : (0.62f * (1.f - 0.25f * t));
        float cb = (i == 0) ? 0.28f : (0.18f + 0.06f * t);
        for (int vx = -1; vx <= 1; vx++) {
            for (int vz = -1; vz <= 1; vz++) {
                if (i != 0 && (vx < 0 ? -vx : vx) + (vz < 0 ? -vz : vz) == 2) continue;
                float ox = (float)vx * voxel * 0.92f * sc;
                float oz = (float)vz * voxel * 0.92f * sc;
                float oy = (vx == 0 && vz == 0) ? voxel * 0.55f : 0.f;
                w_box(api, px + ox, py + oy, pz + oz, voxel * sc, voxel * 0.92f * sc, voxel * sc,
                      cr, cg, cb, 1.f, 0.f, 0, WIN_MAT_SNAKE);
            }
        }
        if (i == 0) {
            w_box(api, px - cellW * 0.22f, py + cellS * 0.42f, pz + cellL * 0.18f,
                  cellS * 0.22f, cellS * 0.20f, cellS * 0.22f, 1.9f, 0.12f + 0.2f * pulse, 0.12f, 1.f, 0.9f);
            w_box(api, px + cellW * 0.22f, py + cellS * 0.42f, pz + cellL * 0.18f,
                  cellS * 0.22f, cellS * 0.20f, cellS * 0.22f, 1.9f, 0.12f + 0.2f * pulse, 0.12f, 1.f, 0.9f);
        }
    }

    float bx, by, bz;
    cell_pos(g_nib.bat_x, g_nib.bat_y, cellS * 1.05f, cw, cl, topY, cellW, cellL, &bx, &by, &bz);
    float flap = sinf(g_nib.bat_wing_phase) * 0.72f;
    w_box(api, bx, by - cellS * 0.15f, bz, cellS * 2.4f, cellS * 0.18f, cellS * 2.4f, 1.6f, 1.15f, 0.35f, 0.55f, 0.6f);
    w_box(api, bx, by, bz, cellS * 0.78f, cellS * 0.62f, cellS * 0.98f, 0.42f, 0.28f, 0.16f);
    w_box(api, bx, by - cellS * 0.12f, bz, cellS * 0.52f, cellS * 0.28f, cellS * 0.62f, 0.86f, 0.72f, 0.48f);
    w_box(api, bx - cellS * 0.22f, by + cellS * 0.42f, bz + cellS * 0.18f, cellS * 0.16f, cellS * 0.36f, cellS * 0.12f, 0.42f, 0.28f, 0.16f);
    w_box(api, bx + cellS * 0.22f, by + cellS * 0.42f, bz + cellS * 0.18f, cellS * 0.16f, cellS * 0.36f, cellS * 0.12f, 0.42f, 0.28f, 0.16f);
    w_box_trs(api, bx - cellS * 0.95f, by + sinf(g_nib.bat_wing_phase) * cellS * 0.28f, bz,
              0.f, 0.f, flap, cellS * 1.45f, cellS * 0.10f, cellS * 0.78f, 0.62f, 0.38f, 0.22f);
    w_box_trs(api, bx + cellS * 0.95f, by + sinf(g_nib.bat_wing_phase) * cellS * 0.28f, bz,
              0.f, 0.f, -flap, cellS * 1.45f, cellS * 0.10f, cellS * 0.78f, 0.62f, 0.38f, 0.22f);
    w_box(api, bx - cellS * 0.16f, by + cellS * 0.16f, bz + cellS * 0.48f,
          cellS * 0.16f, cellS * 0.16f, cellS * 0.16f, 2.0f, 0.35f, 1.1f, 1.f, 0.9f);
    w_box(api, bx + cellS * 0.16f, by + cellS * 0.16f, bz + cellS * 0.48f,
          cellS * 0.16f, cellS * 0.16f, cellS * 0.16f, 2.0f, 0.35f, 1.1f, 1.f, 0.9f);
}

const PgNibbles *win_nibbles_state(void) {
    return &g_nib;
}
