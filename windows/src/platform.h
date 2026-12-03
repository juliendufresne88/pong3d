/* Intégration / cœur : Master-Bait — client Windows. */
#ifndef PONG3D_PLATFORM_H
#define PONG3D_PLATFORM_H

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

#ifdef __cplusplus
}
#endif

#endif
