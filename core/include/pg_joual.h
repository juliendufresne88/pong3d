/* Easter egg « Commentateur de taverne / Joual en feu ».
 * Taper S-E-R-P-E-N-T ou J-O-U-A-L active (ou coupe) le mode.
 * Lot 2 : C-A-B-A-N-E et O-Z-Z-Y affichent un bandeau farfelu, sans
 * changer le mode joual. Aucun effet sur la physique ni les règles. */
#ifndef PG_JOUAL_H
#define PG_JOUAL_H
#include "pg_api.h"

#ifdef __cplusplus
extern "C" {
#endif

PG_API void pg_joual_reset(void);
/* Lettre A-Z / a-z. Autre caractère : ignoré. 1 si le mode vient de basculer. */
PG_API int pg_joual_feed(int ch);
PG_API int pg_joual_actif(void);
PG_API void pg_joual_set(int on);
PG_API void pg_joual_tick(float dt); /* durée des bandeaux CABANE / OZZY */
PG_API const char *pg_joual_bandeau(void); /* "" si inactif */

#ifdef __cplusplus
}
#endif

#endif /* PG_JOUAL_H */
