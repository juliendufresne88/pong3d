#include "pg_nibbles.h"
#include "pg_succes.h"
#include <string.h>

#define PG_NIB_NET_MAGIC 0x54334750u /* 'PG3T' little-endian */
#define PG_NIB1_MAGIC 0x3142494Eu    /* 'NIB1' little-endian */
#define PG_NIB2_MAGIC 0x3242494Eu    /* 'NIB2' little-endian */
#define PG_NIB_NET_VERSION 1
#define PG_NIB_NET_SNAP 4
#define PG_NIB_NET_HDR 8
#define PG_NIB_NET_MAX_PKT 512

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

static void nib_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static void nib_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static uint32_t nib_ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t nib_ru16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

int pg_nibbles_payload_max_len(void) {
    /* 8 octets d'en-tête + magie + 12 champs + longueur envoyée + 4 octets/segment. */
    return (PG_NIB_NET_MAX_PKT - 8 - 4 - 48 - 4) / 4;
}

int pg_nibbles_pack_snap(uint8_t *out, int cap, const PgNibbles *n) {
    int len, send, payload, total, i;
    uint8_t *q;
    if (!out || !n || cap < 64) return -1;
    len = n->len;
    if (len < 0) len = 0;
    if (len > PG_NIBBLES_MAX_LEN) len = PG_NIBBLES_MAX_LEN;
    send = len;
    if (send > pg_nibbles_payload_max_len()) send = pg_nibbles_payload_max_len();
    payload = 4 + 48 + 4 + send * 4;
    total = 8 + payload;
    if (total > cap || total > PG_NIB_NET_MAX_PKT) return -1;
    nib_u32(out, PG_NIB_NET_MAGIC);
    out[4] = (uint8_t)PG_NIB_NET_VERSION;
    out[5] = (uint8_t)PG_NIB_NET_SNAP;
    nib_u16(out + 6, (uint16_t)total);
    q = out + 8;
    nib_u32(q, PG_NIB1_MAGIC); q += 4;
    nib_u32(q, n->rng); q += 4;
    nib_u32(q, (uint32_t)n->phase); q += 4;
    nib_u32(q, (uint32_t)n->level); q += 4;
    nib_u32(q, (uint32_t)n->lives); q += 4;
    nib_u32(q, (uint32_t)n->score); q += 4;
    nib_u32(q, (uint32_t)n->bats_eaten); q += 4;
    nib_u32(q, (uint32_t)n->dir); q += 4;
    nib_u32(q, (uint32_t)n->next_dir); q += 4;
    nib_u32(q, (uint32_t)len); q += 4;
    nib_u32(q, (uint32_t)n->grow); q += 4;
    nib_u32(q, (uint32_t)n->bat_x); q += 4;
    nib_u32(q, (uint32_t)n->bat_y); q += 4;
    nib_u32(q, (uint32_t)send); q += 4;
    for (i = 0; i < send; i++) {
        nib_u16(q, (uint16_t)n->sx[i]); q += 2;
        nib_u16(q, (uint16_t)n->sy[i]); q += 2;
    }
    return total;
}

int pg_nibbles_is_snap(const uint8_t *p, int n) {
    if (!p || n < 12) return 0;
    if (nib_ru32(p) != PG_NIB_NET_MAGIC) return 0;
    if (p[4] != (uint8_t)PG_NIB_NET_VERSION) return 0;
    if (p[5] != (uint8_t)PG_NIB_NET_SNAP) return 0;
    if (nib_ru16(p + 6) > (uint16_t)n) return 0;
    return nib_ru32(p + 8) == PG_NIB1_MAGIC;
}

int pg_nibbles_unpack_snap(const uint8_t *p, int n, PgNibbles *dst) {
    const uint8_t *q;
    int send, i, len;
    /* Assez d'octets pour magie + 13 u32. Les octets après `send` segments
     * (extension compatible) sont ignorés : le paquet n'est pas rejeté. */
    if (!dst || !pg_nibbles_is_snap(p, n) || n < 8 + 4 + 48 + 4) return 0;
    len = (int)nib_ru32(p + 44);
    send = (int)nib_ru32(p + 60);
    if (len < 0) len = 0;
    if (len > PG_NIBBLES_MAX_LEN) len = PG_NIBBLES_MAX_LEN;
    if (send < 0) send = 0;
    if (send > len) send = len;
    if (send > PG_NIBBLES_MAX_LEN) send = PG_NIBBLES_MAX_LEN;
    if (8 + 4 + 48 + 4 + send * 4 > n) return 0;
    q = p + 12;
    dst->rng = nib_ru32(q); q += 4;
    dst->phase = (int)nib_ru32(q); q += 4;
    dst->level = (int)nib_ru32(q); q += 4;
    dst->lives = (int)nib_ru32(q); q += 4;
    dst->score = (int)nib_ru32(q); q += 4;
    dst->bats_eaten = (int)nib_ru32(q); q += 4;
    dst->dir = (int)nib_ru32(q); q += 4;
    dst->next_dir = (int)nib_ru32(q); q += 4;
    q += 4; /* len déjà lu */
    dst->grow = (int)nib_ru32(q); q += 4;
    dst->bat_x = (int)nib_ru32(q); q += 4;
    dst->bat_y = (int)nib_ru32(q); q += 4;
    q += 4; /* send déjà lu */
    dst->len = len;
    for (i = 0; i < send; i++) {
        dst->sx[i] = (int16_t)nib_ru16(q); q += 2;
        dst->sy[i] = (int16_t)nib_ru16(q); q += 2;
    }
    return 1;
}

int pg_nibbles_ext_max_count(void) {
    return PG_NIB2_MAX_COUNT;
}

int pg_nibbles_pack_ext(uint8_t *out, int cap, const PgNibbles *n, int offset, int count) {
    int total, i, len;
    uint8_t *q;
    if (!out || !n || offset < 0 || count <= 0) return -1;
    if (count > PG_NIB2_MAX_COUNT) return -1;
    len = n->len;
    if (len < 0) len = 0;
    if (len > PG_NIBBLES_MAX_LEN) len = PG_NIBBLES_MAX_LEN;
    if (offset + count > len || offset + count > PG_NIBBLES_MAX_LEN) return -1;
    total = 8 + 16 + count * 4;
    if (total > cap || total > PG_NIB_NET_MAX_PKT) return -1;
    nib_u32(out, PG_NIB_NET_MAGIC);
    out[4] = (uint8_t)PG_NIB_NET_VERSION;
    out[5] = (uint8_t)PG_NIB_NET_SNAP;
    nib_u16(out + 6, (uint16_t)total);
    q = out + 8;
    nib_u32(q, PG_NIB2_MAGIC); q += 4;
    nib_u32(q, n->rng); q += 4;
    nib_u32(q, (uint32_t)offset); q += 4;
    nib_u32(q, (uint32_t)count); q += 4;
    for (i = 0; i < count; i++) {
        nib_u16(q, (uint16_t)n->sx[offset + i]); q += 2;
        nib_u16(q, (uint16_t)n->sy[offset + i]); q += 2;
    }
    return total;
}

int pg_nibbles_is_ext(const uint8_t *p, int n) {
    if (!p || n < 12) return 0;
    if (nib_ru32(p) != PG_NIB_NET_MAGIC) return 0;
    if (p[4] != (uint8_t)PG_NIB_NET_VERSION) return 0;
    if (p[5] != (uint8_t)PG_NIB_NET_SNAP) return 0;
    if (nib_ru16(p + 6) > (uint16_t)n) return 0;
    return nib_ru32(p + 8) == PG_NIB2_MAGIC;
}

int pg_nibbles_unpack_ext(const uint8_t *p, int n, PgNibbles *dst, int have_nib1, uint32_t nib_rng, int nib_len) {
    const uint8_t *q;
    uint32_t rng, offset, count, i;
    if (!dst || !pg_nibbles_is_ext(p, n) || n < 8 + 16) return 0;
    q = p + 12;
    rng = nib_ru32(q); q += 4;
    offset = nib_ru32(q); q += 4;
    count = nib_ru32(q); q += 4;
    /* NIB2 avant NIB1, ou rng / offset incohérents : ne pas toucher au plateau. */
    if (!have_nib1 || rng != nib_rng || (int)offset > nib_len) return 0;
    if (count > (uint32_t)PG_NIB2_MAX_COUNT) return 0;
    if (8 + 16 + (int)count * 4 > n) return 0;
    if ((int)(offset + count) > PG_NIBBLES_MAX_LEN) return 0;
    for (i = 0; i < count; i++) {
        dst->sx[offset + i] = (int16_t)nib_ru16(q); q += 2;
        dst->sy[offset + i] = (int16_t)nib_ru16(q); q += 2;
    }
    if ((int)(offset + count) > dst->len) dst->len = (int)(offset + count);
    return 1;
}

void pg_nibbles_apply_net_keys(PgNibbles *n, uint32_t keys) {
    if (!n || n->phase == PG_NIB_OFF) return;
    if (keys & PG_NIB_NET_UP) pg_nibbles_set_dir(n, PG_NIB_DIR_UP);
    else if (keys & PG_NIB_NET_DOWN) pg_nibbles_set_dir(n, PG_NIB_DIR_DOWN);
    else if (keys & PG_NIB_NET_LEFT) pg_nibbles_set_dir(n, PG_NIB_DIR_LEFT);
    else if (keys & PG_NIB_NET_RIGHT) pg_nibbles_set_dir(n, PG_NIB_DIR_RIGHT);
    if (keys & PG_NIB_NET_ACTION) pg_nibbles_action(n);
}
