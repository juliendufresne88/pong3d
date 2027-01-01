/* Intégration / cœur : Master-Bait */
#ifndef PONG3D_INTERNAL_H
#define PONG3D_INTERNAL_H

#define PG_GAME_FULL 1
#include "pong3d.h"
#include "ball_phys.h"

#ifdef __cplusplus
extern "C" {
#endif
int pg_physx_step_ball(PgGame *g, float pos[3], float vel[3], float spin[2], float rad, float dt);
int pg_physx_boot(void);
#ifdef __cplusplus
}
#endif

#include <stdatomic.h>
#include <stdint.h>

#define PG_EV_CAP 16
#define PG_RING_FRAMES 8192u
#define PG_RING_MASK (PG_RING_FRAMES - 1u)

#define PG_VOICES 8
#define PG_MVOICES 28
#define PG_MENU_MAX 32

/* Une bouche de foule. Tout est dans PgGame : le fil audio n'alloue rien. */
typedef struct PgCrowdMouth {
    int on;
    int kind;
    float age, dur, attack, gain, pan;
    float f1, f2;
    float a1, a2, b0;
    float c1, c2, d0;
    float z1, z2, z3, z4;
    float phase, freq;
    uint32_t ns;
    float lp;
} PgCrowdMouth;

/* Une voix de synthèse (blips procéduraux, aucun fichier). */
typedef struct PgVoice {
    int on;
    int env;      /* 0 percussif, 1 nappe, 2 pincé */
    float attack;
    uint32_t ns;  /* bruit */
    float lp;
    int wave; /* 0 sinus, 1 carré, 2 triangle, 3 dent de scie */
    float f0, f1;
    float dur, age;
    float gain, pan; /* pan -1 gauche .. +1 droite */
    double phase;
} PgVoice;

typedef struct PgEvent {
    int type;
    int a, b;
} PgEvent;

/* 3 s à 120 Hz (8 ms), avec marge pour les pas de 9 ms. */
#define PG_REPLAY_CAP 384
#define PG_REPLAY_MIN 15
#define PG_REPLAY_SKIP_MS 250

typedef struct PgReplayFrame {
    float ball[3];
    float vel[3];
    float spin[2];
    float pad_l[3];
    float pad_r[3];
    float roll;     /* angle de coque intégré, radians */
    float span_ms;  /* durée réelle depuis l'échantillon précédent */
    int16_t score_l, score_r;
    int8_t spark;
    int8_t cut;     /* 1 : téléport (service), pas une continuité */
} PgReplayFrame;

struct PgGame {
    uint32_t rng;
    int phase;
    int score_l;
    int score_r;
    int best;
    double time_sec;

    float court_len, court_wid, court_ht;
    float light_dir[3];
    float light_color[3];
    float light_ambient;

    float paddle_l[3];
    float paddle_r[3];
    float paddle_size[3];
    float paddle_vel_l[2];
    float paddle_vel_r[2];

    float ball[3];
    float ball_vel[3];
    float ball_radius;

    int intro_line;
    int intro_ms;
    int intro_done;
    /* Après un saut : la caméra rejoint le menu sans à-coup. */
    int intro_settle_ms;
    int intro_settle_total;
    float intro_settle_zoom;
    float intro_settle_spin;

    uint32_t keys_prev;
    uint32_t menu_rep_mask;
    int menu_rep_ms;

    /* Adversaire ordinateur */
    int players;      /* 1 ou 2 */
    int ai_ms;        /* temps depuis le dernier échantillonnage (délai de réaction) */
    int ai_toward;    /* la balle venait vers l'ordinateur au dernier échantillon */
    float ai_tx, ai_ty;   /* cible courante de la raquette droite */
    float ai_ex, ai_ey;   /* erreur de visée tirée à chaque nouvel aller */

    /* v2 : options, règles, série, touches, stats, menus */
    int opt[PG_OPT_COUNT];
    int games_l, games_r, series_done;
    int rally;
    float ball_spin[2];
    float ball_roll; /* coque : interpolé pendant le ralenti */
    int smash_ms[2]; /* fenêtre Coup Smash armée (ms restants), par côté */
    int smash_cd[2]; /* recharge Coup Smash (ms restants), par côté */
    float smash_fx;  /* éclat visuel Coup Smash (0..1) */
    uint16_t bind[PG_ACT_COUNT][PG_BIND_SLOTS];
    int bind_capture;
    int ptr_on;          /* souris : cible active */
    float ptr_x, ptr_y;
    int stats[PG_STAT_COUNT];
    int prefs_dirty;
    int menu_page, menu_cursor;
    int pause_cursor;    /* menu de pause : 0 Reprendre, 1 Menu principal, 2 Quitter le jeu */
    int tournament_request; /* 1 : le client doit ouvrir l'écran du Tournoi (comme la touche T) */
    int quit_request;    /* 1 : le client doit ouvrir « Êtes-vous sûr de vouloir quitter ? » */
    char menu_txt[PG_MENU_MAX][64];

    /* musique — deux platines (crossfade equal-power). mvoice est coupé en deux. */
    PgVoice mvoice[PG_MVOICES];
    double mus_clock, mus_next;
    int mus_step;
    int mus_world;
    int mus_sr;
    int mus_paused;       /* A1 : 1 pendant la pause, pour recaler sans rafale */
    float mus_smooth;     /* lissage du bus musique seulement */
    int music_ext;        /* 1 : le client macOS joue la musique (pas de double) */
    int mus_from_intro;   /* 1 : fondu doux du menu après PG_PHASE_INTRO */
    int deck_tgt;         /* 0 ou 1, platine qui monte */
    float deck_xf;        /* 0 = platine 0, 1 = platine 1 */
    int deck_world[2];
    int deck_step[2];
    double deck_next[2];
    /* A10 : contexte du point, capturé avant pg_rally_point. */
    int aud_have;
    int aud_rally;
    float aud_speed;
    int aud_game_point;
    int aud_match_point;
    int aud_comeback;
    PgVoice vvoice[4];    /* cris des personnages + répliques d'Ozzy */
    PgVoice creact[2];    /* réaction de foule (hors lit continu) */

    PgEvent ev[PG_EV_CAP];
    int ev_h;
    int ev_n;
    int cur_valid;
    PgEvent cur;

    PgVoice voice[PG_VOICES];

    float ring[PG_RING_FRAMES * 2u];
    _Alignas(8) atomic_uint audio_wr;
    _Alignas(8) atomic_uint audio_rd;

    /* Personnages, réseau */
    int char_id[2];
    int char_cursor, char_pick;
    float char_hit[2];
    int net_role, net_ping_ms, net_peer_ok, net_port, net_tick;
    uint32_t net_peer_feat;
    uint32_t net_in_seq, net_remote_keys;
    float net_remote_x, net_remote_y;
    int net_remote_ptr, net_event_flags, net_action;
    int net_lan_n, net_saved_players;
    int net_ball_physics; /* mode reçu de l'hôte, non sauvegardé */
    int net_ball_peer;    /* un adversaire LAN a été détecté */
    int net_ball_notice;  /* 0 : aucun message ; 1 : connexion ; 2 : en jeu */
    int net_smash_notice;
    int net_smash_enabled, net_replay_enabled; /* choix de l'hôte reçus par le client */
    uint32_t net_smash_local_prev, net_smash_remote_prev;
    int net_smash_remote_pending; /* appui distant reçu entre deux ticks de l'hôte */
    int net_smash_client_pending; /* appui bref du client (clic, manette) à envoyer */
    float net_smash_flash[2];     /* effet Smash par camp, pour les snapshots */
    int net_smash_seen;           /* derniers événements Smash reçus */
    char net_ip[64], net_code[24], net_join[64], net_pub[48], net_status[128];
    char net_lan_name[8][48];
    char net_lan_addr[8][64];
    int player_elo, player_points, player_elo_delta, opp_elo_delta;
    int char_elo[PG_CHAR_COUNT];
    int char_points[PG_CHAR_COUNT];
    int rank_order[31]; /* 0..29 persos, 30 = joueur, trié par Elo */
    int rank_sort; /* 0 rang, 1 elo, 2 points, 3 nom */
    int arena_sel; /* -1 auto, 0..26 forcé */
    int arena_cursor, brief_page, brief_ms, transit_ms;
    int serve_ms;     /* > 0 : balle immobile au centre */
    int serve_toward; /* camp vers lequel partira le service */
    int ozzy_whistle_n;     /* sifflets d'Ozzy déjà joués dans ce match */
    int ozzy_kick_pending;  /* 1 : le GO du premier service doit siffler */

    /* Lits foule + salle : bruit rose/brun et formants. L'état des pôles
     * reste vivant d'un tampon à l'autre (le remettre à zéro crépite). */
    uint32_t crowd_ns;
    uint32_t room_ns;
    float crowd_pink;   /* pôle rose */
    float crowd_brown;  /* pôle brun, corps du murmure */
    float crowd_f1s, crowd_f1f; /* formant grave, deux pôles */
    float crowd_f2s, crowd_f2f; /* formant aigu, s'ouvre avec la clameur */
    float room_brown;   /* salle : brun plus sombre */
    float room_s, room_f; /* bande de hall, deux pôles */
    float crowd_hp;     /* réservé : ancienne phase sinusoïdale, plus lue */
    float crowd_gain;   /* amplitude lissée, commune aux deux lits */
    float crowd_cheer;  /* clameur : 0,65 au point, 1 à la balle de match, décroît en ~0,9 s */
    float dc_x[2];      /* bloqueur de continu, par canal */
    float dc_y[2];
    int crowd_have;     /* 1 : crowd_ext est fourni par le client */
    PgCrowdOut crowd_ext;

    /* Usure des parois, tension d'échange, souffle de poussière (PR #9). */
    int wall_wear[PG_WALL_COUNT];
    int tension_flags;
    int tension_rise;
    uint32_t dust_ns;
    float dust_hp;
    int crowd_sides;    /* 1 : crowd_host / crowd_al / crowd_ar fournis par le client */
    int crowd_host, crowd_al, crowd_ar;

    /* Bouches de la foule : grains fixes, aucun malloc sur le fil audio.
     * 0 syllabe, 1 cri, 2 claquement, 3 sifflet. */
    PgCrowdMouth mouth[8];
    uint32_t crowd_rng;
    float crowd_gap;       /* secondes avant la prochaine syllabe */
    float crowd_near_gap;  /* secondes avant le prochain cri / clap / sifflet */
    float crowd_mod_l, crowd_mod_r;
    float crowd_mod_lt, crowd_mod_rt;
    float crowd_mod_tl, crowd_mod_tr;
    float crowd_pan_sm;
    float crowd_pulse, crowd_pulse_t, crowd_pulse_p;
    float crowd_replay;
    float crowd_coeff_sr;
    int crowd_flavor;

    /* Vitre des bandes : impacts du tick en cours, carte d'usure hors du struct
     * (1 Mio, allouée à part pour rester alignée). */
    PgGlassHit glass_hit[PG_GLASS_CAP];
    int glass_n;
    uint8_t *glass_wear;
    int glass_dirty;
    int glass_dx, glass_dy, glass_dw, glass_dh;


    /* Dernier point, figé avant pg_rally_point. */
    int pt_rally;
    float pt_speed;
    int pt_game, pt_match, pt_comeback;

    /* Replay : un échantillon par tick (120 Hz), anneau fixe, aucun malloc. */
    PgReplayFrame replay_ring[PG_REPLAY_CAP];
    int replay_count, replay_head, replay_prev_dt;
    int replay_on, replay_play_i, replay_play_acc, replay_elapsed;
    float replay_play_ms, replay_alpha, replay_roll;
    int replay_spark_pending;
    float replay_hold_ball[3], replay_hold_vel[3];
    float replay_hold_pl[3], replay_hold_pr[3];
    int replay_hold_serve_ms, replay_hold_serve_toward, replay_hold_phase;

    /* Classement local + cache mondial, identité du joueur. */
    char lb_name[40];
    char lb_cc[8];
    int lb_cc_i;
    int lb_glyph;
    char lb_err[48];
    int lb_dirty;
    int lb_pf, lb_pa, lb_sw, lb_sl, lb_sent;
    int lb_rallies, lb_best_rally;
    double lb_t0;
    int lb_pending;
    PgLbSubmit lb_pend;
    PgLbSlot lb_local[PG_LB_CAP];
    int lb_local_n;
    PgLbSlot lb_remote[PG_LB_CAP];
    int lb_remote_n;
    PgLbMatch lb_hist[PG_LB_HIST_CAP];
    int lb_hist_n;
};

static inline int pg_ball_pingpong(const PgGame *g) {
    return pg_opt_get(g, PG_OPT_BALL_PHYSICS) == 1;
}
#define PG_LAN_LEGACY_MESSAGE "Adversaire en ancienne version : physique ping-pong"
void pg_lan_physics_notice(int show);
void pg_net_ball_notice(PgGame *g);
#define PG_LAN_SMASH_MESSAGE "Adversaire en ancienne version : Smash désactivé"
void pg_lan_smash_notice(int show);
int pg_net_smash_negotiated(const PgGame *g);
void pg_net_smash_notice(PgGame *g);

/* Événements de snapshot réservés aux pairs ayant négocié PG_NET_FEAT_SMASH. */
#define PG_NET_EV_BASE 0x07
#define PG_NET_EV_SMASH_L 0x08
#define PG_NET_EV_SMASH_R 0x10
#define PG_NET_EV_ARMED_L 0x20
#define PG_NET_EV_ARMED_R 0x40
/* bit 0x80 de s->ball_features : option Smash de l'hôte ; 0x40 : ralentis activés. */
#define PG_NET_OPT_SMASH_ON 0x80
#define PG_NET_OPT_REPLAY_ON 0x40

void pg_lb_init(PgGame *g);
void pg_lb_note_game(PgGame *g, int winner);
void pg_lb_close_series(PgGame *g);
void pg_lb_series_reset(PgGame *g);

void pg_glass_init(PgGame *g);
void pg_glass_free(PgGame *g);
/* side = -1 (x < 0) ou +1. vy, vz = vitesse dans le plan avant le rebond.
 * Enregistre l'impact et, si le contact est sur la vitre, tamponne la carte. */
void pg_glass_note(PgGame *g, int side, float y, float z, float vy, float vz);
void pg_wall_note(PgGame *g, int wall);
void pg_tension_update(PgGame *g);


uint32_t pg_rng(PgGame *g);
void pg_emit_event(PgGame *g, int type, int a, int b);
/* Déclenche le son associé à un évènement (appelé par pg_emit_event). */
void pg_audio_trigger(PgGame *g, int type, int a, int b);
/* A10 : rally, vitesse, balle de jeu / de match, remontée — avant pg_rally_point. */
void pg_audio_capture(PgGame *g, int type, int a, int b);
/* Franchissements du délai de service : 1500 ms, 1000 ms, et 0 (GO). */
void pg_audio_serve_tick(PgGame *g, int prev_ms, int new_ms);
/* Pose la balle au centre et arme PG_SERVE_HOLD_MS. Premier service compris. */
void pg_phys_arm_serve(PgGame *g, int toward_side);
void pg_settings_init(PgGame *g);
void pg_series_game_over(PgGame *g, int winner);
void pg_rally_point(PgGame *g);
void pg_replay_record(PgGame *g, int dt_ms);
void pg_replay_note_hit(PgGame *g, int kind);
void pg_replay_begin(PgGame *g);
void pg_replay_service(PgGame *g, uint32_t edges, int dt_ms);
void pg_menu_to_main(PgGame *g);
/* 0 au premier instant de l'intro, 1 à la fin (et hors intro). */
float pg_intro_progress(const PgGame *g);
#define PG_INTRO_SETTLE_MS 420
void pg_intro_settle_tick(PgGame *g, int dt_ms);

#endif
