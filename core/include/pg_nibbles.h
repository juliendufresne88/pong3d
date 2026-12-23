#ifndef PG_NIBBLES_HEADER_H
#define PG_NIBBLES_HEADER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PG_NIBBLES_W 40
#define PG_NIBBLES_H 24
#define PG_NIBBLES_MAX_LEN 512
#define PG_NIBBLES_BATS_PER_LEVEL 9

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
} PgNibbles;

void pg_nibbles_init(PgNibbles *n, uint32_t seed);
void pg_nibbles_start(PgNibbles *n, uint32_t seed);
void pg_nibbles_stop(PgNibbles *n);
void pg_nibbles_set_dir(PgNibbles *n, int dir);
void pg_nibbles_action(PgNibbles *n); /* Espace / Entrée : passer intro ou rejouer */
int  pg_nibbles_wall_at(int level, int x, int y);
void pg_nibbles_tick(PgNibbles *n, float dt);

/* SNAP LAN Nibbles : même charge 'NIB1' que le client Windows (PR #59).
 * En-tête PG3T / version 1 / type 4 / port 47474 inchangés.
 * Le lecteur accepte des octets supplémentaires après les `send` segments. */
int pg_nibbles_payload_max_len(void);
int pg_nibbles_pack_snap(uint8_t *out, int cap, const PgNibbles *n);
int pg_nibbles_is_snap(const uint8_t *p, int n);
int pg_nibbles_unpack_snap(const uint8_t *p, int n, PgNibbles *dst);

#ifdef __cplusplus
}
#endif

#endif /* PG_NIBBLES_HEADER_H */
