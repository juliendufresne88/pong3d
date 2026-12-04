/* Gradins plats. Tous les rangs partagent le même plancher (râteau 0).
 * Le rang 0 est le plus près du terrain ; chaque rang suivant recule de
 * 0,80 m sans monter. Deux files par rang, à la même hauteur.
 * 24 × 2 × 43 = 2064 places, le plafond des visages uniques.
 */
#include "pong3d.h"

#include <math.h>

static const int k_sec_n[PG_STAND_SECTIONS] = {11, 11, 11, 10};

static float layout_span(void) {
    return (float)PG_STAND_SLOTS * PG_STAND_SEAT_PITCH
        + (float)(PG_STAND_SECTIONS - 1) * PG_STAND_AISLE_W;
}

static float z_origin(void) {
    return -layout_span() * 0.5f;
}

float pg_stand_rake_deg(int tier) {
    (void)tier;
    return 0.0f;
}

float pg_stand_front_nosing(void) {
    return PG_STAND_FRONT;
}

int pg_stand_row_count(void) {
    return PG_STAND_ROWS;
}

int pg_stand_row(int index, PgStandRow *out) {
    PgStandRow r;
    if (!out || index < 0 || index >= PG_STAND_ROWS) return 0;
    r.index = index;
    r.tier = 0;
    r.row = index;
    r.riser = 0.0f;
    r.tread = PG_STAND_ROW_DEPTH;
    r.nosing_x = PG_STAND_FRONT - (float)index * PG_STAND_ROW_DEPTH;
    r.back_x = r.nosing_x - PG_STAND_ROW_DEPTH;
    r.top_y = PG_STAND_FLOOR_TOP;
    r.foot_x = r.nosing_x - PG_STAND_FILE_INSET;
    *out = r;
    return 1;
}

static int lod_for(int row) {
    if (row < 6) return 0;
    if (row < 14) return 2;
    return 4;
}

/* slot 0..42 le long de +z, en quatre blocs séparés par une allée. */
static void slot_place(int slot, float *z, int *section) {
    int sec, base = 0;
    float zpos = z_origin();
    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        int n = k_sec_n[sec];
        if (slot < base + n) {
            if (z) *z = zpos + ((float)(slot - base) + 0.5f) * PG_STAND_SEAT_PITCH;
            if (section) *section = sec;
            return;
        }
        zpos += (float)n * PG_STAND_SEAT_PITCH + PG_STAND_AISLE_W;
        base += n;
    }
    if (z) *z = zpos;
    if (section) *section = PG_STAND_SECTIONS - 1;
}

static void section_span(int sec, float *z0, float *z1) {
    int s, base = 0;
    float zpos = z_origin();
    for (s = 0; s < sec; s++) {
        zpos += (float)k_sec_n[s] * PG_STAND_SEAT_PITCH + PG_STAND_AISLE_W;
        base += k_sec_n[s];
    }
    if (z0) *z0 = zpos;
    if (z1) *z1 = zpos + (float)k_sec_n[sec] * PG_STAND_SEAT_PITCH;
    (void)base;
}

int pg_stand_seat_count(void) {
    return PG_STAND_ROWS * PG_STAND_FILES * PG_STAND_SLOTS;
}

int pg_stand_seat(int index, PgStandSeat *out) {
    int row, file, slot, section;
    float z;
    PgStandRow geom;
    PgStandSeat s;
    if (!out || index < 0 || index >= pg_stand_seat_count()) return 0;
    row = index / (PG_STAND_FILES * PG_STAND_SLOTS);
    file = (index / PG_STAND_SLOTS) % PG_STAND_FILES;
    slot = index % PG_STAND_SLOTS;
    if (!pg_stand_row(row, &geom)) return 0;
    slot_place(slot, &z, &section);
    s.index = index;
    s.tier = file;
    s.row = row;
    s.global_row = row;
    s.section = section;
    s.slot = slot;
    s.foot_x = geom.nosing_x - PG_STAND_FILE_INSET - (float)file * PG_STAND_FILE_GAP;
    s.foot_y = PG_STAND_FLOOR_TOP;
    s.foot_z = z;
    s.lod = lod_for(row);
    *out = s;
    return 1;
}

int pg_stand_foot_on_tread(float x, float y, float z) {
    int row, sec;
    if (fabsf(y - PG_STAND_FLOOR_TOP) > 1.0e-3f) return 0;
    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        pg_stand_row(row, &r);
        if (x <= r.back_x + 0.05f || x >= r.nosing_x - 0.05f) continue;
        for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
            float z0, z1;
            section_span(sec, &z0, &z1);
            if (z >= z0 + 0.02f && z <= z1 - 0.02f) return 1;
        }
    }
    return 0;
}

float pg_stand_inner_x(void) {
    return PG_STAND_FRONT - (float)PG_STAND_ROWS * PG_STAND_ROW_DEPTH - PG_STAND_REAR_GAP;
}

float pg_stand_wall_x(void) {
    return pg_stand_inner_x() - PG_STAND_WALL_T * 0.5f;
}

void pg_stand_roof(float *cx, float *sx, float *sz) {
    float right = PG_STAND_FRONT + 0.35f;
    float left = pg_stand_inner_x();
    if (cx) *cx = (left + right) * 0.5f;
    if (sx) *sx = right - left;
    if (sz) *sz = layout_span() + 1.2f;
}

void pg_stand_floor_extra(float *cx, float *sx) {
    float outer = pg_stand_wall_x() - PG_STAND_WALL_T * 0.5f - 0.15f;
    float join = -PG_STAND_HALL_HALF_X;
    if (cx) *cx = (join + outer) * 0.5f;
    if (sx) *sx = join - outer;
}

static void box_set(PgStandBox *b, float x, float y, float z, float sx, float sy, float sz, int kind, int section) {
    b->x = x;
    b->y = y;
    b->z = z;
    b->sx = sx;
    b->sy = sy;
    b->sz = sz;
    b->kind = kind;
    b->section = section;
}

static int take(int *cursor, int want) {
    int here = *cursor;
    *cursor += 1;
    return here == want;
}

int pg_stand_box_count(void) {
    return PG_STAND_SECTIONS
        + (PG_STAND_SECTIONS - 1)
        + PG_STAND_ROWS * PG_STAND_SECTIONS
        + PG_STAND_SECTIONS
        + PG_STAND_SECTIONS * 4
        + (PG_STAND_SECTIONS - 1) * 2
        + 1
        + 2
        + PG_STAND_SECTIONS;
}

int pg_stand_box(int index, PgStandBox *out) {
    int cursor = 0;
    int sec, row, p, side;
    float depth = (float)PG_STAND_ROWS * PG_STAND_ROW_DEPTH;
    float x_mid = PG_STAND_FRONT - depth * 0.5f;
    float slab_y = PG_STAND_FLOOR_TOP - PG_STAND_SLAB_T * 0.5f;
    PgStandBox b;
    if (!out || index < 0 || index >= pg_stand_box_count()) return 0;

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        float z0, z1;
        section_span(sec, &z0, &z1);
        if (take(&cursor, index)) {
            box_set(&b, x_mid, slab_y, (z0 + z1) * 0.5f, depth, PG_STAND_SLAB_T, z1 - z0,
                    PG_STAND_BOX_STEP, sec);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS - 1; sec++) {
        float a, b0, z0, z1;
        section_span(sec, &a, &z0);
        section_span(sec + 1, &z1, &b0);
        (void)a;
        (void)b0;
        if (take(&cursor, index)) {
            box_set(&b, x_mid, slab_y, (z0 + z1) * 0.5f, depth, PG_STAND_SLAB_T, z1 - z0,
                    PG_STAND_BOX_AISLE, -1);
            *out = b;
            return 1;
        }
    }

    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        pg_stand_row(row, &r);
        for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
            float z0, z1;
            section_span(sec, &z0, &z1);
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x - 0.03f, PG_STAND_FLOOR_TOP + 0.012f, (z0 + z1) * 0.5f,
                        0.06f, 0.024f, (z1 - z0) * 0.96f, PG_STAND_BOX_NOSING, sec);
                *out = b;
                return 1;
            }
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        float z0, z1;
        section_span(sec, &z0, &z1);
        if (take(&cursor, index)) {
            box_set(&b, PG_STAND_FRONT + 0.05f, PG_STAND_FLOOR_TOP + 0.48f, (z0 + z1) * 0.5f,
                    0.06f, 0.96f, (z1 - z0) - 0.08f, PG_STAND_BOX_RAIL, sec);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        float z0, z1;
        section_span(sec, &z0, &z1);
        for (p = 0; p < 4; p++) {
            float z = z0 + (z1 - z0) * ((float)p + 0.5f) / 4.0f;
            if (take(&cursor, index)) {
                box_set(&b, PG_STAND_FRONT + 0.05f, PG_STAND_FLOOR_TOP + 0.48f, z,
                        0.07f, 0.96f, 0.07f, PG_STAND_BOX_RAIL, sec);
                *out = b;
                return 1;
            }
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS - 1; sec++) {
        float a, b0, z0, z1;
        section_span(sec, &a, &z0);
        section_span(sec + 1, &z1, &b0);
        (void)a;
        (void)b0;
        for (side = 0; side < 2; side++) {
            float z = (side == 0) ? z0 : z1;
            if (take(&cursor, index)) {
                box_set(&b, x_mid, PG_STAND_FLOOR_TOP + 0.45f, z,
                        depth * 0.98f, 0.04f, 0.05f, PG_STAND_BOX_RAIL, -1);
                *out = b;
                return 1;
            }
        }
    }

    if (take(&cursor, index)) {
        float back = PG_STAND_FRONT - depth;
        box_set(&b, (back + pg_stand_inner_x()) * 0.5f, PG_STAND_FLOOR_TOP - PG_STAND_SLAB_T * 0.5f, 0.0f,
                pg_stand_inner_x() - back, PG_STAND_SLAB_T, layout_span(),
                PG_STAND_BOX_CONCOURSE, -1);
        /* sx must be positive: inner is more negative than back, so back - inner. */
        b.sx = back - pg_stand_inner_x();
        b.x = (back + pg_stand_inner_x()) * 0.5f;
        *out = b;
        return 1;
    }

    for (side = 0; side < 2; side++) {
        float z = (side == 0) ? z_origin() : (z_origin() + layout_span());
        if (take(&cursor, index)) {
            box_set(&b, x_mid, PG_STAND_FLOOR_TOP + 0.45f, z, depth, 0.90f, 0.08f,
                    PG_STAND_BOX_PARAPET, -1);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        float z0, z1;
        section_span(sec, &z0, &z1);
        if (take(&cursor, index)) {
            box_set(&b, PG_STAND_FRONT + 0.09f, PG_STAND_FLOOR_TOP + 0.55f, (z0 + z1) * 0.5f,
                    0.035f, 0.22f, (z1 - z0) * 0.55f, PG_STAND_BOX_BAND, sec);
            *out = b;
            return 1;
        }
    }

    return 0;
}
