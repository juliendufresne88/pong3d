/* Guides visuels Nibbles 3D : grille contrastée, colonne/rangée de la tête,
 * flèche de direction, alignement vers la cible. Géométrie partagée Mac / Windows / Linux. */
#ifndef PG_NIBBLES_GUIDES_H
#define PG_NIBBLES_GUIDES_H
#include "pg_api.h"

#include "pg_nibbles.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PG_NIB_GUIDE_MAX 2048

enum {
    PG_NIB_GUIDE_GRID = 0,
    PG_NIB_GUIDE_HEAD_COL = 1,
    PG_NIB_GUIDE_HEAD_ROW = 2,
    PG_NIB_GUIDE_HEAD_CELL = 3,
    PG_NIB_GUIDE_EDGE = 4,
    PG_NIB_GUIDE_DIR = 5,
    PG_NIB_GUIDE_NEXT = 6,
    PG_NIB_GUIDE_TARGET_COL = 7,
    PG_NIB_GUIDE_TARGET_ROW = 8,
    PG_NIB_GUIDE_ALIGN = 9
};

typedef struct PgNibGuideBox {
    float pos[3];
    float size[3];
    float rgba[4];
    float glow;
    int kind;
} PgNibGuideBox;

/* Remplit `out` avec les dalles et guides du plateau. Retourne le nombre d'éléments. */
PG_API int pg_nibbles_guides(const PgNibbles *n, float court_wid, float court_len, float court_ht,
                      PgNibGuideBox *out, int cap);

/* Position monde du centre d'une case (même convention que les clients). */
PG_API void pg_nibbles_cell_world(int gx, int gy, float court_wid, float court_len, float court_ht,
                           float y_off, float out[3]);

#ifdef __cplusplus
}
#endif

#endif /* PG_NIBBLES_GUIDES_H */
