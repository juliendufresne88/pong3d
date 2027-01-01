/* Joueur Pong 3D articulé : IK des bras vers la raquette, surfaces colorées /
 * texturées très transparentes et arêtes fil de fer. Géométrie partagée. */
#ifndef PG_PLAYER_RIG_H
#define PG_PLAYER_RIG_H
#include "pg_api.h"

#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PG_RIG_MAX 1024

enum {
    PG_RIG_FILL = 0,  /* volume intérieur translucide, couleurs / texture du perso */
    PG_RIG_WIRE = 1,  /* arête fil de fer colorée */
    PG_RIG_JOINT = 2  /* articulation */
};

enum {
    PG_RIG_REG_SKIN = 1,
    PG_RIG_REG_CLOTH = 2,
    PG_RIG_REG_FACE = 3,
    PG_RIG_REG_HAIR = 5
};

typedef struct PgRigPart {
    float pos[3];
    float rot[3]; /* rx, ry, rz (radians), convention pg_mat4_trs */
    float size[3];
    float rgba[4];
    float glow;
    int kind;
    int region; /* PG_RIG_REG_* : peau, vêtement, visage, cheveux */
    int slice;  /* identifiant personnage 0..29, pour la texture Mac */
} PgRigPart;

/* Construit le personnage `side` derrière sa raquette. `hit` = pg_char_hit. */
PG_API int pg_player_rig(const PgGame *g, int side, float time_sec, float hit,
                  PgRigPart *out, int cap);

/* Palette lisible du personnage (vêtements, peau, cheveux, accent). */
PG_API void pg_player_rig_palette(int char_id, float cloth[3], float skin[3], float hair[3], float accent[3]);

#ifdef __cplusplus
}
#endif

#endif /* PG_PLAYER_RIG_H */
