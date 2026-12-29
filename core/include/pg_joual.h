/* Easter egg « Commentateur de taverne / Joual en feu ».
 * Taper S-E-R-P-E-N-T ou J-O-U-A-L active (ou coupe) le mode.
 * Lot 2 : C-A-B-A-N-E et O-Z-Z-Y affichent un bandeau farfelu, sans
 * changer le mode joual. Aucun effet sur la physique ni les règles. */
#ifndef PG_JOUAL_H
#define PG_JOUAL_H

#ifdef __cplusplus
extern "C" {
#endif

void pg_joual_reset(void);
/* Lettre A-Z / a-z. Autre caractère : ignoré. 1 si le mode vient de basculer. */
int pg_joual_feed(int ch);
int pg_joual_actif(void);
void pg_joual_set(int on);
void pg_joual_tick(float dt); /* durée des bandeaux CABANE / OZZY */
const char *pg_joual_bandeau(void); /* "" si inactif */

#ifdef __cplusplus
}
#endif

#endif /* PG_JOUAL_H */
