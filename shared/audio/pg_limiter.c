/* Limiteur maître Windows / Linux. Voir pg_limiter.h. */
#include "pg_limiter.h"

#include <math.h>

float pg_limiter_sample(float x) {
    float ax, span, y;
    if (!isfinite(x)) return 0.0f;
    ax = fabsf(x);
    if (ax <= PG_LIMITER_KNEE || ax == 0.0f) return x;
    span = PG_LIMITER_CEIL - PG_LIMITER_KNEE;
    y = PG_LIMITER_KNEE + span * tanhf((ax - PG_LIMITER_KNEE) / span);
    if (y > PG_LIMITER_CEIL) y = PG_LIMITER_CEIL;
    return copysignf(y, x);
}

void pg_limiter_mix(float *stereo, int frames) {
    int i, n;
    if (!stereo || frames <= 0) return;
    n = frames * 2;
    for (i = 0; i < n; i++) stereo[i] = pg_limiter_sample(stereo[i]);
}
