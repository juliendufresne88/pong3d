/* Textes d'interface Nibbles 3D, français québécois.
 * UTF-8 : les accents restent dans les textes ; pg_glyph_fold les garde
 * pour le glyphe accentué de la police, sans les ramener à la lettre nue.
 * Lot 2 : on étend les tables, sans retirer les répliques déjà en place. */
#include "pg_nibbles.h"
#include "pg_joual.h"

#include <stdio.h>
#include <string.h>

static char g_l1[96];
static char g_l2[160];
static char g_l3[160];
static unsigned g_slogan_salt;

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

#define PG_NIB_N(tab) ((int)(sizeof(tab) / sizeof((tab)[0])))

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
    "Le plexiglas a dit non, tourne avant, champion !",
    "Collision de bande, le serpent a vu trop tard !",
};
static const char *const kMurJ[] = {
    "T'as frappé le mur comme un cave, calvaire !",
    "Le plexiglas t'a rincé, sacrament !",
    "Face contre la bande, la taverne a grimacé !",
};
static const char *const kQueue[] = {
    "T'as mangé ton propre bout de queue, champion !",
    "Le serpent s'est mordu, ça goûte le regret !",
    "Ta queue était dans le chemin, mon homme !",
    "Mordu par derrière, fallait laisser de l'espace !",
};
static const char *const kQueueJ[] = {
    "T'as mangé ta propre queue, sacrament de champion !",
    "Calvaire, le serpent s'est mordu tout seul !",
    "Queue dans les dents, la taverne a ri jaune !",
};
static const char *const kObs[] = {
    "Obstacle en pleine face, fallait tourner !",
    "Le bloc t'attendait, t'as pas swigné !",
    "Coin mortel, le serpent a pas passé !",
    "Le bloc a gagné cette manche, swigne plus tôt !",
};
static const char *const kObsJ[] = {
    "L'obstacle t'a rincé, t'avais juste à swigner !",
    "Le bloc t'attendait au détour, calvaire !",
};
static const char *const kOver[] = {
    "Fin de partie ! Le serpent retourne dans sa tanière.",
    "Plus de vies, champion. Entrée pour une revanche !",
    "Ozzy reprend sa tête. Échap pour revenir à Pong 3D.",
    "Rideau ! Le serpent range ses crocs pour ce soir.",
    "Plus de vies. Nibbles 3D t'attend pour la revanche.",
    "Fin de run, champion. Le plexiglas reprend son souffle.",
};
static const char *const kOverJ[] = {
    "T'es mort, calvaire. Entrée pour te reprendre en main !",
    "Fin de la run, la taverne paye même pas la traite !",
    "Plus de vies, mon homme. Entrée pour une autre tournée !",
    "Le serpent plie bagage. La taverne garde ta place !",
};
static const char *const kPlay[] = {
    "Mange les chauves-souris, évite ta queue !",
    "WASD ou flèches : le serpent t'écoute.",
    "Neuf bouchées et le niveau est à toi !",
    "Garde le museau loin des coins, champion !",
    "Une bouchée à la fois, le plexiglas est patient.",
};
static const char *const kGrow[] = {
    "Le serpent allonge, la table devient petite !",
    "Encore une bouchée, la queue prend de la place !",
    "La queue pousse en arrière, surveille tes détours !",
    "Le corps suit, laisse-toi de l'espace, champion !",
};
static const char *const kGrowJ[] = {
    "Le serpent allonge, la taverne manque d'espace !",
    "Encore une bouchée, la queue devient une vraie file !",
};
static const char *const kPresque[] = {
    "Dernière vie, chaque virage compte, champion !",
    "Presque mort, un coin de trop et c'est fini !",
    "Plus qu'une vie, le plexiglas te regarde !",
    "Dernière chance, tourne large et respire !",
};
static const char *const kPresqueJ[] = {
    "Dernière vie, calvaire, faut plus niaiser !",
    "Presque mort, la taverne retient son souffle !",
};
static const char *const kRecord[] = {
    "Le score grimpe, le record de salon tremble !",
    "Belle run, le tableau des records te zieute !",
    "Score de quartier, encore quelques chauves-souris !",
};
static const char *const kRecordJ[] = {
    "Le score grimpe, le record de taverne tremble !",
    "Belle run, la taverne commence à jaser record !",
};
static const char *const kSlogan[] = {
    "Le serpent d'Ozzy sur le plexiglas !",
    "Neuf bouchées, zéro niaisage !",
    "Le serpent possédé veut tout le salon !",
    "Chauves-souris au menu, queue à éviter !",
    "Plexiglas chaud, virages serrés, cœur solide !",
    "Ozzy a faim, le serpent aussi, champion !",
    "Une run de plus, le record peut tomber !",
    "Krackhead Productions présente : rampe et croque !",
    "Le museau décide, la queue suit, toi tu pries !",
    "Niveau après niveau, le serpent prend ses aises !",
    "Pas de pause pour la queue, champion de cuisine !",
};
static const char *const kSloganJ[] = {
    "Serpent de taverne, joual en feu !",
    "Fond de cour, joual au micro !",
    "Le serpent de taverne veut toute la table !",
    "Chauves-souris, joual, et pas de niaisage !",
    "Plexiglas de taverne, virages croches, cœur solide !",
};

const char *pg_nibbles_titre(void) { return "Nibbles 3D"; }

const char *pg_nibbles_slogan(void) {
    if (pg_joual_actif())
        return pick(kSloganJ, PG_NIB_N(kSloganJ), g_slogan_salt);
    return pick(kSlogan, PG_NIB_N(kSlogan), g_slogan_salt);
}

const char *pg_nibbles_controles(void) {
    return "Flèches / WASD : tourner · Entrée : passer · Échap : Pong 3D";
}

static const char *mort_ligne(const PgNibbles *n, int joual) {
    unsigned s = spin_of(n);
    if (!n) return kMur[0];
    if (n->death_cause == PG_NIB_DIE_QUEUE)
        return pick(joual ? kQueueJ : kQueue, joual ? PG_NIB_N(kQueueJ) : PG_NIB_N(kQueue), s);
    if (n->death_cause == PG_NIB_DIE_OBSTACLE)
        return pick(joual ? kObsJ : kObs, joual ? PG_NIB_N(kObsJ) : PG_NIB_N(kObs), s);
    return pick(joual ? kMurJ : kMur, joual ? PG_NIB_N(kMurJ) : PG_NIB_N(kMur), s);
}

const char *pg_nibbles_replique(const PgNibbles *n) {
    int joual = pg_joual_actif();
    unsigned s = spin_of(n);
    int lv;
    if (!n || n->phase == PG_NIB_OFF) return "";
    lv = ((n->level - 1) % 5);
    switch (n->phase) {
    case PG_NIB_INTRO:
        return pick(joual ? kIntroJ : kIntro, joual ? PG_NIB_N(kIntroJ) : PG_NIB_N(kIntro), s);
    case PG_NIB_PLAY:
        if (n->phase_sec < 1.6f) return kNiveau[lv];
        if (n->lives <= 1)
            return pick(joual ? kPresqueJ : kPresque,
                        joual ? PG_NIB_N(kPresqueJ) : PG_NIB_N(kPresque), s);
        if (n->grow > 0)
            return pick(joual ? kGrowJ : kGrow, joual ? PG_NIB_N(kGrowJ) : PG_NIB_N(kGrow), s);
        if (n->score >= 400 || n->level >= 3)
            return pick(joual ? kRecordJ : kRecord,
                        joual ? PG_NIB_N(kRecordJ) : PG_NIB_N(kRecord), s);
        return pick(kPlay, PG_NIB_N(kPlay), s);
    case PG_NIB_LEVEL_CLEAR:
        return pick(joual ? kClearJ : kClear, joual ? PG_NIB_N(kClearJ) : PG_NIB_N(kClear), s);
    case PG_NIB_DEAD:
        return mort_ligne(n, joual);
    case PG_NIB_GAME_OVER:
        return pick(joual ? kOverJ : kOver, joual ? PG_NIB_N(kOverJ) : PG_NIB_N(kOver), s);
    default:
        return "";
    }
}

void pg_nibbles_hud_lignes(const PgNibbles *n, char *l1, int c1, char *l2, int c2, char *l3, int c3) {
    if (l1 && c1 > 0) l1[0] = 0;
    if (l2 && c2 > 0) l2[0] = 0;
    if (l3 && c3 > 0) l3[0] = 0;
    if (!n || n->phase == PG_NIB_OFF) return;
    /* Rotation lisible : le slogan tient environ 10 s, puis change avec le palier. */
    g_slogan_salt = (unsigned)n->level + (unsigned)(n->time_sec / 10.0f);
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
