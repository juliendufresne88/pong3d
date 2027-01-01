/* Aides Windows encore locales : extérieur de vitre, masque des boîtes,
 * taches d'usure. La pose des bandes et des drapeaux vient du cœur
 * (pg_rink_along, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD, PG_RINK_END_OFF). */
#ifndef PONG3D_WIN_RINK_H
#define PONG3D_WIN_RINK_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Tache d'usure Windows : même épaisseur que Renderer.swift Mac. */
#define WIN_RINK_WEAR_T      0.04f

/* Centre d'une pièce posée à l'extérieur du plan (vitre déjà au plan, puis montant). */
static inline float win_rink_outside(float sign, float plane, float gap, float thick) {
    return sign * (plane + gap) + sign * thick * 0.5f;
}

/* Mac RinkScene.hidesBox : murs 2-3 et rails 6-9 remplacés par les bandes. */
static inline int win_rink_hides_box(int index) {
    return index == 2 || index == 3 || (index >= 6 && index <= 9);
}

/* Dos du drapeau, côté bande. */
static inline float win_rink_flag_back(float sign, float half_w) {
    float c = pg_rink_side_flag_x(sign, half_w);
    return c + sign * PG_RINK_FLAG_T * 0.5f;
}

/* Centre de tache : face côté jeu sur le dos du drapeau, le reste dans la bande. */
static inline float win_rink_wear_x(float sign, float half_w) {
    return win_rink_flag_back(sign, half_w) + sign * WIN_RINK_WEAR_T * 0.5f;
}

#ifdef __cplusplus
}
#endif

#endif
