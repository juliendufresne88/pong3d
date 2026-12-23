/* Parité Windows : Nibbles 3D, classement, raquettes, logo, Hard as Fuck. */
#ifndef PONG3D_WIN_PARITY_H
#define PONG3D_WIN_PARITY_H

#include "pong3d.h"
#include "pg_nibbles.h"
#include "win_render_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- Nibbles 3D (5 clics sur Ozzy, comme le client Mac) --- */
void win_nibbles_boot(void);
void win_nibbles_begin_frame(void);
void win_nibbles_register_ozzy(float x, float y, float z, int close_up);
int  win_nibbles_active(void);
const PgNibbles *win_nibbles_state(void);
void win_nibbles_tick(float dt);
/* 1 si le clic est absorbé (Ozzy ou partie Nibbles en cours). */
int  win_nibbles_mouse(int px, int py, int vw, int vh, const float view_proj[16]);
/* 1 si la touche Windows est consommée par Nibbles. edge = front montant. */
int  win_nibbles_key(int vk, int edge);
void win_nibbles_camera(float court_wid, float court_len, float court_ht,
                        float eye[3], float tgt[3], float *fov);
void win_draw_nibbles(const WinSceneApi *api, const PgView *view);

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
