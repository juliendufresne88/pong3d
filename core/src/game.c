/* Intégration / cœur : Master-Bait
 * Orchestre les phases et appelle les modules. Pas de logique de
 * raquette, balle, intro, physique ou menu ici au-delà du câblage. */
#include "internal.h"

#include <stdlib.h>
#include <string.h>

uint32_t pg_rng(PgGame *g) {
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0) x = 0xA341316Cu;
    g->rng = x;
    return x;
}

const char *pg_build_id(void) { return "pong-3d-v2"; }

static void pg_tension_update(PgGame *g);

void pg_emit_event(PgGame *g, int type, int a, int b) {
    if (!g) return;
    if (type == PG_EVT_HIT && (a == PG_SIDE_LEFT || a == PG_SIDE_RIGHT)) {
        g->rally++;
        g->char_hit[a == PG_SIDE_RIGHT ? 1 : 0] = 0.45f;
        g->net_event_flags |= 1u << (a == PG_SIDE_RIGHT ? 1 : 0);
    }
    if (type == PG_EVT_SCORE) {
        pg_rally_point(g);
        g->net_event_flags |= 4;
    }
    pg_audio_trigger(g, type, a, b);
    if (g->ev_n >= PG_EV_CAP) return;
    int i = (g->ev_h + g->ev_n) % PG_EV_CAP;
    g->ev[i].type = type;
    g->ev[i].a = a;
    g->ev[i].b = b;
    g->ev_n++;
}

PgGame *pg_game_create(uint32_t seed) {
    PgGame *g = (PgGame *)calloc(1, sizeof(PgGame));
    if (!g) return NULL;
    if (seed == 0) seed = 1;
    g->rng = seed;
    atomic_init(&g->audio_wr, 0);
    atomic_init(&g->audio_rd, 0);
    pg_settings_init(g); /* options par défaut : 1 joueur contre l'ordinateur, Normal, 7 points */
    g->net_ping_ms = -1;
    g->net_action = -1;
    g->char_id[0] = g->char_id[1] = 0;
    g->arena_sel = -1;
    pg_rank_init(g);
    pg_scene_init(g);
    pg_paddles_init(g);
    pg_ball_init(g);
    pg_physics_init(g);
    g->mus_world = -1;
    /* Intro au lancement, même mécanisme de phases que Bloc-Fugeur 3D. */
    pg_intro_start(g);
    return g;
}

void pg_game_destroy(PgGame *g) { free(g); }

void pg_match_start(PgGame *g, int new_series) {
    float sc;
    if (!g) return;
    if (new_series) {
        g->games_l = g->games_r = 0;
        g->series_done = 0;
    }
    sc = pg_rules_paddle_scale(g);
    g->paddle_size[0] = PG_PADDLE_W * sc;
    g->paddle_size[1] = PG_PADDLE_H * sc;
    g->paddle_size[2] = PG_PADDLE_T;
    pg_paddles_reset(g);
    pg_ball_reset(g, PG_SIDE_RIGHT);
    g->ball_vel[2] = pg_rules_serve_speed(g);
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    g->serve_ms = 0;
    pg_ai_reset(g);
    g->score_l = 0;
    g->score_r = 0;
    g->rally = 0;
    g->phase = PG_PHASE_PLAY;
}

#define PG_MOVE_P1 (PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT | PG_KEY_P1_UP | PG_KEY_P1_DOWN)
#define PG_MOVE_P2 (PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_UP | PG_KEY_P2_DOWN)

/* Touches de déplacement du joueur 1 (bits P1) vers celles d'un côté, avec inversion gauche/droite. */
static uint32_t pg_route(uint32_t p1bits, int side, int flip) {
    uint32_t l = (p1bits & PG_KEY_P1_LEFT) != 0, r = (p1bits & PG_KEY_P1_RIGHT) != 0;
    uint32_t u = (p1bits & PG_KEY_P1_UP) != 0, d = (p1bits & PG_KEY_P1_DOWN) != 0;
    uint32_t out = 0;
    if (flip) { uint32_t t = l; l = r; r = t; }
    if (side == PG_SIDE_LEFT) {
        if (l) out |= PG_KEY_P1_LEFT;
        if (r) out |= PG_KEY_P1_RIGHT;
        if (u) out |= PG_KEY_P1_UP;
        if (d) out |= PG_KEY_P1_DOWN;
    } else {
        if (l) out |= PG_KEY_P2_LEFT;
        if (r) out |= PG_KEY_P2_RIGHT;
        if (u) out |= PG_KEY_P2_UP;
        if (d) out |= PG_KEY_P2_DOWN;
    }
    return out;
}

/* La caméra regarde-t-elle vers +z (écran inversé en x) ? */
static int pg_camera_flips_x(const PgGame *g) {
    float eye[3], tgt[3], up[3], fov;
    pg_scene_camera(g, eye, tgt, up, &fov);
    return (tgt[2] - eye[2]) > 0.5f && up[1] > 0.5f;
}

/* Le joueur 1 a-t-il une direction au clavier ou à la manette ? (priorité sur la souris) */
static int pg_human_dir_held(const PgGame *g, uint32_t keys) {
    uint32_t d = keys & (PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT | PG_KEY_P1_UP | PG_KEY_P1_DOWN);
    if (g->players == 1) d |= keys & (PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_UP | PG_KEY_P2_DOWN);
    return d != 0;
}

static uint32_t pg_play_keys(PgGame *g, uint32_t keys, int dt_ms) {
    int flip = pg_camera_flips_x(g);
    if (g->players == 1) {
        /* Les deux jeux de touches pilotent le joueur ; l'autre raquette est à l'ordinateur. */
        uint32_t human = 0;
        if (keys & (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT)) human |= PG_KEY_P1_LEFT;
        if (keys & (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT)) human |= PG_KEY_P1_RIGHT;
        if (keys & (PG_KEY_P1_UP | PG_KEY_P2_UP)) human |= PG_KEY_P1_UP;
        if (keys & (PG_KEY_P1_DOWN | PG_KEY_P2_DOWN)) human |= PG_KEY_P1_DOWN;
        return pg_route(human, pg_opt_get(g, PG_OPT_SIDE), flip) | pg_ai_keys(g, dt_ms);
    }
    {
        uint32_t p2 = 0;
        if (keys & PG_KEY_P2_LEFT) p2 |= PG_KEY_P1_LEFT;
        if (keys & PG_KEY_P2_RIGHT) p2 |= PG_KEY_P1_RIGHT;
        if (keys & PG_KEY_P2_UP) p2 |= PG_KEY_P1_UP;
        if (keys & PG_KEY_P2_DOWN) p2 |= PG_KEY_P1_DOWN;
        return pg_route(keys & PG_MOVE_P1, PG_SIDE_LEFT, flip) | pg_route(p2, PG_SIDE_RIGHT, flip);
    }
}

void pg_game_tick(PgGame *g, uint32_t keys, int dt_ms) {
    if (!g) return;
    if (dt_ms < 0) dt_ms = 0;
    if (dt_ms > 5000) dt_ms = 5000;
    uint32_t edges = keys & ~g->keys_prev;
    if (g->phase == PG_PHASE_INTRO && edges != 0) {
        /* N'importe quelle touche saute l'intro (et ne fait rien d'autre). */
        (void)pg_intro_skip(g);
    } else {
        (void)pg_menu_handle(g, edges);
    }
    pg_briefing_tick(g, dt_ms);
    if (g->char_hit[0] > 0.0f) { g->char_hit[0] -= (float)dt_ms / 1000.0f; if (g->char_hit[0] < 0) g->char_hit[0] = 0; }
    if (g->char_hit[1] > 0.0f) { g->char_hit[1] -= (float)dt_ms / 1000.0f; if (g->char_hit[1] < 0) g->char_hit[1] = 0; }
    if (g->net_role == PG_NET_HOST && g->net_peer_ok)
        keys |= g->net_remote_keys;
    if (g->phase != PG_PHASE_PAUSE) {
        g->time_sec += (double)dt_ms / 1000.0;
        if (g->phase == PG_PHASE_INTRO) {
            pg_intro_tick(g, dt_ms);
        } else if (g->phase == PG_PHASE_PLAY) {
            uint32_t pk = pg_play_keys(g, keys, dt_ms);
            {
                int follow = g->ptr_on && !pg_human_dir_held(g, keys);
                int hs = pg_human_side(g);
                float sp[3], sv[2];
                float *hp = hs == PG_SIDE_RIGHT ? g->paddle_r : g->paddle_l;
                float *hv = hs == PG_SIDE_RIGHT ? g->paddle_vel_r : g->paddle_vel_l;
                if (follow) {
                    sp[0] = hp[0]; sp[1] = hp[1]; sp[2] = hp[2];
                    sv[0] = hv[0]; sv[1] = hv[1];
                }
                pg_paddles_tick(g, pk, dt_ms);
                if (follow) {
                    /* Ne pas intégrer le frein clavier sur cette raquette : le suivi 1:1 s'en charge. */
                    hp[0] = sp[0]; hp[1] = sp[1]; hp[2] = sp[2];
                    hv[0] = sv[0]; hv[1] = sv[1];
                    pg_paddles_follow(g, hs, g->ptr_x, g->ptr_y, dt_ms);
                }
            }
            if (g->players == 1) pg_ai_limit(g);
            pg_physics_tick(g, dt_ms);
            pg_tension_update(g);
            if (g->phase == PG_PHASE_OVER)
                pg_series_game_over(g, g->score_l > g->score_r ? PG_SIDE_LEFT : PG_SIDE_RIGHT);
        }
    }
    g->keys_prev = keys;
}

static void pg_tension_update(PgGame *g) {
    int flags = 0, target, sl, sr, d, rose;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) {
        g->tension_flags = 0;
        return;
    }
    target = pg_rules_target(g);
    if (target < 1) target = 1;
    sl = g->score_l;
    sr = g->score_r;
    if (g->rally >= 8) flags |= PG_TENSION_LONG_RALLY;
    if (sl > 0 && sl == sr) flags |= PG_TENSION_TIED;
    d = sl - sr;
    if (d < 0) d = -d;
    if (d <= 1 && (sl >= target - 1 || sr >= target - 1) && (sl > 0 || sr > 0))
        flags |= PG_TENSION_MATCH_BALL;
    rose = flags & ~g->tension_flags;
    g->tension_flags = flags;
    g->tension_rise |= rose;
}

int pg_gfx_mode(const PgGame *g) {
    int m = pg_opt_get(g, PG_OPT_GFX);
    if (m < 0 || m >= PG_GFX_COUNT) return PG_GFX_HARD_AS_FUCK;
    return m;
}

const char *pg_gfx_name(int mode) {
    return pg_opt_text(PG_OPT_GFX, mode);
}

int pg_wall_wear(const PgGame *g, int wall) {
    if (!g || wall < 0 || wall >= PG_WALL_COUNT) return 0;
    return g->wall_wear[wall];
}

void pg_wall_wear_reset(PgGame *g) {
    int i;
    if (!g) return;
    for (i = 0; i < PG_WALL_COUNT; i++) g->wall_wear[i] = 0;
}

int pg_tension_flags(const PgGame *g) { return g ? g->tension_flags : 0; }

int pg_tension_take(PgGame *g) {
    int r;
    if (!g) return 0;
    r = g->tension_rise;
    g->tension_rise = 0;
    return r;
}

static const char *pg_side_name(const PgGame *g, int side) {
    if (g->players == 1)
        return pg_ui(side == pg_opt_get(g, PG_OPT_SIDE) ? PG_UI_YOU : PG_UI_CPU);
    return pg_ui(side == PG_SIDE_LEFT ? PG_UI_P1 : PG_UI_P2);
}

static const char *pg_result_text(const PgGame *g, int winner) {
    int series = pg_opt_get(g, PG_OPT_SERIES);
    int human_won = g->players == 1 && winner == pg_opt_get(g, PG_OPT_SIDE);
    if (series <= 1) {
        if (g->players == 1) return pg_ui(human_won ? PG_UI_WIN_YOU : PG_UI_WIN_CPU);
        return pg_ui(winner == PG_SIDE_LEFT ? PG_UI_WIN_P1 : PG_UI_WIN_P2);
    }
    if (g->series_done) {
        if (g->players == 1) return pg_ui(human_won ? PG_UI_WIN_SERIES_YOU : PG_UI_WIN_SERIES_CPU);
        return pg_ui(winner == PG_SIDE_LEFT ? PG_UI_WIN_SERIES_P1 : PG_UI_WIN_SERIES_P2);
    }
    if (g->players == 1) return pg_ui(human_won ? PG_UI_GAME_YOU : PG_UI_GAME_CPU);
    return pg_ui(winner == PG_SIDE_LEFT ? PG_UI_GAME_P1 : PG_UI_GAME_P2);
}

void pg_view(const PgGame *g, PgView *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->intro_text = "";
    out->speech_text = "";
    out->result_text = "";
    out->name_l = "";
    out->name_r = "";
    out->winner = -1;
    out->ai_side = -1;
    out->bind_capture = -1;
    if (!g) return;
    out->phase = g->phase;
    out->score_l = g->score_l;
    out->score_r = g->score_r;
    out->best = g->best;
    out->time_sec = (float)g->time_sec;
    memcpy(out->paddle_l, g->paddle_l, sizeof(out->paddle_l));
    memcpy(out->paddle_r, g->paddle_r, sizeof(out->paddle_r));
    memcpy(out->paddle_size, g->paddle_size, sizeof(out->paddle_size));
    memcpy(out->ball, g->ball, sizeof(out->ball));
    memcpy(out->ball_vel, g->ball_vel, sizeof(out->ball_vel));
    out->ball_spin[0] = g->ball_spin[0];
    out->ball_spin[1] = g->ball_spin[1];
    out->ball_radius = g->ball_radius;
    out->court_len = g->court_len;
    out->court_wid = g->court_wid;
    out->court_ht = g->court_ht;
    out->intro_line = pg_intro_line(g);
    out->intro_zoom = pg_intro_zoom(g);
    out->intro_spin = pg_intro_spin(g);
    out->intro_text = pg_intro_text(g);
    out->speech_text = out->intro_text;
    out->players = g->players;
    out->rally = g->rally;
    out->games_l = g->games_l;
    out->games_r = g->games_r;
    out->series = pg_opt_get(g, PG_OPT_SERIES);
    out->series_over = g->series_done;
    out->target = pg_rules_target(g);
    out->win_by_2 = pg_opt_get(g, PG_OPT_WINBY2);
    out->human_side = pg_opt_get(g, PG_OPT_SIDE);
    out->ai_side = pg_ai_side(g);
    out->ai_level = pg_opt_get(g, PG_OPT_AI);
    out->world = pg_opt_get(g, PG_OPT_WORLD);
    out->camera = pg_opt_get(g, PG_OPT_CAMERA);
    out->bind_capture = g->bind_capture;
    out->name_l = pg_side_name(g, PG_SIDE_LEFT);
    out->name_r = pg_side_name(g, PG_SIDE_RIGHT);
    out->serve_ms = g->serve_ms;
    if (g->phase == PG_PHASE_OVER) {
        out->winner = (g->score_l > g->score_r) ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
        out->result_text = pg_result_text(g, out->winner);
    }
}

int pg_poll_event(PgGame *g) {
    if (!g || g->ev_n <= 0) {
        if (g) g->cur_valid = 0;
        return 0;
    }
    g->cur = g->ev[g->ev_h];
    g->ev_h = (g->ev_h + 1) % PG_EV_CAP;
    g->ev_n--;
    g->cur_valid = 1;
    return 1;
}

int pg_event_type(const PgGame *g) { return (g && g->cur_valid) ? g->cur.type : 0; }
int pg_event_a(const PgGame *g) { return (g && g->cur_valid) ? g->cur.a : 0; }
int pg_event_b(const PgGame *g) { return (g && g->cur_valid) ? g->cur.b : 0; }

void pg_debug_begin_play(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_PLAY;
    g->intro_done = 1;
    pg_paddles_reset(g);
    pg_ball_reset(g, PG_SIDE_RIGHT);
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    g->rally = 0;
    g->serve_ms = 0;
    pg_ai_reset(g);
}

void pg_debug_set_phase(PgGame *g, int phase) {
    if (!g) return;
    g->phase = phase;
}

int pg_debug_check(const PgGame *g) {
    if (!g) return 1;
    if (g->phase < 0 || g->phase > PG_PHASE_TRANSIT) return 2;
    if (g->ball_radius <= 0.0f) return 3;
    if (g->court_len <= 0.0f || g->court_wid <= 0.0f || g->court_ht <= 0.0f) return 4;
    return 0;
}


void pg_debug_force_score(PgGame *g, int side) {
    int score, other;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) pg_debug_begin_play(g);
    if (side == PG_SIDE_LEFT) { score = ++g->score_l; other = g->score_r; }
    else { side = PG_SIDE_RIGHT; score = ++g->score_r; other = g->score_l; }
    if (score > g->best) g->best = score;
    pg_emit_event(g, PG_EVT_SCORE, side, score);
    if (pg_rules_is_win(g, score, other)) {
        pg_emit_event(g, PG_EVT_GAMEOVER, side, score);
        g->phase = PG_PHASE_OVER;
        pg_series_game_over(g, side);
        return;
    }
    pg_ball_reset(g, side == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT);
    g->ball_vel[2] = pg_rules_serve_speed(g) * (side == PG_SIDE_LEFT ? 1.0f : -1.0f);
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    g->serve_ms = 0;
}

void pg_debug_force_over(PgGame *g) {
    int target;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) pg_debug_begin_play(g);
    target = pg_rules_target(g);
    if (target < 1) target = 7;
    g->score_r = target;
    if (g->score_l >= target) g->score_l = target - 1;
    pg_emit_event(g, PG_EVT_GAMEOVER, PG_SIDE_RIGHT, g->score_r);
    g->phase = PG_PHASE_OVER;
    pg_series_game_over(g, PG_SIDE_RIGHT);
}

float pg_char_hit(const PgGame *g, int side) {
    if (!g) return 0.0f;
    return g->char_hit[side == PG_SIDE_RIGHT ? 1 : 0];
}
