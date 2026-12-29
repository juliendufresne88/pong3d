/* Textes d'interface Nibbles 3D, français québécois.
 * UTF-8 : les accents restent dans les textes ; pg_glyph_fold les garde
 * pour le glyphe accentué de la police, sans les ramener à la lettre nue. */
#include "pg_nibbles.h"
#include "pg_joual.h"

#include <stdio.h>
#include <string.h>

static char g_l1[96];
static char g_l2[160];
static char g_l3[160];

static unsigned spin_of(const PgNibbles *n) {
    unsigned s = 1;
    if (!n) return s;
    s = (unsigned)n->score * 17u + (unsigned)n->level * 31u + (unsigned)n->lives * 13u
        + (unsigned)n->phase * 7u + (unsigned)n->death_cause * 3u + n->rng;
    return s ? s : 1u;
}

static const char *pick(const char *const *tab, int n, unsigned salt) {
    if (!tab || n <= 0) return "";
    return tab[salt % (unsigned)n];
}

static const char *const kIntro[] = {
    "Ozzy lâche le serpent... accroche-toi, champion !",
    "La tête part, la colonne suit, le plexiglas tremble !",
    "Nibbles 3D : le serpent possédé veut des chauves-souris !",
};
static const char *const kIntroJ[] = {
    "Calvaire, Ozzy s'arrache la tête, le serpent est en sacrament !",
    "La taverne hurle : le serpent possédé veut toute la table !",
};
static const char *const kNiveau[] = {
    "Niveau suivant, le serpent accélère !",
    "Les murs se resserrent, ouvre l'œil !",
    "Chauves-souris en vue, garde ta queue loin des coins !",
    "Le plexiglas chauffe, ça va aller vite !",
    "Dernier genre de détour : les obstacles poussent !",
};
static const char *const kClear[] = {
    "Serpent en feu ! Niveau suivant !",
    "Neuf chauves-souris, t'es un vrai glouton !",
    "Niveau plié, le serpent en redemande !",
};
static const char *const kClearJ[] = {
    "Serpent en feu, calvaire, niveau suivant sacrament !",
    "T'as toute mangé, le plexiglas est vide !",
};
static const char *const kMur[] = {
    "Face contre le plexiglas, champion !",
    "Le mur était pas en sucre, aïe !",
    "T'as foncé dans la bande, ouvre les yeux !",
};
static const char *const kMurJ[] = {
    "T'as frappé le mur comme un cave, calvaire !",
    "Le plexiglas t'a rincé, sacrament !",
};
static const char *const kQueue[] = {
    "T'as mangé ton propre bout de queue, champion !",
    "Le serpent s'est mordu, ça goûte le regret !",
    "Ta queue était dans le chemin, mon homme !",
};
static const char *const kQueueJ[] = {
    "T'as mangé ta propre queue, sacrament de champion !",
    "Calvaire, le serpent s'est mordu tout seul !",
};
static const char *const kObs[] = {
    "Obstacle en pleine face, fallait tourner !",
    "Le bloc t'attendait, t'as pas swigné !",
    "Coin mortel, le serpent a pas passé !",
};
static const char *const kObsJ[] = {
    "L'obstacle t'a rincé, t'avais juste à swigner !",
};
static const char *const kOver[] = {
    "Fin de partie ! Le serpent retourne dans sa tanière.",
    "Plus de vies, champion. Entrée pour une revanche !",
    "Ozzy reprend sa tête. Échap pour revenir à Pong 3D.",
};
static const char *const kOverJ[] = {
    "T'es mort, calvaire. Entrée pour te reprendre en main !",
    "Fin de la run, la taverne paye même pas la traite !",
};
static const char *const kPlay[] = {
    "Mange les chauves-souris, évite ta queue !",
    "WASD ou flèches : le serpent t'écoute.",
    "Neuf bouchées et le niveau est à toi !",
};

const char *pg_nibbles_titre(void) { return "Nibbles 3D"; }

const char *pg_nibbles_slogan(void) {
    return pg_joual_actif() ? "Serpent de taverne, joual en feu !"
                            : "Le serpent d'Ozzy sur le plexiglas !";
}

const char *pg_nibbles_controles(void) {
    return "Flèches / WASD : tourner · Entrée : passer · Échap : Pong 3D";
}

static const char *mort_ligne(const PgNibbles *n, int joual) {
    unsigned s = spin_of(n);
    if (!n) return kMur[0];
    if (n->death_cause == PG_NIB_DIE_QUEUE) return pick(joual ? kQueueJ : kQueue, joual ? 2 : 3, s);
    if (n->death_cause == PG_NIB_DIE_OBSTACLE) return pick(joual ? kObsJ : kObs, joual ? 1 : 3, s);
    return pick(joual ? kMurJ : kMur, joual ? 2 : 3, s);
}

const char *pg_nibbles_replique(const PgNibbles *n) {
    int joual = pg_joual_actif();
    unsigned s = spin_of(n);
    int lv;
    if (!n || n->phase == PG_NIB_OFF) return "";
    lv = ((n->level - 1) % 5);
    switch (n->phase) {
    case PG_NIB_INTRO:
        return pick(joual ? kIntroJ : kIntro, joual ? 2 : 3, s);
    case PG_NIB_PLAY:
        if (n->phase_sec < 1.6f) return kNiveau[lv];
        return pick(kPlay, 3, s);
    case PG_NIB_LEVEL_CLEAR:
        return pick(joual ? kClearJ : kClear, joual ? 2 : 3, s);
    case PG_NIB_DEAD:
        return mort_ligne(n, joual);
    case PG_NIB_GAME_OVER:
        return pick(joual ? kOverJ : kOver, joual ? 2 : 3, s);
    default:
        return "";
    }
}

void pg_nibbles_hud_lignes(const PgNibbles *n, char *l1, int c1, char *l2, int c2, char *l3, int c3) {
    if (l1 && c1 > 0) l1[0] = 0;
    if (l2 && c2 > 0) l2[0] = 0;
    if (l3 && c3 > 0) l3[0] = 0;
    if (!n || n->phase == PG_NIB_OFF) return;
    if (l1 && c1 > 0)
        snprintf(l1, (size_t)c1, "%s  ·  %s", pg_nibbles_titre(), pg_nibbles_slogan());
    if (l2 && c2 > 0)
        snprintf(l2, (size_t)c2, "Score %d    Niveau %d    Vies %d    Chauves-souris %d/%d",
                 n->score, n->level, n->lives, n->bats_eaten, PG_NIBBLES_BATS_PER_LEVEL);
    if (l3 && c3 > 0) {
        const char *r = pg_nibbles_replique(n);
        if (n->phase == PG_NIB_GAME_OVER)
            snprintf(l3, (size_t)c3, "%s", r);
        else if (n->phase == PG_NIB_DEAD)
            snprintf(l3, (size_t)c3, "%s  (%d vie%s)", r, n->lives, n->lives > 1 ? "s" : "");
        else
            snprintf(l3, (size_t)c3, "%s", r);
    }
}

/* Tampons internes pour les clients qui veulent des pointeurs stables le temps d'une frame. */
void pg_nibbles_hud_rafraichir(const PgNibbles *n) {
    pg_nibbles_hud_lignes(n, g_l1, (int)sizeof g_l1, g_l2, (int)sizeof g_l2, g_l3, (int)sizeof g_l3);
}
const char *pg_nibbles_hud_l1(void) { return g_l1; }
const char *pg_nibbles_hud_l2(void) { return g_l2; }
const char *pg_nibbles_hud_l3(void) { return g_l3; }
