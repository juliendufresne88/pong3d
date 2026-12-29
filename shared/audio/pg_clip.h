/* Chargeur léger WAV/MP3 + manifeste partagé Windows / Linux.
 * Mêmes noms de clips que AudioDirector.swift : music-a, music-b, sfx-hit,
 * crowd-bed, vocal-bus, plus intro-bed pour une piste ElevenLabs optionnelle. */
#ifndef PONG3D_PG_CLIP_H
#define PONG3D_PG_CLIP_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

int pg_clip_boot(void);
void pg_clip_shutdown(void);
int pg_clip_count(void);
/* Ajoute les clips chargés au tampon stéréo déjà rempli par le cœur. */
void pg_clip_mix(float *stereo, int frames, int rate, const PgGame *g);
/* 1 si intro-bed est chargé et n'a pas encore fini (loop = 0). */
int pg_clip_intro_playing(void);
/* Remet intro-bed au début. À appeler à chaque entrée dans PG_PHASE_INTRO. */
void pg_clip_intro_rewind(void);

#ifdef __cplusplus
}
#endif

#endif
