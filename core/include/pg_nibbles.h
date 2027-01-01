#ifndef PG_NIBBLES_HEADER_H
#define PG_NIBBLES_HEADER_H
#include "pg_api.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PG_NIBBLES_W 40
#define PG_NIBBLES_H 24
#define PG_NIBBLES_MAX_LEN 512
#define PG_NIBBLES_BATS_PER_LEVEL 9
#define PG_NIB_STEP_L1  0.270f /* secondes par case au niveau 1 */
#define PG_NIB_STEP_DEC 0.024f /* accélération par niveau */
#define PG_NIB_STEP_MIN 0.130f /* plancher de rythme */

typedef enum {
    PG_NIB_OFF = 0,
    PG_NIB_INTRO = 1,       /* Cinématique : tête d'Ozzy arrachée + colonne + chair de serpent */
    PG_NIB_PLAY = 2,        /* Partie active sur le dessus du plexiglas */
    PG_NIB_LEVEL_CLEAR = 3, /* Transition de niveau */
    PG_NIB_DEAD = 4,        /* Collision : perte d'une vie */
    PG_NIB_GAME_OVER = 5    /* Fin de partie (Entrée/Espace = rejouer, Échap = quitter) */
} PgNibblesPhase;

typedef enum {
    PG_NIB_DIR_RIGHT = 0,
    PG_NIB_DIR_DOWN = 1,
    PG_NIB_DIR_LEFT = 2,
    PG_NIB_DIR_UP = 3
} PgNibblesDir;

typedef enum {
    PG_NIB_DIE_NONE = 0,
    PG_NIB_DIE_MUR = 1,       /* bordure du plexiglas */
    PG_NIB_DIE_QUEUE = 2,     /* conservé pour compatibilité : plus de mort par la queue */
    PG_NIB_DIE_OBSTACLE = 3   /* mur intérieur du niveau */
} PgNibblesDeath;

typedef struct {
    int phase;              /* PgNibblesPhase */
    int level;              /* 1..N */
    int lives;              /* 3 au départ */
    int score;
    int bats_eaten;         /* 0..8 dans le niveau courant */
    int dir;                /* PgNibblesDir */
    int next_dir;           /* Prochaine direction validée */
    int len;                /* Nombre de segments actifs (tête = 0) */
    int grow;               /* Segments restants à ajouter */
    int16_t sx[PG_NIBBLES_MAX_LEN];
    int16_t sy[PG_NIBBLES_MAX_LEN];
    int bat_x;
    int bat_y;
    float time_sec;         /* Temps total écoulé */
    float phase_sec;        /* Temps dans la phase courante */
    float step_accum;       /* Accumulateur de pas de grille */
    float step_period;      /* Secondes par case (diminue avec le niveau) */
    float bat_wing_phase;   /* Phase de battement des ailes (radians) */
    float intro_u;          /* 0..1 progression de la cinématique Ozzy */
    float possessed;        /* 0..1 intensité possédée du serpent */
    uint32_t rng;
    int death_cause;        /* PgNibblesDeath, dernier choc */
} PgNibbles;

PG_API void pg_nibbles_init(PgNibbles *n, uint32_t seed);
PG_API void pg_nibbles_start(PgNibbles *n, uint32_t seed);
PG_API void pg_nibbles_stop(PgNibbles *n);
PG_API void pg_nibbles_set_dir(PgNibbles *n, int dir);
PG_API void pg_nibbles_action(PgNibbles *n); /* Espace / Entrée : passer intro ou rejouer */
PG_API int  pg_nibbles_wall_at(int level, int x, int y);
PG_API void pg_nibbles_tick(PgNibbles *n, float dt);

/* Textes d'interface (français québécois, UTF-8). Jamais NULL. */
PG_API const char *pg_nibbles_titre(void);
PG_API const char *pg_nibbles_slogan(void);
PG_API const char *pg_nibbles_controles(void);
PG_API const char *pg_nibbles_replique(const PgNibbles *n);
PG_API void pg_nibbles_hud_lignes(const PgNibbles *n, char *l1, int c1, char *l2, int c2, char *l3, int c3);
PG_API void pg_nibbles_hud_rafraichir(const PgNibbles *n);
PG_API const char *pg_nibbles_hud_l1(void);
PG_API const char *pg_nibbles_hud_l2(void);
PG_API const char *pg_nibbles_hud_l3(void);

/* SNAP LAN Nibbles : même charge 'NIB1' que le client Windows (PR #59).
 * En-tête PG3T / version 1 / type 4 / port 47474 inchangés.
 * Le lecteur accepte des octets supplémentaires après les `send` segments.
 * Serpent long (PR #62) : SNAP séparé 'NIB2', seulement si len > send.
 * death_cause reste local : il n'entre pas dans la charge NIB1. */
enum {
    PG_NIB_NET_UP = 1u << 0,
    PG_NIB_NET_DOWN = 1u << 1,
    PG_NIB_NET_LEFT = 1u << 2,
    PG_NIB_NET_RIGHT = 1u << 3,
    PG_NIB_NET_ACTION = 1u << 4
};
#define PG_NIB2_MAX_COUNT 122

PG_API int pg_nibbles_payload_max_len(void);
PG_API int pg_nibbles_pack_snap(uint8_t *out, int cap, const PgNibbles *n);
PG_API int pg_nibbles_is_snap(const uint8_t *p, int n);
PG_API int pg_nibbles_unpack_snap(const uint8_t *p, int n, PgNibbles *dst);
PG_API int pg_nibbles_ext_max_count(void);
PG_API int pg_nibbles_pack_ext(uint8_t *out, int cap, const PgNibbles *n, int offset, int count);
PG_API int pg_nibbles_is_ext(const uint8_t *p, int n);
/* have_nib1 = 0 : NIB2 arrivé avant son NIB1, le plateau n'est pas modifié. */
PG_API int pg_nibbles_unpack_ext(const uint8_t *p, int n, PgNibbles *dst, int have_nib1, uint32_t nib_rng, int nib_len);
PG_API void pg_nibbles_apply_net_keys(PgNibbles *n, uint32_t keys);

#ifdef __cplusplus
}
#endif

#endif /* PG_NIBBLES_HEADER_H */
