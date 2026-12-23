/* Parité Windows : Nibbles 3D, classement, raquettes, logo, Hard as Fuck. */
#ifndef PONG3D_WIN_PARITY_H
#define PONG3D_WIN_PARITY_H

#include "pong3d.h"
#include "pg_nibbles.h"
#include "win_render_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- Nibbles 3D (5 clics sur Ozzy, menu, --game nibbles) --- */
void win_nibbles_boot(int persist);
void win_nibbles_bind_game(PgGame *game);
void win_nibbles_begin_frame(void);
void win_nibbles_register_ozzy(float x, float y, float z, int close_up);
int  win_nibbles_active(void);
int  win_nibbles_paused(void);
const PgNibbles *win_nibbles_state(void);
void win_nibbles_start(void);
void win_nibbles_stop(void);
void win_nibbles_tick(float dt);
/* 1 si le clic est absorbé (Ozzy ou partie Nibbles en cours). */
int  win_nibbles_mouse(int px, int py, int vw, int vh, const float view_proj[16]);
/* 1 si la touche Windows est consommée par Nibbles. edge = front montant. */
int  win_nibbles_key(int vk, int edge);
/* Manette : stick gauche + masque PG_PAD_*. 1 si Nibbles consomme l'etat. */
int  win_nibbles_pad(float sx, float sy, unsigned buttons);
void win_nibbles_camera(float court_wid, float court_len, float court_ht,
                        float eye[3], float tgt[3], float *fov);
void win_draw_nibbles(const WinSceneApi *api, const PgView *view);
int  win_nibbles_record(void);
int  win_nibbles_pause_sel(void);
void win_nibbles_pause_set_sel(int sel);
void win_nibbles_pause_activate(void);
int  win_nibbles_menu_hot(void);
void win_nibbles_set_menu_hot(int on);
float win_nibbles_flash(void);
int  win_nibbles_flash_kind(void); /* 1 mange, 2 collision, 3 niveau */
float win_nibbles_hit_flash(void);   /* 0..1, collision */
float win_nibbles_clear_flash(void); /* 0..1, niveau réussi */
int  win_nibbles_death_cause(void);  /* 1 mur, 2 queue, 3 obstacle */
const char *win_nibbles_banner(void);
float win_nibbles_banner_a(void);
void win_nibbles_save_record(void);
int  win_nibbles_options_open(void);
void win_nibbles_options_set_open(int on);
int  win_nibbles_options_sel(void);
void win_nibbles_options_set_sel(int sel);
void win_nibbles_options_move(int delta);
void win_nibbles_options_adjust(int dir);
void win_nibbles_options_activate(void);
int  win_nibbles_opt_speed(void);     /* 0 lente, 1 normale, 2 rapide */
int  win_nibbles_opt_music(void);     /* 0..10 */
int  win_nibbles_opt_sfx(void);       /* 0..10 */
void win_nibbles_options_save(void);

/* Sons Nibbles : pg_audio_nibbles si le coeur l'offre (PR #46), sinon repli Windows. */
void win_nibbles_sfx(int kind);

/* --- Classement local + WinHTTP --- */
void win_lb_boot(PgGame *game);
void win_lb_load(PgGame *game);
void win_lb_save(PgGame *game);
void win_lb_service(PgGame *game);
void win_lb_shutdown(PgGame *game);
const char *win_lb_status(void);

/* --- Rendu de parité --- */
void win_draw_rackets(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal);
void win_draw_krackhead_logo(const WinSceneApi *api, const PgView *view, const PgPalette *pal);
void win_draw_hard_fx(const WinSceneApi *api, PgGame *game, const PgView *view, const PgPalette *pal);
void win_draw_plexiglas(const WinSceneApi *api, PgGame *game, const PgView *view, int nibbles_on);
void win_draw_ozzy_cameo(const WinSceneApi *api, PgGame *game, const PgView *view);

#ifdef __cplusplus
}
#endif

#endif
