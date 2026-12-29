/* Tribune à 25°. Chaque rang est une marche plane.
 * Contremarche = giron × tan(25°). Les pieds sont sur le dessus de la marche.
 * 24 × 2 × 43 = 2064 places. La file du fond est décalée d'un demi-pas.
 */
#include "pong3d.h"

#include <math.h>

static const int k_sec_n[PG_STAND_SECTIONS] = {11, 11, 11, 10};
static const float k_pi = 3.14159265358979323846f;

float pg_stand_riser(void) {
    return PG_STAND_ROW_DEPTH * tanf(PG_STAND_RAKE_DEG * k_pi / 180.0f);
}

float pg_stand_rake_deg(int tier) {
    (void)tier;
    return atan2f(pg_stand_riser(), PG_STAND_ROW_DEPTH) * (180.0f / k_pi);
}

float pg_stand_front_nosing(void) {
    return PG_STAND_FRONT;
}

static float section_len(int n) {
    return (float)n * PG_STAND_SEAT_PITCH + 2.0f * PG_STAND_SEC_PAD;
}

static float layout_span(void) {
    float s = 0.0f;
    int i;
    for (i = 0; i < PG_STAND_SECTIONS; i++) s += section_len(k_sec_n[i]);
    s += (float)(PG_STAND_SECTIONS - 1) * PG_STAND_AISLE_W;
    return s;
}

static float z_origin(void) {
    return -layout_span() * 0.5f;
}

int pg_stand_row_count(void) {
    return PG_STAND_ROWS;
}

int pg_stand_row(int index, PgStandRow *out) {
    PgStandRow r;
    float rise;
    if (!out || index < 0 || index >= PG_STAND_ROWS) return 0;
    rise = pg_stand_riser();
    r.index = index;
    r.tier = 0;
    r.row = index;
    r.riser = rise;
    r.tread = PG_STAND_ROW_DEPTH;
    r.nosing_x = PG_STAND_FRONT - (float)index * PG_STAND_ROW_DEPTH;
    r.back_x = r.nosing_x - PG_STAND_ROW_DEPTH;
    r.top_y = PG_STAND_FLOOR_TOP + (float)index * rise;
    r.foot_x = r.nosing_x - PG_STAND_FILE_INSET;
    *out = r;
    return 1;
}

static int lod_for(int row) {
    if (row < 6) return 0;
    if (row < 14) return 2;
    return 4;
}

static void section_span(int sec, float *z0, float *z1) {
    int s;
    float zpos = z_origin();
    for (s = 0; s < sec; s++) zpos += section_len(k_sec_n[s]) + PG_STAND_AISLE_W;
    if (z0) *z0 = zpos;
    if (z1) *z1 = zpos + section_len(k_sec_n[sec]);
}

static void slot_place(int slot, int file, float *z, int *section) {
    int sec, base = 0;
    float zpos = z_origin();
    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        int n = k_sec_n[sec];
        if (slot < base + n) {
            float local = zpos + PG_STAND_SEC_PAD + ((float)(slot - base) + 0.5f) * PG_STAND_SEAT_PITCH;
            if (file) local += PG_STAND_STAGGER;
            if (z) *z = local;
            if (section) *section = sec;
            return;
        }
        zpos += section_len(n) + PG_STAND_AISLE_W;
        base += n;
    }
    if (z) *z = zpos;
    if (section) *section = PG_STAND_SECTIONS - 1;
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
    slot_place(slot, file, &z, &section);
    s.index = index;
    s.tier = file;
    s.row = row;
    s.global_row = row;
    s.section = section;
    s.slot = slot;
    s.foot_x = geom.nosing_x - PG_STAND_FILE_INSET - (float)file * PG_STAND_FILE_GAP;
    s.foot_y = geom.top_y;
    s.foot_z = z;
    s.lod = lod_for(row);
    *out = s;
    return 1;
}

int pg_stand_foot_on_tread(float x, float y, float z) {
    int row, sec;
    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        if (!pg_stand_row(row, &r)) continue;
        if (fabsf(y - r.top_y) > 1.0e-3f) continue;
        if (x <= r.back_x + 0.08f || x >= r.nosing_x - 0.08f) continue;
        for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
            float z0, z1;
            section_span(sec, &z0, &z1);
            if (z >= z0 + 0.05f && z <= z1 - 0.05f) return 1;
        }
    }
    return 0;
}

float pg_stand_min_clearance(void) {
    /* Œil à PG_STAND_EYE_H, tête du rang devant à PG_STAND_HEAD_H,
     * même file, un giron plus près du terrain. Point visé : bord proche
     * du plan de jeu (x = -demi-largeur, y = 0). */
    float rise = pg_stand_riser();
    float focus_x = -PG_COURT_WID * 0.5f;
    float focus_y = 0.0f;
    float worst = 1.0e9f;
    int row, file;
    for (row = 1; row < PG_STAND_ROWS; row++) {
        for (file = 0; file < PG_STAND_FILES; file++) {
            float inset = PG_STAND_FILE_INSET + (float)file * PG_STAND_FILE_GAP;
            float xe = PG_STAND_FRONT - (float)row * PG_STAND_ROW_DEPTH - inset;
            float ye = PG_STAND_FLOOR_TOP + (float)row * rise + PG_STAND_EYE_H;
            float xh = PG_STAND_FRONT - (float)(row - 1) * PG_STAND_ROW_DEPTH - inset;
            float yh = PG_STAND_FLOOR_TOP + (float)(row - 1) * rise + PG_STAND_HEAD_H;
            float t = (xh - xe) / (focus_x - xe);
            float yline = ye + t * (focus_y - ye);
            float c = yline - yh;
            if (c < worst) worst = c;
        }
    }
    return worst;
}

float pg_stand_inner_x(void) {
    return PG_STAND_FRONT - (float)PG_STAND_ROWS * PG_STAND_ROW_DEPTH - PG_STAND_REAR_GAP;
}

float pg_stand_wall_x(void) {
    return pg_stand_inner_x() - PG_STAND_WALL_T * 0.5f;
}

void pg_stand_roof(float *cx, float *sx, float *sz) {
    float right = PG_STAND_FRONT + 0.40f;
    float left = pg_stand_inner_x();
    if (cx) *cx = (left + right) * 0.5f;
    if (sx) *sx = right - left;
    if (sz) *sz = layout_span() + 1.4f;
}

void pg_stand_floor_extra(float *cx, float *sx) {
    float outer = pg_stand_wall_x() - PG_STAND_WALL_T * 0.5f - 0.20f;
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

static int seg_count(void) {
    return PG_STAND_SECTIONS * 2 - 1;
}

int pg_stand_box_count(void) {
    int seg = seg_count();
    int aisles = PG_STAND_SECTIONS - 1;
    return PG_STAND_ROWS * seg * 2
        + PG_STAND_SECTIONS
        + PG_STAND_SECTIONS * 4
        + PG_STAND_ROWS * aisles * 2
        + 2
        + PG_STAND_SECTIONS;
}

static void seg_at(int s, float *z0, float *z1, int *aisle, int *section) {
    int sec = 0;
    float zpos = z_origin();
    int i = 0;
    while (sec < PG_STAND_SECTIONS) {
        float len = section_len(k_sec_n[sec]);
        if (i == s) {
            if (z0) *z0 = zpos;
            if (z1) *z1 = zpos + len;
            if (aisle) *aisle = 0;
            if (section) *section = sec;
            return;
        }
        i++;
        zpos += len;
        if (sec < PG_STAND_SECTIONS - 1) {
            if (i == s) {
                if (z0) *z0 = zpos;
                if (z1) *z1 = zpos + PG_STAND_AISLE_W;
                if (aisle) *aisle = 1;
                if (section) *section = -1;
                return;
            }
            i++;
            zpos += PG_STAND_AISLE_W;
        }
        sec++;
    }
}

int pg_stand_box(int index, PgStandBox *out) {
    int cursor = 0;
    int row, s, sec, p, side, a;
    int seg = seg_count();
    float rise = pg_stand_riser();
    PgStandBox b;
    if (!out || index < 0 || index >= pg_stand_box_count()) return 0;

    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        float bot, sy, cy;
        pg_stand_row(row, &r);
        bot = (row == 0) ? -0.25f : (r.top_y - rise);
        sy = r.top_y - bot;
        cy = (r.top_y + bot) * 0.5f;
        for (s = 0; s < seg; s++) {
            float z0 = 0.0f, z1 = 0.0f;
            int aisle = 0, section = -1;
            seg_at(s, &z0, &z1, &aisle, &section);
            if (take(&cursor, index)) {
                box_set(&b, (r.nosing_x + r.back_x) * 0.5f, cy, (z0 + z1) * 0.5f,
                        PG_STAND_ROW_DEPTH, sy, z1 - z0,
                        aisle ? PG_STAND_BOX_AISLE : PG_STAND_BOX_STEP, section);
                *out = b;
                return 1;
            }
        }
    }

    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        float bot, sy, cy;
        pg_stand_row(row, &r);
        bot = (row == 0) ? -0.25f : (r.top_y - rise);
        sy = r.top_y - bot;
        cy = (r.top_y + bot) * 0.5f;
        for (s = 0; s < seg; s++) {
            float z0 = 0.0f, z1 = 0.0f;
            int aisle = 0, section = -1;
            seg_at(s, &z0, &z1, &aisle, &section);
            if (take(&cursor, index)) {
                box_set(&b, r.nosing_x + 0.015f, cy, (z0 + z1) * 0.5f,
                        0.03f, sy, z1 - z0, PG_STAND_BOX_RISER, section);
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
                    0.06f, 0.96f, (z1 - z0) - 0.10f, PG_STAND_BOX_RAIL, sec);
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

    for (row = 0; row < PG_STAND_ROWS; row++) {
        PgStandRow r;
        pg_stand_row(row, &r);
        for (a = 0; a < PG_STAND_SECTIONS - 1; a++) {
            float z0, z1, a0, b1;
            section_span(a, &a0, &z0);
            section_span(a + 1, &z1, &b1);
            (void)a0;
            (void)b1;
            for (side = 0; side < 2; side++) {
                float z = (side == 0) ? z0 : z1;
                if (take(&cursor, index)) {
                    box_set(&b, (r.nosing_x + r.back_x) * 0.5f, r.top_y + 0.45f, z,
                            PG_STAND_ROW_DEPTH * 0.92f, 0.90f, 0.05f, PG_STAND_BOX_RAIL, -1);
                    *out = b;
                    return 1;
                }
            }
        }
    }

    for (side = 0; side < 2; side++) {
        float z = (side == 0) ? z_origin() : z_origin() + layout_span();
        float depth = (float)PG_STAND_ROWS * PG_STAND_ROW_DEPTH;
        float xmid = PG_STAND_FRONT - depth * 0.5f;
        if (take(&cursor, index)) {
            box_set(&b, xmid, PG_STAND_FLOOR_TOP + 11.0f * 0.5f, z,
                    depth, 11.0f, 0.10f, PG_STAND_BOX_PARAPET, -1);
            *out = b;
            return 1;
        }
    }

    for (sec = 0; sec < PG_STAND_SECTIONS; sec++) {
        float z0, z1;
        section_span(sec, &z0, &z1);
        if (take(&cursor, index)) {
            box_set(&b, PG_STAND_FRONT + 0.09f, PG_STAND_FLOOR_TOP + 0.62f, (z0 + z1) * 0.5f,
                    0.035f, 0.22f, (z1 - z0) * 0.50f, PG_STAND_BOX_BAND, sec);
            *out = b;
            return 1;
        }
    }

    return 0;
}
