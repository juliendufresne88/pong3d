/* Commentateur québécois : bandeau de match + phrases de fin avec rotation. */
#include "internal.h"
#include "pg_commentateur.h"
#include "pg_joual.h"

#include <stdio.h>
#include <string.h>

#define PG_COM_HOLD 3.15f
#define PG_COM_COOL 1.85f

static char g_line[192];
static float g_hold;
static float g_cool;
static int g_last_l, g_last_r;
static int g_last_phase;
static int g_last_rally;
static int g_said_match;
static int g_trail_l, g_trail_r; /* plus gros retard vu pour chaque camp */
static unsigned g_spin;

static const char *pick(const char *const *tab, int n, unsigned salt) {
    if (!tab || n <= 0) return "";
    g_spin = g_spin * 1664525u + 1013904223u + salt;
    return tab[g_spin % (unsigned)n];
}

static void dire(const char *s, int force) {
    if (!s || !s[0]) return;
    if (!force && g_cool > 0.0f) return;
    snprintf(g_line, sizeof g_line, "%s", s);
    g_hold = PG_COM_HOLD;
    g_cool = PG_COM_COOL;
}

/* ---------- phrases de fin ---------- */

static const char *const kWinYou[] = {
    "T'as sacré ça, champion !",
    "Victoire nette, comme une bonne toastée !",
    "L'adversaire a mangé une volee, tabarnouche !",
    "T'es en feu, mon homme !",
};
static const char *const kWinYouJ[] = {
    "T'as toute scrappe, mon sacrament de champion !",
    "Calvaire que t'es bon, la taverne est a toi !",
    "Y'a mange une claque, l'autre est dans le dash !",
    "Envoye donc, t'as ferme la shop !",
};
static const char *const kWinCpu[] = {
    "L'ordinateur t'a passé un sapin...",
    "Défaite, mais la revanche est dans le fond d'la cour !",
    "Aie, ça fait mal au ego, ça.",
    "L'ordi a fessé plus fort. On reprend ça.",
};
static const char *const kWinCpuJ[] = {
    "L'crisse d'ordinateur t'a rince !",
    "T'as mange une volee solide, reviens-en pas les mains vides !",
    "Calvaire, l'ordi t'a passe un sapin de Noel !",
    "La taverne se moque, mais on rejoue, tabarnouche !",
};
static const char *const kWinP1[] = {
    "Joueur 1 gagne, la foule capote !",
    "Joueur 1 a tout cassé ça !",
    "Manche pour le joueur 1, y'avait pas de doute !",
};
static const char *const kWinP1J[] = {
    "Joueur 1 a toute scrappe, tabarnak !",
    "Le 1 a ferme la shop, l'autre est dans le dash !",
};
static const char *const kWinP2[] = {
    "Joueur 2 gagne, quel spectacle !",
    "Joueur 2 a fessé comme un sourd !",
    "C'est le joueur 2 qui lève les bras !",
};
static const char *const kWinP2J[] = {
    "Joueur 2 a toute scrappe, sacrament !",
    "Le 2 a rince l'autre, la taverne hurle !",
};
static const char *const kGameYou[] = {
    "Manche gagnée, t'es encore dans le match !",
    "Belle manche, champion, on continue !",
    "T'as pris la manche, garde le rythme !",
};
static const char *const kGameYouJ[] = {
    "Manche dans poche, envoye donc !",
    "T'as vole la manche, mon sacrament !",
};
static const char *const kGameCpu[] = {
    "Manche pour l'ordinateur... serre les dents !",
    "L'ordi prend la manche. Revanche tout de suite !",
    "Pas grave, la série est pas finie !",
};
static const char *const kGameCpuJ[] = {
    "L'ordi t'a vole la manche, calvaire !",
    "Serre-toi les fesses, la série continue !",
};
static const char *const kGameP1[] = {
    "Manche pour le joueur 1 !",
    "Joueur 1 empoche la manche !",
};
static const char *const kGameP1J[] = {
    "Manche au joueur 1, l'autre braille !",
};
static const char *const kGameP2[] = {
    "Manche pour le joueur 2 !",
    "Joueur 2 empoche la manche !",
};
static const char *const kGameP2J[] = {
    "Manche au joueur 2, la table tremble !",
};
static const char *const kSerYou[] = {
    "Série gagnée ! T'es le boss de la table !",
    "La série est dans poche, champion !",
    "Vous gagnez la série, la cabane à sucre est fière !",
};
static const char *const kSerYouJ[] = {
    "Série scrappee, t'es le roi de la taverne !",
    "Calvaire de belle série, tout le monde paye la traite !",
};
static const char *const kSerCpu[] = {
    "L'ordinateur gagne la série... pour l'instant.",
    "Série perdue. La revanche sera sale !",
};
static const char *const kSerCpuJ[] = {
    "L'crisse d'ordi prend la série. On va le rincer !",
};
static const char *const kSerP1[] = {
    "Joueur 1 gagne la série !",
    "Série au joueur 1, respect !",
};
static const char *const kSerP1J[] = {
    "Série au joueur 1, l'autre peut aller se rhabiller !",
};
static const char *const kSerP2[] = {
    "Joueur 2 gagne la série !",
    "Série au joueur 2, quel duel !",
};
static const char *const kSerP2J[] = {
    "Série au joueur 2, la taverne est a lui !",
};

static const char *const *table_of(int kind, int joual, int *n) {
    const char *const *t = kWinYou;
    int c = 4;
    switch (kind) {
    case PG_COM_WIN_YOU: t = joual ? kWinYouJ : kWinYou; c = joual ? 4 : 4; break;
    case PG_COM_WIN_CPU: t = joual ? kWinCpuJ : kWinCpu; c = joual ? 4 : 4; break;
    case PG_COM_WIN_P1: t = joual ? kWinP1J : kWinP1; c = joual ? 2 : 3; break;
    case PG_COM_WIN_P2: t = joual ? kWinP2J : kWinP2; c = joual ? 2 : 3; break;
    case PG_COM_GAME_YOU: t = joual ? kGameYouJ : kGameYou; c = joual ? 2 : 3; break;
    case PG_COM_GAME_CPU: t = joual ? kGameCpuJ : kGameCpu; c = joual ? 2 : 3; break;
    case PG_COM_GAME_P1: t = joual ? kGameP1J : kGameP1; c = joual ? 1 : 2; break;
    case PG_COM_GAME_P2: t = joual ? kGameP2J : kGameP2; c = joual ? 1 : 2; break;
    case PG_COM_SERIES_YOU: t = joual ? kSerYouJ : kSerYou; c = joual ? 2 : 3; break;
    case PG_COM_SERIES_CPU: t = joual ? kSerCpuJ : kSerCpu; c = joual ? 1 : 2; break;
    case PG_COM_SERIES_P1: t = joual ? kSerP1J : kSerP1; c = joual ? 1 : 2; break;
    case PG_COM_SERIES_P2: t = joual ? kSerP2J : kSerP2; c = joual ? 1 : 2; break;
    default: t = kWinYou; c = 0; break;
    }
    if (n) *n = c;
    return t;
}

int pg_commentateur_variante_n(int kind, int joual) {
    int n = 0;
    (void)table_of(kind, joual, &n);
    return n;
}

const char *pg_commentateur_variante(int kind, int index, int joual) {
    int n = 0;
    const char *const *t = table_of(kind, joual, &n);
    if (n <= 0) return "";
    if (index < 0) index = 0;
    return t[index % n];
}

int pg_commentateur_resultat_connu(int kind, const char *texte) {
    int j, i, n;
    if (!texte) return 0;
    for (j = 0; j < 2; j++) {
        n = pg_commentateur_variante_n(kind, j);
        for (i = 0; i < n; i++)
            if (strcmp(texte, pg_commentateur_variante(kind, i, j)) == 0) return 1;
    }
    return 0;
}

static int kind_from_game(const PgGame *g, int winner) {
    int series = pg_opt_get(g, PG_OPT_SERIES);
    int human_won = g->players == 1 && winner == pg_opt_get(g, PG_OPT_SIDE);
    if (series <= 1) {
        if (g->players == 1) return human_won ? PG_COM_WIN_YOU : PG_COM_WIN_CPU;
        return winner == PG_SIDE_LEFT ? PG_COM_WIN_P1 : PG_COM_WIN_P2;
    }
    if (g->series_done) {
        if (g->players == 1) return human_won ? PG_COM_SERIES_YOU : PG_COM_SERIES_CPU;
        return winner == PG_SIDE_LEFT ? PG_COM_SERIES_P1 : PG_COM_SERIES_P2;
    }
    if (g->players == 1) return human_won ? PG_COM_GAME_YOU : PG_COM_GAME_CPU;
    return winner == PG_SIDE_LEFT ? PG_COM_GAME_P1 : PG_COM_GAME_P2;
}

const char *pg_commentateur_resultat(const PgGame *g, int winner) {
    int kind, n, idx;
    unsigned salt;
    if (!g) return "";
    kind = kind_from_game(g, winner);
    n = pg_commentateur_variante_n(kind, pg_joual_actif());
    if (n <= 0) return pg_ui(PG_UI_WIN_YOU);
    salt = (unsigned)(g->score_l * 31 + g->score_r * 17 + g->games_l * 13 + g->games_r * 7 + winner);
    idx = (int)(salt % (unsigned)n);
    return pg_commentateur_variante(kind, idx, pg_joual_actif());
}

/* ---------- live ---------- */

static const char *const kRally[] = {
    "Quel échange, la table va prendre feu !",
    "Rallye de malade, personne lâche !",
    "Ça joue dur, tabarnouche !",
};
static const char *const kRallyJ[] = {
    "Crisse de bel échange, la taverne est debout !",
    "Y lâchent pas, sacrament, ça va peter !",
};
static const char *const kSmash[] = {
    "Smash ! La balle a sacré le camp !",
    "Quelle claque, la balle a disparu !",
    "Vitesse de malade, t'as pas le temps de dire ouf !",
};
static const char *const kSmashJ[] = {
    "Calvaire de smash, la balle a crisse le camp !",
    "Y'a fessé comme un sourd, tabarnak !",
};
static const char *const kMatch[] = {
    "Balle de match ! Tout le monde retient son souffle !",
    "Attention, balle de match, ça se joue là !",
};
static const char *const kMatchJ[] = {
    "Balle de match, sacrament, faut pas niaiser !",
};
static const char *const kCome[] = {
    "Remontée ! On dirait une fin de 3e période !",
    "Y revient dans le match, quel cœur !",
};
static const char *const kComeJ[] = {
    "Remontée de fond de cour, calvaire que c'est beau !",
};
static const char *const kShut[] = {
    "Blanchissage ! Pas un point pour l'autre bord !",
    "Cabane à sucre : l'adversaire a même pas goûté !",
};
static const char *const kShutJ[] = {
    "Blanchissage total, l'autre a rien vu passer, sacrament !",
};
static const char *const kQuick[] = {
    "Point éclair ! À peine le temps de servir !",
    "Service gagnant, trop rapide pour les yeux !",
};
static const char *const kQuickJ[] = {
    "Point éclair, l'autre a même pas levé sa palette !",
};
static const char *const kWinLive[] = {
    "Et c'est fini ! Quel match, mesdames et messieurs !",
};
static const char *const kWinLiveJ[] = {
    "C'est fini, calvaire, quel match de taverne !",
};

void pg_commentateur_reset(void) {
    g_line[0] = 0;
    g_hold = 0;
    g_cool = 0;
    g_last_l = g_last_r = 0;
    g_last_phase = PG_PHASE_TITLE;
    g_last_rally = 0;
    g_said_match = 0;
    g_trail_l = g_trail_r = 0;
}

void pg_commentateur_match_start(PgGame *g) {
    pg_commentateur_reset();
    if (!g) return;
    g_last_phase = g->phase;
    dire(pg_joual_actif() ? "La taverne est ouverte, que le meilleur sacre !"
                          : "Match parti ! Que le meilleur gagne, gang !", 1);
}

const char *pg_commentateur_bandeau(void) { return g_hold > 0.0f ? g_line : ""; }
float pg_commentateur_reste(void) { return g_hold > 0.0f ? g_hold : 0.0f; }

static int human_side(const PgGame *g) {
    return g->players == 1 ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
}

void pg_commentateur_tick(PgGame *g, int dt_ms) {
    float dt;
    int joual, scored, sl, sr, winner;
    float maxsp;
    if (!g) return;
    if (dt_ms < 0) dt_ms = 0;
    dt = (float)dt_ms / 1000.0f;
    if (g_hold > 0.0f) {
        g_hold -= dt;
        if (g_hold < 0.0f) g_hold = 0.0f;
    }
    if (g_cool > 0.0f) {
        g_cool -= dt;
        if (g_cool < 0.0f) g_cool = 0.0f;
    }
    joual = pg_joual_actif();

    if (g->phase == PG_PHASE_PLAY && g_last_phase != PG_PHASE_PLAY && g_last_phase != PG_PHASE_PAUSE)
        pg_commentateur_match_start(g);

    sl = g->score_l;
    sr = g->score_r;
    if (sr - sl > g_trail_l) g_trail_l = sr - sl;
    if (sl - sr > g_trail_r) g_trail_r = sl - sr;

    if (g->phase == PG_PHASE_PLAY && g->rally >= 8 && g->rally != g_last_rally && (g->rally % 4) == 0)
        dire(pick(joual ? kRallyJ : kRally, joual ? 2 : 3, (unsigned)g->rally), 0);
    g_last_rally = g->rally;

    if (g->phase == PG_PHASE_PLAY && !g_said_match) {
        int t = pg_rules_target(g);
        int near_l = pg_rules_is_win(g, sl + 1, sr);
        int near_r = pg_rules_is_win(g, sr + 1, sl);
        if ((sl >= t - 1 || sr >= t - 1) && (near_l || near_r)) {
            dire(pick(joual ? kMatchJ : kMatch, joual ? 1 : 2, (unsigned)(sl + sr)), 1);
            g_said_match = 1;
        }
    }

    scored = (sl != g_last_l) || (sr != g_last_r);
    if (scored && (g->phase == PG_PHASE_PLAY || g->phase == PG_PHASE_OVER)) {
        winner = (sl > g_last_l) ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
        maxsp = pg_rules_max_speed(g);
        if (g->pt_rally >= 10)
            dire(pick(joual ? kRallyJ : kRally, joual ? 2 : 3, (unsigned)g->pt_rally), 1);
        else if (g->pt_speed >= maxsp * 0.72f)
            dire(pick(joual ? kSmashJ : kSmash, joual ? 2 : 3, (unsigned)(g->pt_speed * 10)), 1);
        else if (g->pt_rally <= 2)
            dire(pick(joual ? kQuickJ : kQuick, joual ? 1 : 2, (unsigned)(sl + sr + 3)), 0);

        if (g->players == 1) {
            int hs = human_side(g);
            int mine = hs == PG_SIDE_LEFT ? sl : sr;
            int theirs = hs == PG_SIDE_LEFT ? sr : sl;
            int trail = hs == PG_SIDE_LEFT ? g_trail_l : g_trail_r;
            if (winner == hs && trail >= 3 && mine >= theirs)
                dire(pick(joual ? kComeJ : kCome, joual ? 1 : 2, (unsigned)trail), 1);
            if (g->phase == PG_PHASE_OVER && winner == hs && theirs == 0)
                dire(pick(joual ? kShutJ : kShut, joual ? 1 : 2, 9), 1);
        } else if (g->phase == PG_PHASE_OVER) {
            int theirs = winner == PG_SIDE_LEFT ? sr : sl;
            if (theirs == 0) dire(pick(joual ? kShutJ : kShut, joual ? 1 : 2, 9), 1);
        }
        g_said_match = 0;
    }

    if (g->phase == PG_PHASE_OVER && g_last_phase != PG_PHASE_OVER) {
        dire(pg_commentateur_resultat(g, sl > sr ? PG_SIDE_LEFT : PG_SIDE_RIGHT), 1);
        if (g_hold < 2.0f)
            dire(pick(joual ? kWinLiveJ : kWinLive, 1, 1), 1);
    }

    g_last_l = sl;
    g_last_r = sr;
    g_last_phase = g->phase;
}
