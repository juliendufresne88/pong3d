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
    "La gang de Krackhead Productions se lève !",
    "Victoire de salon, le voisin est jaloux !",
    "T'as rentré ça propre, comme une toast beurrée !",
};
static const char *const kWinYouJ[] = {
    "T'as toute scrappe, mon sacrament de champion !",
    "Calvaire que t'es bon, la taverne est a toi !",
    "Y'a mange une claque, l'autre est dans le dash !",
    "Envoye donc, t'as ferme la shop !",
    "T'as sacré ça, la taverne paye la traite !",
    "Victoire de fond de cour, mon champion de cuisine !",
};
static const char *const kWinCpu[] = {
    "L'ordinateur t'a passé un sapin...",
    "Défaite, mais la revanche est dans le fond d'la cour !",
    "Aie, ça fait mal au ego, ça.",
    "L'ordi a fessé plus fort. On reprend ça.",
    "L'ordi a eu le dernier mot. Café, puis revanche !",
    "Défaite polie, le cœur est encore dans le match.",
    "Même les champions mangent une toast brûlée.",
};
static const char *const kWinCpuJ[] = {
    "L'crisse d'ordinateur t'a rince !",
    "T'as mange une volee solide, reviens-en pas les mains vides !",
    "Calvaire, l'ordi t'a passe un sapin de Noel !",
    "La taverne se moque, mais on rejoue, tabarnouche !",
    "L'ordi a fermé la shop. On rouvre dans deux minutes !",
    "Défaite de taverne, la revanche va être croche !",
};
static const char *const kWinP1[] = {
    "Joueur 1 gagne, la foule capote !",
    "Joueur 1 a tout cassé ça !",
    "Manche pour le joueur 1, y'avait pas de doute !",
    "Joueur 1 lève les bras, le salon applaudit !",
    "C'est le joueur 1 qui ramène la coupe de cuisine !",
};
static const char *const kWinP1J[] = {
    "Joueur 1 a toute scrappe, tabarnak !",
    "Le 1 a fermé la shop, l'autre est dans le dash !",
    "Joueur 1 a sacré ça, la taverne est debout !",
};
static const char *const kWinP2[] = {
    "Joueur 2 gagne, quel spectacle !",
    "Joueur 2 a fessé comme un sourd !",
    "C'est le joueur 2 qui lève les bras !",
    "Joueur 2 empoche ça, quel cœur de quartier !",
    "Le joueur 2 a le dernier mot, respect !",
};
static const char *const kWinP2J[] = {
    "Joueur 2 a toute scrappe, sacrament !",
    "Le 2 a rince l'autre, la taverne hurle !",
    "Joueur 2 a sacré ça, payez la traite !",
};
static const char *const kGameYou[] = {
    "Manche gagnée, t'es encore dans le match !",
    "Belle manche, champion, on continue !",
    "T'as pris la manche, garde le rythme !",
    "Manche dans poche, la série sourit encore !",
    "T'as tenu la table, on remet ça tout de suite !",
};
static const char *const kGameYouJ[] = {
    "Manche dans poche, envoye donc !",
    "T'as vole la manche, mon sacrament !",
    "Manche à toi, la taverne reprend son souffle !",
};
static const char *const kGameCpu[] = {
    "Manche pour l'ordinateur... serre les dents !",
    "L'ordi prend la manche. Revanche tout de suite !",
    "Pas grave, la série est pas finie !",
    "L'ordi empoche la manche. Respire, champion !",
    "Manche perdue, la série a encore de la jasette !",
};
static const char *const kGameCpuJ[] = {
    "L'ordi t'a vole la manche, calvaire !",
    "Serre-toi les fesses, la série continue !",
    "Manche à l'ordi, on va le faire suer après !",
};
static const char *const kGameP1[] = {
    "Manche pour le joueur 1 !",
    "Joueur 1 empoche la manche !",
    "Joueur 1 prend la manche, la table chauffe !",
};
static const char *const kGameP1J[] = {
    "Manche au joueur 1, l'autre braille !",
    "Manche au joueur 1, la taverne note ça !",
};
static const char *const kGameP2[] = {
    "Manche pour le joueur 2 !",
    "Joueur 2 empoche la manche !",
    "Joueur 2 prend la manche, quel répondant !",
};
static const char *const kGameP2J[] = {
    "Manche au joueur 2, la table tremble !",
    "Manche au joueur 2, la gang se lève !",
};
static const char *const kSerYou[] = {
    "Série gagnée ! T'es le boss de la table !",
    "La série est dans poche, champion !",
    "Vous gagnez la série, la cabane à sucre est fière !",
    "Série pliée, Krackhead Productions applaudit !",
    "T'as la série, le quartier peut se rasseoir !",
};
static const char *const kSerYouJ[] = {
    "Série scrappee, t'es le roi de la taverne !",
    "Calvaire de belle série, tout le monde paye la traite !",
    "Série à toi, la taverne ferme plus tard ce soir !",
};
static const char *const kSerCpu[] = {
    "L'ordinateur gagne la série... pour l'instant.",
    "Série perdue. La revanche sera sale !",
    "L'ordi prend la série. On revient avec du café.",
    "Série à l'ordinateur, le cœur reste dans le match.",
};
static const char *const kSerCpuJ[] = {
    "L'crisse d'ordi prend la série. On va le rincer !",
    "Série à l'ordi, la revanche sera de taverne !",
};
static const char *const kSerP1[] = {
    "Joueur 1 gagne la série !",
    "Série au joueur 1, respect !",
    "Série au joueur 1, le salon est à lui !",
};
static const char *const kSerP1J[] = {
    "Série au joueur 1, l'autre peut aller se rhabiller !",
    "Série au joueur 1, la taverne a choisi !",
};
static const char *const kSerP2[] = {
    "Joueur 2 gagne la série !",
    "Série au joueur 2, quel duel !",
    "Série au joueur 2, la table a parlé !",
};
static const char *const kSerP2J[] = {
    "Série au joueur 2, la taverne est à lui !",
    "Série au joueur 2, payez donc la traite !",
};

#define PG_COM_N(tab) ((int)(sizeof(tab) / sizeof((tab)[0])))

static const char *const *table_of(int kind, int joual, int *n) {
    const char *const *t = kWinYou;
    int c = PG_COM_N(kWinYou);
    switch (kind) {
    case PG_COM_WIN_YOU: t = joual ? kWinYouJ : kWinYou; c = joual ? PG_COM_N(kWinYouJ) : PG_COM_N(kWinYou); break;
    case PG_COM_WIN_CPU: t = joual ? kWinCpuJ : kWinCpu; c = joual ? PG_COM_N(kWinCpuJ) : PG_COM_N(kWinCpu); break;
    case PG_COM_WIN_P1: t = joual ? kWinP1J : kWinP1; c = joual ? PG_COM_N(kWinP1J) : PG_COM_N(kWinP1); break;
    case PG_COM_WIN_P2: t = joual ? kWinP2J : kWinP2; c = joual ? PG_COM_N(kWinP2J) : PG_COM_N(kWinP2); break;
    case PG_COM_GAME_YOU: t = joual ? kGameYouJ : kGameYou; c = joual ? PG_COM_N(kGameYouJ) : PG_COM_N(kGameYou); break;
    case PG_COM_GAME_CPU: t = joual ? kGameCpuJ : kGameCpu; c = joual ? PG_COM_N(kGameCpuJ) : PG_COM_N(kGameCpu); break;
    case PG_COM_GAME_P1: t = joual ? kGameP1J : kGameP1; c = joual ? PG_COM_N(kGameP1J) : PG_COM_N(kGameP1); break;
    case PG_COM_GAME_P2: t = joual ? kGameP2J : kGameP2; c = joual ? PG_COM_N(kGameP2J) : PG_COM_N(kGameP2); break;
    case PG_COM_SERIES_YOU: t = joual ? kSerYouJ : kSerYou; c = joual ? PG_COM_N(kSerYouJ) : PG_COM_N(kSerYou); break;
    case PG_COM_SERIES_CPU: t = joual ? kSerCpuJ : kSerCpu; c = joual ? PG_COM_N(kSerCpuJ) : PG_COM_N(kSerCpu); break;
    case PG_COM_SERIES_P1: t = joual ? kSerP1J : kSerP1; c = joual ? PG_COM_N(kSerP1J) : PG_COM_N(kSerP1); break;
    case PG_COM_SERIES_P2: t = joual ? kSerP2J : kSerP2; c = joual ? PG_COM_N(kSerP2J) : PG_COM_N(kSerP2); break;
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
    "Échange interminable, les palettes fument !",
    "Personne veut lâcher, vrai ping de cuisine !",
    "La balle voyage plus que mon oncle à Noël !",
    "Rallye de fond de cour, tout le monde est debout !",
};
static const char *const kRallyJ[] = {
    "Crisse de bel échange, la taverne est debout !",
    "Y lâchent pas, sacrament, ça va peter !",
    "Échange de taverne, les palettes ont soif !",
    "Y lâchent pas le morceau, quel cœur de fond de cour !",
};
static const char *const kSmash[] = {
    "Smash ! La balle a sacré le camp !",
    "Quelle claque, la balle a disparu !",
    "Vitesse de malade, t'as pas le temps de dire ouf !",
    "Smash de salon, la balle a demandé pardon !",
    "Claque sèche, même le filet a sursauté !",
    "Pas un retour : un envoi recommandé, champion !",
};
static const char *const kSmashJ[] = {
    "Calvaire de smash, la balle a crisse le camp !",
    "Y'a fessé comme un sourd, tabarnak !",
    "Smash de taverne, la balle a demandé son chemin !",
    "Claque solide, le plexiglas a dit aie !",
};
static const char *const kMatch[] = {
    "Balle de match ! Tout le monde retient son souffle !",
    "Attention, balle de match, ça se joue là !",
    "Balle de match, respire par le nez, champion !",
    "Un point et c'est plié, pas le temps de niaiser !",
};
static const char *const kMatchJ[] = {
    "Balle de match, sacrament, faut pas niaiser !",
    "Balle de match, la taverne retient son souffle !",
    "Un point, puis la traite, faut pas flancher !",
};
static const char *const kCome[] = {
    "Remontée ! On dirait une fin de 3e période !",
    "Y revient dans le match, quel cœur !",
    "Remontée tranquille, le match reprend des couleurs !",
    "Y recolle au score, la gang reprend espoir !",
    "De moins en moins loin, ça sent la 3e période !",
};
static const char *const kComeJ[] = {
    "Remontée de fond de cour, calvaire que c'est beau !",
    "Y revient dans le match, la taverne y croit encore !",
    "Remontée croche, quel cœur de champion de cuisine !",
};
static const char *const kPoint[] = {
    "Point dans poche, la table applaudit !",
    "Bien joué, le point est rentré propre !",
    "Ça compte au tableau, champion !",
};
static const char *const kPointJ[] = {
    "Point dans poche, la taverne applaudit !",
    "Ça compte au tableau, mon champion de cuisine !",
};
static const char *const kAmbiance[] = {
    "Match parti ! Que le meilleur gagne, gang !",
    "Pong 3D, Krackhead Productions, table prête !",
    "Les gradins jasent déjà, ça va brasser !",
    "Palette en main, café de travers, c'est parti !",
    "Ce soir, le plexiglas a des oreilles !",
    "Un p'tit match, une grosse fierté de quartier !",
    "La balle est blanche, le suspense est orange !",
    "Bienvenue à la table, essuie tes mains, champion !",
    "Ici, on joue pour le fun et le dernier point !",
    "Les voisins ont sorti les chaises, ça promet !",
    "Simple comme bonjour, dur comme un smash !",
};
static const char *const kAmbianceJ[] = {
    "La taverne est ouverte, que le meilleur sacre !",
    "Pong 3D de taverne, Krackhead Productions au micro !",
    "Les chaises craquent, la gang veut du spectacle !",
    "Palette levée, joual au micro, que ça brasse !",
    "Bienvenue dans le fond de cour, champion de cuisine !",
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
    if (pg_joual_actif())
        dire(pick(kAmbianceJ, PG_COM_N(kAmbianceJ), (unsigned)g->score_l + 3u), 1);
    else
        dire(pick(kAmbiance, PG_COM_N(kAmbiance), (unsigned)g->score_r + 5u), 1);
}

const char *pg_commentateur_bandeau(void) { return g_hold > 0.0f ? g_line : ""; }
float pg_commentateur_reste(void) { return g_hold > 0.0f ? g_hold : 0.0f; }

static int human_side(const PgGame *g) {
    return g->players == 1 ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
}

/* Le ralenti remet phase à PLAY ; la manche finie reste dans replay_hold_phase. */
static int manche_finie(const PgGame *g) {
    return g->phase == PG_PHASE_OVER ||
           (g->replay_on && g->replay_hold_phase == PG_PHASE_OVER);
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
        dire(pick(joual ? kRallyJ : kRally, joual ? PG_COM_N(kRallyJ) : PG_COM_N(kRally),
                  (unsigned)g->rally), 0);
    g_last_rally = g->rally;

    if (g->phase == PG_PHASE_PLAY && !g_said_match) {
        int t = pg_rules_target(g);
        int near_l = pg_rules_is_win(g, sl + 1, sr);
        int near_r = pg_rules_is_win(g, sr + 1, sl);
        if ((sl >= t - 1 || sr >= t - 1) && (near_l || near_r)) {
            dire(pick(joual ? kMatchJ : kMatch, joual ? PG_COM_N(kMatchJ) : PG_COM_N(kMatch),
                      (unsigned)(sl + sr)), 1);
            g_said_match = 1;
        }
    }

    scored = (sl != g_last_l) || (sr != g_last_r);
    if (scored && (g->phase == PG_PHASE_PLAY || g->phase == PG_PHASE_OVER)) {
        winner = (sl > g_last_l) ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
        maxsp = pg_rules_max_speed(g);
        if (g->pt_rally >= 10)
            dire(pick(joual ? kRallyJ : kRally, joual ? PG_COM_N(kRallyJ) : PG_COM_N(kRally),
                      (unsigned)g->pt_rally), 1);
        else if (g->pt_speed >= maxsp * 0.72f)
            dire(pick(joual ? kSmashJ : kSmash, joual ? PG_COM_N(kSmashJ) : PG_COM_N(kSmash),
                      (unsigned)(g->pt_speed * 10)), 1);
        else if (g->pt_rally <= 2)
            dire(pick(joual ? kQuickJ : kQuick, joual ? PG_COM_N(kQuickJ) : PG_COM_N(kQuick),
                      (unsigned)(sl + sr + 3)), 0);
        else
            dire(pick(joual ? kPointJ : kPoint, joual ? PG_COM_N(kPointJ) : PG_COM_N(kPoint),
                      (unsigned)(sl + sr + 7)), 0);

        if (g->players == 1) {
            int hs = human_side(g);
            int mine = hs == PG_SIDE_LEFT ? sl : sr;
            int theirs = hs == PG_SIDE_LEFT ? sr : sl;
            int trail = hs == PG_SIDE_LEFT ? g_trail_l : g_trail_r;
            if (winner == hs && trail >= 3 && mine >= theirs)
                dire(pick(joual ? kComeJ : kCome, joual ? PG_COM_N(kComeJ) : PG_COM_N(kCome),
                          (unsigned)trail), 1);
            if (manche_finie(g) && winner == hs && theirs == 0)
                dire(pick(joual ? kShutJ : kShut, joual ? PG_COM_N(kShutJ) : PG_COM_N(kShut), 9), 1);
        } else if (manche_finie(g)) {
            int theirs = winner == PG_SIDE_LEFT ? sr : sl;
            if (theirs == 0)
                dire(pick(joual ? kShutJ : kShut, joual ? PG_COM_N(kShutJ) : PG_COM_N(kShut), 9), 1);
        }
        g_said_match = 0;
    }

    if (manche_finie(g) && g_last_phase != PG_PHASE_OVER) {
        dire(pg_commentateur_resultat(g, sl > sr ? PG_SIDE_LEFT : PG_SIDE_RIGHT), 1);
        if (g_hold < 2.0f)
            dire(pick(joual ? kWinLiveJ : kWinLive,
                      joual ? PG_COM_N(kWinLiveJ) : PG_COM_N(kWinLive), 1), 1);
    }

    g_last_l = sl;
    g_last_r = sr;
    /* Pendant le ralenti de fin, garder OVER pour ne pas répéter la phrase au retour. */
    g_last_phase = manche_finie(g) ? PG_PHASE_OVER : g->phase;
}
