/* Replay de 3 secondes. Anneau fixe de 90 images, aucun malloc. */
#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int pg_replay_oldest(const PgGame *g) {
    return (g->replay_head - g->replay_count + PG_REPLAY_CAP) % PG_REPLAY_CAP;
}

static void pg_replay_apply(PgGame *g, int chrono) {
    int idx;
    const PgReplayFrame *f;
    if (chrono < 0) chrono = 0;
    if (chrono >= g->replay_count) chrono = g->replay_count - 1;
    idx = (pg_replay_oldest(g) + chrono) % PG_REPLAY_CAP;
    f = &g->replay_ring[idx];
    memcpy(g->ball, f->ball, sizeof g->ball);
    memcpy(g->ball_vel, f->vel, sizeof g->ball_vel);
    memcpy(g->paddle_l, f->pad_l, sizeof g->paddle_l);
    memcpy(g->paddle_r, f->pad_r, sizeof g->paddle_r);
}

static void pg_replay_push(PgGame *g) {
    PgReplayFrame *f = &g->replay_ring[g->replay_head];
    memcpy(f->ball, g->ball, sizeof f->ball);
    memcpy(f->vel, g->ball_vel, sizeof f->vel);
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
    g->replay_elapsed = 0;
    g->phase = PG_PHASE_PLAY;
    pg_replay_apply(g, 0);
    fprintf(stderr, "Replay: %d images, orbite\n", g->replay_count);
}

void pg_replay_service(PgGame *g, uint32_t edges, int dt_ms) {
    int step;
    if (!g || !g->replay_on) return;
    if (dt_ms < 0) dt_ms = 0;
    if (edges != 0 && g->replay_elapsed >= PG_REPLAY_SKIP_MS) {
        pg_replay_restore(g);
        return;
    }
    g->replay_elapsed += dt_ms;
    /* 0,75× : 3 s de jeu se lisent en 4 s. */
    step = (dt_ms * 3) / 4;
    if (step < 1 && dt_ms > 0) step = 1;
    g->replay_play_acc += step;
    while (g->replay_play_acc >= PG_REPLAY_STEP_MS && g->replay_play_i + 1 < g->replay_count) {
        g->replay_play_acc -= PG_REPLAY_STEP_MS;
        g->replay_play_i++;
    }
    if (g->replay_play_i + 1 >= g->replay_count && g->replay_play_acc >= PG_REPLAY_STEP_MS) {
        pg_replay_restore(g);
        return;
    }
    pg_replay_apply(g, g->replay_play_i);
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
        f->pad_l[2] = -PG_COURT_LEN * 0.5f;
        f->pad_r[2] = PG_COURT_LEN * 0.5f;
        f->pad_l[1] = f->pad_r[1] = 1.4f;
        f->spark = (i == 40 || i == 70) ? 1 : 0;
        g->replay_count++;
        g->replay_head = (g->replay_head + 1) % PG_REPLAY_CAP;
    }
    g->serve_ms = PG_SERVE_HOLD_MS;
    pg_replay_begin(g);
}
