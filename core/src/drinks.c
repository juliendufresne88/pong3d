/* Boissons des gradins. Déterministe : même graine et même siège, même verre.
 * Les positions au repos passent par pg_stand_seat et les boîtes du garde-corps,
 * jamais par une grille figée en dur. */
#include "pong3d.h"

#include <math.h>

static unsigned drink_hash(unsigned a, unsigned b) {
    unsigned x = a + b * 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

int pg_crowd_seat_index(int row, int file, int slot) {
    if (row < 0 || file < 0 || slot < 0) return -1;
    if (row >= PG_STAND_ROWS || file >= PG_STAND_FILES || slot >= PG_STAND_SLOTS) return -1;
    return (row * PG_STAND_FILES + file) * PG_STAND_SLOTS + slot;
}

float pg_crowd_drink_height(int kind) {
    if (kind == PG_DRINK_CUP) return 0.105f;
    if (kind == PG_DRINK_CARTON) return 0.175f;
    if (kind == PG_DRINK_BOTTLE) return 0.210f;
    return 0.0f;
}

void pg_crowd_drink_linear(unsigned seed, int seat, int spec_kind, PgCrowdDrink *out) {
    unsigned idx, h, h2, pick;
    PgCrowdDrink d;
    if (!out) return;
    d.kind = PG_DRINK_NONE;
    d.brand = PG_DRINK_GATORADE;
    d.liquid = PG_LIQ_G_ORANGE;
    d.place = PG_DRINK_FLOOR;
    d.sip = 0;
    if (seat < 0) {
        *out = d;
        return;
    }
    idx = (unsigned)seat;
    h = drink_hash(seed, idx ^ 0xD81A4u);
    /* 51/256 ≈ 19,9 %. La bande demandée est 15 %…25 %. */
    if ((h >> 24) >= 51u) {
        *out = d;
        return;
    }
    h2 = drink_hash(h, 0xB071C0A9u);
    d.brand = ((h >> 16) & 1u) ? PG_DRINK_JUICE : PG_DRINK_GATORADE;
    pick = (h >> 4) & 7u;
    if (d.brand == PG_DRINK_GATORADE) {
        d.kind = (pick < 5u) ? PG_DRINK_BOTTLE : PG_DRINK_CUP;
        d.liquid = (int)((h >> 8) % 3u);
    } else {
        unsigned v = pick % 3u;
        d.kind = (v == 0u) ? PG_DRINK_BOTTLE : (v == 1u ? PG_DRINK_CARTON : PG_DRINK_CUP);
        d.liquid = PG_LIQ_J_ORANGE + (int)((h >> 8) % 3u);
    }
    pick = h2 % 100u;
    if (pick < 46u) d.place = PG_DRINK_HELD;
    else if (pick < 76u) d.place = PG_DRINK_FLOOR;
    else d.place = PG_DRINK_RAIL;
    d.sip = (d.place == PG_DRINK_HELD && ((h2 >> 9) & 3u) == 0u) ? 1 : 0;
    if (d.place == PG_DRINK_HELD && (spec_kind == PG_SPEC_CHILD || spec_kind == PG_SPEC_SLEEPER)) {
        d.place = PG_DRINK_FLOOR;
        d.sip = 0;
    }
    *out = d;
}

void pg_crowd_drink(unsigned seed, int row, int file, int slot, int spec_kind, PgCrowdDrink *out) {
    int idx = (row * PG_STAND_FILES + file) * PG_STAND_SLOTS + slot;
    pg_crowd_drink_linear(seed, idx, spec_kind, out);
}

/* Garde-corps avant du bloc : la longue barre, pas les poteaux. */
static int front_rail(int section, float *x, float *top, float *z0, float *z1) {
    int i, n = pg_stand_box_count();
    float best = 0.0f;
    int found = 0;
    for (i = 0; i < n; i++) {
        PgStandBox b;
        if (!pg_stand_box(i, &b)) continue;
        if (b.kind != PG_STAND_BOX_RAIL || b.section != section) continue;
        if (b.sz < 0.5f || b.sz < best) continue;
        best = b.sz;
        if (x) *x = b.x;
        if (top) *top = b.y + b.sy * 0.5f;
        if (z0) *z0 = b.z - b.sz * 0.5f;
        if (z1) *z1 = b.z + b.sz * 0.5f;
        found = 1;
    }
    return found;
}

/* Nez de la marche : le verre pose sur le giron, juste derrière le nez.
 * La hauteur est top_y du rang (pg_stand_row), pas un plancher unique. */
static int row_ledge(int row, float *x, float *top) {
    PgStandRow r;
    if (!pg_stand_row(row, &r)) return 0;
    if (x) *x = r.nosing_x - 0.05f;
    if (top) *top = r.top_y;
    return 1;
}

/* Sol côté terrain, devant la première marche : le bas de cette contremarche. */
static int front_step_floor(float *nose, float *floor_y) {
    int i, n = pg_stand_box_count();
    float best = -1.0e9f;
    float y = 0.0f;
    int found = 0;
    for (i = 0; i < n; i++) {
        PgStandBox b;
        float edge;
        if (!pg_stand_box(i, &b)) continue;
        if (b.kind != PG_STAND_BOX_STEP) continue;
        edge = b.x + b.sx * 0.5f;
        if (edge <= best) continue;
        best = edge;
        y = b.y - b.sy * 0.5f;
        found = 1;
    }
    if (!found) return 0;
    if (nose) *nose = best;
    if (floor_y) *floor_y = y;
    return 1;
}

int pg_crowd_drink_rest(const PgCrowdDrink *d, int row, int file, int slot, PgDrinkRest *out) {
    int index;
    PgStandSeat s;
    float h, side, rx, top, z0, z1, z, lx;
    if (!d || !out || d->kind == PG_DRINK_NONE) return 0;
    index = pg_crowd_seat_index(row, file, slot);
    if (index < 0 || !pg_stand_seat(index, &s)) return 0;
    h = pg_crowd_drink_height(d->kind);
    side = (slot & 1) ? 1.0f : -1.0f;
    out->height = h;
    out->visible = (s.lod < 4) ? 1 : 0;
    if (d->place == PG_DRINK_RAIL && row == 0 && front_rail(s.section, &rx, &top, &z0, &z1)) {
        z = s.foot_z;
        if (z < z0 + 0.08f) z = z0 + 0.08f;
        if (z > z1 - 0.08f) z = z1 - 0.08f;
        out->x = rx;
        out->y = top + h * 0.5f;
        out->z = z;
        out->surface = PG_DRINK_RAIL;
        return 1;
    }
    if (d->place == PG_DRINK_RAIL && row_ledge(row, &lx, &top)) {
        out->x = lx;
        out->y = top + h * 0.5f;
        out->z = s.foot_z;
        out->surface = PG_DRINK_RAIL;
        return 1;
    }
    /* Plancher du rang, à côté des pieds. Tenu : le client remplace par la main ;
     * ce point reste un repli à hauteur de buste si la pose manque. */
    out->x = s.foot_x;
    out->z = s.foot_z + side * 0.12f;
    if (d->place == PG_DRINK_HELD) {
        out->y = s.foot_y + 0.95f;
        out->z = s.foot_z - 0.10f;
        out->surface = PG_DRINK_HELD;
    } else {
        out->y = s.foot_y + h * 0.5f;
        out->surface = PG_DRINK_FLOOR;
    }
    return 1;
}

int pg_crowd_cooler_count(void) {
    return PG_STAND_SECTIONS;
}

int pg_crowd_cooler(int i, float *x, float *y, float *z) {
    float rx, top, z0, z1, nose, floor_y;
    if (i < 0 || i >= PG_STAND_SECTIONS) return 0;
    if (!front_rail(i, &rx, &top, &z0, &z1)) return 0;
    if (!front_step_floor(&nose, &floor_y)) return 0;
    (void)rx;
    (void)top;
    /* Devant la première marche, sur le sol côté terrain. */
    if (x) *x = nose + 0.55f;
    if (y) *y = floor_y;
    if (z) *z = (z0 + z1) * 0.5f;
    return 1;
}
