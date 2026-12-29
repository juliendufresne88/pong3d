/* Lecteur d'événements ponctuels PCM WAV. Distinct des boucles de bus de pg_clip. */
#ifndef PONG3D_PG_SFX_H
#define PONG3D_PG_SFX_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

int pg_sfx_boot(void);
void pg_sfx_attach(const PgGame *g);
void pg_sfx_shutdown(void);
int pg_sfx_count(void);
int pg_sfx_have(const char *id);
/* 1 si `path` est un WAV PCM 16 bits mono/stéréo accepté. Pour les tests. */
int pg_sfx_try_load_wav(const char *path);
void pg_sfx_play(const char *id, float gain);
void pg_sfx_event(const PgGame *g, int type, int a, int b);
void pg_sfx_snake_step(void);
void pg_sfx_ui(int kind);
void pg_sfx_nibbles(int kind);
void pg_sfx_pause(void);
void pg_sfx_record(void);
void pg_sfx_victory(void);
/* Suit pause Pong, intro, meilleur score. À appeler sur le fil principal. */
void pg_sfx_tick(const PgGame *g);
void pg_sfx_mix(float *stereo, int frames, int rate, const PgGame *g);
/* Enregistre les crochets du cœur et coupe la synthèse seulement si le WAV est chargé. */
void pg_sfx_bind_core(void);

#ifdef __cplusplus
}
#endif

#endif
