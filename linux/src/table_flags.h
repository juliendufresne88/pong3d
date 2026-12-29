/* Drapeaux de table Pong 3D — port Linux de SectionTables.swift (27 arènes). */
#ifndef PONG3D_LINUX_TABLE_FLAGS_H
#define PONG3D_LINUX_TABLE_FLAGS_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { PG_TABLE_FLAG_MAX = 192 };

typedef struct PgTableFlagBox {
    float pos[3];
    float size[3];
    float rot_y;
    float rgba[4];
} PgTableFlagBox;

/* Recolore les boîtes du terrain (0..13) comme recolorTable sur Mac.
 * La boîte 0 prend le fond du drapeau et descend de 5 cm. */
void pg_table_recolor(PgSceneBox *boxes, int n, int arena);

/* Boîtes plates du drapeau, dans l'épaisseur du plateau. Renvoie le nombre écrit. */
int pg_table_flag_boxes(int arena, float court_w, float court_l, PgTableFlagBox *out, int cap);

#ifdef __cplusplus
}
#endif

#endif
