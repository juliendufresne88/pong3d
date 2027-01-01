/* Intégration / cœur : Master-Bait
 * Orchestre les phases et appelle les modules. Pas de logique de
 * raquette, balle, intro, physique ou menu ici au-delà du câblage. */
#include "internal.h"
#include "pg_commentateur.h"
#include "pg_succes.h"

#include <math.h>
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

static void pg_capture_point(PgGame *g, int scorer, int score) {
    int other, before, won, games;
    float s0, s1, s2;
    other = (scorer == PG_SIDE_LEFT) ? g->score_r : g->score_l;
    before = score - 1;
    if (before < 0) before = 0;
    s0 = g->ball_vel[0];
    s1 = g->ball_vel[1];
    s2 = g->ball_vel[2];
    g->pt_speed = sqrtf(s0 * s0 + s1 * s1 + s2 * s2);
    g->pt_rally = g->rally;
    won = pg_rules_is_win(g, score, other);
    games = (scorer == PG_SIDE_LEFT) ? g->games_l : g->games_r;
    g->pt_game = won;
    g->pt_match = won && (games + 1 >= pg_series_needed(g));
    g->pt_comeback = before < other;
}

void pg_point_snap(const PgGame *g, PgPointSnap *out) {
    if (!out) return;
    if (!g) {
        out->rally = 0;
        out->ball_speed = 0.0f;
        out->game_point = out->match_point = out->comeback = 0;
        return;
    }
    out->rally = g->pt_rally;
    out->ball_speed = g->pt_speed;
    out->game_point = g->pt_game;
    out->match_point = g->pt_match;
    out->comeback = g->pt_comeback;
}

void pg_emit_event(PgGame *g, int type, int a, int b) {
    if (!g) return;
    if (type == PG_EVT_HIT && (a == PG_SIDE_LEFT || a == PG_SIDE_RIGHT)) {
        g->rally++;
        g->char_hit[a == PG_SIDE_RIGHT ? 1 : 0] = 0.45f;
        g->net_event_flags |= 1u << (a == PG_SIDE_RIGHT ? 1 : 0);
        if (b > 0) g->net_smash_flash[a == PG_SIDE_RIGHT ? 1 : 0] = 1.0f;
        pg_replay_note_hit(g, a == PG_SIDE_RIGHT ? 2 : 1);
    } else if (type == PG_EVT_HIT) {
        pg_replay_note_hit(g, 3);
    }
    /* A10 : pg_rally_point remet g->rally à 0. Le son doit voir l'échange fini. */
    pg_audio_capture(g, type, a, b);
    if (type == PG_EVT_SCORE) {
        /* La longueur d'échange, la vitesse et les situations de point
         * doivent être lues avant que pg_rally_point ne remette rally à 0. */
        pg_capture_point(g, a, b);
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
    pg_lb_init(g);
    pg_scene_init(g);
    pg_glass_init(g);
    pg_paddles_init(g);
    pg_ball_init(g);
    pg_physics_init(g);
    g->mus_world = -1;
    g->deck_world[0] = g->deck_world[1] = -1;
    /* Le menu s'ouvre directement. La cinématique reste disponible via pg_intro_start. */
    g->phase = PG_PHASE_TITLE;
    g->intro_done = 1;
    g->menu_page = PG_PAGE_MAIN;
    g->menu_cursor = 0;
    return g;
}

void pg_game_destroy(PgGame *g) {
    if (!g) return;
    pg_glass_free(g);
    free(g);
}

void pg_match_start(PgGame *g, int new_series) {
    float sc;
    if (!g) return;
    if (new_series) {
        g->games_l = g->games_r = 0;
        g->series_done = 0;
        pg_lb_series_reset(g);
    }
    sc = pg_rules_paddle_scale(g);
    g->paddle_size[0] = PG_PADDLE_W * sc;
    g->paddle_size[1] = PG_PADDLE_H * sc;
    g->paddle_size[2] = PG_PADDLE_T;
    pg_paddles_reset(g);
    g->phase = PG_PHASE_PLAY;
    pg_net_ball_notice(g);
    /* Premier service armé comme les suivants : 3-2-1, Ozzy lance, GO.
     * serve_ms voyage déjà dans le snapshot PG3T v1 (serve_units) : pas de
     * changement de format. L'hôte pilote ; le client affiche le délai. */
    g->ozzy_whistle_n = 0;
    g->ozzy_kick_pending = 1;
    pg_phys_arm_serve(g, PG_SIDE_RIGHT);
    pg_ai_reset(g);
    g->score_l = 0;
    g->score_r = 0;
    g->rally = 0;
    g->smash_ms[0] = g->smash_ms[1] = 0;
    g->smash_cd[0] = g->smash_cd[1] = 0;
    g->smash_fx = 0.0f;
    pg_glass_wear_reset(g);
    pg_wall_wear_reset(g);
    g->tension_flags = 0;
    g->tension_rise = 0;
    pg_commentateur_match_start(g);
}

void pg_wall_note(PgGame *g, int wall) {
    if (!g || wall < 0 || wall >= PG_WALL_COUNT) return;
    if (g->wall_wear[wall] < 1000000) g->wall_wear[wall]++;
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

float pg_wall_wear_level(const PgGame *g, int wall) {
    float t = (float)pg_wall_wear(g, wall) / 24.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t;
}

void pg_tension_update(PgGame *g) {
    int flags = 0, sl, sr, rose;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) {
        g->tension_flags = 0;
        return;
    }
    sl = g->score_l;
    sr = g->score_r;
    if (g->rally >= 8) flags |= PG_TENSION_LONG_RALLY;
    if (sl > 0 && sl == sr) flags |= PG_TENSION_TIED;
    /* Balle de match : le prochain point peut clore la manche, des deux côtés,
     * à égalité ou non, selon pg_rules_is_win (cible et écart de 2). */
    if (pg_rules_is_win(g, sl + 1, sr) || pg_rules_is_win(g, sr + 1, sl))
        flags |= PG_TENSION_MATCH_BALL;
    rose = flags & ~g->tension_flags;
    g->tension_flags = flags;
    g->tension_rise |= rose;
}

int pg_tension_flags(const PgGame *g) { return g ? g->tension_flags : 0; }

int pg_tension_take(PgGame *g) {
    int r;
    if (!g) return 0;
    r = g->tension_rise;
    g->tension_rise = 0;
    return r;
}

const char *pg_tension_text(int flags) {
    if (flags & PG_TENSION_MATCH_BALL) return "Balle de match";
    if (flags & PG_TENSION_TIED) return "Égalité";
    if (flags & PG_TENSION_LONG_RALLY) return "Long échange";
    return "";
}

float pg_dust_hiss_gain(const PgGame *g) {
    int arena, fx, gfx;
    float gain;
    if (!g) return 0.0f;
    if (g->phase != PG_PHASE_PLAY && g->phase != PG_PHASE_PAUSE) return 0.0f;
    if (pg_opt_get(g, PG_OPT_MUTE) || pg_opt_get(g, PG_OPT_SFX_VOL) <= 0) return 0.0f;
    arena = pg_arena_current(g);
    fx = pg_arena_ball_fx(arena);
    gfx = pg_opt_get(g, PG_OPT_GFX);
    gain = 0.012f;
    if (fx == PG_BALLFX_DUST) gain = 0.035f;
    if (gfx >= PG_GFX_HARD) gain += 0.008f;
    if (g->phase == PG_PHASE_PAUSE) gain *= 0.45f;
    gain *= (float)pg_opt_get(g, PG_OPT_SFX_VOL) / 10.0f;
    return gain;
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
    uint32_t local_keys = keys;
    uint32_t remote_edges = 0;
    if (g->phase != PG_PHASE_PLAY && g->phase != PG_PHASE_INTRO && !g->replay_on) {
        const uint32_t nav_mask = PG_KEY_P1_UP | PG_KEY_P1_DOWN | PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT |
                                  PG_KEY_P2_UP | PG_KEY_P2_DOWN | PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT;
        uint32_t nav = keys & nav_mask;
        if (nav == 0 || nav != g->menu_rep_mask) {
            g->menu_rep_mask = nav;
            g->menu_rep_ms = 0;
        } else if ((edges & nav) == 0) {
            g->menu_rep_ms += dt_ms;
            if (g->menu_rep_ms >= 260) {
                edges |= nav;
                g->menu_rep_ms -= 65;
            }
        }
    } else {
        g->menu_rep_mask = 0;
        g->menu_rep_ms = 0;
    }
    if (g->replay_on) {
        pg_replay_service(g, edges, dt_ms);
        g->keys_prev = keys;
        return;
    }
    if (g->phase == PG_PHASE_INTRO) {
        /* Avant 4,0 s : aucune touche, clic ou manette ne saute l'intro. */
        if (edges != 0 && pg_intro_elapsed_ms(g) >= 4000)
            (void)pg_intro_skip(g);
    } else {
        (void)pg_menu_handle(g, edges);
    }
    pg_briefing_tick(g, dt_ms);
    if (g->char_hit[0] > 0.0f) { g->char_hit[0] -= (float)dt_ms / 1000.0f; if (g->char_hit[0] < 0) g->char_hit[0] = 0; }
    if (g->char_hit[1] > 0.0f) { g->char_hit[1] -= (float)dt_ms / 1000.0f; if (g->char_hit[1] < 0) g->char_hit[1] = 0; }
    if (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT)
        pg_net_smash_notice(g);
    if (g->net_role == PG_NET_HOST && g->net_peer_ok) {
        uint32_t remote_mask = PG_NET_REMOTE_KEYS;
        uint32_t remote, remote_smash;
        if (pg_net_smash_negotiated(g)) remote_mask |= (uint32_t)PG_KEY_SMASH;
        remote = g->net_remote_keys & remote_mask;
        keys |= remote;
        /* Front du Smash distant calculé après la fusion, indépendamment de l'hôte. */
        remote_smash = (keys & remote & (uint32_t)PG_KEY_SMASH);
        remote_edges = remote_smash & ~g->net_smash_remote_prev;
        if (pg_net_smash_negotiated(g) && g->net_smash_remote_pending)
            remote_edges |= (uint32_t)PG_KEY_SMASH;
        g->net_smash_remote_prev = remote_smash;
        g->net_smash_remote_pending = 0;
    }
    if (g->net_role == PG_NET_HOST) {
        uint32_t local_smash = local_keys & (uint32_t)(PG_KEY_SMASH | PG_KEY_OK);
        edges = (edges & ~(uint32_t)(PG_KEY_SMASH | PG_KEY_OK)) |
                (local_smash & ~g->net_smash_local_prev);
        g->net_smash_local_prev = local_smash;
    } else if (g->net_role == PG_NET_CLIENT) {
        if (pg_net_smash_negotiated(g) && pg_opt_get(g, PG_OPT_SMASH) &&
            g->phase == PG_PHASE_PLAY && (edges & (PG_KEY_SMASH | PG_KEY_OK)))
            g->net_smash_client_pending = 1;
    }
    if (g->phase != PG_PHASE_PAUSE) {
        g->time_sec += (double)dt_ms / 1000.0;
        if (g->phase == PG_PHASE_INTRO) {
            pg_intro_tick(g, dt_ms);
        } else if (g->phase == PG_PHASE_PLAY) {
            uint32_t pk = pg_play_keys(g, keys, dt_ms);
            int s;
            for (s = 0; s < 2; s++) {
                if (g->smash_ms[s] > 0) { g->smash_ms[s] -= dt_ms; if (g->smash_ms[s] < 0) g->smash_ms[s] = 0; }
                if (g->smash_cd[s] > 0) { g->smash_cd[s] -= dt_ms; if (g->smash_cd[s] < 0) g->smash_cd[s] = 0; }
            }
            if (g->smash_fx > 0.0f) {
                g->smash_fx -= (float)dt_ms / 450.0f;
                if (g->smash_fx < 0.0f) g->smash_fx = 0.0f;
            }
            for (s = 0; s < 2; s++) {
                if (g->net_smash_flash[s] > 0.0f) {
                    g->net_smash_flash[s] -= (float)dt_ms / 450.0f;
                    if (g->net_smash_flash[s] < 0.0f) g->net_smash_flash[s] = 0.0f;
                }
            }
            if (g->net_role == PG_NET_HOST) {
                if (pg_net_smash_negotiated(g) && pg_opt_get(g, PG_OPT_SMASH) && g->serve_ms <= 0) {
                    int side;
                    for (side = 0; side < 2; side++) {
                        int asked = side == PG_SIDE_LEFT
                            ? (edges & (PG_KEY_SMASH | PG_KEY_OK)) != 0
                            : (remote_edges & PG_KEY_SMASH) != 0;
                        if (asked && g->smash_cd[side] <= 0) {
                            g->smash_ms[side] = 170;
                            g->smash_cd[side] = 750;
                        }
                    }
                }
            } else if (g->net_role != PG_NET_CLIENT && g->players == 2 &&
                       pg_opt_get(g, PG_OPT_SMASH) && g->serve_ms <= 0) {
                /* Local à deux : chaque joueur arme sa propre raquette. */
                for (s = 0; s < 2; s++) {
                    uint32_t wanted = s == PG_SIDE_LEFT
                        ? (uint32_t)(PG_KEY_SMASH | PG_KEY_OK)
                        : (uint32_t)PG_KEY_P2_SMASH;
                    if ((edges & wanted) && g->smash_cd[s] <= 0) {
                        g->smash_ms[s] = 170;
                        g->smash_cd[s] = 750;
                    }
                }
            } else if (g->net_role != PG_NET_CLIENT &&
                       pg_opt_get(g, PG_OPT_SMASH) && g->serve_ms <= 0 && (edges & (PG_KEY_SMASH | PG_KEY_OK))) {
                int side = pg_human_side(g);
                if (side >= 0 && side <= 1 && g->smash_cd[side] <= 0) {
                    g->smash_ms[side] = 170;
                    g->smash_cd[side] = 750;
                }
            }
            pg_replay_record(g, dt_ms);
            {
                int follow = g->ptr_on && !pg_human_dir_held(g, keys);
                int hs = pg_human_side(g);
                float sp[3] = {0.0f, 0.0f, 0.0f}, sv[2] = {0.0f, 0.0f};
                float *hp = hs == PG_SIDE_RIGHT ? g->paddle_r : g->paddle_l;
                float *hv = hs == PG_SIDE_RIGHT ? g->paddle_vel_r : g->paddle_vel_l;
                if (follow) {
                    sp[0] = hp[0]; sp[1] = hp[1]; sp[2] = hp[2];
                    sv[0] = hv[0]; sv[1] = hv[1];
                }
                int rfollow = g->net_role == PG_NET_HOST && g->net_peer_ok && g->players != 1 &&
                              g->net_remote_ptr && (g->net_remote_keys & PG_NET_P2_MOVE) == 0;
                float rp[3] = {0.0f, 0.0f, 0.0f}, rv[2] = {0.0f, 0.0f};
                if (rfollow) {
                    rp[0] = g->paddle_r[0]; rp[1] = g->paddle_r[1]; rp[2] = g->paddle_r[2];
                    rv[0] = g->paddle_vel_r[0]; rv[1] = g->paddle_vel_r[1];
                }
                pg_paddles_tick(g, pk, dt_ms);
                if (follow) {
                    /* Ne pas intégrer le frein clavier sur cette raquette : le suivi 1:1 s'en charge. */
                    hp[0] = sp[0]; hp[1] = sp[1]; hp[2] = sp[2];
                    hv[0] = sv[0]; hv[1] = sv[1];
                    pg_paddles_follow(g, hs, g->ptr_x, g->ptr_y, dt_ms);
                }
                if (rfollow) {
                    /* Client réseau à la souris : suivi 1:1 de sa raquette (côté droit) sur l'hôte. */
                    g->paddle_r[0] = rp[0]; g->paddle_r[1] = rp[1]; g->paddle_r[2] = rp[2];
                    g->paddle_vel_r[0] = rv[0]; g->paddle_vel_r[1] = rv[1];
                    pg_paddles_follow(g, PG_SIDE_RIGHT, g->net_remote_x, g->net_remote_y, dt_ms);
                }
            }
            if (g->players == 1) pg_ai_limit(g);
            pg_physics_tick(g, dt_ms);
            pg_tension_update(g);
            /* Le ralenti remet la phase à PLAY pour dessiner l'échange. La manche
             * gagnante est déjà décidée : on la compte tout de suite, sur la phase
             * gardée, sinon la série ne se ferme pas tant que l'orbite tourne. */
            if (g->phase == PG_PHASE_OVER || (g->replay_on && g->replay_hold_phase == PG_PHASE_OVER))
                pg_series_game_over(g, g->score_l > g->score_r ? PG_SIDE_LEFT : PG_SIDE_RIGHT);
        }
    }
    pg_intro_settle_tick(g, dt_ms);
    pg_commentateur_tick(g, dt_ms);
    pg_succes_observe_pong(g);
    pg_succes_toast_tick((float)dt_ms / 1000.0f);
    g->keys_prev = keys;
}

void pg_keys_latch(PgGame *g, uint32_t keys) {
    if (!g) return;
    g->keys_prev = keys;
}

static const char *pg_side_name(const PgGame *g, int side) {
    if (g->players == 1)
        return pg_ui(side == pg_opt_get(g, PG_OPT_SIDE) ? PG_UI_YOU : PG_UI_CPU);
    return pg_ui(side == PG_SIDE_LEFT ? PG_UI_P1 : PG_UI_P2);
}

static const char *pg_result_text(const PgGame *g, int winner) {
    return pg_commentateur_resultat(g, winner);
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
    out->ball_roll = g->ball_roll;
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
    out->serve_toward = g->serve_toward;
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
    pg_wall_wear_reset(g);
    g->smash_ms[0] = g->smash_ms[1] = 0;
    g->smash_cd[0] = g->smash_cd[1] = 0;
    g->smash_fx = 0.0f;
    g->tension_flags = 0;
    g->tension_rise = 0;
    g->ozzy_kick_pending = 0;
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
    pg_replay_begin(g);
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

float pg_smash_fx(const PgGame *g) {
    if (!g) return 0.0f;
    if ((g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT) &&
        (!pg_net_smash_negotiated(g) || !pg_opt_get(g, PG_OPT_SMASH)))
        return 0.0f;
    return g->smash_fx;
}

int pg_smash_armed(const PgGame *g, int side) {
    if (!g || (side != PG_SIDE_LEFT && side != PG_SIDE_RIGHT)) return 0;
    return (pg_opt_get(g, PG_OPT_SMASH) && g->smash_ms[side] > 0) ? 1 : 0;
}
