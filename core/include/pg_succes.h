/* Succès / trophées québécois, Pong 3D + Nibbles 3D.
 * Sauvegarde locale simple (chaîne texte). Notification à l'écran. */
#ifndef PG_SUCCES_H
#define PG_SUCCES_H
#include "pg_api.h"

#include "pg_nibbles.h"
#include "pong3d.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PG_SUC_CABANE = 0,     /* Blanchissage de cabane à sucre */
    PG_SUC_MUR,            /* Mur de brique */
    PG_SUC_REMONTEE,       /* Remontée de fin de 3e période */
    PG_SUC_GLOUTON,        /* Serpent glouton */
    PG_SUC_QUEUE,          /* Mordu par sa propre queue */
    PG_SUC_OZZY,           /* 5 clics sur Ozzy */
    PG_SUC_SMASH,          /* Smash de taverne */
    PG_SUC_JOUAL,          /* Joual en feu */
    PG_SUC_NIVEAU,         /* Serpent en feu */
    PG_SUC_SERIE,          /* Champion de la série */
    PG_SUC_PLEXI,          /* Face contre le plexiglas */
    PG_SUC_BALLE,          /* Balle de match convertie */
    PG_SUC_ECLAIR,         /* Point éclair */
    PG_SUC_SURVIE,         /* Encore une vie, sacrament */
    PG_SUC_COUNT
};

PG_API void pg_succes_reset(void);
PG_API int pg_succes_count(void);
PG_API int pg_succes_debloque(int id);
PG_API const char *pg_succes_nom(int id);
PG_API const char *pg_succes_desc(int id);
PG_API int pg_succes_total(void);

/* 1 si le succès vient d'être débloqué. */
PG_API int pg_succes_unlock(int id);

PG_API void pg_succes_note_ozzy(void);
PG_API void pg_succes_note_joual(void);
PG_API void pg_succes_observe_pong(PgGame *g);
PG_API void pg_succes_observe_nibbles(const PgNibbles *n);

/* Notification : "" s'il n'y en a pas. */
PG_API const char *pg_succes_toast(void);
PG_API void pg_succes_toast_tick(float dt);

PG_API int pg_succes_save(char *buf, int cap);     /* longueur, -1 si trop petit */
PG_API int pg_succes_load(const char *text);       /* nombre d'entrées lues */
PG_API int pg_succes_dirty(void);
PG_API void pg_succes_clear_dirty(void);

#ifdef __cplusplus
}
#endif

#endif /* PG_SUCCES_H */
