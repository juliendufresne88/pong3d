/* Client Linux — rendu OpenGL 3.3 de Pong 3D. */
#ifndef PONG3D_LINUX_RENDERER_H
#define PONG3D_LINUX_RENDERER_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PgLinuxRenderer PgLinuxRenderer;

PgLinuxRenderer *pg_linux_renderer_create(int w, int h);
const char *pg_linux_renderer_last_error(void);
void pg_linux_renderer_destroy(PgLinuxRenderer *r);
void pg_linux_renderer_resize(PgLinuxRenderer *r, int w, int h);
void pg_linux_renderer_set_note(PgLinuxRenderer *r, const char *note);
void pg_linux_renderer_set_quit(PgLinuxRenderer *r, int open, int sel);
void pg_linux_renderer_set_mouse(PgLinuxRenderer *r, int x, int y);
void pg_linux_renderer_burst(PgLinuxRenderer *r, float x, float y, float z,
                             float cr, float cg, float cb, float power);
void pg_linux_renderer_cycle_ball_stripe(PgLinuxRenderer *r);
int pg_linux_renderer_frame(PgLinuxRenderer *r, PgGame *game, float dt_sec,
                            const char *shot, int *bright);
int pg_linux_renderer_hit(const PgLinuxRenderer *r, int x, int y, int *kind, int *id);
int pg_linux_renderer_pointer(const PgLinuxRenderer *r, PgGame *game, int x, int y,
                              float *out_x, float *out_y);
void pg_linux_renderer_viewproj(const PgLinuxRenderer *r, float out[16]);
void pg_linux_renderer_view_size(const PgLinuxRenderer *r, int *w, int *h);

#ifdef __cplusplus
}
#endif

#endif
