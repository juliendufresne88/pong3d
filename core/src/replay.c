/* Replay de 3 secondes. Un échantillon par tick (120 Hz), anneau fixe, aucun malloc.
 * La lecture est à 0,75× : chaque image d'affichage avance d'une fraction
 * du pas réel et pose une Hermite (position + vitesse) entre deux échantillons. */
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

/* Cubique de Hermite : passe par p0 et p1 avec les vitesses v0 et v1.
 * dt est la durée réelle du segment, en secondes. À vitesse constante
 * le résultat est exactement la droite, donc aucun palier ni à-coup. */
static void pg_replay_hermite3(float d[3],
                               const float p0[3], const float v0[3],
                               const float p1[3], const float v1[3],
                               float dt, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
    float h10 = t3 - 2.0f * t2 + t;
    float h01 = -2.0f * t3 + 3.0f * t2;
    float h11 = t3 - t2;
    int k;
    for (k = 0; k < 3; k++)
        d[k] = h00 * p0[k] + h10 * v0[k] * dt + h01 * p1[k] + h11 * v1[k] * dt;
}

static float pg_replay_speed(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/* Pose l'image `chrono` et la suivante, mélangées par alpha dans [0, 1]. */
static void pg_replay_apply(PgGame *g, int chrono, float alpha) {
    const PgReplayFrame *a, *b;
    float span, dt;
    int next;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    if (chrono < 0) chrono = 0;
    if (g->replay_count <= 1) {
        chrono = 0;
        alpha = 0.0f;
        next = 0;
    } else if (chrono >= g->replay_count - 1) {
        chrono = g->replay_count - 2;
        alpha = 1.0f;
        next = chrono + 1;
    } else {
        next = chrono + 1;
    }
    a = pg_replay_at(g, chrono);
    b = pg_replay_at(g, next);
    span = b->span_ms;
    if (!(span > 0.0f)) span = 1.0f;
    dt = span * 0.001f;
    if (b->cut || next == chrono) {
        pg_replay_lerp3(g->ball, b->ball, b->ball, 0.0f);
        pg_replay_lerp3(g->ball_vel, b->vel, b->vel, 0.0f);
        g->ball_spin[0] = b->spin[0];
        g->ball_spin[1] = b->spin[1];
        g->ball_roll = b->roll;
        pg_replay_lerp3(g->paddle_l, b->pad_l, b->pad_l, 0.0f);
        pg_replay_lerp3(g->paddle_r, b->pad_r, b->pad_r, 0.0f);
        alpha = 0.0f;
    } else {
        pg_replay_hermite3(g->ball, a->ball, a->vel, b->ball, b->vel, dt, alpha);
        pg_replay_lerp3(g->ball_vel, a->vel, b->vel, alpha);
        g->ball_spin[0] = a->spin[0] + (b->spin[0] - a->spin[0]) * alpha;
        g->ball_spin[1] = a->spin[1] + (b->spin[1] - a->spin[1]) * alpha;
        g->ball_roll = a->roll + (b->roll - a->roll) * alpha;
        pg_replay_lerp3(g->paddle_l, a->pad_l, b->pad_l, alpha);
        pg_replay_lerp3(g->paddle_r, a->pad_r, b->pad_r, alpha);
    }
    g->replay_play_i = chrono;
    g->replay_alpha = alpha;
}

static int pg_replay_teleport(const PgGame *g, float span_ms) {
    const PgReplayFrame *p;
    float dx, dy, dz, dist, dt, reach, sp0, sp1;
    int prev;
    if (g->replay_count <= 0 || !(span_ms > 0.0f)) return 0;
    prev = (g->replay_head - 1 + PG_REPLAY_CAP) % PG_REPLAY_CAP;
    p = &g->replay_ring[prev];
    dx = g->ball[0] - p->ball[0];
    dy = g->ball[1] - p->ball[1];
    dz = g->ball[2] - p->ball[2];
    dist = sqrtf(dx * dx + dy * dy + dz * dz);
    dt = span_ms * 0.001f;
    sp0 = pg_replay_speed(p->vel);
    sp1 = pg_replay_speed(g->ball_vel);
    /* Un rebond reste dans l'enveloppe vitesse × durée. Un service, non. */
    reach = (sp0 + sp1) * dt + 0.35f;
    return dist > reach;
}

static void pg_replay_push(PgGame *g, float span_ms, int cut) {
    PgReplayFrame *f = &g->replay_ring[g->replay_head];
    float base;
    memcpy(f->ball, g->ball, sizeof f->ball);
    memcpy(f->vel, g->ball_vel, sizeof f->vel);
    f->spin[0] = g->ball_spin[0];
    f->spin[1] = g->ball_spin[1];
    memcpy(f->pad_l, g->paddle_l, sizeof f->pad_l);
    memcpy(f->pad_r, g->paddle_r, sizeof f->pad_r);
    /* Une raquette à l'origine ou sous le sol n'est pas une pose de jeu :
     * on la ramène sur sa ligne de fond pour qu'elle reste dessinable. */
    base = g->court_len * 0.5f - 0.6f;
    if (!(base > 1.0f)) base = PG_COURT_LEN * 0.5f - 0.6f;
    if (!(f->pad_l[2] < -1.0f)) f->pad_l[2] = -base;
    if (!(f->pad_r[2] > 1.0f)) f->pad_r[2] = base;
    if (!(f->pad_l[1] > 0.2f)) f->pad_l[1] = 1.4f;
    if (!(f->pad_r[1] > 0.2f)) f->pad_r[1] = 1.4f;
    if (f->pad_l[1] > g->court_ht) f->pad_l[1] = g->court_ht;
    if (f->pad_r[1] > g->court_ht) f->pad_r[1] = g->court_ht;
    f->roll = g->replay_roll;
    f->span_ms = span_ms;
    f->score_l = (int16_t)g->score_l;
    f->score_r = (int16_t)g->score_r;
    f->spark = (int8_t)g->replay_spark_pending;
    f->cut = cut ? 1 : 0;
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
    float span, dt_s;
    int cut;
    if (!g || g->replay_on || g->phase != PG_PHASE_PLAY || g->serve_ms > 0) return;
    if (!pg_opt_get(g, PG_OPT_REPLAY)) return;
    if (dt_ms <= 0) return;
    if (dt_ms > 5000) dt_ms = 5000;
    if (g->replay_count == 0) {
        pg_replay_push(g, 0.0f, 0);
        g->replay_prev_dt = dt_ms;
        return;
    }
    /* Le pas stocké est le dt du tick qui a produit CET état, pas une grille de 33 ms. */
    span = (float)g->replay_prev_dt;
    if (!(span > 0.0f)) span = (float)dt_ms;
    dt_s = span * 0.001f;
    g->replay_roll += pg_replay_speed(g->ball_vel) * dt_s * 3.5f;
    cut = pg_replay_teleport(g, span);
    pg_replay_push(g, span, cut);
    g->replay_prev_dt = dt_ms;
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

static void pg_replay_drop_newest(PgGame *g) {
    if (g->replay_count <= 0) return;
    g->replay_head = (g->replay_head - 1 + PG_REPLAY_CAP) % PG_REPLAY_CAP;
    g->replay_count--;
}

/* Garde le dernier tronçon continu d'au moins PG_REPLAY_MIN images.
 * Une coupe en queue (balle posée dans le but) est retirée : ce n'est pas
 * l'échange. Une suite de téléports ne lance pas le ralenti. */
static int pg_replay_prepare(PgGame *g) {
    int k, last, tail;
    while (g->replay_count > 0 && pg_replay_at(g, g->replay_count - 1)->cut) {
        if (g->replay_count - 1 < PG_REPLAY_MIN) break;
        pg_replay_drop_newest(g);
    }
    last = 0;
    for (k = 1; k < g->replay_count; k++) {
        if (pg_replay_at(g, k)->cut) last = k;
    }
    tail = g->replay_count - last;
    if (tail < PG_REPLAY_MIN) return 0;
    if (last > 0) g->replay_count -= last;
    return 1;
}

void pg_replay_begin(PgGame *g) {
    if (!g || g->replay_on || !pg_opt_get(g, PG_OPT_REPLAY) || g->replay_count < PG_REPLAY_MIN) return;
    if (!pg_replay_prepare(g)) return;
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
    int guard;
    if (!g || !g->replay_on) return;
    if (dt_ms < 0) dt_ms = 0;
    if (edges != 0 && g->replay_elapsed >= PG_REPLAY_SKIP_MS) {
        pg_replay_restore(g);
        return;
    }
    g->replay_elapsed += dt_ms;
    /* 0,75× en temps flottant : un pas par image, calé sur la durée réelle
     * de chaque échantillon (8 ms à 120 Hz), pas sur une grille de 33 ms. */
    g->replay_play_ms += (float)dt_ms * 0.75f;
    guard = g->replay_count + 2;
    while (guard-- > 0) {
        const PgReplayFrame *b;
        float span;
        int next;
        if (g->replay_play_i + 1 >= g->replay_count) {
            pg_replay_restore(g);
            return;
        }
        next = g->replay_play_i + 1;
        b = pg_replay_at(g, next);
        if (b->cut) {
            g->replay_play_ms = 0.0f;
            g->replay_play_i = next;
            continue;
        }
        span = b->span_ms;
        if (!(span > 0.01f)) span = 0.01f;
        if (g->replay_play_ms < span) {
            pg_replay_apply(g, g->replay_play_i, g->replay_play_ms / span);
            return;
        }
        g->replay_play_ms -= span;
        g->replay_play_i++;
    }
    pg_replay_restore(g);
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
    float vz;
    if (!g) return;
    if (g->phase != PG_PHASE_PLAY) g->phase = PG_PHASE_PLAY;
    g->replay_on = 0;
    g->replay_count = 0;
    g->replay_head = 0;
    g->replay_roll = 0.0f;
    g->replay_prev_dt = 8;
    vz = 12.0f / ((float)(PG_REPLAY_CAP - 1) * 0.008f);
    for (i = 0; i < PG_REPLAY_CAP; i++) {
        float u = (float)i / (float)(PG_REPLAY_CAP - 1);
        float z = -6.0f + 12.0f * u;
        PgReplayFrame *f = &g->replay_ring[i];
        memset(f, 0, sizeof *f);
        f->ball[0] = sinf(u * 6.2831853f) * 1.4f;
        f->ball[1] = 1.4f + 0.6f * sinf(u * 3.14159265f);
        f->ball[2] = z;
        f->vel[2] = vz;
        f->roll = u * 12.0f;
        f->span_ms = (i == 0) ? 0.0f : 8.0f;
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
