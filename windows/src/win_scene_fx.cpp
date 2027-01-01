#include "win_render_internal.h"
#include "win_parity.h"
#include <cmath>

enum { FW_CAP = 220 };

struct FwPart {
    float x, y, z, vx, vy, vz;
    float life, maxl, r, g, b, s;
    int rocket;
};

static FwPart g_fw[FW_CAP];
static int g_fwN = 0;
static int g_fwOn = 0;
static int g_fwGrand = 0;
static int g_fwPhase = -1;
static float g_fwT = 0.f;
static float g_fwDur = 3.4f;
static float g_fwLast = -1.f;
static float g_fwNext = 0.f;
static uint32_t g_fwRng = 0xA341316Cu;
static float g_fwPal[3][3];

static float fw_rand(void) {
    g_fwRng ^= g_fwRng << 13;
    g_fwRng ^= g_fwRng >> 17;
    g_fwRng ^= g_fwRng << 5;
    return (float)(g_fwRng & 0xFFFFFFu) / 16777215.f;
}

static float fw_signed(void) { return fw_rand() * 2.f - 1.f; }

static void fw_add(float x, float y, float z, float vx, float vy, float vz,
                   float life, float r, float g, float b, float s, int rocket) {
    if (g_fwN >= FW_CAP) return;
    FwPart *p = &g_fw[g_fwN++];
    p->x = x; p->y = y; p->z = z;
    p->vx = vx; p->vy = vy; p->vz = vz;
    p->life = life; p->maxl = life;
    p->r = r; p->g = g; p->b = b; p->s = s;
    p->rocket = rocket;
}

static void fw_burst(float x, float y, float z, int n, float speed) {
    int iPal = (int)(fw_rand() * 2.99f);
    float cr = g_fwPal[iPal][0], cg = g_fwPal[iPal][1], cb = g_fwPal[iPal][2];
    for (int i = 0; i < n && g_fwN < FW_CAP; i++) {
        float zdir = fw_signed();
        float a = fw_rand() * 6.2831853f;
        float q = sqrtf(w_clamp(1.f - zdir * zdir, 0.f, 1.f));
        float sp = speed * (0.72f + fw_rand() * 0.45f);
        fw_add(x, y, z, cosf(a) * q * sp, zdir * sp, sinf(a) * q * sp,
               1.15f + fw_rand() * 0.7f, cr, cg, cb, 0.10f + fw_rand() * 0.05f, 0);
    }
    fw_add(x, y, z, 0.f, 0.f, 0.f, 0.28f, 1.f, 0.92f, 0.75f, 0.55f, 0);
}

static void fw_start(const PgView *view, const PgPalette *pal, int gfx) {
    g_fwOn = 1;
    g_fwT = 0.f;
    g_fwN = 0;
    g_fwNext = 0.08f;
    g_fwGrand = view->series_over || (view->winner == view->human_side && view->players == 1);
    g_fwDur = g_fwGrand ? 7.2f : 3.2f;
    g_fwRng = 0xC0FFEEu ^ (uint32_t)(view->score_l * 17 + view->score_r * 31 + 9);
    g_fwPal[0][0] = pal->paddle_l[0]; g_fwPal[0][1] = pal->paddle_l[1]; g_fwPal[0][2] = pal->paddle_l[2];
    g_fwPal[1][0] = pal->paddle_r[0]; g_fwPal[1][1] = pal->paddle_r[1]; g_fwPal[1][2] = pal->paddle_r[2];
    g_fwPal[2][0] = pal->accent[0];   g_fwPal[2][1] = pal->accent[1];   g_fwPal[2][2] = pal->accent[2];
    (void)gfx;
}

static void fw_tick_draw(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    int gfx = pg_opt_get(game, PG_OPT_GFX);
    int burstN = (gfx >= PG_GFX_HARD) ? 18 : ((gfx == PG_GFX_MEDIUM) ? 14 : 10);
    float tNow = (float)view->time_sec;
    float dt = (g_fwLast < 0.f) ? 0.016f : (tNow - g_fwLast);
    g_fwLast = tNow;
    if (dt < 0.f) dt = 0.f;
    if (dt > 0.05f) dt = 0.05f;

    if (view->phase == PG_PHASE_OVER) {
        if (!g_fwOn || g_fwPhase != PG_PHASE_OVER) fw_start(view, pal, gfx);
    } else {
        g_fwOn = 0;
        g_fwN = 0;
    }
    g_fwPhase = view->phase;
    if (!g_fwOn) return;

    g_fwT += dt;
    if (g_fwT < g_fwDur && g_fwT >= g_fwNext) {
        float x = fw_signed() * (g_fwGrand ? 9.5f : 6.5f);
        float z = -8.2f - fw_rand() * 3.4f;
        fw_add(x, 0.4f, z, fw_signed() * 0.6f, 9.2f + fw_rand() * 1.6f, fw_signed() * 0.4f,
               0.95f, 1.f, 0.82f, 0.45f, 0.13f, 1);
        g_fwNext += g_fwGrand ? (0.28f + fw_rand() * 0.18f) : (0.42f + fw_rand() * 0.16f);
    }

    int i = 0;
    while (i < g_fwN) {
        FwPart *p = &g_fw[i];
        p->life -= dt;
        if (p->life <= 0.f) {
            int wasRocket = p->rocket;
            float bx = p->x, by = p->y, bz = p->z;
            g_fw[i] = g_fw[g_fwN - 1];
            g_fwN--;
            if (wasRocket) fw_burst(bx, by, bz, burstN, g_fwGrand ? 7.4f : 5.6f);
            continue;
        }
        if (!p->rocket) {
            p->vy -= 4.2f * dt;
            p->vx *= (1.f - 1.1f * dt);
            p->vy *= (1.f - 0.7f * dt);
            p->vz *= (1.f - 1.1f * dt);
        } else {
            p->vy -= 1.6f * dt;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->z += p->vz * dt;
        float a = w_clamp(p->life / (p->maxl > 0.05f ? p->maxl : 0.05f), 0.f, 1.f);
        w_sphere(api, p->x, p->y, p->z, p->s * (0.45f + 0.55f * a),
                 p->r, p->g, p->b, a, 0.92f, 1);
        i++;
    }
}

static void geo_dir(int arena, float *dx, float *dy, float *dz) {
    float la = 0.f, lo = 0.f;
    pg_arena_geo(arena, &la, &lo);
    float a = la * 0.017453292f, o = lo * 0.017453292f;
    *dx = cosf(a) * cosf(o);
    *dy = sinf(a);
    *dz = -cosf(a) * sinf(o);
}

static void draw_planet_voyage(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float tNow = (float)view->time_sec;
    int focus = pg_arena_current(game);
    float u = 0.35f;
    if (view->phase == PG_PHASE_TRANSIT) {
        u = w_clamp((float)pg_transit_ms(game) / (float)PG_TRANSIT_DURATION_MS, 0.f, 1.f);
    }
    float rise = (view->phase == PG_PHASE_TRANSIT)
                     ? ((u < 0.42f) ? (u / 0.42f) : (1.f - (u - 0.42f) / 0.58f))
                     : 0.22f;
    if (rise < 0.f) rise = 0.f;
    float gx = 0.f;
    float gy = 5.2f + 10.5f * rise;
    float gz = -12.5f - 6.f * rise;
    float diam = 3.1f + 2.4f * rise;
    float spin = tNow * 0.18f;

    /* Globe texturé (NASA 2048) + atmosphère + marqueurs des 27 salles. */
    w_sphere_trs(api, gx, gy, gz, 0.18f, spin, 0.f, diam, diam, diam,
                 0.22f, 0.42f, 0.78f, 1.f, 0.08f, 0, WIN_MAT_PLANET);
    w_sphere_trs(api, gx, gy, gz, 0.f, 0.f, 0.f, diam * 1.06f, diam * 1.06f, diam * 1.06f,
                 0.35f, 0.58f, 0.95f, 0.16f + 0.10f * rise, 0.35f, 1, WIN_MAT_FLAT);

    int nArena = pg_arena_count();
    if (nArena > PG_ARENA_COUNT) nArena = PG_ARENA_COUNT;
    float rad = diam * 0.52f;
    for (int i = 0; i < nArena; i++) {
        float dx, dy, dz;
        geo_dir(i, &dx, &dy, &dz);
        float cs = cosf(spin), sn = sinf(spin);
        float rx = dx * cs + dz * sn;
        float rz = -dx * sn + dz * cs;
        float pulse = (i == focus) ? (0.11f + 0.04f * (0.5f + 0.5f * sinf(tNow * 6.2f))) : 0.055f;
        float mr = (i == focus) ? pal->accent[0] : 0.92f;
        float mg = (i == focus) ? pal->accent[1] : 0.90f;
        float mb = (i == focus) ? pal->accent[2] : 0.55f;
        w_sphere(api, gx + rx * rad, gy + dy * rad, gz + rz * rad, pulse, mr, mg, mb, 1.f, 0.85f, 0);
    }
}

void win_draw_fx_and_cinema(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal) {
    float tNow = (float)view->time_sec;

    /* 1. Intro 3D : logo Krackhead Productions en volume & balle scénarisée */
    if (view->phase == PG_PHASE_INTRO) {
        float sp[3] = {};
        if (pg_intro_script_ball(view->intro_line, 0.5f, sp)) {
            w_sphere(api, sp[0], sp[1], sp[2], 0.22f, 0.96f, 0.96f, 0.96f, 1.f, 0.f, 0);
        }
        win_draw_krackhead_logo(api, view, pal);
        win_draw_ozzy_cameo(api, game, view);
    }

    /* 2. Voyage planétaire (PlanetTravel) pendant le choix de salle et la transition */
    if (view->phase == PG_PHASE_TRANSIT || view->phase == PG_PHASE_ARENA) {
        draw_planet_voyage(api, game, view, pal);
    }

    /* 3. Mise au jeu avec Ozzy (pipe + boucane) + ventilateur 3D qui descend et souffle la balle */
    if (view->phase == PG_PHASE_PLAY && view->serve_ms > 0) {
        float uServe = 1.f - (float)view->serve_ms / (float)(PG_SERVE_HOLD_MS > 0 ? PG_SERVE_HOLD_MS : 1);
        PgOzzy ozst;
        float ox = view->court_wid * 0.5f + 2.0f, oy = 1.2f, oz = 0.f;
        float fx = -1.f, fz = 0.f;
        int haveOz = pg_ozzy_state(game, &ozst);
        float raise = 0.f;
        if (haveOz) {
            ox = ozst.pos[0]; oy = ozst.pos[1]; oz = ozst.pos[2];
            fx = ozst.face[0]; fz = ozst.face[1];
            raise = ozst.raise;
        }
        w_box(api, ox, oy + 0.72f, oz, 0.64f, 0.92f, 0.36f, 0.08f, 0.08f, 0.10f);
        w_sphere(api, ox, oy + 1.42f, oz, 0.20f, 0.82f, 0.66f, 0.54f);
        /* Bras : même hauteur que Linux, oz.raise déjà normalisé par le cœur. */
        {
            float hx = ox + fx * 0.45f + fz * 0.30f;
            float hy = oy + 1.05f + 0.62f * raise;
            float hz = oz + fz * 0.45f - fx * 0.30f;
            w_sphere(api, hx, hy, hz, 0.07f, 0.22f, 0.17f, 0.15f);
        }
        w_box(api, ox + fx * 0.25f, oy + 1.31f, oz + fz * 0.25f, 0.18f, 0.03f, 0.03f, 0.10f, 0.07f, 0.05f);
        w_box(api, ox + fx * 0.35f, oy + 1.34f, oz + fz * 0.35f, 0.07f, 0.09f, 0.07f, 0.28f, 0.13f, 0.06f);
        w_box(api, ox + fx * 0.35f, oy + 1.39f, oz + fz * 0.35f, 0.045f, 0.02f, 0.045f, 0.95f, 0.35f, 0.05f, 1.f, 0.8f);
        /* Sifflet : tossing ou fin de manche, même seuil que Linux. */
        if (haveOz && pg_ozzy_whistle_on(&ozst, view->phase))
            w_box(api, ox + fx * 0.42f, oy + 1.28f, oz + fz * 0.42f, 0.10f, 0.04f, 0.04f, 0.85f, 0.85f, 0.90f, 1.f, 0.55f);
        for (int k = 0; k < 6; k++) {
            float ph = fmodf(tNow * 0.85f + (float)k * 0.167f, 1.f);
            w_sphere(api, ox + fx * (0.35f + ph * 0.22f), oy + 1.42f + ph * 0.85f, oz + fz * (0.35f + ph * 0.22f),
                     0.07f + ph * 0.15f, 0.78f, 0.80f, 0.84f, (1.f - ph) * 0.38f, 0.1f, 1);
        }
        /* La balle visible est posée par le renderer sur oz.toss. */
        if (!(haveOz && ozst.tossing)) {
            float flight = w_clamp((uServe - 0.12f) / 0.40f, 0.f, 1.f);
            if (flight < 1.f) {
                float hx = ox + fx * 0.45f, hy = oy + 1.35f, hz = oz + fz * 0.45f;
                float bx = hx + (0.f - hx) * flight;
                float by = hy + (view->ball[1] - hy) * flight + sinf(flight * 3.14159f) * 1.35f;
                float bz = hz + (0.f - hz) * flight;
                w_sphere(api, bx, by, bz, 0.16f, 0.85f, 0.75f, 0.58f);
            }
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
    fw_tick_draw(api, game, view, pal);

    /* 5. Ozzy hors intro (cameo / 5 clics Nibbles) + paliers Hard as Fuck */
    if (view->phase != PG_PHASE_INTRO) win_draw_ozzy_cameo(api, game, view);
    win_draw_hard_fx(api, game, view, pal);
}
