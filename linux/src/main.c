/* Client Linux Pong 3D — SDL2 (Wayland/X11), OpenGL, audio du cœur. */
#define _POSIX_C_SOURCE 200809L
#include "keys.h"
#include "internal.h"
#include "renderer.h"
#include "pg_clip.h"
#include "pg_sfx.h"
#include "pg_limiter.h"

#include <SDL2/SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int no_intro;
    int fullscreen;
    int noaudio;
    int demo;
    int frames;
    int play;
    int menu_page;
    int win_w, win_h;
    int arena;
    const char *shot;
} Cli;

static PgGame *g_game;
static int g_audio_ok;
static char g_prefs[512];
static char g_lb[512];

static void mkdir_p(const char *path) {
    char tmp[512];
    size_t i, n;
    snprintf(tmp, sizeof(tmp), "%s", path);
    n = strlen(tmp);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void data_dir(char *out, int cap) {
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && xdg[0])
        snprintf(out, (size_t)cap, "%s/krackhead/pong3d", xdg);
    else if (home && home[0])
        snprintf(out, (size_t)cap, "%s/.config/krackhead/pong3d", home);
    else
        snprintf(out, (size_t)cap, "/tmp/krackhead-pong3d");
    mkdir_p(out);
}

static int g_lb_save_blocked = 0;

static void prefs_load(PgGame *g) {
    FILE *f = fopen(g_prefs, "rb");
    size_t cap = 8192, n = 0;
    char *buf;
    if (!f) return;
    buf = (char *)malloc(cap);
    if (!buf) { fclose(f); return; }
    for (;;) {
        n += fread(buf + n, 1, cap - n - 1, f);
        if (ferror(f)) { free(buf); fclose(f); return; }
        if (feof(f)) break;
        if (n + 1 >= cap) {
            char *next;
            if (cap >= 16u * 1024u * 1024u) { free(buf); fclose(f); return; }
            cap *= 2;
            next = (char *)realloc(buf, cap);
            if (!next) { free(buf); fclose(f); return; }
            buf = next;
        }
    }
    fclose(f);
    buf[n] = 0;
    pg_prefs_load(g, buf);
    pg_prefs_clear_dirty(g);
    free(buf);
}

static int write_local_file(const char *path, const char *buf, int n) {
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(buf, 1, (size_t)n, f) == (size_t)n;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static void prefs_save(PgGame *g) {
    if (!pg_prefs_dirty(g) && !pg_lb_dirty(g)) return;
    if (pg_prefs_dirty(g)) {
        int cap;
        for (cap = 8192; cap <= 16 * 1024 * 1024; cap *= 2) {
            char *buf = (char *)malloc((size_t)cap);
            int n;
            if (!buf) break;
            n = pg_prefs_save(g, buf, cap);
            if (n > 0 && n < cap) {
                if (write_local_file(g_prefs, buf, n)) pg_prefs_clear_dirty(g);
                free(buf);
                break;
            }
            free(buf);
        }
    }
    if (!g_lb_save_blocked && pg_lb_dirty(g)) {
        int n = 0;
        char *buf = pg_lb_export_alloc(g, &n);
        if (buf) {
            if (write_local_file(g_lb, buf, n)) pg_lb_clear_dirty(g);
            free(buf);
        }
    }
}

static void lb_load(PgGame *g) {
    if (!g_lb[0]) return;
    g_lb_save_blocked = pg_lb_load_file(g, g_lb) < 0;
}

static void audio_cb(void *userdata, Uint8 *stream, int len) {
    PgGame *g = (PgGame *)userdata;
    int frames = len / (int)(2 * sizeof(float));
    if (!g || frames <= 0) {
        memset(stream, 0, (size_t)len);
        return;
    }
    if (pg_audio_read(g, (float *)stream, frames) < frames)
        memset(stream, 0, (size_t)len);
    pg_clip_mix((float *)stream, frames, 48000, g);
    pg_sfx_mix((float *)stream, frames, 48000, g);
    pg_dust_hiss_mix(g, (float *)stream, frames, 48000);
    pg_limiter_mix((float *)stream, frames);
}

static int audio_start(PgGame *g) {
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    want.userdata = g;
    if (SDL_OpenAudio(&want, &have) != 0) {
        fprintf(stderr, "Pong 3D : audio indisponible (%s), silence.\n", SDL_GetError());
        return 0;
    }
    SDL_PauseAudio(0);
    return 1;
}

static void parse_cli(int argc, char **argv, Cli *c) {
    int i;
    memset(c, 0, sizeof(*c));
    c->menu_page = -1;
    c->arena = -1;
    c->win_w = 1280;
    c->win_h = 720;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-intro")) c->no_intro = 1;
        else if (!strcmp(argv[i], "--fullscreen")) c->fullscreen = 1;
        else if (!strcmp(argv[i], "--noaudio")) c->noaudio = 1;
        else if (!strcmp(argv[i], "--demo")) c->demo = 1;
        else if (!strcmp(argv[i], "--play")) c->play = 1;
        else if (!strcmp(argv[i], "--menu-page") && i + 1 < argc) c->menu_page = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            int ww = 0, hh = 0;
            if (sscanf(argv[++i], "%dx%d", &ww, &hh) == 2 && ww > 320 && hh > 240) {
                c->win_w = ww;
                c->win_h = hh;
            }
        }
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) c->frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) c->shot = argv[++i];
        else if (!strcmp(argv[i], "--arena") && i + 1 < argc) c->arena = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--help")) {
            printf("Pong 3D Linux — Krackhead Productions\n"
                   "  --no-intro  --fullscreen  --noaudio  --demo\n"
                   "  --arena N  --frames N  --screenshot fichier.bmp\n");
            exit(0);
        }
    }
}

int main(int argc, char **argv) {
    Cli cli;
    SDL_Window *win;
    SDL_GLContext ctx;
    PgLinuxRenderer *rend;
    Uint32 tprev, seed;
    int running = 1, frame = 0, w = 1280, h = 720;
    int fs = 0, quit_open = 0, quit_sel = 1;
    uint16_t held[32];
    int nheld = 0;
    char dir[512];
    Uint8 mouse_down = 0;
    int fps_frames = 0;
    Uint32 fps_stamp = SDL_GetTicks();

    parse_cli(argc, argv, &cli);
    w = cli.win_w;
    h = cli.win_h;
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland,x11");
    SDL_SetHint(SDL_HINT_APP_NAME, "Pong 3D");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init : %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    win = SDL_CreateWindow("Pong 3D — Krackhead Productions", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w,
                           h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                  (cli.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!win) {
        /* Repli sans profil core strict : certains pilotes GLX refusent 3.3 + MSAA. */
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        win = SDL_CreateWindow("Pong 3D — Krackhead Productions", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                         (cli.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    }
    if (!win) {
        fprintf(stderr, "fenêtre : %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        fprintf(stderr, "contexte OpenGL : %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(win, &w, &h);

    seed = (Uint32)SDL_GetTicks() ^ 0xC0FFEEu;
    g_game = pg_game_create(seed);
    if (pg_physx_boot()) {
        fprintf(stderr, "Pong 3D : NVIDIA PhysX actif (processeur)\n");
        printf("Pong 3D : NVIDIA PhysX actif (processeur)\n");
    } else {
        fprintf(stderr, "Pong 3D : NVIDIA PhysX inactif\n");
    }
    data_dir(dir, (int)sizeof(dir));
    snprintf(g_prefs, sizeof(g_prefs), "%s/prefs.txt", dir);
    snprintf(g_lb, sizeof(g_lb), "%s/classement.json", dir);
    prefs_load(g_game);
    lb_load(g_game);
    if (cli.arena >= 0 && cli.arena < PG_ARENA_COUNT) pg_arena_set_choice(g_game, cli.arena);
    if (cli.play) pg_debug_begin_play(g_game);
    else if (!cli.no_intro) pg_intro_start(g_game);
    if (cli.menu_page >= 0 && cli.menu_page < PG_PAGE_COUNT) {
        g_game->phase = PG_PHASE_TITLE;
        g_game->intro_done = 1;
        g_game->menu_page = cli.menu_page;
        g_game->menu_cursor = 0;
        if (cli.menu_page == PG_PAGE_ARENA)
            g_game->arena_cursor = (g_game->arena_sel < 0) ? 0 : (g_game->arena_sel + 1);
    }
    if (cli.fullscreen) {
        pg_opt_set(g_game, PG_OPT_FULLSCREEN, 1);
        fs = 1;
    }

    rend = pg_linux_renderer_create(w, h);
    if (!rend) {
        fprintf(stderr, "rendu : %s\n", pg_linux_renderer_last_error());
        pg_game_destroy(g_game);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    pg_linux_renderer_resize(rend, w, h);
    if (!cli.noaudio) {
        pg_clip_boot();
        pg_sfx_attach(g_game);
        pg_sfx_boot();
        g_audio_ok = audio_start(g_game);
    }

    tprev = SDL_GetTicks();
    while (running) {
        SDL_Event e;
        Uint32 now = SDL_GetTicks();
        int dt = (int)(now - tprev);
        uint32_t keys = 0;
        int i, mx = 0, my = 0, click = 0;
        PgView view;
        if (dt < 1) dt = 1;
        if (dt > 50) dt = 50;
        tprev = now;
        nheld = 0;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                SDL_GL_GetDrawableSize(win, &w, &h);
                pg_linux_renderer_resize(rend, w, h);
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                int mk = pg_linux_mac_key(e.key.keysym.scancode);
                if (e.key.keysym.scancode == SDL_SCANCODE_F11 ||
                    (e.key.keysym.scancode == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                    fs = !fs;
                    SDL_SetWindowFullscreen(win, fs ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                    pg_opt_set(g_game, PG_OPT_FULLSCREEN, fs);
                } else if (e.key.keysym.scancode == SDL_SCANCODE_B) {
                    pg_linux_renderer_cycle_ball_stripe(rend);
                } else if (pg_bind_capturing(g_game) >= 0) {
                    if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) pg_bind_capture_cancel(g_game);
                    else if (mk >= 0) pg_bind_capture_key(g_game, mk);
                } else if (quit_open) {
                    if (e.key.keysym.scancode == SDL_SCANCODE_LEFT || e.key.keysym.scancode == SDL_SCANCODE_RIGHT ||
                        e.key.keysym.scancode == SDL_SCANCODE_UP || e.key.keysym.scancode == SDL_SCANCODE_DOWN)
                        quit_sel = !quit_sel;
                    else if (e.key.keysym.scancode == SDL_SCANCODE_RETURN ||
                             e.key.keysym.scancode == SDL_SCANCODE_SPACE) {
                        if (quit_sel == 0) running = 0;
                        quit_open = 0;
                    } else if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                        quit_open = 0;
                    }
                } else if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                    pg_view(g_game, &view);
                    if (view.phase == PG_PHASE_TITLE) {
                        quit_open = 1;
                        quit_sel = 1;
                    }
                }
                if (pg_menu_page(g_game) == PG_PAGE_IDENTITY && mk >= 0) {
                    if (e.key.keysym.sym >= 32 && e.key.keysym.sym < 127)
                        pg_lb_name_edit(g_game, (int)e.key.keysym.sym);
                    else if (e.key.keysym.scancode == SDL_SCANCODE_BACKSPACE)
                        pg_lb_name_edit(g_game, 8);
                }
                if (pg_net_code_row(g_game) && mk >= 0) {
                    if (e.key.keysym.sym >= 32 && e.key.keysym.sym < 127)
                        pg_net_join_edit(g_game, (int)e.key.keysym.sym);
                    else if (e.key.keysym.scancode == SDL_SCANCODE_BACKSPACE)
                        pg_net_join_edit(g_game, 8);
                }
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                mouse_down = 1;
                click = 1;
                mx = e.button.x;
                my = e.button.y;
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                mouse_down = 0;
                pg_pointer_set(g_game, 0, 0, 0);
            } else if (e.type == SDL_MOUSEMOTION) {
                mx = e.motion.x;
                my = e.motion.y;
            }
        }

        {
            const Uint8 *ks = SDL_GetKeyboardState(NULL);
            SDL_Scancode sc;
            for (sc = 0; sc < SDL_NUM_SCANCODES && nheld < 32; sc++) {
                int mk;
                if (!ks[sc]) continue;
                mk = pg_linux_mac_key(sc);
                if (mk >= 0) held[nheld++] = (uint16_t)mk;
            }
            keys = pg_bind_mask(g_game, held, nheld);
        }

        if (SDL_NumJoysticks() > 0) {
            SDL_GameController *pad = NULL;
            int ji;
            for (ji = 0; ji < SDL_NumJoysticks(); ji++) {
                if (SDL_IsGameController(ji)) {
                    pad = SDL_GameControllerOpen(ji);
                    break;
                }
            }
            if (pad) {
                float sx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
                float sy = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
                unsigned btn = 0;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP) || sy < -PG_PAD_DEADZONE)
                    btn |= PG_PAD_UP;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || sy > PG_PAD_DEADZONE)
                    btn |= PG_PAD_DOWN;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || sx < -PG_PAD_DEADZONE)
                    btn |= PG_PAD_LEFT;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || sx > PG_PAD_DEADZONE)
                    btn |= PG_PAD_RIGHT;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) btn |= PG_PAD_A;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) btn |= PG_PAD_B;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) btn |= PG_PAD_MENU;
                keys |= pg_pad_mask(g_game, sx, sy, btn);
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X) ||
                    SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 10000)
                    keys |= PG_KEY_SMASH;
                SDL_GameControllerClose(pad);
            }
        }

        SDL_GetMouseState(&mx, &my);
        pg_view(g_game, &view);
        if (view.phase == PG_PHASE_TITLE || view.phase == PG_PHASE_PAUSE) {
            int kind = 0, id = 0;
            if (pg_linux_renderer_hit(rend, mx, my, &kind, &id)) {
                if (view.phase == PG_PHASE_TITLE) pg_menu_set_cursor(g_game, id);
                else pg_pause_set_cursor(g_game, id);
                if (click) keys |= PG_KEY_OK | PG_KEY_ANY;
            }
        } else if (view.phase == PG_PHASE_PLAY && mouse_down) {
            float px, py;
            if (pg_linux_renderer_pointer(rend, g_game, mx, my, &px, &py)) pg_pointer_set(g_game, 1, px, py);
            if (click) keys |= PG_KEY_SMASH;
        }
        if (view.phase == PG_PHASE_PLAY) {
            const Uint8 *ks = SDL_GetKeyboardState(NULL);
            if (ks && ks[SDL_SCANCODE_SPACE]) keys |= PG_KEY_SMASH;
        }

        if (cli.demo) {
            if (view.phase == PG_PHASE_INTRO && frame > 8) keys |= PG_KEY_OK | PG_KEY_ANY;
            else if (view.phase == PG_PHASE_TITLE && pg_menu_page(g_game) == PG_PAGE_MAIN &&
                     pg_menu_cursor(g_game) != 0)
                keys |= PG_KEY_P1_UP;
            else if (view.phase != PG_PHASE_PLAY && (frame % 20) == 0)
                keys |= PG_KEY_OK;
            else if (view.phase == PG_PHASE_PLAY)
                keys |= ((frame / 12) % 2) ? PG_KEY_P1_UP : PG_KEY_P1_DOWN;
        }

        if (quit_open) keys = 0;
        pg_game_tick(g_game, keys, dt);
        if (pg_pause_take_quit_request(g_game)) {
            quit_open = 1;
            quit_sel = 1;
        }
        pg_linux_renderer_set_quit(rend, quit_open, quit_sel);

        while (pg_poll_event(g_game)) {
            int typ = pg_event_type(g_game);
            if (typ == PG_EVT_HIT || typ == PG_EVT_SCORE) {
                float bp[3], bv[3], br;
                int b = pg_event_b(g_game);
                pg_ball_get(g_game, bp, bv, &br);
                pg_linux_renderer_burst(rend, bp[0], bp[1], bp[2], 1.0f, 0.85f, 0.3f,
                                        (typ == PG_EVT_HIT && b > 0) ? 1.85f : 1.0f);
            }
        }
        fps_frames++;
        {
            Uint32 fps_now = SDL_GetTicks();
            if (fps_now - fps_stamp >= 500) {
                pg_linux_renderer_set_fps(rend, (float)fps_frames * 1000.0f / (float)(fps_now - fps_stamp));
                fps_frames = 0;
                fps_stamp = fps_now;
            }
        }

        if (g_audio_ok) {
            int queued = pg_audio_queued(g_game);
            pg_sfx_tick(g_game);
            if (queued < 48000 / 8) pg_audio_render(g_game, 48000, 48000 / 20);
        }

        pg_linux_renderer_frame(rend, g_game, dt / 1000.0f,
                                (cli.shot && cli.frames > 0 && frame + 1 >= cli.frames) ? cli.shot : NULL, NULL);
        SDL_GL_SwapWindow(win);
        prefs_save(g_game);
        frame++;
        if (cli.frames > 0 && frame >= cli.frames) running = 0;
        (void)i;
    }

    prefs_save(g_game);
    if (g_audio_ok) SDL_CloseAudio();
    pg_clip_shutdown();
    pg_sfx_shutdown();
    pg_linux_renderer_destroy(rend);
    pg_game_destroy(g_game);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
