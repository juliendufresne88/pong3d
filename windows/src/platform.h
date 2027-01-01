/* Intégration / cœur : Master-Bait — client Windows. */
#ifndef PONG3D_PLATFORM_H
#define PONG3D_PLATFORM_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct PgGame; /* défini dans pong3d.h ; le .cpp l'inclut */

/* 1 si XAudio2 a démarré, 0 si dégradation silencieuse (pas de périphérique, HRESULT en échec). */
int  pg_win_audio_start(struct PgGame *game);
void pg_win_audio_pump(void);   /* fil principal uniquement, après pg_game_tick */
void pg_win_audio_stop(void);   /* idempotent ; sûr si start a échoué ou n'a jamais été appelé */
/* Minimisation : Stop sans détruire les voix. 0 = reprise (Start). No-op si l'audio n'a pas démarré. */
void pg_win_audio_set_suspended(int suspended);
/* Repli Windows si le cœur n'a pas encore pg_audio_nibbles (PR #46). */
void pg_win_audio_nibbles(int kind);

/* Rendu D3D11. hwnd est un HWND. vsync : 1 = Present(1), 0 = Present(0). */
typedef struct PgWinRenderer PgWinRenderer;
PgWinRenderer *pg_win_renderer_create(void *hwnd, int vsync);
const char *pg_win_renderer_last_error(void);
void pg_win_renderer_destroy(PgWinRenderer *r);
void pg_win_renderer_resize(PgWinRenderer *r, int w, int h);
void pg_win_renderer_set_vsync(PgWinRenderer *r, int vsync);
/* Note affichée sous le menu (réseau). NULL pour l'effacer. */
void pg_win_renderer_set_note(PgWinRenderer *r, const char *note);
void pg_win_renderer_set_fps(PgWinRenderer *r, float fps);
void pg_win_renderer_set_quit(PgWinRenderer *r, int open, int sel);
void pg_win_renderer_set_tour(PgWinRenderer *r, int open);
void pg_win_renderer_set_version(PgWinRenderer *r, const char *version);
/* Éclat visuel (raquette, mur, point). Le son est déjà déclenché par le cœur. */
void pg_win_renderer_burst(PgWinRenderer *r, float x, float y, float z, float cr, float cg, float cb, float power);
void pg_win_renderer_cycle_ball_stripe(PgWinRenderer *r);
void pg_win_renderer_viewproj(const PgWinRenderer *r, float out[16]);
void pg_win_renderer_view_size(const PgWinRenderer *r, int *w, int *h);
void pg_win_renderer_set_lb_status(PgWinRenderer *r, const char *status);

/* Dessine une image et la présente. shot != NULL : écrit un BMP 24 bits avant Present
 * et remplit *bright (pixels dont un canal dépasse 40) si bright != NULL.
 * Renvoie 1 si une image a été présentée. */
int pg_win_renderer_frame(PgWinRenderer *r, struct PgGame *game, float dt_sec,
                          const wchar_t *shot, int *bright);

/* Clic / survol, en pixels client, d'après la dernière image.
 * kind : 1 menu, 2 pause, 3 confirmation de sortie, 4 bouton Retour.
 * Renvoie 1 si (x, y) tombe sur une ligne. */
int pg_win_renderer_hit(const PgWinRenderer *r, int x, int y, int *kind, int *id);

/* Projette le pointeur sur le plan de la raquette du joueur (caméra de la dernière image). */
int pg_win_renderer_pointer(const PgWinRenderer *r, struct PgGame *game, int x, int y,
                            float *out_x, float *out_y);

const wchar_t *pg_win_renderer_adapter(const PgWinRenderer *r);

#ifdef __cplusplus
}
#endif

#endif
