/* Commentateur de match en direct + phrases de fin québécoises.
 * Module autonome : n'altère ni la physique ni les règles.
 * Les tables du lot 2 s'ajoutent aux variantes déjà en place. */
#ifndef PG_COMMENTATEUR_H
#define PG_COMMENTATEUR_H
#include "pg_api.h"

#include "pong3d.h"
/* Inclure internal.h avant ce header dans les .c du cœur (PgGame complet). */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PG_COM_WIN_YOU = 0,
    PG_COM_WIN_CPU,
    PG_COM_WIN_P1,
    PG_COM_WIN_P2,
    PG_COM_GAME_YOU,
    PG_COM_GAME_CPU,
    PG_COM_GAME_P1,
    PG_COM_GAME_P2,
    PG_COM_SERIES_YOU,
    PG_COM_SERIES_CPU,
    PG_COM_SERIES_P1,
    PG_COM_SERIES_P2,
    PG_COM_KIND_COUNT
};

PG_API void pg_commentateur_reset(void);
PG_API void pg_commentateur_match_start(PgGame *g);
/* À appeler après la physique, une fois par tick de jeu. */
PG_API void pg_commentateur_tick(PgGame *g, int dt_ms);
/* Bandeau HUD : "" s'il n'y a rien à dire. Jamais NULL. */
PG_API const char *pg_commentateur_bandeau(void);
PG_API float pg_commentateur_reste(void); /* secondes d'affichage restantes */

/* Phrase de fin (victoire, défaite, manche, série), avec rotation. */
PG_API const char *pg_commentateur_resultat(const PgGame *g, int winner);
PG_API int pg_commentateur_resultat_connu(int kind, const char *texte);
PG_API const char *pg_commentateur_variante(int kind, int index, int joual);
PG_API int pg_commentateur_variante_n(int kind, int joual);

#ifdef __cplusplus
}
#endif

#endif /* PG_COMMENTATEUR_H */
