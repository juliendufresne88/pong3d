/* Gradins en marches réelles.
 *
 * Avant cette géométrie, les planches (5 étagères de 0,20 m, écartées de
 * 0,70 m en hauteur et de +0,35 m vers le terrain) et les pieds
 * (12 rangs, +0,58 m / +0,50 m vers le terrain) n'étaient pas la même
 * formule. Il n'y a pas de gravité, de ragdoll ni d'état « mort » sur la
 * foule : les spectateurs sont des instances. Ceux dont le pied ne tombe
 * pas sur une planche sont dessinés dans le vide, sur une pente qui penche
 * vers les joueurs.
 *
 * Ici le rang 0 est le plus bas et le plus près du terrain. Chaque rang
 * suivant recule (x diminue) d'un giron et monte d'une contremarche.
 * Râteau = atan(contremarche / giron).
 */
#include "pong3d.h"

#include <math.h>

static int row_count(void) {
    return PG_STAND_LOWER_ROWS + PG_STAND_UPPER_ROWS;
}

static int seg_count(void) {
    return PG_STAND_SECTIONS * 2 - 1;
}

static float rake_of(float riser, float tread) {
    return atan2f(riser, tread) * (180.0f / 3.14159265358979323846f);
}

float pg_stand_rake_deg(int tier) {
    if (tier == 0) return rake_of(PG_STAND_LOWER_RISER, PG_STAND_LOWER_TREAD);
    if (tier == 1) return rake_of(PG_STAND_UPPER_RISER, PG_STAND_UPPER_TREAD);
    return 0.0f;
}

float pg_stand_front_nosing(void) {
    return PG_STAND_FRONT_NOSING;
}

static void seg_span(int s, float *z0, float *z1, int *aisle) {
    float z = PG_STAND_Z0;
    int i;
    for (i = 0; i < s; i++) z += (i % 2 == 0) ? PG_STAND_SECTION_W : PG_STAND_AISLE_W;
    if (aisle) *aisle = (s % 2);
    if (z0) *z0 = z;
    if (z1) *z1 = z + ((s % 2) ? PG_STAND_AISLE_W : PG_STAND_SECTION_W);
}

int pg_stand_row_count(void) {
    return row_count();
}

int pg_stand_row(int index, PgStandRow *out) {
    PgStandRow r;
    if (!out || index < 0 || index >= row_count()) return 0;
    r.index = index;
    if (index < PG_STAND_LOWER_ROWS) {
        r.tier = 0;
        r.row = index;
        r.riser = PG_STAND_LOWER_RISER;
        r.tread = PG_STAND_LOWER_TREAD;
        r.nosing_x = PG_STAND_FRONT_NOSING - (float)index * r.tread;
        r.top_y = PG_STAND_LOWER_TOP0 + (float)index * r.riser;
    } else {
        int k = index - PG_STAND_LOWER_ROWS;
        float lower_back = PG_STAND_FRONT_NOSING - (float)PG_STAND_LOWER_ROWS * PG_STAND_LOWER_TREAD;
        float lower_top = PG_STAND_LOWER_TOP0 + (float)(PG_STAND_LOWER_ROWS - 1) * PG_STAND_LOWER_RISER;
        r.tier = 1;
        r.row = k;
        r.riser = PG_STAND_UPPER_RISER;
        r.tread = PG_STAND_UPPER_TREAD;
        r.nosing_x = lower_back - (float)k * r.tread;
        r.top_y = lower_top + r.riser + (float)k * r.riser;
    }
    r.back_x = r.nosing_x - r.tread;
    r.foot_x = r.nosing_x - PG_STAND_FOOT_INSET;
    *out = r;
    return 1;
}

static int lod_for(int global_row) {
    if (global_row < 5) return 0;
    if (global_row < 13) return 2;
    return 4;
}

static float seat_z(int section, int slot) {
    float z0, z1, used, pad;
    seg_span(section * 2, &z0, &z1, 0);
    used = (float)PG_STAND_SEATS_PER_SECTION * PG_STAND_SEAT_PITCH;
    pad = (PG_STAND_SECTION_W - used) * 0.5f;
    return z0 + pad + ((float)slot + 0.5f) * PG_STAND_SEAT_PITCH;
}

int pg_stand_seat_count(void) {
    return row_count() * PG_STAND_SECTIONS * PG_STAND_SEATS_PER_SECTION;
}

int pg_stand_seat(int index, PgStandSeat *out) {
    int per, grow, rem, section, slot;
    PgStandRow row;
    PgStandSeat s;
    if (!out || index < 0 || index >= pg_stand_seat_count()) return 0;
    per = PG_STAND_SECTIONS * PG_STAND_SEATS_PER_SECTION;
    grow = index / per;
    rem = index - grow * per;
    section = rem / PG_STAND_SEATS_PER_SECTION;
    slot = rem - section * PG_STAND_SEATS_PER_SECTION;
    if (!pg_stand_row(grow, &row)) return 0;
    s.index = index;
    s.tier = row.tier;
    s.row = row.row;
    s.global_row = grow;
    s.section = section;
    s.slot = slot;
    s.foot_x = row.foot_x;
    s.foot_y = row.top_y;
    s.foot_z = seat_z(section, slot);
    s.lod = lod_for(grow);
    *out = s;
    return 1;
}

int pg_stand_foot_on_tread(float x, float y, float z) {
    int i, s, n = row_count();
    for (i = 0; i < n; i++) {
        PgStandRow r;
        if (!pg_stand_row(i, &r)) continue;
        if (x < r.back_x + 0.12f || x > r.nosing_x - 0.12f) continue;
        if (fabsf(y - r.top_y) > 0.03f) continue;
        for (s = 0; s < PG_STAND_SECTIONS; s++) {
            float z0, z1;
            seg_span(s * 2, &z0, &z1, 0);
            if (z >= z0 + 0.04f && z <= z1 - 0.04f) return 1;
        }
    }
    return 0;
}

static float stand_back_x(void) {
    PgStandRow r;
    pg_stand_row(row_count() - 1, &r);
    return r.back_x;
}

float pg_stand_inner_x(void) {
    return stand_back_x() - PG_STAND_CONCOURSE;
}

float pg_stand_wall_x(void) {
    return pg_stand_inner_x() - PG_STAND_WALL_T * 0.5f;
}

void pg_stand_roof(float *cx, float *sx, float *sz) {
    float right = PG_STAND_FRONT_NOSING + 0.40f;
    float left = pg_stand_inner_x();
    if (cx) *cx = (left + right) * 0.5f;
    if (sx) *sx = right - left;
    if (sz) *sz = (PG_STAND_Z1 - PG_STAND_Z0) + 0.6f;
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
    int rows = row_count();
    int seg = seg_count();
    int aisles = PG_STAND_SECTIONS - 1;
    return rows * seg * 4
        + rows * PG_STAND_SECTIONS
        + PG_STAND_SECTIONS
        + PG_STAND_SECTIONS * 5
        + rows * aisles * 2
        + rows * 2
        + 2
        + PG_STAND_SECTIONS;
}

int pg_stand_box(int index, PgStandBox *out) {
    int cursor = 0;
    int grow, s, sec, p, a, side;
    int rows = row_count();
    int seg = seg_count();
    PgStandBox b;
    if (!out || index < 0 || index >= pg_stand_box_count()) return 0;

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        float bot, sy, cy;
        pg_stand_row(grow, &r);
        bot = (grow == 0) ? PG_STAND_FLOOR_Y : (r.top_y - r.riser);
        sy = r.top_y - bot;
        cy = (r.top_y + bot) * 0.5f;
        for (s = 0; s < seg; s++) {
            float z0, z1, zc, zd;
            int aisle = 0;
            seg_span(s, &z0, &z1, &aisle);
            zc = (z0 + z1) * 0.5f;
            zd = z1 - z0;
            if (take(&cursor, index)) {
                box_set(&b, (r.nosing_x + r.back_x) * 0.5f, cy, zc, r.tread, sy, zd,
                        aisle ? PG_STAND_BOX_AISLE : PG_STAND_BOX_STEP, aisle ? -1 : s / 2);
                *out = b;
                return 1;
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        float bot, sy, cy;
        pg_stand_row(grow, &r);
        bot = (grow == 0) ? PG_STAND_FLOOR_Y : (r.top_y - r.riser);
        sy = r.top_y - bot;
        cy = (r.top_y + bot) * 0.5f;
        for (s = 0; s < seg; s++) {
            float z0, z1, zc, zd;
            int aisle = 0;
            seg_span(s, &z0, &z1, &aisle);
            zc = (z0 + z1) * 0.5f;
            zd = z1 - z0;
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x + 0.015f, cy, zc, 0.03f, sy, zd, PG_STAND_BOX_RISER,
                        aisle ? -1 : s / 2);
                *out = b;
                return 1;
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        pg_stand_row(grow, &r);
        for (s = 0; s < seg; s++) {
            float z0, z1, zc, zd;
            int aisle = 0;
            seg_span(s, &z0, &z1, &aisle);
            zc = (z0 + z1) * 0.5f;
            zd = z1 - z0;
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x - 0.045f, r.top_y + 0.015f, zc, 0.09f, 0.03f, zd,
                        PG_STAND_BOX_NOSING, aisle ? -1 : s / 2);
                *out = b;
                return 1;
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        pg_stand_row(grow, &r);
        for (s = 0; s < seg; s++) {
            float z0, z1, zc, zd;
            int aisle = 0;
            seg_span(s, &z0, &z1, &aisle);
            zc = (z0 + z1) * 0.5f;
            zd = z1 - z0;
            if (take(&cursor, index)) {
                box_set(&b, r.back_x + 0.05f, r.top_y + 0.012f, zc, 0.08f, 0.024f, zd * 0.98f,
                        PG_STAND_BOX_SHADOW, aisle ? -1 : s / 2);
                *out = b;
                return 1;
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        pg_stand_row(grow, &r);
        for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
            float z0, z1;
            seg_span(sec * 2, &z0, &z1, 0);
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x - 0.12f, r.top_y - 0.03f, (z0 + z1) * 0.5f,
                        0.06f, 0.04f, (z1 - z0) * 0.84f, PG_STAND_BOX_LIGHT, sec);
                *out = b;
                return 1;
            }
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        PgStandRow r;
        float z0, z1;
        pg_stand_row(0, &r);
        seg_span(sec * 2, &z0, &z1, 0);
        if (take(&cursor, index)) {
            box_set(&b, r.nosing_x + 0.05f, r.top_y + 0.45f, (z0 + z1) * 0.5f,
                    0.06f, 0.90f, (z1 - z0) - 0.08f, PG_STAND_BOX_RAIL, sec);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        PgStandRow r;
        float z0, z1;
        pg_stand_row(0, &r);
        seg_span(sec * 2, &z0, &z1, 0);
        for (p = 0; p < 5; p++) {
            float z = z0 + (z1 - z0) * ((float)p + 0.5f) / 5.0f;
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x + 0.05f, r.top_y + 0.45f, z, 0.07f, 0.90f, 0.07f,
                        PG_STAND_BOX_RAIL, sec);
                *out = b;
                return 1;
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        pg_stand_row(grow, &r);
        for (a = 0; a < PG_STAND_SECTIONS - 1; a++) {
            float z0, z1;
            seg_span(a * 2 + 1, &z0, &z1, 0);
            for (side = 0; side < 2; side++) {
                float z = (side == 0) ? z0 : z1;
                if (take(&cursor, index)) {
                    box_set(&b, r.foot_x, r.top_y + 0.45f, z, 0.05f, 0.90f, 0.05f,
                            PG_STAND_BOX_RAIL, -1);
                    *out = b;
                    return 1;
                }
            }
        }
    }

    for (grow = 0; grow < rows; grow++) {
        PgStandRow r;
        float bot, sy, cy;
        pg_stand_row(grow, &r);
        bot = (grow == 0) ? PG_STAND_FLOOR_Y : (r.top_y - r.riser);
        sy = r.top_y - bot;
        cy = (r.top_y + bot) * 0.5f;
        for (side = 0; side < 2; side++) {
            float z = (side == 0) ? PG_STAND_Z0 : PG_STAND_Z1;
            if (take(&cursor, index)) {
                box_set(&b, (r.nosing_x + r.back_x) * 0.5f, cy, z, r.tread, sy, 0.10f,
                        PG_STAND_BOX_PARAPET, -1);
                *out = b;
                return 1;
            }
        }
    }

    {
        PgStandRow r;
        float back, inner, top;
        pg_stand_row(rows - 1, &r);
        back = r.back_x;
        inner = pg_stand_inner_x();
        top = r.top_y;
        if (take(&cursor, index)) {
            box_set(&b, (back + inner) * 0.5f, top - 0.11f, 0.0f,
                    back - inner, 0.22f, PG_STAND_Z1 - PG_STAND_Z0, PG_STAND_BOX_CONCOURSE, -1);
            *out = b;
            return 1;
        }
        if (take(&cursor, index)) {
            box_set(&b, inner + 0.06f, top + 0.52f, 0.0f,
                    0.10f, 1.05f, PG_STAND_Z1 - PG_STAND_Z0, PG_STAND_BOX_PARAPET, -1);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        PgStandRow r;
        float z0, z1;
        pg_stand_row(0, &r);
        seg_span(sec * 2, &z0, &z1, 0);
        if (take(&cursor, index)) {
            box_set(&b, r.nosing_x + 0.09f, r.top_y + 0.55f, (z0 + z1) * 0.5f,
                    0.035f, 0.24f, (z1 - z0) * 0.62f, PG_STAND_BOX_BAND, sec);
            *out = b;
            return 1;
        }
    }

    return 0;
}
