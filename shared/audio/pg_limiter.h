/* Limiteur maître Windows / Linux. Même courbe que AudioDirector.masterLimit
 * (genou 0,90, plafond 0,94) : linéaire sous le genou, tanh ensuite.
 * À appliquer après la somme du cœur, de pg_clip et de pg_sfx. */
#ifndef PONG3D_PG_LIMITER_H
#define PONG3D_PG_LIMITER_H

#ifdef __cplusplus
extern "C" {
#endif

#define PG_LIMITER_KNEE 0.90f
#define PG_LIMITER_CEIL 0.94f

float pg_limiter_sample(float x);
void pg_limiter_mix(float *stereo, int frames);

#ifdef __cplusplus
}
#endif

#endif
