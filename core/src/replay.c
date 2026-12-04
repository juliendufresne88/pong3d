/* Replay de 3 secondes. Anneau fixe de 90 images, aucun malloc. */
#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int pg_replay_oldest(const PgGame *g) {
    return (g->replay_head - g->replay_count + PG_REPLAY_CAP) % PG_REPLAY_CAP;
}

static const PgReplayFrame *pg_replay_at(const PgGame *g, int chrono) {
    int idx;
    if (chrono < 0) chrono = 0;
    if (chrono >= g->replay_count) chrono = g->replay_count - 1;
    idx = (pg_replay_oldest(g) + chrono) % PG_REPLAY_CAP;
    return &g->replay_ring[idx];
}

static void pg_replay_lerp3(float d[3], const float a[3], const float b[3], float t) {
    d[0] = a[0] + (b[0] - a[0]) * t;
    d[1] = a[1] + (b[1] - a[1]) * t;
    d[2] = a[2] + (b[2] - a[2]) * t;
}

/* Pose l'image `chrono` et la suivante, mélangées par alpha dans [0, 1].
 * Chaque tick d'affichage (≈ 8 ms à 120 Hz) avance la fraction : la balle
 * et les deux raquettes bougent à chaque image, sans rester collées à
 * l'échantillon entier de 33 ms. */
static void pg_replay_apply(PgGame *g, int chrono, float alpha) {
    const PgReplayFrame *a, *b;
    int next;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    if (chrono < 0) chrono = 0;
    if (g->replay_count <= 1) {
        chrono = 0;
        alpha = 0.0f;
    } else if (chrono >= g->replay_count - 1) {
        chrono = g->replay_count - 2;
        alpha = 1.0f;
    }
    next = chrono + 1;
    if (next >= g->replay_count) next = chrono;
    a = pg_replay_at(g, chrono);
    b = pg_replay_at(g, next);
    pg_replay_lerp3(g->ball, a->ball, b->ball, alpha);
    pg_replay_lerp3(g->ball_vel, a->vel, b->vel, alpha);
    g->ball_spin[0] = a->spin[0] + (b->spin[0] - a->spin[0]) * alpha;
    g->ball_spin[1] = a->spin[1] + (b->spin[1] - a->spin[1]) * alpha;
    pg_replay_lerp3(g->paddle_l, a->pad_l, b->pad_l, alpha);
    pg_replay_lerp3(g->paddle_r, a->pad_r, b->pad_r, alpha);
    g->replay_play_i = chrono;
    g->replay_alpha = alpha;
}

static void pg_replay_push(PgGame *g) {
    PgReplayFrame *f = &g->replay_ring[g->replay_head];
    memcpy(f->ball, g->ball, sizeof f->ball);
    memcpy(f->vel, g->ball_vel, sizeof f->vel);
    f->spin[0] = g->ball_spin[0];
    f->spin[1] = g->ball_spin[1];
    memcpy(f->pad_l, g->paddle_l, sizeof f->pad_l);
    memcpy(f->pad_r, g->paddle_r, sizeof f->pad_r);
    f->score_l = (int16_t)g->score_l;
    f->score_r = (int16_t)g->score_r;
    f->spark = (int8_t)g->replay_spark_pending;
    g->replay_spark_pending = 0;
    g->replay_head = (g->replay_head + 1) % PG_REPLAY_CAP;
    if (g->replay_count < PG_REPLAY_CAP) g->replay_count++;
}

void pg_replay_note_hit(PgGame *g, int kind) {
    if (!g || g->replay_on) return;
    if (kind < 1) kind = 1;
    if (kind > 3) kind = 3;
    g->replay_spark_pending = kind;
}

void pg_replay_record(PgGame *g, int dt_ms) {
    if (!g || g->replay_on || g->phase != PG_PHASE_PLAY || g->serve_ms > 0) return;
    if (dt_ms < 0) dt_ms = 0;
    g->replay_acc_ms += dt_ms;
    while (g->replay_acc_ms >= PG_REPLAY_STEP_MS) {
        g->replay_acc_ms -= PG_REPLAY_STEP_MS;
        pg_replay_push(g);
    }
}

static void pg_replay_hold(PgGame *g) {
    memcpy(g->replay_hold_ball, g->ball, sizeof g->ball);
    memcpy(g->replay_hold_vel, g->ball_vel, sizeof g->ball_vel);
    memcpy(g->replay_hold_pl, g->paddle_l, sizeof g->paddle_l);
    memcpy(g->replay_hold_pr, g->paddle_r, sizeof g->paddle_r);
    g->replay_hold_serve_ms = g->serve_ms;
    g->replay_hold_serve_toward = g->serve_toward;
    g->replay_hold_phase = g->phase;
}

static void pg_replay_restore(PgGame *g) {
    memcpy(g->ball, g->replay_hold_ball, sizeof g->ball);
    memcpy(g->ball_vel, g->replay_hold_vel, sizeof g->ball_vel);
    memcpy(g->paddle_l, g->replay_hold_pl, sizeof g->paddle_l);
    memcpy(g->paddle_r, g->replay_hold_pr, sizeof g->paddle_r);
    g->serve_ms = g->replay_hold_serve_ms;
    g->serve_toward = g->replay_hold_serve_toward;
    g->phase = g->replay_hold_phase;
    g->replay_on = 0;
}

void pg_replay_begin(PgGame *g) {
    if (!g || g->replay_on || g->replay_count < PG_REPLAY_MIN) return;
    pg_replay_hold(g);
    g->replay_on = 1;
    g->replay_play_i = 0;
    g->replay_play_acc = 0;
    g->replay_play_ms = 0.0f;
    g->replay_alpha = 0.0f;
    g->replay_elapsed = 0;
    g->phase = PG_PHASE_PLAY;
    /* Le point a déjà armé le service. Pendant le ralenti on rejoue l'échange,
     * pas la pose de service : sinon la raquette adverse reste tournée (et le
     * compte à rebours recouvre la balle). La valeur est rendue à la sortie. */
    g->serve_ms = 0;
    pg_replay_apply(g, 0, 0.0f);
    fprintf(stderr, "Replay: %d images, orbite\n", g->replay_count);
}

void pg_replay_service(PgGame *g, uint32_t edges, int dt_ms) {
    float span, advance, max_ms, alpha;
    int i, last;
    if (!g || !g->replay_on) return;
    if (dt_ms < 0) dt_ms = 0;
    if (edges != 0 && g->replay_elapsed >= PG_REPLAY_SKIP_MS) {
        pg_replay_restore(g);
        return;
    }
    g->replay_elapsed += dt_ms;
    /* 0,75× en temps flottant : un seul pas par tick, sans quantifier à la
     * milliseconde ni forcer un pas d'au moins 1 ms (qui saccadait les dt courts). */
    advance = (float)dt_ms * 0.75f;
    g->replay_play_ms += advance;
    last = g->replay_count - 1;
    span = (float)PG_REPLAY_STEP_MS;
    if (last < 1 || span <= 0.0f) {
        pg_replay_apply(g, 0, 0.0f);
        return;
    }
    max_ms = (float)last * span;
    if (g->replay_play_ms >= max_ms) {
        pg_replay_restore(g);
        return;
    }
    i = (int)(g->replay_play_ms / span);
    if (i < 0) i = 0;
    if (i > last - 1) i = last - 1;
    alpha = (g->replay_play_ms - (float)i * span) / span;
    pg_replay_apply(g, i, alpha);
}

int pg_replay_active(const PgGame *g) { return g && g->replay_on ? 1 : 0; }
int pg_replay_count(const PgGame *g) { return g ? g->replay_count : 0; }

float pg_replay_orbit(const PgGame *g) {
    if (!g || !g->replay_on) return 0.0f;
    return (float)g->replay_elapsed * 0.0009f;
}

int pg_replay_spark(const PgGame *g) {
    int idx, spark;
    if (!g || !g->replay_on || g->replay_count <= 0) return 0;
    idx = (pg_replay_oldest(g) + g->replay_play_i) % PG_REPLAY_CAP;
    spark = g->replay_ring[idx].spark;
    if (spark == 0) return 0;
    return g->replay_play_i * 4 + spark;
}

void pg_replay_seed(PgGame *g) {
    int i;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) g->phase = PG_PHASE_PLAY;
    g->replay_on = 0;
    g->replay_count = 0;
    g->replay_head = 0;
    for (i = 0; i < PG_REPLAY_CAP; i++) {
        float u = (float)i / (float)(PG_REPLAY_CAP - 1);
        float z = -6.0f + 12.0f * u;
        PgReplayFrame *f = &g->replay_ring[i];
        memset(f, 0, sizeof *f);
        f->ball[0] = sinf(u * 6.2831853f) * 1.4f;
        f->ball[1] = 1.4f + 0.6f * sinf(u * 3.14159265f);
        f->ball[2] = z;
        f->vel[2] = 8.0f;
        /* Sur la ligne de fond réelle (0,6 m devant le but), pas dans la vitre. */
        f->pad_l[0] = sinf(u * 3.14159265f) * 2.0f;
        f->pad_r[0] = cosf(u * 3.14159265f) * 2.0f;
        f->pad_l[2] = -PG_COURT_LEN * 0.5f + 0.6f;
        f->pad_r[2] = PG_COURT_LEN * 0.5f - 0.6f;
        f->pad_l[1] = f->pad_r[1] = 1.4f;
        f->spark = (i == 40 || i == 70) ? 1 : 0;
        g->replay_count++;
        g->replay_head = (g->replay_head + 1) % PG_REPLAY_CAP;
    }
    g->serve_ms = PG_SERVE_HOLD_MS;
    pg_replay_begin(g);
}
