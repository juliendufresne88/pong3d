/*
 * Pong 3D — cœur portable (squelette).
 * Même cadre que Bloc Fugère 3D : un cœur C partagé par le client
 * macOS (Swift + Metal) et le client Windows (D3D11, ébauche).
 *
 * pg_game_tick et pg_audio_render : même fil.
 * pg_audio_read : peut être appelé depuis le fil audio.
 * Les chaînes renvoyées sont des littéraux stables (jamais NULL).
 *
 * Intégration / cœur : Master-Bait
 */
#ifndef PONG3D_H
#define PONG3D_H
#include "pg_api.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PG_COURT_LEN 20.0f
#define PG_COURT_WID 12.0f
#define PG_COURT_HT   6.0f
#define PG_PADDLE_W   2.2f
#define PG_PADDLE_H   1.4f
#define PG_PADDLE_T   0.28f
#define PG_BALL_RADIUS 0.28f
/* Après pg_match_start et après un point (pas en fin de manche) : la balle
 * reste au centre, immobile, pendant ce délai. Trois temps égaux : 3, 2, 1. */
#define PG_SERVE_HOLD_MS 2000

enum {
    PG_PHASE_TITLE = 0,
    PG_PHASE_INTRO = 1,
    PG_PHASE_PLAY = 2,
    PG_PHASE_PAUSE = 3,
    PG_PHASE_OVER = 4,
    PG_PHASE_SELECT = 5,
    PG_PHASE_ARENA = 6,
    PG_PHASE_BRIEFING = 7,
    PG_PHASE_TRANSIT = 8
};

enum {
    PG_SIDE_LEFT = 0,
    PG_SIDE_RIGHT = 1
};

enum {
    PG_KEY_P1_LEFT = 1u << 0,
    PG_KEY_P1_RIGHT = 1u << 1,
    PG_KEY_P1_UP = 1u << 2,
    PG_KEY_P1_DOWN = 1u << 3,
    PG_KEY_P2_LEFT = 1u << 4,
    PG_KEY_P2_RIGHT = 1u << 5,
    PG_KEY_P2_UP = 1u << 6,
    PG_KEY_P2_DOWN = 1u << 7,
    PG_KEY_PAUSE = 1u << 8,
    PG_KEY_BACK = 1u << 9,
    PG_KEY_OK = 1u << 10,
    PG_KEY_QUITMENU = 1u << 11,
    /* Posé par le client quand N'IMPORTE QUELLE touche est enfoncée : sert à sauter l'intro. */
    PG_KEY_ANY = 1u << 12,
    /* Coup Smash (Espace / clic / R2 en jeu lorsque l'option PG_OPT_SMASH est active). */
    PG_KEY_SMASH = 1u << 13,
    /* Smash du joueur 2 en local à deux joueurs (Entrée / Entrée du pavé numérique). */
    PG_KEY_P2_SMASH = 1u << 14
};

enum {
    PG_UI_TITLE = 0,
    PG_UI_COMPANY,
    PG_UI_START,
    PG_UI_SKIP_HINT,
    PG_UI_PAUSE,
    PG_UI_RESUME,
    PG_UI_QUITMENU,
    PG_UI_OVER,
    PG_UI_SCORE,
    PG_UI_CTRL,
    PG_UI_BEST,
    PG_UI_MODE_1P,
    PG_UI_MODE_2P,
    PG_UI_MODE_HINT,
    PG_UI_WIN_YOU,
    PG_UI_WIN_CPU,
    PG_UI_WIN_P1,
    PG_UI_WIN_P2,
    PG_UI_BACK_MENU,
    PG_UI_MENU_HINT,
    PG_UI_CAPTURE,
    PG_UI_WIN_SERIES_YOU,
    PG_UI_WIN_SERIES_CPU,
    PG_UI_WIN_SERIES_P1,
    PG_UI_WIN_SERIES_P2,
    PG_UI_GAME_YOU,
    PG_UI_GAME_CPU,
    PG_UI_GAME_P1,
    PG_UI_GAME_P2,
    PG_UI_NEXT_GAME,
    PG_UI_RALLY,
    PG_UI_TARGET,
    PG_UI_SERIES,
    PG_UI_YOU,
    PG_UI_CPU,
    PG_UI_P1,
    PG_UI_P2,
    PG_UI_PLAY_HINT,
    PG_UI_WINBY2,
    PG_UI_SERVE,
    PG_UI_COUNT
};

enum {
    PG_EVT_NONE = 0,
    PG_EVT_SCORE = 1,
    PG_EVT_HIT = 2,
    PG_EVT_GAMEOVER = 3
};

#if defined(PG_GAME_FULL)
typedef struct PgGame PgGame;
#else
typedef struct PgGame {
    unsigned _opaque;
} PgGame;
#endif

typedef struct PgView {
    int phase;
    int score_l;
    int score_r;
    int best;
    float time_sec;
    float paddle_l[3];
    float paddle_r[3];
    float paddle_size[3];
    float ball[3];
    float ball_radius;
    float court_len, court_wid, court_ht;
    int intro_line;
    float intro_zoom;
    float intro_spin;
    const char *intro_text;
    const char *speech_text;
    int players;            /* 1 = contre l'ordinateur (défaut), 2 = deux joueurs */
    int winner;             /* PG_SIDE_LEFT / PG_SIDE_RIGHT en fin de partie, sinon -1 */
    const char *result_text; /* message de fin ("" hors de PG_PHASE_OVER) */
    /* v2 */
    int rally;              /* renvois de raquette dans l'échange en cours */
    int games_l, games_r;   /* manches gagnées dans la série */
    int series;             /* 1, 3 ou 5 manches */
    int series_over;        /* 1 quand la série est jouée */
    int target;             /* points pour gagner une manche */
    int win_by_2;
    int human_side;         /* côté du joueur humain (mode 1 joueur) */
    int ai_side;            /* côté de l'ordinateur, -1 à 2 joueurs */
    int ai_level;
    int world;
    int camera;
    int bind_capture;       /* action en cours de réassignation, -1 sinon */
    float ball_vel[3];
    float ball_spin[2];
    const char *name_l;     /* "Vous", "Ordinateur", "Joueur 1"... */
    const char *name_r;
    int serve_ms;           /* > 0 : balle au centre, service dans serve_ms ms */
    int serve_toward;       /* PG_SIDE_LEFT (-Z) ou PG_SIDE_RIGHT (+Z) */
    float ball_roll;        /* angle de coque (rad) pendant le ralenti */
} PgView;

typedef struct PgVert {
    float x, y, z;
    float nx, ny, nz;
} PgVert;

PG_API PgGame *pg_game_create(uint32_t seed);
PG_API void pg_game_destroy(PgGame *g);

/* keys = masque maintenu (pas un évènement). dt_ms plafonné à 5000. */
PG_API void pg_game_tick(PgGame *g, uint32_t keys, int dt_ms);
/* Mémorise le masque sans le traiter comme une touche nouvelle (pas de skip). */
PG_API void pg_keys_latch(PgGame *g, uint32_t keys);
PG_API void pg_view(const PgGame *g, PgView *out);

PG_API int pg_poll_event(PgGame *g);
PG_API int pg_event_type(const PgGame *g);
PG_API int pg_event_a(const PgGame *g);
PG_API int pg_event_b(const PgGame *g);

/* --- Scène (La Tannante) --- */
PG_API void pg_scene_init(PgGame *g);
PG_API void pg_scene_camera(const PgGame *g, float eye[3], float target[3], float up[3], float *fov_deg);
PG_API void pg_scene_light(const PgGame *g, float dir[3], float color[3], float *ambient);
PG_API void pg_scene_court(const PgGame *g, float *length, float *width, float *height);

/* Boîtes décoratives du terrain (plancher, ligne centrale, bandes, buts),
 * en unités du terrain : centre pos, dimensions size, couleur rgba.
 * out == NULL : renvoie le nombre de boîtes. Sinon écrit au plus cap boîtes
 * et renvoie le nombre écrit. g == NULL : terrain par défaut. */
typedef struct PgSceneBox {
    float pos[3];
    float size[3];
    float rgba[4];
    float glow; /* 0 = mat, > 0 = lumineux (néon) */
} PgSceneBox;
PG_API int pg_scene_boxes(const PgGame *g, PgSceneBox *out, int cap);
/* Centre d'une pièce Mac : face côté jeu sur `plane`, poussée de `proud` vers le jeu. */
PG_API float pg_rink_along(float sign, float plane, float thick, float proud);
PG_API float pg_rink_side_board_x(float sign, float half_w);
PG_API float pg_rink_side_flag_x(float sign, float half_w);
PG_API void pg_rink_flag_panel_y(float *y0, float *y1, float *yc, float *max_h);

/* Bandes style aréna (LNH) et carte d'usure de vitre.
 * Hauteurs en mètres, face intérieure alignée sur x = ±largeur/2 (le plan
 * de rebond). La vitre part du rebord et monte jusqu'à la hauteur du terrain.
 * La carte est un R8 1024×1024 partagé : moitié basse = bande x < 0,
 * moitié haute = bande x > 0. Lecture UV directe, sans deuxième passe GPU.
 * Les impacts ne sont tamponnés que sur la vitre, là où la balle la touche.
 * pg_match_start et le retour au menu remettent la carte à zéro. */
#define PG_RINK_KICK_H    0.18f
#define PG_RINK_BOARD_H   1.02f
#define PG_RINK_CAP_H     1.14f
#define PG_RINK_BOARD_T   0.120f
#define PG_RINK_KICK_T    0.155f
#define PG_RINK_CAP_T     0.175f
#define PG_RINK_GLASS_T   0.016f
#define PG_RINK_POST_GAP  2.00f
#define PG_RINK_POST_W    0.055f
#define PG_RINK_POST_T    0.040f
/* Drapeau de bande : même dalle que RinkBoards Mac (épaisseur, saillie vers le jeu). */
#define PG_RINK_FLAG_T     0.012f
#define PG_RINK_FLAG_PROUD 0.016f
#define PG_GLASS_MAP      1024
#define PG_GLASS_CAP      12

typedef struct PgGlassHit {
    float x, y, z; /* contact sur le plan de la bande (pas le centre de la balle) */
    float ty, tz;  /* tangente unitaire dans le plan de la vitre, avant rebond */
    float speed;   /* m/s dans ce plan */
} PgGlassHit;

/* Impacts de bande latérale du dernier pg_physics_tick (pas l'aide de visée). */
PG_API int pg_glass_hit_count(const PgGame *g);
PG_API int pg_glass_hit_at(const PgGame *g, int index, PgGlassHit *out);

/* UV 0..1 d'un point sur une vitre latérale. 0 si le point n'est pas sur la vitre
 * (bandeau, sol, fond de but). g == NULL : terrain par défaut. */
PG_API int pg_glass_uv(const PgGame *g, float x, float y, float z, float *u, float *v);

/* Carte R8, PG_GLASS_MAP² octets, ligne majeure. NULL si l'allocation a échoué. */
PG_API const uint8_t *pg_glass_wear_map(const PgGame *g);
PG_API int pg_glass_wear_dirty(const PgGame *g);
PG_API void pg_glass_wear_dirty_rect(const PgGame *g, int *x, int *y, int *w, int *h);
PG_API void pg_glass_wear_clear_dirty(PgGame *g);
PG_API void pg_glass_wear_reset(PgGame *g);
/* 0..255 au texel du point, ou -1 hors vitre. */
PG_API int pg_glass_wear_at(const PgGame *g, float x, float y, float z);

/* --- Raquettes (Mousse de nombril) --- */
PG_API void pg_paddles_init(PgGame *g);
PG_API void pg_paddles_reset(PgGame *g);
PG_API void pg_paddles_tick(PgGame *g, uint32_t keys, int dt_ms);
PG_API void pg_paddles_follow(PgGame *g, int side, float x, float y, int dt_ms);
PG_API void pg_paddle_get(const PgGame *g, int side, float pos[3], float size[3]);

/* --- Balle (Mardàmanger) --- */
PG_API void pg_ball_init(PgGame *g);
PG_API void pg_ball_reset(PgGame *g, int toward_side);
PG_API void pg_ball_get(const PgGame *g, float pos[3], float vel[3], float *radius);
PG_API void pg_ball_set(PgGame *g, const float pos[3], const float vel[3]);

/* Replay 3 s : anneau fixe, déclenché sur un point, saut après 250 ms. */
PG_API int pg_replay_active(const PgGame *g);
PG_API int pg_replay_count(const PgGame *g);
PG_API float pg_replay_orbit(const PgGame *g);
PG_API int pg_replay_spark(const PgGame *g);
PG_API void pg_replay_seed(PgGame *g);

/* --- Intro (Madame Proprette Kosinski) --- */
PG_API void pg_intro_start(PgGame *g);
PG_API void pg_intro_tick(PgGame *g, int dt_ms);
PG_API int pg_intro_done(const PgGame *g);
/* Saute l'intro (n'importe quelle touche). Renvoie 1 si l'intro était en cours, sinon 0. */
PG_API int pg_intro_skip(PgGame *g);
PG_API int pg_intro_line(const PgGame *g);
PG_API float pg_intro_zoom(const PgGame *g);
PG_API float pg_intro_spin(const PgGame *g);
PG_API const char *pg_intro_text(const PgGame *g);
PG_API const char *pg_intro_title(void);
PG_API const char *pg_intro_company(void);
/* Cinématique 114 s, 20 plans (p01–p20). Voir assets/text/intro_timeline.json. */
PG_API int pg_intro_duration_ms(void);
PG_API int pg_intro_shot_count(void);
PG_API int pg_intro_elapsed_ms(const PgGame *g);
PG_API float pg_intro_shot_unit(const PgGame *g); /* 0..1 dans le plan courant */
PG_API const char *pg_intro_subtitle(const PgGame *g);
PG_API const char *pg_intro_act(const PgGame *g);
PG_API const char *pg_intro_shot_id(const PgGame *g);

/* Décors des 20 plans. Le rendu Mac lit ces drapeaux : une arène, des
 * personnages, le globe, la ville de nuit. Les voitures volantes restent
 * éteintes pendant toute l'intro. p20 a un delta caméra nul (pose du menu). */
enum {
    PG_INTRO_MODE_LOGO = 0,
    PG_INTRO_MODE_GYM,
    PG_INTRO_MODE_CRANE,
    PG_INTRO_MODE_GLOBE,
    PG_INTRO_MODE_QUEBEC,
    PG_INTRO_MODE_COASTS,
    PG_INTRO_MODE_AMERICA,
    PG_INTRO_MODE_MEXICO,
    PG_INTRO_MODE_RUSSIA,
    PG_INTRO_MODE_SOUTH,
    PG_INTRO_MODE_CANADA,
    PG_INTRO_MODE_WYATT,
    PG_INTRO_MODE_QC4,
    PG_INTRO_MODE_ROSTER,
    PG_INTRO_MODE_OZZY,
    PG_INTRO_MODE_RALLY,
    PG_INTRO_MODE_CROWD,
    PG_INTRO_MODE_BALL,
    PG_INTRO_MODE_TITLE,
    PG_INTRO_MODE_MENU
};
enum {
    PG_INTRO_CITY_OFF = 0,
    PG_INTRO_CITY_URBAN = 1, /* p07, arènes de nuit */
    PG_INTRO_CITY_MENU = 2   /* p20, même ville que le menu */
};
PG_API const char *pg_intro_scene_id(int line);
PG_API int pg_intro_mode(int line);
PG_API int pg_intro_night_city(int line);
PG_API int pg_intro_flying_cars(int line);
PG_API int pg_intro_lighthouse(int line);
PG_API int pg_intro_globe(int line);
PG_API int pg_intro_crowd(int line);
PG_API int pg_intro_ozzy(int line);
PG_API int pg_intro_logo(int line);
PG_API int pg_intro_menu_settle(int line);
PG_API int pg_intro_trails(int line);
PG_API int pg_intro_sparks(int line);
PG_API int pg_intro_wax(int line);
PG_API int pg_intro_nation_lights(int line);
PG_API int pg_intro_arena_markers(int line);
PG_API int pg_intro_decor_cap(int line);
PG_API int pg_intro_shell_on(int line, float unit);
PG_API int pg_intro_section_enabled(int line, float unit, const char *section_id);
PG_API int pg_intro_arena_at(int line, float unit, int fallback);
PG_API int pg_intro_satellite_count(int line);
PG_API int pg_intro_satellite(int line, int index);
PG_API int pg_intro_cast(int line, float unit, int *out, int cap);
/* 0 = stylo (pen-hold), 1 = shakehand classique. Ozzy joue en shakehand. */
PG_API int pg_intro_racket_model(int index);
PG_API int pg_intro_ozzy_racket(void);
PG_API void pg_intro_camera_delta(int line, float unit, float eye[3], float target[3], float *fov);
PG_API int pg_intro_script_ball(int line, float unit, float out[3]);
PG_API int pg_intro_toss(int line, float unit, float *u);
PG_API float pg_intro_light_weight(int line, float unit);
PG_API void pg_intro_light_tint(int line, float rgb[3], float *ambient);
/* 1 si le plan remplace le voile du monde (néon violet) par une lumière de décor. */
PG_API int pg_intro_grade_on(int line);
PG_API void pg_intro_grade_colors(int line, float bg_top[3], float bg_bottom[3],
                           float accent[3], float accent2[3], float fog[3], float light[3],
                           float *fog_density, float *ambient);
PG_API void pg_intro_trail_rgb(int index, float rgb[3]);

/* --- Adversaire ordinateur (démo solo) ---
 * Mode 1 joueur (défaut) : la raquette droite est pilotée par l'ordinateur ;
 * les touches flèches pilotent alors aussi la raquette gauche.
 * Mode 2 joueurs : W A S D (gauche) et flèches (droite). */
PG_API int pg_players(const PgGame *g);
PG_API void pg_set_players(PgGame *g, int players); /* 1 ou 2 ; autre valeur : ignorée */
PG_API void pg_ai_reset(PgGame *g);
PG_API uint32_t pg_ai_keys(PgGame *g, int dt_ms);   /* masque PG_KEY_P2_* à appliquer */
PG_API void pg_ai_limit(PgGame *g);                 /* plafonne la vitesse de la raquette */

/* --- Physique (Priorités du jour) --- */
PG_API void pg_physics_init(PgGame *g);
PG_API void pg_physics_tick(PgGame *g, int dt_ms);

/* --- Menu (Monsieur Bonheur) --- */
PG_API const char *pg_ui(int id);
PG_API int pg_menu_handle(PgGame *g, uint32_t edges);

/* Glyphes 5x7 dans 8 rangées (bit 0 = gauche, rangée 0 = haut).
 * Minuscules et capitales ASCII ont des dessins distincts (hauteur d'x,
 * hampes, jambages). Accents français (é è ê ë à â ç ô û ù ü î ï et
 * capitales) : glyphe dédié (lettre de base + signe), casse conservée.
 * Ligatures œ / Œ : glyphe dédié, jamais replié vers o / O.
 * Les autres diacritiques restent repliés vers leur lettre de base. */
PG_API uint32_t pg_utf8_next(const char **ps);
PG_API int pg_glyph_rows(uint32_t cp, uint8_t rows[8]);
/* Point de code à dessiner après décodage UTF-8 (pg_utf8_next).
 * ASCII imprimable inchangé. Lettres françaises accentuées : le même
 * point de code, pour le glyphe accentué (jamais la lettre nue).
 * Ligatures œ / Œ : le même point de code (jamais o / O).
 * Autres diacritiques : lettre de base, casse conservée.
 * Guillemets / tirets typographiques : équivalent ASCII. Le tiret
 * cadratin U+2014 reste replié vers '-'. Le signe × (U+00D7) se replie vers 'x'.
 * Tout le reste, y compris un octet UTF-8 isolé hors Latin-1 utile : '?'.
 * Ne renvoie jamais 0 pour un point de code non nul. */
PG_API uint32_t pg_glyph_fold(uint32_t cp);

/* ====================== v2 : options, règles, mondes, touches ====================== */

enum { PG_WORLD_NEON = 0, PG_WORLD_ESPACE, PG_WORLD_PLAGE, PG_WORLD_RETRO, PG_WORLD_DISCO, PG_WORLD_COUNT };
enum { PG_AI_FACILE = 0, PG_AI_NORMAL, PG_AI_DIFFICILE, PG_AI_EXPERT, PG_AI_COUNT };
enum { PG_CAM_TROIS_QUARTS = 0, PG_CAM_DERRIERE, PG_CAM_DESSUS, PG_CAM_COTE, PG_CAM_COUNT };

/* Options du menu. Chaque option a une liste finie de valeurs permises. */
enum {
    PG_OPT_PLAYERS = 0, /* 1 ou 2 */
    PG_OPT_AI,          /* PG_AI_* */
    PG_OPT_SIDE,        /* côté du joueur en solo : PG_SIDE_LEFT (loin) / PG_SIDE_RIGHT (près) */
    PG_OPT_SERIES,      /* 1, 3, 5 manches */
    PG_OPT_CAMERA,      /* PG_CAM_* */
    PG_OPT_POINTS,      /* 5, 7, 11, 21 */
    PG_OPT_WINBY2,      /* 0 / 1 */
    PG_OPT_BALLSPEED,   /* 0 lente, 1 normale, 2 rapide */
    PG_OPT_PADDLE,      /* 0 petite, 1 normale, 2 grande */
    PG_OPT_SPIN,        /* 0 / 1 */
    PG_OPT_WORLD,       /* PG_WORLD_* */
    PG_OPT_MUSIC_VOL,   /* 0..10 */
    PG_OPT_SFX_VOL,     /* 0..10 */
    PG_OPT_MUTE,        /* 0 / 1 */
    PG_OPT_PARTICLES,   /* 0 / 1 */
    PG_OPT_TRAIL,       /* 0 / 1 */
    PG_OPT_FULLSCREEN,  /* 0 / 1 : plein écran (tous les états ; bascule utilisateur) */
    PG_OPT_AIM,         /* 0 / 1 : aide de visée (trajectoire prévue) */
    PG_OPT_PADDLE_MODEL,/* 0..5 : modèle de raquette */
    PG_OPT_CAMEO_HOGAN,
    PG_OPT_CAMEO_OZZY,
    PG_OPT_CAMEO_DJ,
    PG_OPT_CAMEO_ALIEN,
    PG_OPT_CAMEO_SAMURAI,
    PG_OPT_CAMEO_LUCHADOR,
    PG_OPT_OZZY_SMOKE,  /* 0 / 1 : fumée cartoonesque de l'arbitre */
    PG_OPT_GFX,         /* PG_GFX_* : Léger / Moyen / Hard as Fuck (local, jamais imposé par l'hôte Netplay) */
    PG_OPT_BALL_PHYSICS,/* 0 : Pong classique (défaut), 1 : ping-pong avec gravité */
    PG_OPT_BALL_COLOR,  /* PG_BALLCOL_* : Auto / Blanc / Jaune fluo / Orange vif / Cyan (local) */
    PG_OPT_REPLAY,      /* 0 / 1 : ralentis de 3 s sur les points (défaut 1) */
    PG_OPT_BLOOM,       /* PG_BLOOM_* : Désactivé / Doux / Normal / Spectacle (local) */
    PG_OPT_CROWD,       /* PG_CROWD_* : Complète / Réduite / Désactivée (local) */
    PG_OPT_SHOW_FPS,    /* 0 / 1 : afficher FPS et Ping dans le HUD (local) */
    PG_OPT_SMASH,       /* 0 / 1 : coup Smash (défaut 0, jeu classique inchangé) */
    PG_OPT_COUNT
};
enum { PG_GFX_LIGHT = 0, PG_GFX_MEDIUM = 1, PG_GFX_HARD = 2 };
enum { PG_BALLCOL_AUTO = 0, PG_BALLCOL_WHITE = 1, PG_BALLCOL_YELLOW = 2, PG_BALLCOL_ORANGE = 3, PG_BALLCOL_CYAN = 4 };
enum { PG_BLOOM_OFF = 0, PG_BLOOM_SOFT = 1, PG_BLOOM_NORMAL = 2, PG_BLOOM_SPECTACLE = 3 };
enum { PG_CROWD_FULL = 0, PG_CROWD_REDUCED = 1, PG_CROWD_OFF = 2 };
PG_API int pg_opt_get(const PgGame *g, int opt);
PG_API int pg_opt_set(PgGame *g, int opt, int value);   /* 1 si la valeur est permise (et appliquée) */
PG_API int pg_opt_step(PgGame *g, int opt, int dir);    /* valeur suivante / précédente ; renvoie la nouvelle */
PG_API int pg_opt_default(int opt);
PG_API const char *pg_opt_name(int opt);
PG_API const char *pg_opt_text(int opt, int value);     /* "" si valeur non permise */
PG_API void pg_ball_color_rgb(const PgGame *g, float out[3]); /* couleur RGB de la balle (Auto haute visibilité ou teinte choisie) */
PG_API float pg_smash_fx(const PgGame *g);              /* 0..1 après un coup Smash réussi */
PG_API int pg_smash_armed(const PgGame *g, int side);   /* 1 si la fenêtre Smash du camp est armée */

/* Règles et séries */
PG_API int pg_rules_target(const PgGame *g);
PG_API int pg_rules_is_win(const PgGame *g, int score, int other);
PG_API float pg_rules_serve_speed(const PgGame *g);
PG_API float pg_rules_max_speed(const PgGame *g);
PG_API float pg_rules_speedup(const PgGame *g);
PG_API float pg_rules_paddle_scale(const PgGame *g);
/* Frein des raquettes : temps caractéristique (s), typiquement 30 ms.
 * Même constante pour le clavier, la souris et la manette. */
PG_API float pg_paddle_coast_tau(void);
PG_API int pg_series_needed(const PgGame *g);
PG_API int pg_series_over(const PgGame *g);
PG_API void pg_match_start(PgGame *g, int new_series); /* lance une manche (nouvelle série si new_series) */

/* Ozzy, l'arbitre (option PG_OPT_CAMEO_OZZY) : il met chaque balle en jeu, premier service compris.
 * Pendant le délai de service, la balle visible est celle qu'il lance : elle part de sa main
 * et se pose exactement sur la balle de service avant le GO (la vraie balle reste immobile).
 * Distinct de l'easter egg texte OZZY de joual.c (#75) : ici c'est l'état de l'arbitre en jeu. */
typedef struct PgOzzy {
    float pos[3];   /* pieds, au bord du filet ; décalé hors de l'axe en caméra de côté */
    float face[2];  /* direction (x, z) normalisée vers le centre de la table */
    float raise;    /* 0 bras baissé … 1 bras levé */
    float toss[3];  /* position de la balle lancée (valide si tossing) */
    int tossing;    /* 1 : dessiner la balle en toss[] à la place de la vraie */
} PgOzzy;
/* 0 si Ozzy est désactivé (out mis à zéro). */
PG_API int pg_ozzy_state(const PgGame *g, PgOzzy *out);
/* Bras : 0 au départ, 1 dès 38 % du délai. u est la progression du service (0..1). */
PG_API float pg_ozzy_raise_at(float u);
/* Sifflet visible : pendant le lancer, et en fin de manche. oz vient d'un pg_ozzy_state réussi. */
PG_API int pg_ozzy_whistle_on(const PgOzzy *oz, int phase);

/* Mondes (couleurs, décor, musique) */
typedef struct PgPalette {
    float bg_top[3], bg_bottom[3];
    float accent[3], accent2[3];
    float floor[3], line[3], wall[3];
    float goal_l[3], goal_r[3];
    float paddle_l[3], paddle_r[3];
    float ball[3];
    float light[3];
    float fog[3];
    float ambient;
    float glow;     /* intensité des néons */
    int backdrop;   /* style du décor = monde */
} PgPalette;
PG_API const char *pg_world_name(int world);
PG_API void pg_world_palette(int world, PgPalette *out);
PG_API float pg_world_bpm(int world);

/* Touches (codes du client : codes clavier macOS par défaut). Action i = bit i de PG_KEY_*. */
enum { PG_ACT_COUNT = 12, PG_BIND_SLOTS = 3 };
#define PG_KEYCODE_NONE 0xFFFF
PG_API void pg_bind_defaults(PgGame *g);
PG_API int pg_bind_get(const PgGame *g, int action, int slot);
/* Assigne keycode ; l'enlève des autres actions. Refusé (0) si « Valider » perdrait sa dernière touche. */
PG_API int pg_bind_set(PgGame *g, int action, int slot, int keycode);
PG_API uint32_t pg_bind_mask(const PgGame *g, const uint16_t *held, int count); /* + PG_KEY_ANY si count > 0 */
PG_API const char *pg_action_name(int action);
PG_API int pg_bind_capturing(const PgGame *g);
PG_API void pg_bind_capture_start(PgGame *g, int action);
PG_API int pg_bind_capture_key(PgGame *g, int keycode);
PG_API void pg_bind_capture_cancel(PgGame *g);

/* Statistiques (sauvegardées avec les préférences) */
enum { PG_STAT_GAMES = 0, PG_STAT_WINS, PG_STAT_LOSSES, PG_STAT_SERIES_WON, PG_STAT_SERIES_LOST, PG_STAT_BEST_RALLY, PG_STAT_COUNT };
PG_API int pg_stat_get(const PgGame *g, int stat);
PG_API const char *pg_stat_name(int stat);
PG_API void pg_stats_reset(PgGame *g);

/* Préférences : texte « clé=valeur; » (options, touches, statistiques). */
PG_API int pg_prefs_save(const PgGame *g, char *buf, int cap); /* longueur écrite, -1 si cap trop petit */
PG_API int pg_prefs_load(PgGame *g, const char *text);         /* nombre d'entrées appliquées */
PG_API int pg_prefs_dirty(const PgGame *g);
PG_API void pg_prefs_clear_dirty(PgGame *g);

/* Menus à pages (écran titre) */
enum { PG_PAGE_MAIN = 0, PG_PAGE_MODE, PG_PAGE_RULES, PG_PAGE_WORLD, PG_PAGE_CONTROLS, PG_PAGE_OPTIONS, PG_PAGE_STATS, PG_PAGE_NET, PG_PAGE_PADDLE, PG_PAGE_CAMEOS, PG_PAGE_RANKING, PG_PAGE_ARENA, PG_PAGE_BOARD, PG_PAGE_IDENTITY, PG_PAGE_COUNT };
enum { PG_ITEM_PLAY = 0, PG_ITEM_PAGE, PG_ITEM_OPTION, PG_ITEM_BIND, PG_ITEM_RESET_BINDS, PG_ITEM_RESET_STATS, PG_ITEM_STAT, PG_ITEM_WORLD, PG_ITEM_BACK, PG_ITEM_NET, PG_ITEM_PADDLE, PG_ITEM_INFO, PG_ITEM_QUIT /* « Quitter » : lève pg_pause_take_quit_request */,
       PG_ITEM_TOURNAMENT /* « Tournoi des nations » : lève pg_menu_take_tournament_request */,
       PG_ITEM_REPLAY /* « Revoir l'intro » : relance la cinématique depuis le menu avec pg_intro_start */,
       PG_ITEM_IDENT /* nom et pays : 0 nom, 1 lettre, 2 ajouter, 3 effacer, 4 pays, 5 confirmer */ };

/* Classement des joueurs (top 10 local + cache du classement mondial).
 * score = (points du joueur × difficulté) + manches gagnées × 50
 *   solo Facile ×1, Normal ×3/2, Difficile ×2, Expert ×5/2 ; deux joueurs ×1.
 * Division entière. Joueur nommé = camp humain en solo, joueur 1 à deux.
 * Fichier JSON version 1. Un texte corrompu est refusé : la mémoire ne bouge pas. */
#define PG_LB_CAP 10
#define PG_LB_HIST_CAP 24
typedef struct PgLbSlot {
    char name[40];
    char country[8];
    int score;
    int wins, losses, played, sets;
    int best_rally;
} PgLbSlot;
typedef struct PgLbMatch {
    char name[40];
    char country[8];
    int score, won, sets_won, sets_lost, points_for, points_against;
    int rallies, best_rally;
    long long ts;
} PgLbMatch;
typedef struct PgLbSubmit {
    char name[40];
    char country[8];
    int score, won, sets_won, sets_lost, points_for, points_against, duration_ms;
    long long ts;
} PgLbSubmit;
PG_API int pg_lb_name_ok(const char *name);
PG_API int pg_lb_country_ok(const char *code);
PG_API int pg_lb_country_count(void);
PG_API const char *pg_lb_country_code(int i);
PG_API const char *pg_lb_country_label(int i);
PG_API const char *pg_lb_name(const PgGame *g);
PG_API const char *pg_lb_country(const PgGame *g);
PG_API const char *pg_lb_country_name(const PgGame *g);
PG_API const char *pg_lb_glyph(const PgGame *g);
PG_API const char *pg_lb_hint(const PgGame *g);
PG_API const char *pg_lb_formula(void);
PG_API int pg_lb_score(int points_for, int players, int ai_level, int sets_won);
PG_API int pg_lb_offer(PgGame *g, const char *name, const char *country,
                int score, int won, int sets_won, int sets_lost,
                int points_for, int points_against, int duration_ms);
PG_API int pg_lb_local_count(const PgGame *g);
PG_API int pg_lb_remote_count(const PgGame *g);
PG_API int pg_lb_local_at(const PgGame *g, int i, PgLbSlot *out);
PG_API int pg_lb_view_is_remote(const PgGame *g);
PG_API int pg_lb_view_count(const PgGame *g);
PG_API int pg_lb_view_at(const PgGame *g, int i, PgLbSlot *out);
PG_API int pg_lb_view_fields(const PgGame *g, int i, const char **name, const char **country,
                      int *score, int *wins, int *losses, int *played);
PG_API void pg_lb_remote_begin(PgGame *g);
PG_API int pg_lb_remote_add(PgGame *g, const char *name, const char *country,
                     int score, int wins, int losses, int played, int sets);
PG_API void pg_lb_remote_end(PgGame *g);
PG_API int pg_lb_pending(const PgGame *g);
PG_API int pg_lb_take_pending(PgGame *g, PgLbSubmit *out);
PG_API int pg_lb_dirty(const PgGame *g);
PG_API void pg_lb_clear_dirty(PgGame *g);
PG_API int pg_lb_ident_step(PgGame *g, int what, int dir);
PG_API int pg_lb_name_row(const PgGame *g);
PG_API int pg_lb_name_edit(PgGame *g, int ch);
PG_API int pg_lb_ident_activate(PgGame *g, int what);
PG_API int pg_lb_canonical(const PgLbSubmit *s, char *buf, int cap);
PG_API int pg_lb_hmac_hex(const char *key, const char *msg, char *hex, int cap);
PG_API int pg_lb_pack(const PgLbSubmit *s, const char *key, char *json, int jcap, char *hex, int hcap);
PG_API int pg_lb_hist_count(const PgGame *g);
PG_API int pg_lb_hist_at(const PgGame *g, int i, PgLbMatch *out);
PG_API int pg_lb_export(const PgGame *g, char *buf, int cap);
PG_API int pg_lb_import(PgGame *g, const char *text);
PG_API int pg_lb_merge_import(PgGame *g, const char *text);
/* Charge le classement UTF-8 et fusionne <path>.bak sans jamais modifier la sauvegarde.
 * Un fichier illisible est renommé <path>.bad-AAAAMMJJ-HHMMSS (suffixe unique).
 * 0 : chargé ou absent ; 1 : fichier illisible mis de côté ; -1 : ne pas écraser le fichier actuel. */
PG_API int pg_lb_load_file(PgGame *g, const char *path);
/* Export dynamique : l'appelant libère avec pg_lb_export_free(). NULL en cas d'échec. */
PG_API char *pg_lb_export_alloc(const PgGame *g, int *len);
PG_API void pg_lb_export_free(char *buf);
PG_API int pg_lb_sha256_selftest(void);
PG_API int pg_menu_page(const PgGame *g);
PG_API const char *pg_menu_page_title(int page);
PG_API int pg_menu_count(const PgGame *g);
PG_API int pg_menu_cursor(const PgGame *g);
PG_API int pg_menu_kind(const PgGame *g, int i);
PG_API int pg_menu_arg(const PgGame *g, int i);
PG_API const char *pg_menu_label(const PgGame *g, int i);
PG_API const char *pg_menu_value(PgGame *g, int i); /* tampon interne, valide jusqu'au prochain appel pour i */

/* Adversaire : réglages par niveau (exposés pour les tests). */
PG_API int pg_ai_side(const PgGame *g);
PG_API void pg_ai_params(int level, int *react_ms, float *vmax, float *err, int *predict);

/* Musique procédurale (originale, synthétisée) et pulsation pour l'image. */
PG_API float pg_audio_beat(PgGame *g);          /* 0..1, 1 au moment du temps fort */
PG_API float pg_audio_bpm(const PgGame *g);     /* tempo du monde courant, 120 si g est nul */

/* Photo du point, prise avant la remise à zéro de l'échange. */
typedef struct PgPointSnap {
    int rally;
    float ball_speed;
    int game_point;
    int match_point;
    int comeback;
} PgPointSnap;
PG_API void pg_point_snap(const PgGame *g, PgPointSnap *out);
PG_API int pg_audio_music_on(const PgGame *g);
/* Tempo du monde courant (A13). Déclaration plus haut. */
/* 1 : le client (AudioDirector macOS) joue la musique. Le cœur garde le tempo pour pg_audio_beat
 * et n'écrit plus le bus musique (pas de double avec les platines). 0 : musique du cœur. */
PG_API void pg_audio_set_external_music(PgGame *g, int on);

/* ====================== Manette et souris (v2) ====================== */
/* Manette (DualSense ou autre « extended gamepad ») : état brut -> masque d'actions.
 * Joystick gauche (zone morte 0,2) et croix -> déplacements du joueur 1 ;
 * A (X sur DualSense) -> Valider ; B (rond) -> Retour ; Options (menu) -> Pause.
 * Jamais d'action pendant une capture de touche, et Valider est retiré sur une
 * ligne « touche » du menu Contrôles (la manette ne lance jamais de capture). */
enum { PG_PAD_UP = 1, PG_PAD_DOWN = 2, PG_PAD_LEFT = 4, PG_PAD_RIGHT = 8,
       PG_PAD_A = 16, PG_PAD_B = 32, PG_PAD_MENU = 64 };
#define PG_PAD_DEADZONE 0.2f
PG_API uint32_t pg_pad_mask(const PgGame *g, float stick_x, float stick_y, unsigned buttons);

/* Souris / trackpad : cible de la raquette du joueur 1 en coordonnées du terrain
 * (x, y sur le plan de la raquette). on = 0 : la souris ne pilote plus. La raquette
 * suit la cible à la vitesse normale (mêmes touches virtuelles que le clavier) ;
 * une touche de direction tenue a priorité. */
PG_API void pg_pointer_set(PgGame *g, int on, float x, float y);
PG_API int pg_pointer_active(const PgGame *g);
PG_API int pg_human_side(const PgGame *g); /* raquette du joueur 1 (solo : option ; à 2 : gauche) */
/* Menu à la souris : le survol choisit la ligne (ignoré pendant une capture). */
PG_API int pg_menu_set_cursor(PgGame *g, int i);
/* Menu de pause (Échap en jeu) : Reprendre / Menu principal / Quitter le jeu.
 * Haut/Bas ou Gauche/Droite : choisir ; Entrée : valider ; Échap ou P : reprendre.
 * « Quitter le jeu » ne quitte pas : il lève une demande que le client lit
 * (pg_pause_take_quit_request) pour ouvrir la confirmation de sortie. */
enum { PG_PAUSE_RESUME = 0, PG_PAUSE_MAIN, PG_PAUSE_QUIT, PG_PAUSE_COUNT };
PG_API int pg_pause_cursor(const PgGame *g);
PG_API int pg_pause_set_cursor(PgGame *g, int i);
PG_API const char *pg_pause_label(int i);
PG_API int pg_menu_take_tournament_request(PgGame *g); /* 1 une seule fois quand « Tournoi des nations » est validé au menu principal */
PG_API int pg_pause_take_quit_request(PgGame *g); /* 1 une seule fois par demande (pause ou bouton « Quitter » du menu) */

/* NULL : nombre de sommets d'une sphère UV (stacks x slices). */
PG_API int pg_mesh_sphere(PgVert *out, int cap, int stacks, int slices);

/* Aide de visée : points de la trajectoire prévue après le coup du joueur
 * (rebonds murs / raquette adverse, sans aller jusqu'au but, au plus 2 rebonds).
 * 0 si l'option est off, si la balle ne s'approche pas, ou si elle raterait. */
enum { PG_AIM_MAX = 48 };
PG_API int pg_aim_path(const PgGame *g, float out[][3], int cap);


/* Matrices colonne-majeur. Perspective : NDC z dans [0, 1] (Metal et D3D). */
PG_API void pg_mat4_perspective(float m[16], float fov_deg, float aspect, float znear, float zfar);
PG_API void pg_mat4_look_at(float m[16], const float eye[3], const float target[3], const float up[3]);
PG_API void pg_mat4_mul(float out[16], const float a[16], const float b[16]);
PG_API void pg_mat4_trs(float m[16], float tx, float ty, float tz,
                 float rot_x, float rot_y, float rot_z,
                 float sx, float sy, float sz);

/* NULL : renvoie le nombre de sommets requis. Triangles CCW, cube centré, demi-taille 0.5. */
PG_API int pg_mesh_cube(PgVert *out, int cap);

PG_API void pg_audio_render(PgGame *g, int sample_rate, int frames);
PG_API int pg_audio_read(PgGame *g, float *interleaved_stereo, int frames);
PG_API int pg_audio_queued(PgGame *g);

/* Sons d'interface et de service, synthétisés. N'enfile pas pg_poll_event. */
enum {
    PG_AUD_MENU_MOVE = 0, /* navigation d'un curseur */
    PG_AUD_MENU_OK   = 1, /* validation */
    PG_AUD_MENU_BACK = 2, /* retour / annulation */
    PG_AUD_SERVE_3   = 3,
    PG_AUD_SERVE_2   = 4,
    PG_AUD_SERVE_1   = 5,
    PG_AUD_SERVE_GO  = 6,
    PG_AUD_BRIEF     = 7, /* page de briefing, feuilletage d'arène */
    PG_AUD_OZZY_WHISTLE = 8 /* sifflet d'arbitre : départ et fin de match */
};
PG_API void pg_audio_ui(PgGame *g, int kind);

/* Sons synthétisés de Nibbles 3D. N'enfile pas pg_poll_event.
 * Même contrat que pg_audio_ui : sourdine et SFX_VOL, jeu nul ignoré. */
enum {
    PG_AUD_NIB_EAT   = 0, /* chauve-souris / cible mangée */
    PG_AUD_NIB_DIE   = 1, /* collision, perte de vie */
    PG_AUD_NIB_LEVEL = 2, /* niveau terminé */
    PG_AUD_NIB_INTRO = 3  /* jingle d'intro Nibbles */
};
PG_API void pg_audio_nibbles(PgGame *g, int kind);

/* Crochets du lecteur WAV ponctuel. NULL = aucun. La synthèse du cœur reste
 * le repli tant que pg_audio_set_sfx_replace n'a pas marqué le créneau. */
enum {
    PG_SFX_REP_HIT_PAD = 0,
    PG_SFX_REP_HIT_WALL,
    PG_SFX_REP_SCORE,
    PG_SFX_REP_GAMEOVER,
    PG_SFX_REP_MENU_OK,
    PG_SFX_REP_MENU_BACK,
    PG_SFX_REP_SERVE_GO,
    PG_SFX_REP_NIB_EAT,
    PG_SFX_REP_NIB_DIE,
    PG_SFX_REP_NIB_LEVEL,
    PG_SFX_REP_HIT_TABLE,
    PG_SFX_REP_COUNT
};
PG_API void pg_audio_set_sfx_hooks(void (*event_fn)(int type, int a, int b),
                            void (*ui_fn)(int kind),
                            void (*nibbles_fn)(int kind));
PG_API void pg_audio_set_sfx_replace(int slot, int on);
/* 1 tant que le clip d'intro ElevenLabs joue : coupe pg_intro_mix.
 * 0 par défaut : les tests du cœur gardent la nappe synthétisée. */
PG_API void pg_audio_set_intro_clip_playing(int on);

PG_API const char *pg_build_id(void);

/* Crochets de test. Les clients n'ont pas à s'en servir. */
PG_API void pg_debug_begin_play(PgGame *g);
/* Arme le compte à rebours de service (comme après un point). Crochet de test. */
PG_API void pg_debug_arm_serve(PgGame *g, int toward);
PG_API void pg_debug_set_phase(PgGame *g, int phase);
PG_API int pg_debug_check(const PgGame *g);
PG_API void pg_debug_force_score(PgGame *g, int side);
PG_API void pg_debug_force_over(PgGame *g);

/* Personnages jouables (30) — source : design/characters/characters.json.
 * Le client Mac « Hard as Fuck » les habille avec une texture2DArray (une tranche chacun). */
enum { PG_CHAR_COUNT = 30, PG_CHAR_RANDOM = 30 };
typedef struct PgCharBody {
    float height, leg_ratio, torso, shoulder, head, bulk;
} PgCharBody;
typedef struct PgCharInfo {
    int id;
    const char *name, *first, *last, *origin;
    const char *gait, *expression, *move, *outfit;
    const char *region, *country, *flag, *portrait;
    PgCharBody body;
    const char *hat, *hair, *glasses, *beard;
    int scarf, left_handed;
    float view_yaw;
    unsigned neon, accent, paddle_hex;
} PgCharInfo;
PG_API int pg_char_count(void);
PG_API const PgCharInfo *pg_char_get(int index);
PG_API const char *pg_char_name(int index);
PG_API void pg_char_rgb(unsigned hex, float out[3]);
PG_API int pg_char_id(const PgGame *g, int side);
PG_API int pg_char_cursor(const PgGame *g);
PG_API int pg_char_picking(const PgGame *g);
PG_API int pg_char_set_cursor(PgGame *g, int i);
PG_API void pg_char_set(PgGame *g, int side, int index);
PG_API void pg_char_begin_select(PgGame *g);
PG_API int pg_char_confirm(PgGame *g);
PG_API int pg_char_handle(PgGame *g, uint32_t edges);
PG_API int pg_debug_cycle_chars(PgGame *g, int *unique_names, int *unique_colors);
PG_API float pg_char_hit(const PgGame *g, int side);
PG_API const char *pg_paddle_model_name(int model);
PG_API const char *pg_paddle_model_stats(int model); /* tampon court, stats affichées */

/* Réseau (protocole hôte-autorité, pas de serveur public) */
enum { PG_NET_OFF = 0, PG_NET_HOST = 1, PG_NET_CLIENT = 2, PG_NET_VERSION = 1, PG_NET_PORT_DEFAULT = 47474 };
enum { PG_NET_FEAT_V1 = 1, PG_NET_FEAT_ARENA = 2, PG_NET_FEAT_BALLPHYS = 4, PG_NET_FEAT_SMASH = 8 }; /* HELLO : salle/usure, choix de physique, Coup Smash */
enum {
    PG_NET_P1_MOVE = 0x0Fu, PG_NET_P2_MOVE = 0xF0u,
    PG_NET_REMOTE_KEYS = 0xF0u
};
typedef struct PgNetInput {
    uint32_t seq, keys;
    float paddle_x, paddle_y;
    int ptr_on, char_id, paddle_model;
} PgNetInput;
typedef struct PgNetSnap {
    uint32_t tick, ack_seq;
    float ball[3], ball_vel[3], ball_spin[2];
    float paddle_l[3], paddle_r[3];
    float paddle_vel_l[2], paddle_vel_r[2];
    int16_t score_l, score_r, games_l, games_r, phase, rally;
    uint8_t char_l, char_r, paddle_model, events, series_done;
    uint8_t serve_units; /* serve_ms / 4, octet déjà réservé dans le paquet */
    uint8_t ball_physics; /* si négocié : 0 Pong classique, 1 ping-pong */
    uint8_t ball_features; /* octet réservé : bits de physique de l'hôte */
    int ext;             /* 1 : extension capacité ARENA présente */
    int arena;           /* salle de l'hôte, 0..26 */
    int wall_wear[4];    /* usure PG_WALL_* de l'hôte */
} PgNetSnap;
typedef struct PgNetWelcome {
    uint32_t seed;
    int side, char_id, paddle_model, ok;
    int opt[64];
    int arena;           /* -1 : absent (vieux paquet) ; sinon salle de l'hôte */
} PgNetWelcome;
PG_API uint32_t pg_net_feat_local(void);
PG_API void pg_net_set_peer_feat(PgGame *g, uint32_t feat);
PG_API uint32_t pg_net_peer_feat(const PgGame *g);
PG_API int pg_net_pack_hello(uint8_t *out, int cap, uint32_t feat);
PG_API int pg_net_unpack_hello(const uint8_t *p, int n, uint32_t *feat);
PG_API int pg_net_pack_welcome(uint8_t *out, int cap, const PgNetWelcome *w);
PG_API int pg_net_unpack_welcome(const uint8_t *p, int n, PgNetWelcome *w);
PG_API int pg_net_pack_input(uint8_t *out, int cap, const PgNetInput *in);
PG_API int pg_net_unpack_input(const uint8_t *p, int n, PgNetInput *in);
PG_API int pg_net_pack_snap(uint8_t *out, int cap, const PgNetSnap *s);
PG_API int pg_net_unpack_snap(const uint8_t *p, int n, PgNetSnap *s);
PG_API int pg_net_pack_ping(uint8_t *out, int cap, uint32_t t_ms, int pong);
PG_API int pg_net_unpack_ping(const uint8_t *p, int n, uint32_t *t_ms, int *pong);
PG_API int pg_net_pack_bye(uint8_t *out, int cap);
PG_API int pg_net_is_bye(const uint8_t *p, int n);
PG_API int pg_net_pkt_type(const uint8_t *p, int n);
PG_API int pg_net_room_encode(const char *ipv4, int port, char *out, int cap);
PG_API int pg_net_room_decode(const char *code, char *ip, int ip_cap, int *port);
PG_API void pg_net_capture_snap(const PgGame *g, PgNetSnap *s);
PG_API void pg_net_apply_snap(PgGame *g, const PgNetSnap *s);
PG_API void pg_net_set_remote_input(PgGame *g, const PgNetInput *in);
/* Entrée du client réseau : touches (bits J2), pointeur, personnage et modèle de raquette. seq : à renseigner par l'appelant. */
PG_API void pg_net_local_input(const PgGame *g, uint32_t keys, PgNetInput *in);
PG_API void pg_net_set_role(PgGame *g, int role);
PG_API int pg_net_role(const PgGame *g);
PG_API int pg_net_ping_ms(const PgGame *g);
PG_API void pg_net_set_ping(PgGame *g, int ms);
PG_API void pg_net_set_peer(PgGame *g, int ok);
PG_API int pg_net_peer_ok(const PgGame *g);
PG_API int pg_net_loopback_test(int duration_ms, int latency_ms, int loss_pct, char *err, int err_cap);
/* 0 = en-tête acceptable, 1 = trop court, 2 = magie, 3 = version, 4 = longueur. */
PG_API int pg_net_header_problem(const uint8_t *p, int n);
/* Texte saisi (code ou IP). ch > 0 ajoute, 8 ou 127 efface, 0 vide le champ. */
PG_API int pg_net_join_edit(PgGame *g, int ch);
/* 1 si le curseur est sur « Rejoindre par code ou IP ». */
PG_API int pg_net_code_row(const PgGame *g);
/* Décode un code, « a.b.c.d » ou « a.b.c.d:port ». Message français si err != NULL. */
PG_API int pg_net_join_target(const char *text, char *ip, int ip_cap, int *port, char *err, int err_cap);
PG_API void pg_net_set_status(PgGame *g, const char *text);
PG_API const char *pg_net_status(const PgGame *g);
PG_API void pg_net_set_public(PgGame *g, const char *ip);
PG_API const char *pg_net_public(const PgGame *g);
PG_API void pg_net_apply_welcome(PgGame *g, const PgNetWelcome *w);

/* Classement mondial (Elo) */
PG_API void pg_rank_init(PgGame *g);
PG_API void pg_rank_sort(PgGame *g);
PG_API void pg_rank_record_match(PgGame *g, int char_index, int player_won);
PG_API int pg_rank_apply_elo(int elo, int opp, int win, int k);
PG_API int pg_rank_elo_expected_i(int elo, int opp);
PG_API int pg_rank_of_char(const PgGame *g, int index);
PG_API int pg_rank_of_player(const PgGame *g);
PG_API int pg_rank_player_elo(const PgGame *g);
PG_API int pg_rank_player_points(const PgGame *g);
PG_API int pg_rank_player_delta(const PgGame *g);
PG_API int pg_rank_opp_delta(const PgGame *g);
PG_API int pg_rank_char_elo(const PgGame *g, int index);
PG_API int pg_rank_char_points(const PgGame *g, int index);
PG_API int pg_rank_entry(const PgGame *g, int pos, int *is_player, int *char_index, int *elo, int *points);
PG_API int pg_rank_view_entry(const PgGame *g, int pos, int *is_player, int *char_index, int *elo, int *points);
PG_API void pg_rank_set_player_elo(PgGame *g, int elo);
PG_API void pg_rank_set_char_elo(PgGame *g, int index, int elo);
enum { PG_RANK_SORT_RANK = 0, PG_RANK_SORT_ELO, PG_RANK_SORT_POINTS, PG_RANK_SORT_NAME };
PG_API void pg_rank_set_sort(PgGame *g, int mode);

/* Arènes de ligue (27 régions). */
enum { PG_ARENA_COUNT = 27 };
PG_API int pg_arena_count(void);
PG_API const char *pg_arena_name(int i);
PG_API const char *pg_arena_region(int i);
PG_API const char *pg_arena_country(int i);
PG_API const char *pg_arena_flag(int i);
PG_API const char *pg_arena_style(int i);
PG_API const char *pg_arena_condition(int i);
PG_API const char *pg_arena_lore(int i);
PG_API unsigned pg_arena_seed(int i);
PG_API int pg_arena_kit(int i);
/* Usure d'entretien 0..1 : pays riches plus bas, pays en développement plus haut. */
PG_API float pg_arena_wear(int arena);
/* 1 si ce tick a intégré la balle avec NVIDIA PhysX, 0 si le cœur a simulé. */
PG_API int pg_physx_active(void);
/* Démarre PhysX tout de suite. 1 si le moteur processeur est prêt. */
PG_API int pg_physx_boot(void);
PG_API int pg_arena_for_char(int index);
PG_API int pg_arena_choice(const PgGame *g);
PG_API void pg_arena_set_choice(PgGame *g, int sel); /* -1 = auto (région de l'adversaire) */
PG_API int pg_arena_current(const PgGame *g);
PG_API void pg_arena_begin_pick(PgGame *g);
PG_API int pg_arena_cursor(const PgGame *g);
PG_API void pg_arena_step(PgGame *g, int dir);
PG_API void pg_arena_goto(PgGame *g, int cursor); /* 0 = auto, 1..27 (tests / captures) */
PG_API void pg_menu_open_arena(PgGame *g); /* ouvre la page « Choisir l'arène » du menu (aussi pour les tests) */ /* -1 / +1, 0=auto puis 1..27 */
PG_API void pg_briefing_begin(PgGame *g);
PG_API void pg_transit_begin(PgGame *g);
PG_API void pg_briefing_finish(PgGame *g);
PG_API int pg_briefing_handle(PgGame *g, uint32_t edges);
PG_API void pg_briefing_tick(PgGame *g, int dt_ms);
PG_API int pg_briefing_pages(void);
PG_API int pg_briefing_page_index(const PgGame *g);
PG_API const char *pg_briefing_title(int page);
PG_API const char *pg_briefing_page(int page);
PG_API const char *pg_briefing_match_text(PgGame *g);
PG_API int pg_transit_ms(const PgGame *g);
enum { PG_TRANSIT_DURATION_MS = 3500 };
PG_API int pg_rank_sort_mode(const PgGame *g);

/* Actions menu réseau */
enum { PG_NET_ACT_HOST = 0, PG_NET_ACT_LAN, PG_NET_ACT_CODE, PG_NET_ACT_CANCEL, PG_NET_ACT_PASTE, PG_NET_ACT_JOIN };
PG_API void pg_net_menu_set_host_info(PgGame *g, const char *ip, int port, const char *code);
PG_API void pg_net_menu_set_lan(PgGame *g, int index, const char *name, const char *addr);
PG_API void pg_net_menu_clear_lan(PgGame *g);
PG_API int pg_net_lan_count(const PgGame *g);
PG_API const char *pg_net_lan_addr(const PgGame *g, int index);
PG_API const char *pg_net_host_code(const PgGame *g);
PG_API void pg_net_set_join_text(PgGame *g, const char *text);
PG_API const char *pg_net_join_text(const PgGame *g);
PG_API int pg_net_menu_action(const PgGame *g); /* dernière action choisie, -1 sinon */
PG_API void pg_net_menu_ack(PgGame *g);


/* ---------- Tournoi inter-pays (séries façon LNH) ---------- */
typedef struct {
    int hi, lo;        /* têtes de série (0 = première) ; hi = mieux classé */
    int w_hi, w_lo;    /* victoires de match dans la série */
    int done;
    int winner;        /* tête de série gagnante, -1 en cours */
} PgTourSeries;
typedef struct {
    int size;          /* 8 ou 16 */
    int rounds;        /* 3 ou 4 */
    int wins_needed;   /* 1..4 (3 = meilleur de 5) */
    int team[16];      /* arène (pays/région) de chaque tête de série */
    int player;        /* tête de série du joueur, -1 = aucun */
    unsigned seed;
    int round;
    PgTourSeries s[4][8];
    int champion;      /* tête de série championne, -1 en cours */
} PgTour;
PG_API void pg_tour_init(PgTour *t, int size, int wins_needed, const int *arenas, int player_seed, unsigned seed);
PG_API int pg_tour_series_count(const PgTour *t, int round);
PG_API int pg_tour_game_host(const PgTour *t, int round, int k, int game_no); /* tête de série qui reçoit le match n (1..) */
PG_API int pg_tour_next_host(const PgTour *t, int round, int k);
PG_API int pg_tour_player_series(const PgTour *t);   /* série du joueur dans la ronde courante, -1 si aucune */
PG_API int pg_tour_player_alive(const PgTour *t);
PG_API int pg_tour_record(PgTour *t, int round, int k, int hi_won); /* 1 si la série se termine */
PG_API int pg_tour_sim_game(const PgTour *t, int round, int k);     /* 1 si le mieux classé gagnerait (déterministe) */
PG_API void pg_tour_sim_round(PgTour *t);  /* simule les séries IA contre IA de la ronde courante */
PG_API int pg_tour_round_done(const PgTour *t);
PG_API int pg_tour_advance(PgTour *t);
PG_API void pg_tour_sim_all(PgTour *t);
/* Sérialisation texte du tableau (PGT1). save : octets écrits, -1 si trop petit.
 * load : 1 si le tampon décrit un tournoi cohérent. */
PG_API int pg_tour_save(const PgTour *t, char *buf, int cap);
PG_API int pg_tour_load(PgTour *t, const char *text);

/* ---------- CNO du tennis de table olympique (1988-2024), pour le pongiste du menu Échap ---------- */
PG_API int pg_noc_count(void);
PG_API const char *pg_noc_code(int i);
PG_API const char *pg_noc_name(int i);
PG_API int pg_noc_colors(int i, unsigned out[3]); /* renvoie 2 ou 3 */
PG_API int pg_noc_pick(unsigned *state, int prev); /* jamais prev deux fois de suite */

/* Atlas des drapeaux, même ordre que pg_noc_* . RGBA8, proportions du fichier officiel. */
PG_API int pg_flag_count(void);
PG_API float pg_flag_aspect(int i);                              /* largeur / hauteur, 0 si invalide */
PG_API int pg_flag_uv(int i, float uv[4]);                       /* u0, v0, u1, v1 ; v0 = haut de l'image */
PG_API int pg_flag_index_for_slot(unsigned seed, int slot);      /* permutation : slot, slot+1, … couvrent tout */
PG_API int pg_flag_size(int i, int *w, int *h);
PG_API int pg_flag_pixel(int i, int x, int y, unsigned char rgba[4]);
/* Copie l'atlas RGBA8. *rgba reçoit un tampon alloué, à libérer avec pg_flag_copy_free.
 * Le pointeur n'est pas l'atlas interne : il reste valide après le retour, sans verrou. */
PG_API int pg_flag_atlas(int *w, int *h, const unsigned char **rgba);
PG_API void pg_flag_copy_free(const unsigned char *copy);
PG_API void pg_flag_atlas_release(void); /* libère les pixels CPU internes ; UV et dimensions restent valides */
/* 1 si ce siège porte un drapeau de foule, même règle que le Mac. Écrit l'index 0..108. */
PG_API int pg_crowd_seat_flag(unsigned seed, int seat_index, int *noc);
/* Drapeau d'un siège déjà dessiné. full_detail = 1 en Hard (crowdFullDetail Mac).
 * *noc : index atlas, ou -1 si le Mac dessine des bandes (Uruguay, Géorgie, Malte).
 * *foule_id : 0 drapeau d'atlas ordinaire, sinon le drapeau FouleNod 1..8.
 * *big : 1 pour la poche et la vitrine. *scale_one : 1 si le Mac force l'échelle à 1. */
PG_API int pg_crowd_seat_drawn_flag(unsigned seed, int arena, int seat_index, int full_detail,
                             int *noc, int *foule_id, int *big, int *scale_one);

/* ---------- Soutien de la foule (crowdSupport) ---------- */
enum { PG_DISC_PINGPONG = 0, PG_DISC_TENNIS, PG_DISC_PADEL, PG_DISC_PLAGE, PG_DISC_BADMINTON, PG_DISC_COUNT };
typedef struct PgCrowdIn {
    int host_arena, arena_l, arena_r;   /* salle en cours ; salle (région) de chaque camp, -1 si inconnue */
    int discipline;                     /* PG_DISC_* */
    int round, rounds;                  /* ronde du tournoi (0 = première), nombre de rondes ; 0/1 hors tournoi */
    int series_l, series_r, wins_needed;/* état de la série */
    int score_l, score_r;
} PgCrowdIn;
typedef struct PgCrowdOut {
    float share_l;    /* part des fans du camp gauche avec l'effet du score (0,15…0,85) */
    float base_l;     /* part figée pour la partie (allégeances), sans le score */
    float intensity;  /* ferveur 0…1 */
    float popularity; /* popularité de la discipline dans la salle hôte */
} PgCrowdOut;
PG_API int pg_crowd_discipline_for_model(int model);
PG_API float pg_crowd_popularity(int arena, int disc);
PG_API float pg_crowd_popularity_country(const char *cc, int disc);
PG_API float pg_crowd_affinity(int host, int arena);
PG_API const char *pg_arena_country_code(int arena);         /* « US », « MX », « RU », « CA » ; "" si inconnue */
PG_API float pg_crowd_host_popularity(int arena, int disc);  /* 75 % région + 25 % pays hôte */
PG_API void pg_crowd_compute(const PgCrowdIn *in, PgCrowdOut *out);
/* Facultatif : le client pousse le PgCrowdOut déjà calculé (tournoi).
 * NULL retire la surcharge : le cœur reprend la branche hors tournoi.
 * Sans appel, le cœur calcule lui-même (arènes des personnages, série, score). */
PG_API void pg_audio_set_crowd(PgGame *g, const PgCrowdOut *out);
PG_API int pg_crowd_fan_side(unsigned seed, int index, float base_l);
/* La foule locale (affinité stricte avec la salle) est 1,35× plus agitée
 * et plus bruyante que l'adversaire. Site neutre : 1 des deux côtés. */
#define PG_CROWD_LOCAL_AGITATION 1.35f
PG_API float pg_crowd_local_agitation(int host, int arena_l, int arena_r, int side);
PG_API void pg_crowd_local_mix(int host, int arena_l, int arena_r, float share_l, float *loud, float *pan_share);
/* Le client (tournoi compris) dit quel camp est à la maison pour le lit audio. */
PG_API void pg_audio_set_crowd_sides(PgGame *g, int host, int arena_l, int arena_r);
PG_API int pg_arena_geo(int i, float *lat, float *lon); /* latitude / longitude réelles (degrés) */

/* Profils d'arène (port de la PR #9, adaptés aux 27 salles actuelles). */
enum { PG_MOOD_CALM = 0, PG_MOOD_WARM = 1, PG_MOOD_LOUD = 2, PG_MOOD_FRENZIED = 3, PG_MOOD_COUNT = 4 };
enum {
    PG_CULTURE_HOCKEY = 0, PG_CULTURE_BASEBALL, PG_CULTURE_FOOTBALL, PG_CULTURE_BASKET,
    PG_CULTURE_SOCCER, PG_CULTURE_BOXING, PG_CULTURE_TENNIS, PG_CULTURE_SKI,
    PG_CULTURE_RODEO, PG_CULTURE_COUNT
};
enum {
    PG_BALLFX_NEON = 0, PG_BALLFX_DUST, PG_BALLFX_ICE, PG_BALLFX_FIRE,
    PG_BALLFX_OCEAN, PG_BALLFX_GOLD, PG_BALLFX_SNOW, PG_BALLFX_PALM, PG_BALLFX_COUNT
};
enum { PG_WALL_SIDE_L = 0, PG_WALL_SIDE_R = 1, PG_WALL_FLOOR = 2, PG_WALL_CEIL = 3, PG_WALL_COUNT = 4 };
/* Tension d'échange. Bits, hors de la file pg_poll_event. */
enum {
    PG_TENSION_NONE = 0,
    PG_TENSION_LONG_RALLY = 1,
    PG_TENSION_TIED = 2,
    PG_TENSION_MATCH_BALL = 4
};
PG_API int pg_arena_mood(int arena);                 /* PG_MOOD_* */
PG_API int pg_arena_culture(int arena);              /* PG_CULTURE_* */
PG_API int pg_arena_ball_fx(int arena);              /* PG_BALLFX_* */
PG_API const char *pg_mood_name(int id);
PG_API const char *pg_culture_name(int id);
PG_API const char *pg_ball_fx_name(int id);
PG_API void pg_ball_country_tint(int arena, float rgb[3]); /* teinte de balle selon le pays de la salle */
PG_API void pg_ball_fx_tint(int arena, float rgb[3]);      /* teinte de traînée selon l'effet de salle */
PG_API int pg_wall_wear(const PgGame *g, int wall);  /* impacts cumulés, 0 si inconnu */
PG_API void pg_wall_wear_reset(PgGame *g);
PG_API float pg_wall_wear_level(const PgGame *g, int wall); /* 0..1, même courbe sur Mac, Windows et Linux */
PG_API int pg_tension_flags(const PgGame *g);        /* bits PG_TENSION_* en cours */
PG_API int pg_tension_take(PgGame *g);               /* fronts montés depuis le dernier take, puis 0 */
PG_API const char *pg_tension_text(int flags);       /* libellé HUD, "" si aucun */
PG_API float pg_dust_hiss_gain(const PgGame *g);     /* 0 hors jeu / sourdine ; plus fort en salle poussière */
PG_API void pg_dust_hiss_mix(PgGame *g, float *stereo, int frames, int rate);

/* ---------- Gradins ----------
 * Même grille pour Léger, Moyen et Hard as Fuck.
 * Chaque rang est une marche plane. Les rangs reculent de PG_STAND_ROW_DEPTH
 * et montent de pg_stand_riser() = profondeur × tan(25°), donc le râteau
 * de la tribune est 25°. Le rang 0 est le plus près du terrain et le plus bas.
 * Deux files tiennent sur le giron (retrait du nez et de la contremarche).
 * La file 1 est décalée d'un demi-pas le long du rang pour regarder entre les têtes.
 *
 * Identifiant dense, inchangé :
 *   index = (rang * PG_STAND_FILES + file) * PG_STAND_SLOTS + slot
 *   rang 0..23, file 0..1, slot 0..42. 24×2×43 = 2064.
 * Plafond des visages uniques : 2 064 / salle, 55 728 / 27 salles.
 */
#define PG_STAND_ROWS              24
#define PG_STAND_FILES             2
#define PG_STAND_SLOTS             43
#define PG_STAND_ROW_DEPTH         0.800f
#define PG_STAND_RAKE_DEG          25.0f
#define PG_STAND_FILE_INSET        0.300f
#define PG_STAND_FILE_GAP          0.280f
#define PG_STAND_SEAT_PITCH        0.520f
#define PG_STAND_STAGGER           0.260f
#define PG_STAND_AISLE_W           1.200f
#define PG_STAND_SEC_PAD           0.300f
#define PG_STAND_SECTIONS          4
#define PG_STAND_FLOOR_TOP         0.400f
#define PG_STAND_FRONT             (-38.00f)
#define PG_STAND_REAR_GAP          0.550f
#define PG_STAND_WALL_T            0.40f
#define PG_STAND_HALL_HALF_X       16.0f
#define PG_STAND_ARENAS            27
#define PG_STAND_EYE_H             1.60f
#define PG_STAND_HEAD_H            1.74f
#define PG_STAND_CLEAR_MIN         0.060f
/* Alias historiques. */
#define PG_STAND_FRONT_NOSING      PG_STAND_FRONT
#define PG_STAND_FLOOR_Y           PG_STAND_FLOOR_TOP

#define PG_STAND_BOX_STEP      0
#define PG_STAND_BOX_AISLE     1
#define PG_STAND_BOX_RISER     2
#define PG_STAND_BOX_NOSING    3
#define PG_STAND_BOX_SHADOW    4
#define PG_STAND_BOX_LIGHT     5
#define PG_STAND_BOX_RAIL      6
#define PG_STAND_BOX_CONCOURSE 7
#define PG_STAND_BOX_PARAPET   8
#define PG_STAND_BOX_BAND      9

typedef struct PgStandRow {
    int index;
    int tier;
    int row;
    float nosing_x;
    float back_x;
    float top_y;
    float foot_x;
    float riser;
    float tread;
} PgStandRow;

typedef struct PgStandSeat {
    int index;
    int tier;
    int row;
    int global_row;
    int section;
    int slot;
    float foot_x;
    float foot_y;
    float foot_z;
    int lod;
} PgStandSeat;

typedef struct PgStandBox {
    float x, y, z;
    float sx, sy, sz;
    int kind;
    int section;
} PgStandBox;

PG_API int pg_stand_row_count(void);
PG_API int pg_stand_row(int index, PgStandRow *out);
PG_API float pg_stand_riser(void);
PG_API float pg_stand_rake_deg(int tier);
/* Plus petit dégagement vertical (m) entre la ligne de vue d'un œil
 * (PG_STAND_EYE_H au-dessus du giron) vers le bord proche du terrain
 * et la tête du même file, un rang devant. */
PG_API float pg_stand_min_clearance(void);
PG_API int pg_stand_seat_count(void);
PG_API int pg_stand_seat(int index, PgStandSeat *out);
PG_API int pg_stand_foot_on_tread(float x, float y, float z);
PG_API int pg_stand_box_count(void);
PG_API int pg_stand_box(int index, PgStandBox *out);
PG_API float pg_stand_wall_x(void);
PG_API float pg_stand_inner_x(void);
PG_API float pg_stand_front_nosing(void);
PG_API void pg_stand_roof(float *cx, float *sx, float *sz);
PG_API void pg_stand_floor_extra(float *cx, float *sx);

/* ---------- Boissons dans les gradins (Hard as Fuck) ----------
 * Répartition déterministe par siège. L'identifiant est celui des gradins plats :
 *   index = (rang * PG_STAND_FILES + file) * PG_STAND_SLOTS + slot
 * Environ un spectateur sur cinq a un verre (toujours entre 15 % et 25 %).
 * Parmi eux, Gatorade et jus à parts à peu près égales.
 * Le client pose le verre avec pg_crowd_drink_rest (plancher ou garde-corps
 * du bloc) ou, s'il est tenu, sur la main animée. Les rangs lointains
 * (lod 4) ont visible = 0 : on ne les dessine pas.
 * PG_SPEC_CHILD et PG_SPEC_SLEEPER sont les mêmes codes que FouleKind :
 * ces deux-là ne tiennent pas le verre, il descend au plancher. */
enum {
    PG_DRINK_NONE = 0,
    PG_DRINK_BOTTLE = 1,
    PG_DRINK_CUP = 2,
    PG_DRINK_CARTON = 3
};
enum { PG_DRINK_GATORADE = 0, PG_DRINK_JUICE = 1 };
enum {
    PG_LIQ_G_ORANGE = 0,
    PG_LIQ_G_LEMON = 1,
    PG_LIQ_G_PUNCH = 2,
    PG_LIQ_J_ORANGE = 3,
    PG_LIQ_J_APPLE = 4,
    PG_LIQ_J_GRAPE = 5,
    PG_LIQ_COUNT = 6
};
enum { PG_DRINK_HELD = 0, PG_DRINK_FLOOR = 1, PG_DRINK_RAIL = 2 };
#define PG_SPEC_CHILD 4
#define PG_SPEC_SLEEPER 5

typedef struct PgCrowdDrink {
    int kind;    /* PG_DRINK_* */
    int brand;   /* PG_DRINK_GATORADE ou PG_DRINK_JUICE */
    int liquid;  /* PG_LIQ_* */
    int place;   /* PG_DRINK_HELD / FLOOR / RAIL */
    int sip;     /* 1 : ce spectateur porte le verre à la bouche pendant une clameur */
} PgCrowdDrink;

typedef struct PgDrinkRest {
    float x, y, z; /* centre du récipient, au repos */
    float height;  /* hauteur totale : le bas est à y - height/2 */
    int surface;   /* PG_DRINK_FLOOR ou PG_DRINK_RAIL (HELD : point de repli près du buste) */
    int visible;   /* 0 si le rang est trop loin pour un accessoire */
} PgDrinkRest;

PG_API int pg_crowd_seat_index(int row, int file, int slot);
PG_API void pg_crowd_drink(unsigned seed, int row, int file, int slot, int spec_kind, PgCrowdDrink *out);
PG_API float pg_crowd_drink_height(int kind);
PG_API int pg_crowd_drink_rest(const PgCrowdDrink *d, int row, int file, int slot, PgDrinkRest *out);
PG_API int pg_crowd_cooler_count(void);
/* y est le plancher (PG_STAND_FLOOR_TOP). x est côté terrain du garde-corps avant du bloc. */
PG_API int pg_crowd_cooler(int i, float *x, float *y, float *z);

/* Visages de foule : un paramétrage par spectateur (salle × siège), unique sur
 * les 27 salles. Le tampon GPU est PgFaceGPU (160 octets, que des flottants).
 * Le client l'envoie une fois par salle ; l'animation d'expression est dans le nuanceur. */
typedef struct PgFaceGPU {
    float skin_r, skin_g, skin_b, age;
    float hair_r, hair_g, hair_b, hair_style;
    float face_w, jaw, cheek, ear;
    float nose_w, nose_h, nose_bridge, nostril;
    float eye_size, eye_gap, eye_tilt, pupil;
    float brow_shape, brow_thick, brow_dense, brow_shift;
    float mouth_w, lip_full, lip_gloss, expression;
    float lip_r, lip_g, lip_b, beard;
    float iris_r, iris_g, iris_b, glasses;
    float hair_len, accessory, phase, seed;
} PgFaceGPU;

typedef struct PgFace {
    PgFaceGPU gpu;
    uint64_t key;
    uint32_t code;
    uint8_t q[6]; /* forme, mâchoire, joues, nez, yeux, sourcil — pas pair, distance L1 */
    uint8_t salt;
    uint8_t skin_bin;
} PgFace;

typedef struct PgFaceStats {
    int seats;          /* sièges d'une salle */
    int simultaneous;   /* spectateurs en même temps (une salle) */
    int spectators;     /* toutes les salles / pays */
    int unique_faces;
    int collisions;     /* clés refusées */
    int salts;          /* spectateurs régénérés (sel > 0) */
    int min_distance;   /* L1 des 6 quanta structurels */
    double milliseconds;
} PgFaceStats;

PG_API int pg_face_slots_per_file(void);
PG_API int pg_face_seats_per_arena(void);
PG_API int pg_face_max_simultaneous(void);
PG_API int pg_face_spectator_count(void);
PG_API void pg_face_make(int arena, int seat, PgFace *out);
PG_API uint64_t pg_face_key(const PgFace *f);
PG_API int pg_face_distance(const PgFace *a, const PgFace *b);
PG_API int pg_face_audit(PgFaceStats *st);      /* 1 si 0 collision et distance min ≥ 4 */
PG_API int pg_face_rejection_probe(void);       /* 1 si une collision forcée change la clé */
PG_API float pg_face_mean_skin_luma(int arena);
/* variant 0 : grille (arena, siège) variés. variant 1 : gros plans. PPM binaire. */
PG_API int pg_face_write_sheet(const char *path, int cols, int rows, int cell, int variant);

#ifdef __cplusplus
}
#endif

#endif
