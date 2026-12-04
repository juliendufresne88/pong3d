/* Liste les verres d'une salle pour la planche de prévisualisation.
 * Même index de siège et même type de spectateur que le client. */
#include "pong3d.h"

#include <stdio.h>

static unsigned spec_hash(unsigned a, unsigned b) {
    unsigned x = a + b * 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static int spec_kind(unsigned seed, const PgStandSeat *s) {
    unsigned h0 = spec_hash(seed, (unsigned)(s->global_row * 4096 + s->slot * 17 + s->section * 257));
    float u0 = (float)(h0 & 0x00FFFFFFu) / (float)0x01000000u;
    if (u0 < 0.10f) return PG_SPEC_CHILD;
    if (u0 >= 0.42f && u0 < 0.50f) return PG_SPEC_SLEEPER;
    return 0;
}

int main(void) {
    int arena = 18; /* Québec, même graine que pg_arena_seed(18) */
    int row, file, slot, i;
    unsigned seed = 0x51430013u;
    printf("ARENA %d %u\n", arena, seed);
    (void)arena;
    for (i = 0; i < pg_crowd_cooler_count(); i++) {
        float x, y, z;
        pg_crowd_cooler(i, &x, &y, &z);
        printf("COOLER %.4f %.4f %.4f\n", x, y, z);
    }
    for (row = 0; row < PG_STAND_ROWS; row++) {
        for (file = 0; file < PG_STAND_FILES; file++) {
            for (slot = 0; slot < PG_STAND_SLOTS; slot++) {
                int index = pg_crowd_seat_index(row, file, slot);
                PgStandSeat seat;
                PgCrowdDrink d;
                PgDrinkRest rest;
                pg_stand_seat(index, &seat);
                printf("SEAT %d %d %d %.4f %.4f %.4f %d %d\n",
                       row, file, slot, seat.foot_x, seat.foot_y, seat.foot_z, seat.lod, seat.section);
                pg_crowd_drink(seed, row, file, slot, spec_kind(seed, &seat), &d);
                if (d.kind == PG_DRINK_NONE) continue;
                if (!pg_crowd_drink_rest(&d, row, file, slot, &rest)) continue;
                printf("DRINK %d %d %d %d %.4f %.4f %.4f %.4f %d %d %d\n",
                       d.kind, d.brand, d.liquid, d.place,
                       rest.x, rest.y, rest.z, rest.height, rest.visible, row, file);
            }
        }
    }
    return 0;
}
