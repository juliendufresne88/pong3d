#include "pg_nibbles.h"
#include "pg_succes.h"
#include <string.h>

static uint32_t nib_rand(PgNibbles *n) {
    uint32_t x = n->rng ? n->rng : 0xA511E9B3u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    n->rng = x;
    return x;
}

int pg_nibbles_wall_at(int level, int x, int y) {
    if (x < 0 || y < 0 || x >= PG_NIBBLES_W || y >= PG_NIBBLES_H) return 1;
    if (x == 0 || y == 0 || x == PG_NIBBLES_W - 1 || y == PG_NIBBLES_H - 1) return 1;
    int lv = ((level - 1) % 5) + 1;
    if (lv == 2) {
        if (y == PG_NIBBLES_H / 2 && x >= 10 && x <= PG_NIBBLES_W - 11) return 1;
    } else if (lv == 3) {
        if ((x == 12 || x == PG_NIBBLES_W - 13) && y >= 5 && y <= PG_NIBBLES_H - 6) return 1;
    } else if (lv == 4) {
        if (x == PG_NIBBLES_W / 2 && y >= 4 && y <= PG_NIBBLES_H - 5 && (y < 10 || y > 13)) return 1;
        if (y == PG_NIBBLES_H / 2 && x >= 8 && x <= PG_NIBBLES_W - 9 && (x < 17 || x > 22)) return 1;
    } else if (lv == 5) {
        if ((x == 10 || x == PG_NIBBLES_W - 11) && (y == 6 || y == PG_NIBBLES_H - 7)) return 1;
        if (y == 6 && x >= 10 && x <= 16) return 1;
        if (y == PG_NIBBLES_H - 7 && x >= PG_NIBBLES_W - 17 && x <= PG_NIBBLES_W - 11) return 1;
        if (x == 10 && y >= 6 && y <= 11) return 1;
        if (x == PG_NIBBLES_W - 11 && y >= PG_NIBBLES_H - 12 && y <= PG_NIBBLES_H - 7) return 1;
    }
    return 0;
}

static int snake_occupies(const PgNibbles *n, int x, int y) {
    for (int i = 0; i < n->len; i++) {
        if (n->sx[i] == x && n->sy[i] == y) return 1;
    }
    return 0;
}

static void spawn_bat(PgNibbles *n) {
    for (int tries = 0; tries < 512; tries++) {
        int bx = 1 + (int)(nib_rand(n) % (uint32_t)(PG_NIBBLES_W - 2));
        int by = 1 + (int)(nib_rand(n) % (uint32_t)(PG_NIBBLES_H - 2));
        if (!pg_nibbles_wall_at(n->level, bx, by) && !snake_occupies(n, bx, by)) {
            n->bat_x = bx;
            n->bat_y = by;
            return;
        }
    }
    for (int y = 1; y < PG_NIBBLES_H - 1; y++) {
        for (int x = 1; x < PG_NIBBLES_W - 1; x++) {
            if (!pg_nibbles_wall_at(n->level, x, y) && !snake_occupies(n, x, y)) {
                n->bat_x = x;
                n->bat_y = y;
                return;
            }
        }
    }
}

static void reset_snake(PgNibbles *n) {
    int start_x = 8;
    int start_y = 3;
    n->len = 5;
    n->grow = 0;
    n->dir = PG_NIB_DIR_RIGHT;
    n->next_dir = PG_NIB_DIR_RIGHT;
    for (int i = 0; i < n->len; i++) {
        n->sx[i] = (int16_t)(start_x - i);
        n->sy[i] = (int16_t)start_y;
    }
    n->step_accum = 0.0f;
    float p = 0.135f - 0.012f * (float)(n->level - 1);
    n->step_period = p < 0.065f ? 0.065f : p;
    spawn_bat(n);
}

void pg_nibbles_init(PgNibbles *n, uint32_t seed) {
    if (!n) return;
    memset(n, 0, sizeof(*n));
    n->rng = seed ? seed : 0x51A7E666u;
    n->phase = PG_NIB_OFF;
    n->level = 1;
    n->lives = 3;
    n->step_period = 0.135f;
    n->death_cause = PG_NIB_DIE_NONE;
}

void pg_nibbles_start(PgNibbles *n, uint32_t seed) {
    if (!n) return;
    pg_nibbles_init(n, seed);
    n->phase = PG_NIB_INTRO;
    n->phase_sec = 0.0f;
    n->intro_u = 0.0f;
    n->possessed = 0.0f;
    reset_snake(n);
}

void pg_nibbles_stop(PgNibbles *n) {
    if (!n) return;
    n->phase = PG_NIB_OFF;
    n->phase_sec = 0.0f;
}

void pg_nibbles_set_dir(PgNibbles *n, int dir) {
    if (!n || dir < 0 || dir > 3) return;
    if ((n->dir + 2) % 4 == dir) return; /* Pas de demi-tour sur soi-même */
    n->next_dir = dir;
}

void pg_nibbles_action(PgNibbles *n) {
    if (!n) return;
    if (n->phase == PG_NIB_INTRO && n->phase_sec > 0.6f) {
        n->phase = PG_NIB_PLAY;
        n->phase_sec = 0.0f;
        n->intro_u = 1.0f;
        n->possessed = 1.0f;
    } else if (n->phase == PG_NIB_GAME_OVER) {
        n->level = 1;
        n->lives = 3;
        n->score = 0;
        n->bats_eaten = 0;
        n->phase = PG_NIB_PLAY;
        n->phase_sec = 0.0f;
        n->possessed = 1.0f;
        reset_snake(n);
    }
}

static void step_snake(PgNibbles *n) {
    n->dir = n->next_dir;
    int nx = n->sx[0];
    int ny = n->sy[0];
    if (n->dir == PG_NIB_DIR_RIGHT) nx++;
    else if (n->dir == PG_NIB_DIR_LEFT) nx--;
    else if (n->dir == PG_NIB_DIR_DOWN) ny++;
    else if (n->dir == PG_NIB_DIR_UP) ny--;

    if (pg_nibbles_wall_at(n->level, nx, ny)) {
        int border = (nx <= 0 || ny <= 0 || nx >= PG_NIBBLES_W - 1 || ny >= PG_NIBBLES_H - 1);
        n->death_cause = border ? PG_NIB_DIE_MUR : PG_NIB_DIE_OBSTACLE;
        n->lives--;
        n->phase = (n->lives <= 0) ? PG_NIB_GAME_OVER : PG_NIB_DEAD;
        n->phase_sec = 0.0f;
        pg_succes_observe_nibbles(n);
        return;
    }

    int tail_check = n->grow > 0 ? n->len : n->len - 1;
    for (int i = 0; i < tail_check; i++) {
        if (n->sx[i] == nx && n->sy[i] == ny) {
            n->death_cause = PG_NIB_DIE_QUEUE;
            n->lives--;
            n->phase = (n->lives <= 0) ? PG_NIB_GAME_OVER : PG_NIB_DEAD;
            n->phase_sec = 0.0f;
            pg_succes_observe_nibbles(n);
            return;
        }
    }

    int new_len = n->len;
    if (n->grow > 0 && n->len < PG_NIBBLES_MAX_LEN) {
        new_len = n->len + 1;
        n->grow--;
    }
    for (int i = new_len - 1; i > 0; i--) {
        n->sx[i] = n->sx[i - 1];
        n->sy[i] = n->sy[i - 1];
    }
    n->sx[0] = (int16_t)nx;
    n->sy[0] = (int16_t)ny;
    n->len = new_len;

    if (nx == n->bat_x && ny == n->bat_y) {
        n->score += 100 * n->level;
        n->bats_eaten++;
        n->grow += 4;
        if (n->bats_eaten >= PG_NIBBLES_BATS_PER_LEVEL) {
            n->level++;
            n->bats_eaten = 0;
            n->phase = PG_NIB_LEVEL_CLEAR;
            n->phase_sec = 0.0f;
            pg_succes_observe_nibbles(n);
        } else {
            spawn_bat(n);
        }
    }
}

void pg_nibbles_tick(PgNibbles *n, float dt) {
    if (!n || n->phase == PG_NIB_OFF) return;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;

    n->time_sec += dt;
    n->phase_sec += dt;
    n->bat_wing_phase += dt * 13.5f;

    if (n->phase == PG_NIB_INTRO) {
        const float intro_dur = 3.2f;
        n->intro_u = n->phase_sec / intro_dur;
        if (n->intro_u > 1.0f) n->intro_u = 1.0f;
        n->possessed = n->intro_u;
        if (n->phase_sec >= intro_dur) {
            n->phase = PG_NIB_PLAY;
            n->phase_sec = 0.0f;
            n->intro_u = 1.0f;
            n->possessed = 1.0f;
        }
        return;
    }

    if (n->phase == PG_NIB_LEVEL_CLEAR || n->phase == PG_NIB_DEAD) {
        if (n->phase_sec >= 1.15f) {
            reset_snake(n);
            n->phase = PG_NIB_PLAY;
            n->phase_sec = 0.0f;
        }
        return;
    }

    pg_succes_observe_nibbles(n);

    if (n->phase == PG_NIB_PLAY) {
        n->possessed = 1.0f;
        n->step_accum += dt;
        while (n->step_accum >= n->step_period && n->phase == PG_NIB_PLAY) {
            n->step_accum -= n->step_period;
            step_snake(n);
        }
    }
}
