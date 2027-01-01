/* Géométrie des bandes LNH, copie locale de RinkBoards.swift (référence Mac).
 * pg_rink_along, PG_RINK_FLAG_T et PG_RINK_FLAG_PROUD arriveront dans le cœur
 * avec la PR #91. D'ici là, ce client Windows garde la même formule ici. */
#ifndef PONG3D_WIN_RINK_H
#define PONG3D_WIN_RINK_H

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Dalle de drapeau Mac : épaisseur 1,2 cm, saillie 1,6 cm vers le jeu. */
#define WIN_RINK_FLAG_T      0.012f
#define WIN_RINK_FLAG_PROUD  0.016f
/* Fonds de but Mac : plan intérieur à halfL + 0,34. */
#define WIN_RINK_END_OFF     0.34f
/* Tache d'usure Windows : même épaisseur que Renderer.swift Mac. */
#define WIN_RINK_WEAR_T      0.04f

/* Centre d'une pièce dont la face côté jeu est sur `plane`, poussée de `proud`. */
static inline float win_rink_along(float sign, float plane, float thick, float proud) {
    float face = sign * plane - sign * proud;
    return face + sign * thick * 0.5f;
}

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
    float c = win_rink_along(sign, half_w, WIN_RINK_FLAG_T, WIN_RINK_FLAG_PROUD);
    return c + sign * WIN_RINK_FLAG_T * 0.5f;
}

/* Centre de tache : face côté jeu sur le dos du drapeau, le reste dans la bande.
 * RinkBoards.swift ne pose pas ces taches ; elles ne doivent pas entrer dans
 * le terrain ni passer devant le quadrilatère. */
static inline float win_rink_wear_x(float sign, float half_w) {
    return win_rink_flag_back(sign, half_w) + sign * WIN_RINK_WEAR_T * 0.5f;
}

#ifdef __cplusplus
}
#endif

#endif
