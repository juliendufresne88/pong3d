/* Nibbles 3D Windows : même contrat que macos/Sources/Pong3D/Nibbles3D.swift,
 * plus lancement menu / CLI, pause, manette, record local et retours visuels.
 * Déclenché par 5 clics sur Ozzy. Plateau sur le plexiglas supérieur. */
#include "win_parity.h"
#include "pg_nibbles.h"
#include "pg_sfx.h"
#include "pg_succes.h"
#include "platform.h"
#include "pg_nibbles_guides.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#define WIN_NIB_CORE_SFX 1

enum {
    WIN_NIB_PAUSE_RESUME = 0,
    WIN_NIB_PAUSE_RESTART = 1,
    WIN_NIB_PAUSE_QUIT = 2,
    WIN_NIB_PAUSE_COUNT = 3
};

namespace {

PgNibbles g_nib;
int g_ready = 0;
int g_persist = 1;
int g_paused = 0;
int g_prev_hx = 0, g_prev_hy = 0;
int g_have_head = 0;
int g_pause_sel = 0;
int g_record = 0;
int g_menu_hot = 0;
float g_ozzy[3] = {};
int g_ozzy_vis = 0;
int g_ozzy_close = 0;
int g_clicks = 0;
DWORD g_last_click = 0;
PgGame *g_game = nullptr;
wchar_t g_record_path[MAX_PATH] = {};
wchar_t g_opt_path[MAX_PATH] = {};
int g_opt_open = 0;
int g_opt_sel = 0;
int g_opt_speed = 1; /* 0 lente, 1 normale, 2 rapide */
int g_opt_music = 7;
int g_opt_sfx = 8;

int g_prev_phase = PG_NIB_OFF;
int g_prev_bats = 0;
int g_prev_score = 0;
float g_flash = 0.f;
int g_flash_kind = 0;
int g_death_cause = 0;
char g_banner[80] = {};
float g_banner_t = 0.f;
float g_banner_dur = 0.f;

unsigned g_pad_prev = 0;
int g_stick_dir = -1;
DWORD g_stick_cool = 0;

void ensure(void) {
    if (g_ready) return;
    pg_nibbles_init(&g_nib, 0x02271948u);
    g_ready = 1;
}

void record_path(void) {
    wchar_t app[MAX_PATH];
    DWORD n;
    g_record_path[0] = 0;
    g_opt_path[0] = 0;
    if (!g_persist) return;
    n = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    wchar_t dir[MAX_PATH];
    if (swprintf(dir, MAX_PATH, L"%s\\Pong3D", app) < 0) return;
    CreateDirectoryW(dir, nullptr);
    swprintf(g_record_path, MAX_PATH, L"%s\\nibbles-record.txt", dir);
    swprintf(g_opt_path, MAX_PATH, L"%s\\nibbles-options.txt", dir);
}

void load_record(void) {
    HANDLE f;
    char buf[256];
    DWORD n = 0;
    int rec = 0;
    g_record = 0;
    record_path();
    if (!g_record_path[0]) return;
    f = CreateFileW(g_record_path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    if (ReadFile(f, buf, sizeof(buf) - 1, &n, nullptr)) {
        buf[n] = 0;
        if (std::sscanf(buf, "record=%d", &rec) == 1 && rec > 0) g_record = rec;
        else if (std::sscanf(buf, "%d", &rec) == 1 && rec > 0) g_record = rec;
    }
    CloseHandle(f);
}

void clamp_opt(void) {
    if (g_opt_speed < 0) g_opt_speed = 0;
    if (g_opt_speed > 2) g_opt_speed = 2;
    if (g_opt_music < 0) g_opt_music = 0;
    if (g_opt_music > 10) g_opt_music = 10;
    if (g_opt_sfx < 0) g_opt_sfx = 0;
    if (g_opt_sfx > 10) g_opt_sfx = 10;
}

void apply_volumes(void) {
    if (!g_game) return;
    (void)pg_opt_set(g_game, PG_OPT_MUSIC_VOL, g_opt_music);
    (void)pg_opt_set(g_game, PG_OPT_SFX_VOL, g_opt_sfx);
}

void apply_speed(void) {
    float base, p;
    if (g_nib.phase == PG_NIB_OFF) return;
    /* Aligné sur le cœur : 0,270 s/case au niveau 1, options lente/normale/rapide doublées. */
    if (g_opt_speed <= 0) base = 0.340f;
    else if (g_opt_speed >= 2) base = 0.210f;
    else base = 0.270f;
    p = base - 0.024f * (float)(g_nib.level - 1);
    if (p < 0.120f) p = 0.120f;
    g_nib.step_period = p;
}

void load_options(void) {
    HANDLE f;
    char buf[256];
    DWORD n = 0;
    int speed = 1, music = 7, sfx = 8;
    g_opt_speed = 1;
    g_opt_music = 7;
    g_opt_sfx = 8;
    record_path();
    if (g_game) {
        g_opt_music = pg_opt_get(g_game, PG_OPT_MUSIC_VOL);
        g_opt_sfx = pg_opt_get(g_game, PG_OPT_SFX_VOL);
    }
    if (!g_opt_path[0]) return;
    f = CreateFileW(g_opt_path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        clamp_opt();
        return;
    }
    if (ReadFile(f, buf, sizeof(buf) - 1, &n, nullptr)) {
        buf[n] = 0;
        if (std::sscanf(buf, "speed=%d music=%d sfx=%d", &speed, &music, &sfx) >= 1) {
            g_opt_speed = speed;
            g_opt_music = music;
            g_opt_sfx = sfx;
        }
    }
    CloseHandle(f);
    clamp_opt();
}

void save_options(void) {
    HANDLE f;
    char buf[96];
    DWORD wrote = 0;
    int n;
    if (!g_persist) return;
    if (!g_opt_path[0]) record_path();
    if (!g_opt_path[0]) return;
    clamp_opt();
    n = std::snprintf(buf, sizeof(buf), "speed=%d music=%d sfx=%d\n",
                      g_opt_speed, g_opt_music, g_opt_sfx);
    if (n < 0) return;
    f = CreateFileW(g_opt_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, buf, (DWORD)n, &wrote, nullptr);
    CloseHandle(f);
}

void save_record(void) {
    HANDLE f;
    char buf[64];
    DWORD wrote = 0;
    int n;
    if (!g_persist) return;
    if (!g_record_path[0]) record_path();
    if (!g_record_path[0]) return;
    n = std::snprintf(buf, sizeof(buf), "record=%d\n", g_record);
    if (n < 0) return;
    f = CreateFileW(g_record_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, buf, (DWORD)n, &wrote, nullptr);
    CloseHandle(f);
}

void note_score(void) {
    if (g_nib.score > g_record) {
        g_record = g_nib.score;
        save_record();
        pg_sfx_record();
    }
}

void flash(int kind, float dur) {
    g_flash_kind = kind;
    g_flash = dur;
}

void banner(const char *s, float dur) {
    std::snprintf(g_banner, sizeof(g_banner), "%s", s ? s : "");
    g_banner_dur = dur;
    g_banner_t = dur;
}

int infer_death(void) {
    int nx = (int)g_nib.sx[0];
    int ny = (int)g_nib.sy[0];
    int i, tail;
    if (g_nib.dir == PG_NIB_DIR_RIGHT) nx++;
    else if (g_nib.dir == PG_NIB_DIR_LEFT) nx--;
    else if (g_nib.dir == PG_NIB_DIR_DOWN) ny++;
    else if (g_nib.dir == PG_NIB_DIR_UP) ny--;
    if (nx < 0 || ny < 0 || nx >= PG_NIBBLES_W || ny >= PG_NIBBLES_H)
        return 1;
    if (nx == 0 || ny == 0 || nx == PG_NIBBLES_W - 1 || ny == PG_NIBBLES_H - 1)
        return 1;
    if (pg_nibbles_wall_at(g_nib.level, nx, ny))
        return 3;
    tail = g_nib.grow > 0 ? g_nib.len : g_nib.len - 1;
    for (i = 0; i < tail; i++) {
        if ((int)g_nib.sx[i] == nx && (int)g_nib.sy[i] == ny)
            return 2;
    }
    return 1;
}

void play(int kind) {
    win_nibbles_sfx(kind);
}

void start_game(void) {
    DWORD t = GetTickCount();
    uint32_t seed = (uint32_t)t ^ 0x02270227u;
    if (seed == 0) seed = 1;
    ensure();
    pg_nibbles_start(&g_nib, seed);
    g_paused = 0;
    g_pause_sel = 0;
    g_prev_phase = g_nib.phase;
    g_prev_bats = g_nib.bats_eaten;
    g_prev_score = g_nib.score;
    g_pad_prev = 0;
    g_stick_dir = -1;
    play(PG_AUD_NIB_INTRO);
    flash(3, 0.35f);
    banner(pg_nibbles_titre(), 1.4f);
    g_death_cause = 0;
    apply_speed();
}

int project_ozzy(int px, int py, int vw, int vh, const float vp[16], int close_up) {
    if (vw < 2 || vh < 2) return 0;
    if (close_up) {
        float cx = (float)vw * 0.5f, cy = (float)vh * 0.5f;
        float dx = (float)px - cx, dy = (float)py - cy;
        float lim = ((vw < vh) ? (float)vw : (float)vh) * 0.55f;
        return (dx * dx + dy * dy) < lim * lim;
    }
    float x = g_ozzy[0], y = g_ozzy[1] + 1.0f, z = g_ozzy[2];
    float cx = vp[0] * x + vp[4] * y + vp[8] * z + vp[12];
    float cy = vp[1] * x + vp[5] * y + vp[9] * z + vp[13];
    float cw = vp[3] * x + vp[7] * y + vp[11] * z + vp[15];
    if (cw <= 0.01f) return 0;
    float ndcX = cx / cw, ndcY = cy / cw;
    float sx = (ndcX * 0.5f + 0.5f) * (float)vw;
    float syTop = (0.5f - ndcY * 0.5f) * (float)vh;
    float syBot = (0.5f + ndcY * 0.5f) * (float)vh;
    float radius = ((vw < vh) ? (float)vw : (float)vh) * 0.28f;
    if (radius < 240.f) radius = 240.f;
    float dTop = hypotf((float)px - sx, (float)py - syTop);
    float dBot = hypotf((float)px - sx, (float)py - syBot);
    return dTop <= radius || dBot <= radius;
}

void apply_dir_vk(int vk) {
    if (vk == VK_UP || vk == 'W') pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_UP);
    else if (vk == VK_DOWN || vk == 'S') pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_DOWN);
    else if (vk == VK_LEFT || vk == 'A') pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_LEFT);
    else if (vk == VK_RIGHT || vk == 'D') pg_nibbles_set_dir(&g_nib, PG_NIB_DIR_RIGHT);
}

void toggle_pause(void) {
    if (g_nib.phase == PG_NIB_OFF) return;
    if (g_nib.phase == PG_NIB_GAME_OVER) return;
    g_paused = !g_paused;
    if (g_paused) {
        g_pause_sel = WIN_NIB_PAUSE_RESUME;
        pg_sfx_pause();
    }
}

void observe_events(void) {
    if (g_nib.bats_eaten > g_prev_bats || g_nib.score > g_prev_score) {
        play(PG_AUD_NIB_EAT);
        flash(1, 0.28f);
    }
    if (g_nib.phase == PG_NIB_PLAY && g_have_head &&
        ((int)g_nib.sx[0] != g_prev_hx || (int)g_nib.sy[0] != g_prev_hy))
        pg_sfx_snake_step();
    g_prev_hx = (int)g_nib.sx[0];
    g_prev_hy = (int)g_nib.sy[0];
    g_have_head = g_nib.phase != PG_NIB_OFF;
    if (g_nib.phase != g_prev_phase) {
        if (g_nib.phase == PG_NIB_DEAD || g_nib.phase == PG_NIB_GAME_OVER) {
            g_death_cause = infer_death();
            play(PG_AUD_NIB_DIE);
            if (g_nib.phase == PG_NIB_GAME_OVER) pg_sfx_play("commun/game_over", 0.85f);
            flash(2, 0.55f);
            note_score();
        } else if (g_nib.phase == PG_NIB_LEVEL_CLEAR) {
            play(PG_AUD_NIB_LEVEL);
            flash(3, 0.90f);
            note_score();
        } else if (g_nib.phase == PG_NIB_PLAY &&
                   (g_prev_phase == PG_NIB_INTRO || g_prev_phase == PG_NIB_LEVEL_CLEAR ||
                    g_prev_phase == PG_NIB_DEAD || g_prev_phase == PG_NIB_GAME_OVER)) {
            char msg[80];
            std::snprintf(msg, sizeof(msg), "Niveau %d", g_nib.level);
            banner(msg, 1.15f);
        }
    }
    g_prev_phase = g_nib.phase;
    g_prev_bats = g_nib.bats_eaten;
    g_prev_score = g_nib.score;
}

}  // namespace

extern "C" void win_nibbles_sfx(int kind) {
    if (!g_game) return;
#ifdef WIN_NIB_CORE_SFX
    pg_audio_nibbles(g_game, kind);
#else
    pg_win_audio_nibbles(kind);
#endif
}

extern "C" void win_nibbles_boot(int persist) {
    g_persist = persist ? 1 : 0;
    ensure();
    load_record();
    load_options();
}

extern "C" void win_nibbles_bind_game(PgGame *game) {
    g_game = game;
    load_options();
    apply_volumes();
}

extern "C" void win_nibbles_begin_frame(void) {
    ensure();
    g_ozzy_vis = 0;
    g_ozzy_close = 0;
}

extern "C" void win_nibbles_register_ozzy(float x, float y, float z, int close_up) {
    ensure();
    g_ozzy[0] = x;
    g_ozzy[1] = y;
    g_ozzy[2] = z;
    g_ozzy_vis = 1;
    if (close_up) g_ozzy_close = 1;
}

extern "C" int win_nibbles_active(void) {
    ensure();
    return g_nib.phase != PG_NIB_OFF;
}

extern "C" int win_nibbles_paused(void) {
    return win_nibbles_active() && g_paused;
}

extern "C" const PgNibbles *win_nibbles_state(void) {
    ensure();
    return &g_nib;
}

extern "C" void win_nibbles_start(void) { start_game(); }

extern "C" void win_nibbles_stop(void) {
    ensure();
    note_score();
    pg_nibbles_stop(&g_nib);
    g_paused = 0;
    g_flash = 0.f;
}

extern "C" void win_nibbles_tick(float dt) {
    ensure();
    if (g_nib.phase == PG_NIB_OFF) return;
    if (g_flash > 0.f) {
        g_flash -= dt;
        if (g_flash < 0.f) g_flash = 0.f;
    }
    if (g_banner_t > 0.f) {
        g_banner_t -= dt;
        if (g_banner_t < 0.f) g_banner_t = 0.f;
    }
    if (g_paused) return;
    pg_nibbles_tick(&g_nib, dt);
    apply_speed();
    observe_events();
    if (g_nib.phase == PG_NIB_GAME_OVER) note_score();
}

extern "C" int win_nibbles_mouse(int px, int py, int vw, int vh, const float view_proj[16]) {
    ensure();
    if (g_nib.phase != PG_NIB_OFF) return 1;
    if (!g_ozzy_vis || !view_proj) return 0;
    DWORD now = GetTickCount();
    int hit = project_ozzy(px, py, vw, vh, view_proj, g_ozzy_close);
    if (!hit) {
        if (now - g_last_click > 2500) g_clicks = 0;
        return 0;
    }
    if (now - g_last_click > 2500) g_clicks = 0;
    g_clicks += 1;
    g_last_click = now;
    if (g_clicks >= 5) {
        g_clicks = 0;
        pg_succes_note_ozzy();
        start_game();
    }
    return 1;
}

extern "C" int win_nibbles_key(int vk, int edge) {
    ensure();
    if (g_nib.phase == PG_NIB_OFF) return 0;
    if (!edge) return 1;

    if (g_paused) {
        if (vk == VK_ESCAPE || vk == 'P' || vk == VK_RETURN || vk == VK_SPACE) {
            if (vk == VK_RETURN || vk == VK_SPACE) win_nibbles_pause_activate();
            else g_paused = 0;
            return 1;
        }
        if (vk == VK_UP || vk == 'W') {
            g_pause_sel = (g_pause_sel + WIN_NIB_PAUSE_COUNT - 1) % WIN_NIB_PAUSE_COUNT;
            return 1;
        }
        if (vk == VK_DOWN || vk == 'S') {
            g_pause_sel = (g_pause_sel + 1) % WIN_NIB_PAUSE_COUNT;
            return 1;
        }
        if (vk == 'Q') {
            win_nibbles_stop();
            return 1;
        }
        return 1;
    }

    if (vk == VK_ESCAPE || vk == 'P') {
        if (g_nib.phase == PG_NIB_GAME_OVER) win_nibbles_stop();
        else toggle_pause();
        return 1;
    }
    if (g_nib.phase == PG_NIB_PLAY || g_nib.phase == PG_NIB_INTRO) apply_dir_vk(vk);
    if (vk == VK_SPACE || vk == VK_RETURN) {
        pg_nibbles_action(&g_nib);
        return 1;
    }
    return 1;
}

extern "C" int win_nibbles_pad(float sx, float sy, unsigned buttons) {
    unsigned edge;
    int dir = -1;
    DWORD now;
    ensure();
    if (g_nib.phase == PG_NIB_OFF) {
        g_pad_prev = buttons;
        return 0;
    }
    edge = buttons & ~g_pad_prev;
    g_pad_prev = buttons;
    now = GetTickCount();

    if (g_paused) {
        if (edge & (PG_PAD_MENU | PG_PAD_B)) g_paused = 0;
        else if (edge & PG_PAD_A) win_nibbles_pause_activate();
        else if (edge & PG_PAD_UP)
            g_pause_sel = (g_pause_sel + WIN_NIB_PAUSE_COUNT - 1) % WIN_NIB_PAUSE_COUNT;
        else if (edge & PG_PAD_DOWN)
            g_pause_sel = (g_pause_sel + 1) % WIN_NIB_PAUSE_COUNT;
        return 1;
    }

    if (edge & PG_PAD_MENU) {
        if (g_nib.phase == PG_NIB_GAME_OVER) win_nibbles_stop();
        else toggle_pause();
        return 1;
    }
    if (edge & PG_PAD_B) {
        if (g_nib.phase == PG_NIB_GAME_OVER) win_nibbles_stop();
        else toggle_pause();
        return 1;
    }
    if (edge & PG_PAD_A) pg_nibbles_action(&g_nib);

    if (buttons & PG_PAD_UP) dir = PG_NIB_DIR_UP;
    else if (buttons & PG_PAD_DOWN) dir = PG_NIB_DIR_DOWN;
    else if (buttons & PG_PAD_LEFT) dir = PG_NIB_DIR_LEFT;
    else if (buttons & PG_PAD_RIGHT) dir = PG_NIB_DIR_RIGHT;
    else {
        float ax = sx < 0.f ? -sx : sx;
        float ay = sy < 0.f ? -sy : sy;
        const float dz = 0.38f;
        if (ax > dz || ay > dz) {
            if (ax >= ay) dir = (sx < 0.f) ? PG_NIB_DIR_LEFT : PG_NIB_DIR_RIGHT;
            else dir = (sy > 0.f) ? PG_NIB_DIR_UP : PG_NIB_DIR_DOWN;
        }
    }
    if (dir >= 0 && (g_nib.phase == PG_NIB_PLAY || g_nib.phase == PG_NIB_INTRO)) {
        if (dir != g_stick_dir || now - g_stick_cool > 90) {
            pg_nibbles_set_dir(&g_nib, dir);
            g_stick_dir = dir;
            g_stick_cool = now;
        }
    } else if (dir < 0) {
        g_stick_dir = -1;
    }
    return 1;
}

extern "C" void win_nibbles_camera(float court_wid, float court_len, float court_ht,
                                  float eye[3], float tgt[3], float *fov) {
    ensure();
    float topY = court_ht > 2.8f ? court_ht : 2.8f;
    float cw = court_wid > 8.f ? court_wid : 8.f;
    float cl = court_len > 14.f ? court_len : 14.f;
    if (fov) *fov = 48.f;
    if (g_nib.phase == PG_NIB_INTRO) {
        float u = g_nib.intro_u;
        float start[3] = {0.f, topY + 0.55f, cl * 0.22f};
        float endT[3] = {0.f, topY + 0.06f, 0.f};
        if (u < 0.45f) {
            float k = u / 0.45f;
            float shake = sinf(g_nib.time_sec * 48.f) * 0.03f * k;
            if (eye) {
                eye[0] = start[0] + shake;
                eye[1] = start[1] + 0.35f - 0.1f * k;
                eye[2] = start[2] + 1.45f - 0.25f * k;
            }
            if (tgt) {
                tgt[0] = start[0];
                tgt[1] = start[1] + 0.25f;
                tgt[2] = start[2];
            }
            return;
        }
        float k = (u - 0.45f) / 0.55f;
        if (k > 1.f) k = 1.f;
        float s = k * k * (3.f - 2.f * k);
        float eyeA[3] = {start[0], start[1] + 0.25f, start[2] + 1.2f};
        float eyeB[3] = {0.f, topY + ((cw > cl) ? cw : cl) * 0.88f, cl * 0.46f};
        if (eye) {
            eye[0] = eyeA[0] + (eyeB[0] - eyeA[0]) * s;
            eye[1] = eyeA[1] + (eyeB[1] - eyeA[1]) * s;
            eye[2] = eyeA[2] + (eyeB[2] - eyeA[2]) * s;
        }
        if (tgt) {
            tgt[0] = start[0] + (endT[0] - start[0]) * s;
            tgt[1] = start[1] + (endT[1] - start[1]) * s;
            tgt[2] = start[2] + (endT[2] - start[2]) * s;
        }
        return;
    }
    if (eye) {
        eye[0] = 0.f;
        eye[1] = topY + ((cw > cl) ? cw : cl) * 0.88f;
        eye[2] = cl * 0.46f;
    }
    if (tgt) {
        tgt[0] = 0.f;
        tgt[1] = topY + 0.06f;
        tgt[2] = 0.f;
    }
}

extern "C" int win_nibbles_record(void) { return g_record; }
extern "C" int win_nibbles_pause_sel(void) { return g_pause_sel; }
extern "C" void win_nibbles_pause_set_sel(int sel) {
    if (sel < 0) sel = 0;
    if (sel >= WIN_NIB_PAUSE_COUNT) sel = WIN_NIB_PAUSE_COUNT - 1;
    g_pause_sel = sel;
}
extern "C" void win_nibbles_pause_activate(void) {
    if (!g_paused) return;
    if (g_pause_sel == WIN_NIB_PAUSE_RESUME) g_paused = 0;
    else if (g_pause_sel == WIN_NIB_PAUSE_RESTART) start_game();
    else win_nibbles_stop();
}
extern "C" int win_nibbles_menu_hot(void) { return g_menu_hot; }
extern "C" void win_nibbles_set_menu_hot(int on) { g_menu_hot = on ? 1 : 0; }
extern "C" float win_nibbles_flash(void) { return g_flash; }
extern "C" int win_nibbles_flash_kind(void) { return g_flash_kind; }
extern "C" float win_nibbles_hit_flash(void) {
    if (g_flash_kind != 2 || g_flash <= 0.f) return 0.f;
    return g_flash / 0.55f;
}
extern "C" float win_nibbles_clear_flash(void) {
    if (g_flash_kind != 3 || g_flash <= 0.f) return 0.f;
    return g_flash / 0.90f;
}
extern "C" int win_nibbles_death_cause(void) { return g_death_cause; }
extern "C" const char *win_nibbles_banner(void) { return g_banner; }
extern "C" float win_nibbles_banner_a(void) {
    float a;
    if (g_banner_dur <= 0.01f || g_banner_t <= 0.f) return 0.f;
    a = g_banner_t / g_banner_dur;
    if (a > 1.f) a = 1.f;
    if (g_banner_t < 0.25f) a *= g_banner_t / 0.25f;
    return a;
}
extern "C" void win_nibbles_save_record(void) { note_score(); save_record(); }
extern "C" int win_nibbles_options_open(void) { return g_opt_open; }
extern "C" void win_nibbles_options_set_open(int on) {
    g_opt_open = on ? 1 : 0;
    if (g_opt_open) g_opt_sel = 0;
}
extern "C" int win_nibbles_options_sel(void) { return g_opt_sel; }
extern "C" void win_nibbles_options_set_sel(int sel) {
    if (sel < 0) sel = 0;
    if (sel > 3) sel = 3;
    g_opt_sel = sel;
}
extern "C" void win_nibbles_options_move(int delta) {
    g_opt_sel += delta;
    if (g_opt_sel < 0) g_opt_sel = 3;
    if (g_opt_sel > 3) g_opt_sel = 0;
}
extern "C" void win_nibbles_options_adjust(int dir) {
    if (dir == 0) return;
    if (g_opt_sel == 0) g_opt_speed += (dir > 0) ? 1 : -1;
    else if (g_opt_sel == 1) g_opt_music += (dir > 0) ? 1 : -1;
    else if (g_opt_sel == 2) g_opt_sfx += (dir > 0) ? 1 : -1;
    clamp_opt();
    apply_volumes();
    apply_speed();
    save_options();
}
extern "C" void win_nibbles_options_activate(void) {
    if (g_opt_sel >= 3) {
        save_options();
        g_opt_open = 0;
    } else {
        win_nibbles_options_adjust(1);
    }
}
extern "C" int win_nibbles_opt_speed(void) { return g_opt_speed; }
extern "C" int win_nibbles_opt_music(void) { return g_opt_music; }
extern "C" int win_nibbles_opt_sfx(void) { return g_opt_sfx; }
extern "C" void win_nibbles_options_save(void) { save_options(); }

extern "C" void win_draw_nibbles(const WinSceneApi *api, const PgView *view) {
    ensure();
    if (!api || !view || g_nib.phase == PG_NIB_OFF) return;
    float cw = view->court_wid > 8.f ? view->court_wid : 8.f;
    float cl = view->court_len > 14.f ? view->court_len : 14.f;
    float topY = (view->court_ht > 2.8f ? view->court_ht : 2.8f) + 0.05f;
    float cellW = cw / (float)PG_NIBBLES_W;
    float cellL = cl / (float)PG_NIBBLES_H;
    float cellS = cellW < cellL ? cellW : cellL;

    auto cell = [&](int gx, int gy, float yOff, float *ox, float *oy, float *oz) {
        *ox = ((float)gx + 0.5f - (float)PG_NIBBLES_W * 0.5f) * cellW;
        *oy = topY + yOff;
        *oz = ((float)gy + 0.5f - (float)PG_NIBBLES_H * 0.5f) * cellL;
    };

    if (g_nib.phase == PG_NIB_INTRO) {
        float u = g_nib.intro_u;
        float bx = 0.f, by = topY + 0.15f, bz = cl * 0.22f;
        w_box(api, bx, by, bz, 0.55f, 0.65f, 0.34f, 0.08f, 0.08f, 0.10f);
        float launchK = (u - 0.40f) / 0.35f;
        if (launchK < 0.f) launchK = 0.f;
        if (launchK > 1.f) launchK = 1.f;
        float fleshK = (u - 0.62f) / 0.35f;
        if (fleshK < 0.f) fleshK = 0.f;
        if (fleshK > 1.f) fleshK = 1.f;
        float arcY = sinf(launchK * 3.14159265f) * 2.4f;
        float hx, hy, hz;
        cell((int)g_nib.sx[0], (int)g_nib.sy[0], cellS * 0.55f, &hx, &hy, &hz);
        float startH[3] = {bx, by + 0.52f, bz};
        float head[3] = {
            startH[0] + (hx - startH[0]) * launchK,
            startH[1] + (hy - startH[1]) * launchK + arcY,
            startH[2] + (hz - startH[2]) * launchK};
        for (int i = 1; i <= 7; i++) {
            float frac = (float)i / 7.f;
            float trailK = launchK - frac * 0.22f;
            if (trailK < 0.f) trailK = 0.f;
            float segArc = sinf(trailK * 3.14159265f) * 2.1f;
            float px = startH[0] + (hx - startH[0]) * trailK + sinf(g_nib.time_sec * 18.f + frac * 6.f) * 0.06f * launchK;
            float py = startH[1] + (hy - startH[1]) * trailK + segArc - frac * 0.32f * (1.f - launchK);
            float pz = startH[2] + (hz - startH[2]) * trailK + frac * 0.18f * (1.f - launchK);
            float cr = 0.92f * (1.f - fleshK) + 0.10f * fleshK;
            float cg = 0.88f * (1.f - fleshK) + 0.42f * fleshK;
            float cb = 0.78f * (1.f - fleshK) + 0.18f * fleshK;
            float sc = cellS * (0.55f + 0.38f * fleshK) * (1.f - frac * 0.25f);
            w_box(api, px, py, pz, sc, sc * 0.85f, sc, cr, cg, cb);
            if (fleshK < 0.75f)
                w_box(api, px, py + sc * 0.45f, pz, sc * 0.35f, sc * 0.35f, sc * 0.35f, 0.96f, 0.94f, 0.86f);
        }
        float morphK = u / 0.45f;
        if (morphK > 1.f) morphK = 1.f;
        float hScale = 0.34f * (1.f - launchK * 0.35f);
        float hr = 0.85f * (1.f - morphK) + 0.12f * morphK;
        float hg = 0.72f * (1.f - morphK) + 0.52f * morphK;
        float hb = 0.62f * (1.f - morphK) + 0.20f * morphK;
        w_sphere(api, head[0], head[1], head[2], hScale, hr, hg, hb);
        w_sphere(api, head[0] - hScale * 0.32f, head[1] + hScale * 0.2f, head[2] + hScale * 0.5f,
                 hScale * 0.12f, 1.f, 0.15f, 0.15f, 1.f, 0.9f);
        w_sphere(api, head[0] + hScale * 0.32f, head[1] + hScale * 0.2f, head[2] + hScale * 0.5f,
                 hScale * 0.12f, 1.f, 0.15f, 0.15f, 1.f, 0.9f);
        return;
    }

    float hitK = win_nibbles_hit_flash();
    float clearK = win_nibbles_clear_flash();
    /* Dalle + guides partagés (damier, colonne/rangée, direction, cible). */
    w_box(api, 0.f, topY - 0.012f, 0.f, cw * 0.98f, 0.018f, cl * 0.98f,
          0.10f + 0.35f * hitK, 0.16f + 0.08f * clearK, 0.20f + 0.22f * clearK, 1.f, 0.f, 0);
    {
        PgNibGuideBox guides[PG_NIB_GUIDE_MAX];
        int ng = pg_nibbles_guides(&g_nib, cw, cl, view->court_ht, guides, PG_NIB_GUIDE_MAX);
        for (int i = 0; i < ng; i++) {
            int alpha = guides[i].rgba[3] < 0.95f ? 1 : 0;
            w_box(api, guides[i].pos[0], guides[i].pos[1], guides[i].pos[2],
                  guides[i].size[0], guides[i].size[1], guides[i].size[2],
                  guides[i].rgba[0], guides[i].rgba[1], guides[i].rgba[2], guides[i].rgba[3],
                  guides[i].glow, alpha);
        }
    }

    for (int y = 0; y < PG_NIBBLES_H; y++) {
        for (int x = 0; x < PG_NIBBLES_W; x++) {
            if (!pg_nibbles_wall_at(g_nib.level, x, y)) continue;
            float px, py, pz;
            float wr = 0.75f + 0.20f * hitK;
            float wg = 0.14f;
            float wb = 0.22f + 0.18f * clearK;
            cell(x, y, cellS * 0.42f, &px, &py, &pz);
            w_box(api, px, py, pz, cellW * 0.94f, cellS * 0.85f, cellL * 0.94f, wr, wg, wb);
            /* Face supérieure plus claire : relief lisible sous la caméra du dessus. */
            w_box(api, px, py + cellS * 0.40f, pz, cellW * 0.78f, cellS * 0.08f, cellL * 0.78f,
                  wr * 1.18f, wg * 1.18f, wb * 1.18f);
            if (((x + y) % 4) == 0)
                w_box(api, px, py + cellS * 0.45f, pz, cellW * 0.5f, 0.03f, cellL * 0.5f,
                      1.f, 0.20f, 0.32f, 0.65f, 0.85f + 0.25f * clearK, 1);
        }
    }

    float pulse = 0.5f + 0.5f * sinf(g_nib.time_sec * 12.f);
    float eatBoost = (g_flash_kind == 1) ? g_flash * 1.6f : 0.f;
    int nLen = g_nib.len;
    if (nLen < 0) nLen = 0;
    if (nLen > PG_NIBBLES_MAX_LEN) nLen = PG_NIBBLES_MAX_LEN;
    for (int i = 0; i < nLen; i++) {
        float px, py, pz;
        cell((int)g_nib.sx[i], (int)g_nib.sy[i], cellS * 0.48f, &px, &py, &pz);
        if (i == 0) {
            float hr = 0.18f, hg = 0.92f + 0.08f * eatBoost, hb = 0.38f;
            if (hitK > 0.05f) {
                hr = 0.72f * hitK + hr * (1.f - hitK);
                hg = 0.12f * hitK + hg * (1.f - hitK);
                hb = 0.10f * hitK + hb * (1.f - hitK);
            }
            if (clearK > 0.05f) {
                hr = 0.85f * clearK + hr * (1.f - clearK);
                hg = 0.72f * clearK + hg * (1.f - clearK);
                hb = 0.18f * clearK + hb * (1.f - clearK);
            }
            w_box(api, px, py, pz, cellW * (1.22f + eatBoost * 0.12f), cellS * 1.08f,
                  cellL * (1.22f + eatBoost * 0.12f), hr, hg, hb);
            w_box(api, px, py + cellS * 0.55f, pz, cellW * 1.35f, cellS * 0.10f, cellL * 1.35f,
                  0.95f, 1.0f, 0.45f, 0.85f, 0.85f, 1);
            w_box(api, px, py + cellS * 0.38f, pz, cellW * 0.55f, cellS * 0.16f, cellL * 0.55f,
                  hr * 1.25f, hg * 1.25f, hb * 1.25f);
            w_sphere(api, px - cellW * 0.25f, py + cellS * 0.35f, pz, cellS * 0.12f,
                     1.f, 0.12f + 0.2f * pulse, 0.12f, 1.f, 0.95f);
            w_sphere(api, px + cellW * 0.25f, py + cellS * 0.35f, pz, cellS * 0.12f,
                     1.f, 0.12f + 0.2f * pulse, 0.12f, 1.f, 0.95f);
        } else {
            float t = (float)i / (float)(nLen > 1 ? nLen : 1);
            float sc = 1.f - t * 0.38f;
            float br, bg, bb;
            if (sc < 0.55f) sc = 0.55f;
            br = 0.04f + 0.06f * pulse;
            bg = 0.28f * (1.f - 0.35f * t);
            bb = 0.12f + 0.06f * t;
            if (hitK > 0.05f) {
                br = 0.62f * hitK + br * (1.f - hitK);
                bg = 0.10f * hitK + bg * (1.f - hitK);
                bb = 0.10f * hitK + bb * (1.f - hitK);
            }
            if (clearK > 0.05f) {
                br = 0.70f * (clearK * 0.65f) + br * (1.f - clearK * 0.65f);
                bg = 0.62f * (clearK * 0.65f) + bg * (1.f - clearK * 0.65f);
                bb = 0.16f * (clearK * 0.65f) + bb * (1.f - clearK * 0.65f);
            }
            w_box(api, px, py, pz, cellW * 0.88f * sc, cellS * 0.78f * sc, cellL * 0.88f * sc, br, bg, bb);
            if ((i % 2) == 0)
                w_box(api, px, py + cellS * 0.32f * sc, pz, cellW * 0.42f * sc, cellS * 0.12f * sc,
                      cellL * 0.42f * sc, br * 1.22f, bg * 1.22f, bb * 1.22f);
        }
    }

    if (clearK > 0.08f) {
        float rad = ((cw < cl) ? cw : cl) * (0.18f + 0.22f * (1.f - clearK));
        for (int k = 0; k < 8; k++) {
            float a = (float)k * 0.785398f + g_nib.time_sec * 2.4f;
            w_sphere(api, cosf(a) * rad, topY + cellS * (0.6f + 0.8f * clearK), sinf(a) * rad,
                     cellS * 0.18f, 1.f, 0.88f, 0.28f, 1.f, clearK);
        }
    }

    if (g_nib.phase != PG_NIB_LEVEL_CLEAR) {
        float batP[3];
        float flap = sinf(g_nib.bat_wing_phase) * 0.65f;
        float glow = 0.9f + 0.4f * pulse + eatBoost;
        cell((int)g_nib.bat_x, (int)g_nib.bat_y, cellS * 0.85f, &batP[0], &batP[1], &batP[2]);
        w_box(api, batP[0], batP[1], batP[2], cellS * 0.52f, cellS * 0.45f, cellS * 0.72f, 0.14f, 0.10f, 0.18f);
        w_box(api, batP[0] - cellS * 0.16f, batP[1] + cellS * 0.32f, batP[2] + cellS * 0.15f,
              cellS * 0.12f, cellS * 0.26f, cellS * 0.10f, 0.14f, 0.10f, 0.18f);
        w_box(api, batP[0] + cellS * 0.16f, batP[1] + cellS * 0.32f, batP[2] + cellS * 0.15f,
              cellS * 0.12f, cellS * 0.26f, cellS * 0.10f, 0.14f, 0.10f, 0.18f);
        w_box_trs(api, batP[0] - cellS * 0.68f, batP[1] + sinf(g_nib.bat_wing_phase) * cellS * 0.22f, batP[2],
                  0.f, 0.f, flap, cellS * 1.05f, cellS * 0.08f, cellS * 0.58f, 0.24f, 0.12f, 0.30f);
        w_box_trs(api, batP[0] + cellS * 0.68f, batP[1] + sinf(g_nib.bat_wing_phase) * cellS * 0.22f, batP[2],
                  0.f, 0.f, -flap, cellS * 1.05f, cellS * 0.08f, cellS * 0.58f, 0.24f, 0.12f, 0.30f);
        w_sphere(api, batP[0] - cellS * 0.12f, batP[1] + cellS * 0.12f, batP[2] + cellS * 0.36f,
                 cellS * 0.06f, 1.f, 0.2f, 0.9f, 1.f, glow);
        w_sphere(api, batP[0] + cellS * 0.12f, batP[1] + cellS * 0.12f, batP[2] + cellS * 0.36f,
                 cellS * 0.06f, 1.f, 0.2f, 0.9f, 1.f, glow);
    }
}
