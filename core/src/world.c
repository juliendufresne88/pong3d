/* Intégration v2 (Master-Bait) — mondes : couleurs, décor, tempo.
 * Le décor (backdrop) de chaque monde est dessiné par le client (nuanceur). */
#include "pong3d.h"

#include <string.h>

typedef struct PgWorldDef {
    const char *name;
    float bpm;
    PgPalette pal;
} PgWorldDef;

#define C3(r, g, b) {r, g, b}

static const PgWorldDef kWorld[PG_WORLD_COUNT] = {
    {"Néon", 112.0f, {C3(0.06f, 0.01f, 0.14f), C3(0.01f, 0.00f, 0.04f), C3(1.00f, 0.15f, 0.75f), C3(0.10f, 0.95f, 1.00f),
                      C3(0.05f, 0.04f, 0.10f), C3(1.00f, 0.25f, 0.85f), C3(0.35f, 0.15f, 0.65f),
                      C3(0.10f, 0.80f, 1.00f), C3(1.00f, 0.20f, 0.60f), C3(0.15f, 0.90f, 1.00f), C3(1.00f, 0.25f, 0.70f),
                      C3(1.00f, 1.00f, 0.80f), C3(0.95f, 0.85f, 1.00f), C3(0.10f, 0.02f, 0.18f), 0.20f, 1.30f, 0}},
    {"Espace", 80.0f, {C3(0.02f, 0.03f, 0.10f), C3(0.00f, 0.00f, 0.02f), C3(0.55f, 0.65f, 1.00f), C3(0.85f, 0.45f, 1.00f),
                       C3(0.08f, 0.09f, 0.14f), C3(0.60f, 0.75f, 1.00f), C3(0.30f, 0.35f, 0.55f),
                       C3(0.45f, 0.65f, 1.00f), C3(0.95f, 0.55f, 1.00f), C3(0.55f, 0.75f, 1.00f), C3(0.95f, 0.60f, 1.00f),
                       C3(1.00f, 0.95f, 0.85f), C3(0.80f, 0.85f, 1.00f), C3(0.01f, 0.01f, 0.05f), 0.16f, 1.00f, 1}},
    {"Plage tropicale", 100.0f, {C3(1.00f, 0.55f, 0.35f), C3(0.30f, 0.65f, 0.85f), C3(1.00f, 0.80f, 0.25f), C3(0.10f, 0.85f, 0.70f),
                                 C3(0.90f, 0.78f, 0.55f), C3(1.00f, 1.00f, 0.95f), C3(0.20f, 0.70f, 0.60f),
                                 C3(0.10f, 0.75f, 0.80f), C3(1.00f, 0.45f, 0.30f), C3(0.10f, 0.70f, 0.85f), C3(1.00f, 0.40f, 0.35f),
                                 C3(1.00f, 0.95f, 0.40f), C3(1.00f, 0.92f, 0.80f), C3(0.95f, 0.70f, 0.55f), 0.34f, 0.60f, 2}},
    {"Rétro arcade", 144.0f, {C3(0.00f, 0.00f, 0.00f), C3(0.02f, 0.02f, 0.06f), C3(0.20f, 1.00f, 0.25f), C3(1.00f, 0.90f, 0.10f),
                              C3(0.03f, 0.03f, 0.05f), C3(0.20f, 1.00f, 0.30f), C3(0.15f, 0.20f, 0.90f),
                              C3(0.20f, 0.40f, 1.00f), C3(1.00f, 0.25f, 0.20f), C3(0.30f, 0.50f, 1.00f), C3(1.00f, 0.30f, 0.25f),
                              C3(1.00f, 1.00f, 1.00f), C3(1.00f, 1.00f, 1.00f), C3(0.00f, 0.00f, 0.00f), 0.24f, 1.20f, 3}},
    {"Disco", 120.0f, {C3(0.20f, 0.02f, 0.18f), C3(0.03f, 0.00f, 0.05f), C3(1.00f, 0.75f, 0.10f), C3(0.95f, 0.20f, 0.95f),
                       C3(0.12f, 0.05f, 0.15f), C3(1.00f, 0.80f, 0.30f), C3(0.60f, 0.20f, 0.55f),
                       C3(0.30f, 1.00f, 0.60f), C3(1.00f, 0.35f, 0.80f), C3(0.30f, 1.00f, 0.60f), C3(1.00f, 0.35f, 0.85f),
                       C3(1.00f, 0.95f, 0.95f), C3(1.00f, 0.85f, 0.95f), C3(0.10f, 0.02f, 0.10f), 0.22f, 1.40f, 4}},
};

static int pg_world_ok(int w) { return w >= 0 && w < PG_WORLD_COUNT; }

const char *pg_world_name(int w) { return pg_world_ok(w) ? kWorld[w].name : ""; }
float pg_world_bpm(int w) { return pg_world_ok(w) ? kWorld[w].bpm : 120.0f; }

void pg_world_palette(int w, PgPalette *out) {
    if (!out) return;
    if (!pg_world_ok(w)) w = PG_WORLD_NEON;
    memcpy(out, &kWorld[w].pal, sizeof(*out));
}
