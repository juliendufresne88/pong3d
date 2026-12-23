#ifndef PONG3D_WIN_NIBBLES_H
#define PONG3D_WIN_NIBBLES_H

#include "pong3d.h"
#include "pg_nibbles.h"
#include "win_render_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

void win_nibbles_init(void);
int  win_nibbles_active(void);
void win_nibbles_tick(float dt);
void win_nibbles_stop(void);
/* 1 si la touche a été consommée par Nibbles. edge_vk est un VK Windows, ou -1. */
int  win_nibbles_key(int edge_vk);
/* Clic client. viewProj de la dernière image. 1 si le clic est absorbé. */
int  win_nibbles_click(int mx, int my, int vw, int vh, const float viewProj[16], const PgView *view, PgGame *game);
void win_nibbles_camera(const PgView *view, float eye[3], float tgt[3], float *fov);
void win_nibbles_draw(const WinSceneApi *api, const PgView *view);
const PgNibbles *win_nibbles_state(void);

#ifdef __cplusplus
}
#endif

#endif
