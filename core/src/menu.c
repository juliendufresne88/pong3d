/* Module Monsieur Bonheur — menus, pause, fin de partie, textes d'interface.
 * v2 (intégration) : menus à pages (Jouer, Mode, Règles, Monde, Contrôles,
 * Options, Statistiques), séries de manches.
 *
 * Transitions (edges = fronts montants, calculés par pg_game_tick) :
 *   Lancement : TITLE (la cinématique n'est plus jouée ; pg_intro_start la garde).
 *   INTRO  --OK/BACK-->            TITLE   (pg_intro_skip, si une cinématique est en cours)
 *   TITLE  --OK sur « Jouer »-->   identité, puis sélection, puis PLAY
 *          haut/bas : curseur (borné) ; gauche/droite : change la valeur ;
 *          OK : ouvre la page / valide ; BACK : page principale.
 *   PLAY   --PAUSE/BACK-->         PAUSE
 *   PAUSE  --PAUSE/BACK/OK-->      PLAY
 *   PAUSE  --QUITMENU-->           TITLE   (abandon : meilleur score mis à jour)
 *   OVER   --OK-->                 PLAY si la série continue, sinon TITLE
 *   OVER   --BACK/QUITMENU-->      TITLE
 * Retour : 1 si la phase a changé, 0 sinon. */
#include "internal.h"

#include <stdio.h>
#include <string.h>

const char *pg_ui(int id) {
    switch (id) {
    case PG_UI_TITLE: return "Pong 3D";
    case PG_UI_COMPANY: return "Krackhead Productions";
    case PG_UI_START: return "Appuyez sur Entrée pour jouer";
    case PG_UI_SKIP_HINT: return "Une touche pour passer l'intro";
    case PG_UI_PAUSE: return "Pause";
    case PG_UI_RESUME: return "Échap ou P : reprendre";
    case PG_UI_QUITMENU: return "Q pour revenir au menu";
    case PG_UI_OVER: return "Partie terminée";
    case PG_UI_SCORE: return "Score";
    case PG_UI_CTRL: return "W/S/A/D  et  flèches";
    case PG_UI_BEST: return "Meilleur";
    case PG_UI_MODE_1P: return "1 joueur contre l'ordinateur";
    case PG_UI_MODE_2P: return "2 joueurs";
    case PG_UI_MODE_HINT: return "Flèches : changer de mode";
    case PG_UI_WIN_YOU: return "T'as sacré ça, champion !";
    case PG_UI_WIN_CPU: return "L'ordinateur t'a passé un sapin...";
    case PG_UI_WIN_P1: return "Joueur 1 gagne, la foule capote !";
    case PG_UI_WIN_P2: return "Joueur 2 gagne, quel spectacle !";
    case PG_UI_BACK_MENU: return "Appuyez sur Entrée : retour au menu";
    case PG_UI_MENU_HINT: return "↑↓ Choisir · Entrée OK · Échap Retour";
    case PG_UI_CAPTURE: return "Appuyez sur la touche · Échap : annuler";
    case PG_UI_WIN_SERIES_YOU: return "Série gagnée ! T'es le boss de la table !";
    case PG_UI_WIN_SERIES_CPU: return "L'ordinateur gagne la série... pour l'instant.";
    case PG_UI_WIN_SERIES_P1: return "Joueur 1 gagne la série !";
    case PG_UI_WIN_SERIES_P2: return "Joueur 2 gagne la série !";
    case PG_UI_GAME_YOU: return "Manche gagnée, t'es encore dans le match !";
    case PG_UI_GAME_CPU: return "Manche pour l'ordinateur... serre les dents !";
    case PG_UI_GAME_P1: return "Manche pour le joueur 1 !";
    case PG_UI_GAME_P2: return "Manche pour le joueur 2 !";
    case PG_UI_NEXT_GAME: return "Entrée : manche suivante · Échap : menu";
    case PG_UI_RALLY: return "Échange";
    case PG_UI_TARGET: return "Premier à";
    case PG_UI_SERIES: return "Manches";
    case PG_UI_YOU: return "Vous";
    case PG_UI_CPU: return "Ordinateur";
    case PG_UI_P1: return "Joueur 1";
    case PG_UI_P2: return "Joueur 2";
    case PG_UI_PLAY_HINT: return "P : pause";
    case PG_UI_WINBY2: return "écart de 2";
    case PG_UI_SERVE: return "Service";
    default: return "";
    }
}

/* ---------------- pages ---------------- */

typedef struct PgItem {
    int kind;
    int arg;
    const char *label;
} PgItem;

static const PgItem kMain[] = {
    {PG_ITEM_PLAY, 0, "Jouer"},
    {PG_ITEM_PAGE, PG_PAGE_MODE, "Mode de jeu"},
    {PG_ITEM_PAGE, PG_PAGE_PADDLE, "Raquette"},
    {PG_ITEM_PAGE, PG_PAGE_NET, "Multijoueur"},
    {PG_ITEM_PAGE, PG_PAGE_RULES, "Règles"},
    {PG_ITEM_PAGE, PG_PAGE_WORLD, "Monde"},
    {PG_ITEM_PAGE, PG_PAGE_CONTROLS, "Contrôles"},
    {PG_ITEM_PAGE, PG_PAGE_OPTIONS, "Options"},
    {PG_ITEM_PAGE, PG_PAGE_STATS, "Statistiques"},
    {PG_ITEM_PAGE, PG_PAGE_RANKING, "Classement mondial"},
    {PG_ITEM_PAGE, PG_PAGE_ARENA, "Choisir l'arène"},
    {PG_ITEM_PAGE, PG_PAGE_BOARD, "Classement"},
    {PG_ITEM_TOURNAMENT, 0, "Tournoi des nations"},
    {PG_ITEM_QUIT, 0, "Quitter"},
};
static const PgItem kMode[] = {
    {PG_ITEM_OPTION, PG_OPT_PLAYERS, 0}, {PG_ITEM_OPTION, PG_OPT_AI, 0}, {PG_ITEM_OPTION, PG_OPT_SIDE, 0},
    {PG_ITEM_OPTION, PG_OPT_SERIES, 0}, {PG_ITEM_OPTION, PG_OPT_CAMERA, 0}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kRules[] = {
    {PG_ITEM_OPTION, PG_OPT_POINTS, 0}, {PG_ITEM_OPTION, PG_OPT_WINBY2, 0}, {PG_ITEM_OPTION, PG_OPT_BALLSPEED, 0},
    {PG_ITEM_OPTION, PG_OPT_PADDLE, 0}, {PG_ITEM_OPTION, PG_OPT_BALL_PHYSICS, 0}, {PG_ITEM_OPTION, PG_OPT_SPIN, 0}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kWorlds[] = {
    {PG_ITEM_WORLD, 0, 0}, {PG_ITEM_WORLD, 1, 0}, {PG_ITEM_WORLD, 2, 0}, {PG_ITEM_WORLD, 3, 0}, {PG_ITEM_WORLD, 4, 0},
    {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kControls[] = {
    {PG_ITEM_BIND, 0, 0}, {PG_ITEM_BIND, 1, 0}, {PG_ITEM_BIND, 2, 0}, {PG_ITEM_BIND, 3, 0},
    {PG_ITEM_BIND, 4, 0}, {PG_ITEM_BIND, 5, 0}, {PG_ITEM_BIND, 6, 0}, {PG_ITEM_BIND, 7, 0},
    {PG_ITEM_BIND, 8, 0}, {PG_ITEM_BIND, 9, 0}, {PG_ITEM_BIND, 10, 0}, {PG_ITEM_BIND, 11, 0},
    {PG_ITEM_INFO, 210, "Manettes / Joysticks : fonctionnels"},
    {PG_ITEM_INFO, 211, "Calibration joystick : zone morte 0.20 (OK)"},
    {PG_ITEM_RESET_BINDS, 0, "Touches par défaut"}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kOptions[] = {
    {PG_ITEM_OPTION, PG_OPT_GFX, 0},
    {PG_ITEM_OPTION, PG_OPT_MUSIC_VOL, 0}, {PG_ITEM_OPTION, PG_OPT_SFX_VOL, 0}, {PG_ITEM_OPTION, PG_OPT_MUTE, 0},
    {PG_ITEM_OPTION, PG_OPT_PARTICLES, 0}, {PG_ITEM_OPTION, PG_OPT_TRAIL, 0},
    {PG_ITEM_OPTION, PG_OPT_FULLSCREEN, 0}, {PG_ITEM_OPTION, PG_OPT_AIM, 0},
    {PG_ITEM_PAGE, PG_PAGE_CAMEOS, "Figurants"}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kPaddles[] = {
    {PG_ITEM_PADDLE, 0, 0}, {PG_ITEM_PADDLE, 1, 0}, {PG_ITEM_PADDLE, 2, 0},
    {PG_ITEM_PADDLE, 3, 0}, {PG_ITEM_PADDLE, 4, 0}, {PG_ITEM_PADDLE, 5, 0},
    {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kCameos[] = {
    {PG_ITEM_OPTION, PG_OPT_CAMEO_HOGAN, 0}, {PG_ITEM_OPTION, PG_OPT_CAMEO_OZZY, 0},
    {PG_ITEM_OPTION, PG_OPT_CAMEO_DJ, 0}, {PG_ITEM_OPTION, PG_OPT_CAMEO_ALIEN, 0},
    {PG_ITEM_OPTION, PG_OPT_CAMEO_SAMURAI, 0}, {PG_ITEM_OPTION, PG_OPT_CAMEO_LUCHADOR, 0},
    {PG_ITEM_OPTION, PG_OPT_OZZY_SMOKE, 0}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kArenaTitle[] = {
    {PG_ITEM_INFO, 200, "Automatique (adversaire)"}, {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kRanking[] = {
    {PG_ITEM_INFO, 10, "Trier"},
    {PG_ITEM_INFO, 11, "Vous partez à 1500 Elo (31e et plus)."},
    {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kIdentity[] = {
    {PG_ITEM_IDENT, 0, "Nom"},
    {PG_ITEM_IDENT, 1, "Lettre"},
    {PG_ITEM_IDENT, 2, "Ajouter"},
    {PG_ITEM_IDENT, 3, "Effacer"},
    {PG_ITEM_IDENT, 4, "Pays"},
    {PG_ITEM_IDENT, 5, "Confirmer"},
    {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kNetBase[] = {
    {PG_ITEM_NET, PG_NET_ACT_HOST, "Héberger une partie"},
    {PG_ITEM_NET, PG_NET_ACT_LAN, "Rejoindre (réseau local)"},
    {PG_ITEM_NET, PG_NET_ACT_CODE, "Rejoindre par code ou IP"},
    {PG_ITEM_INFO, 0, "Pas de salle d'attente publique."},
    {PG_ITEM_INFO, 1, "En ligne : ouvrir le port UDP (ou Tailscale)."},
    {PG_ITEM_BACK, 0, "Retour"},
};
static const PgItem kStats[] = {
    {PG_ITEM_STAT, 0, 0}, {PG_ITEM_STAT, 1, 0}, {PG_ITEM_STAT, 2, 0}, {PG_ITEM_STAT, 3, 0}, {PG_ITEM_STAT, 4, 0},
    {PG_ITEM_STAT, 5, 0}, {PG_ITEM_RESET_STATS, 0, "Effacer les statistiques"}, {PG_ITEM_BACK, 0, "Retour"},
};

#define PG_N(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const struct { const PgItem *items; int n; const char *title; } kPages[PG_PAGE_COUNT] = {
    {kMain, PG_N(kMain), "Menu principal"},
    {kMode, PG_N(kMode), "Mode de jeu"},
    {kRules, PG_N(kRules), "Règles"},
    {kWorlds, PG_N(kWorlds), "Monde"},
    {kControls, PG_N(kControls), "Contrôles"},
    {kOptions, PG_N(kOptions), "Options"},
    {kStats, PG_N(kStats), "Statistiques"},
    {kNetBase, PG_N(kNetBase), "Multijoueur"},
    {kPaddles, PG_N(kPaddles), "Raquette"},
    {kCameos, PG_N(kCameos), "Figurants"},
    {kRanking, PG_N(kRanking), "Classement mondial"},
    {kArenaTitle, PG_N(kArenaTitle), "Choisir l'arène"},
    {NULL, 0, "Classement"},
    {kIdentity, PG_N(kIdentity), "Votre nom"},
};

static int pg_page_ok(int p) { return p >= 0 && p < PG_PAGE_COUNT; }

static PgItem kArenaDyn[PG_MENU_MAX];
static int kArenaDynN;
/* Plus de liste complète : le feuilletage se fait page par page (pg_arena_cursor). */
static int pg_arena_rebuild(const PgGame *g) {
    (void)g;
    kArenaDynN = 0;
    return 0;
}
static PgItem kNetDyn[PG_MENU_MAX];
static int kNetDynN;

static int pg_net_rebuild(const PgGame *g) {
    int n = 0, i;
    const char *st;
    kNetDynN = 0;
    if (!g) return 0;
    if (g->net_role == PG_NET_HOST) {
        st = g->net_status[0] ? g->net_status : "En attente d'un adversaire…";
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 2, st};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 3, "Adresse"};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 4, "Code de salon"};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 8, "IP publique"};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 6, "Pare-feu : autoriser Pong 3D, UDP 47474."};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 7, "Réseau local : Confidentialité > Réseau local."};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 9, "Internet : rediriger ce port UDP vers ce Mac."};
        kNetDyn[n++] = (PgItem){PG_ITEM_NET, PG_NET_ACT_CANCEL, "Annuler l'hébergement"};
        kNetDyn[n++] = (PgItem){PG_ITEM_BACK, 0, "Retour"};
    } else {
        kNetDyn[n++] = (PgItem){PG_ITEM_NET, PG_NET_ACT_HOST, "Héberger une partie"};
        kNetDyn[n++] = (PgItem){PG_ITEM_NET, PG_NET_ACT_LAN, "Rejoindre (réseau local)"};
        for (i = 0; i < g->net_lan_n && n < PG_MENU_MAX - 6; i++)
            kNetDyn[n++] = (PgItem){PG_ITEM_NET, PG_NET_ACT_JOIN + i, g->net_lan_name[i]};
        kNetDyn[n++] = (PgItem){PG_ITEM_NET, PG_NET_ACT_CODE, "Rejoindre par code ou IP"};
        if (g->net_status[0] && n < PG_MENU_MAX - 4)
            kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 5, g->net_status};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 0, "Pas de salle d'attente publique."};
        kNetDyn[n++] = (PgItem){PG_ITEM_INFO, 1, "Même Wi-Fi : code ou IP. Sinon, redirection UDP."};
        kNetDyn[n++] = (PgItem){PG_ITEM_BACK, 0, "Retour"};
    }
    if (n > PG_MENU_MAX) n = PG_MENU_MAX;
    kNetDynN = n;
    return n;
}

static PgItem kBoardDyn[PG_MENU_MAX];
static int kBoardDynN;
static char kBoardLab[PG_MENU_MAX][64];

static int pg_board_rebuild(const PgGame *g) {
    int n = 0, i, c;
    PgLbSlot row;
    kBoardDynN = 0;
    if (!g) return 0;
    kBoardDyn[n] = (PgItem){PG_ITEM_INFO, 420, "Score"};
    n++;
    c = pg_lb_view_count(g);
    if (c <= 0) {
        kBoardDyn[n] = (PgItem){PG_ITEM_INFO, 421, "Aucun résultat pour l'instant."};
        n++;
    } else {
        for (i = 0; i < c && n < PG_MENU_MAX - 1; i++) {
            if (!pg_lb_view_at(g, i, &row)) break;
            snprintf(kBoardLab[n], sizeof(kBoardLab[n]), "#%d  %s", i + 1, row.name);
            kBoardDyn[n] = (PgItem){PG_ITEM_INFO, 430 + i, kBoardLab[n]};
            n++;
        }
    }
    kBoardDyn[n] = (PgItem){PG_ITEM_BACK, 0, "Retour"};
    n++;
    kBoardDynN = n;
    return n;
}

static const PgItem *pg_item(const PgGame *g, int i) {
    if (!g || !pg_page_ok(g->menu_page)) return NULL;
    if (g->menu_page == PG_PAGE_BOARD) {
        pg_board_rebuild(g);
        if (i < 0 || i >= kBoardDynN) return NULL;
        return &kBoardDyn[i];
    }
    if (g->menu_page == PG_PAGE_ARENA) {
        pg_arena_rebuild(g);
        if (i < 0 || i >= kArenaDynN) return NULL;
        return &kArenaDyn[i];
    }
    if (g->menu_page == PG_PAGE_NET) {
        pg_net_rebuild(g);
        if (i < 0 || i >= kNetDynN) return NULL;
        return &kNetDyn[i];
    }
    if (i < 0 || i >= kPages[g->menu_page].n) return NULL;
    return &kPages[g->menu_page].items[i];
}

int pg_menu_page(const PgGame *g) { return g ? g->menu_page : PG_PAGE_MAIN; }
const char *pg_menu_page_title(int p) { return pg_page_ok(p) ? kPages[p].title : ""; }
int pg_menu_count(const PgGame *g) {
    if (!g || !pg_page_ok(g->menu_page)) return 0;
    if (g->menu_page == PG_PAGE_NET) return pg_net_rebuild(g);
    if (g->menu_page == PG_PAGE_ARENA) return pg_arena_rebuild(g);
    if (g->menu_page == PG_PAGE_BOARD) return pg_board_rebuild(g);
    return kPages[g->menu_page].n;
}
int pg_menu_cursor(const PgGame *g) { return g ? g->menu_cursor : 0; }
int pg_menu_kind(const PgGame *g, int i) { const PgItem *it = pg_item(g, i); return it ? it->kind : -1; }
int pg_menu_arg(const PgGame *g, int i) { const PgItem *it = pg_item(g, i); return it ? it->arg : -1; }

const char *pg_menu_label(const PgGame *g, int i) {
    const PgItem *it = pg_item(g, i);
    if (!it) return "";
    switch (it->kind) {
    case PG_ITEM_OPTION: return pg_opt_name(it->arg);
    case PG_ITEM_BIND: return pg_action_name(it->arg);
    case PG_ITEM_STAT: return pg_stat_name(it->arg);
    case PG_ITEM_WORLD: return pg_world_name(it->arg);
    case PG_ITEM_PADDLE: return pg_paddle_model_name(it->arg);
    default: return it->label ? it->label : "";
    }
}

const char *pg_menu_value(PgGame *g, int i) {
    const PgItem *it = pg_item(g, i);
    char *buf;
    if (!it || i >= PG_MENU_MAX) return "";
    buf = g->menu_txt[i];
    buf[0] = 0;
    switch (it->kind) {
    case PG_ITEM_PLAY: return pg_opt_text(PG_OPT_PLAYERS, g->players);
    case PG_ITEM_OPTION: return pg_opt_text(it->arg, pg_opt_get(g, it->arg));
    case PG_ITEM_WORLD: return it->arg == pg_opt_get(g, PG_OPT_WORLD) ? "Actif" : "";
    case PG_ITEM_PADDLE:
        if (it->arg == pg_opt_get(g, PG_OPT_PADDLE_MODEL)) {
            snprintf(buf, 64, "Choisi · %s", pg_paddle_model_stats(it->arg));
            return buf;
        }
        return pg_paddle_model_stats(it->arg);
    case PG_ITEM_NET:
        if (it->arg == PG_NET_ACT_CODE) {
            size_t jn = strlen(g->net_join);
            int focused = (g->menu_cursor == i);
            if (jn > 62) jn = 62;
            if (jn > 0) {
                memcpy(buf, g->net_join, jn);
                if (focused) { buf[jn] = '_'; buf[jn + 1] = 0; }
                else buf[jn] = 0;
                return buf;
            }
            return focused ? "code ou IP:port_" : "code ou IP:port";
        }
        if (it->arg >= PG_NET_ACT_JOIN && it->arg < PG_NET_ACT_JOIN + 8)
            return pg_net_lan_addr(g, it->arg - PG_NET_ACT_JOIN);
        return "";
    case PG_ITEM_INFO:
        if (it->arg == 3) {
            if (g->net_ip[0]) snprintf(buf, 64, "%.40s:%d", g->net_ip, g->net_port);
            else snprintf(buf, 64, "introuvable (Wi-Fi)");
            return buf;
        }
        if (it->arg == 4) {
            if (strlen(g->net_code) == 10) {
                snprintf(buf, 64, "%.5s-%.5s", g->net_code, g->net_code + 5);
                return buf;
            }
            return g->net_code[0] ? g->net_code : "—";
        }
        if (it->arg == 8) {
            if (g->net_pub[0]) snprintf(buf, 64, "%.40s", g->net_pub);
            else snprintf(buf, 64, "—");
            return buf;
        }
        if (it->arg == 200)
            return (g->arena_sel < 0) ? "Choisi" : "";
        if (it->arg >= 201 && it->arg < 201 + PG_ARENA_COUNT) {
            int ai = it->arg - 201;
            if (g->arena_sel == ai) return "Choisi";
            snprintf(buf, 64, "%s · %s", pg_arena_style(ai), pg_arena_flag(ai));
            return buf;
        }
        if (it->arg == 10) {
            static const char *kSort[4] = {"Rang", "Elo", "Points", "Nom"};
            int s = pg_rank_sort_mode(g);
            if (s < 0 || s > 3) s = 0;
            return kSort[s];
        }
        if (it->arg == 420) return pg_lb_formula();
        if (it->arg == 421) return "Terminez une partie pour inscrire un score.";
        if (it->arg >= 430 && it->arg < 430 + PG_LB_CAP) {
            PgLbSlot row;
            int ratio;
            if (!pg_lb_view_at(g, it->arg - 430, &row)) return "";
            ratio = row.played > 0 ? (row.wins * 100) / row.played : 0;
            snprintf(buf, 64, "%d  %s  %d-%d  %d%%", row.score, row.country, row.wins, row.losses, ratio);
            return buf;
        }
        return "";
    case PG_ITEM_STAT: snprintf(buf, 64, "%d", pg_stat_get(g, it->arg)); return buf;
    case PG_ITEM_IDENT:
        if (it->arg == 0) return g->lb_name;
        if (it->arg == 1) return pg_lb_glyph(g);
        if (it->arg == 4) {
            snprintf(buf, 64, "%s  %s", pg_lb_country(g), pg_lb_country_name(g));
            return buf;
        }
        if (it->arg == 5) return g->lb_err[0] ? g->lb_err : "Lancer la partie";
        return "";
    case PG_ITEM_PAGE:
        if (it->arg == PG_PAGE_WORLD) return pg_world_name(pg_opt_get(g, PG_OPT_WORLD));
        if (it->arg == PG_PAGE_MODE)
            return g->players == 1 ? pg_opt_text(PG_OPT_AI, pg_opt_get(g, PG_OPT_AI)) : pg_opt_text(PG_OPT_PLAYERS, 2);
        if (it->arg == PG_PAGE_RULES) {
            snprintf(buf, 64, "%s %d%s", pg_ui(PG_UI_TARGET), pg_rules_target(g),
                     pg_opt_get(g, PG_OPT_WINBY2) ? ", écart de 2" : "");
            return buf;
        }
        return "";
    default: return "";
    }
}

void pg_menu_to_main(PgGame *g) {
    if (!g) return;
    g->menu_page = PG_PAGE_MAIN;
    g->menu_cursor = 0;
}

/* Meilleur score = plus haut score atteint par un camp, jamais en baisse. */
static void pg_menu_update_best(PgGame *g) {
    int top = g->score_l > g->score_r ? g->score_l : g->score_r;
    if (top > g->best) g->best = top;
}

static void pg_menu_to_title(PgGame *g) {
    pg_menu_update_best(g);
    g->phase = PG_PHASE_TITLE;
    g->games_l = g->games_r = 0;
    g->series_done = 0;
    pg_menu_to_main(g);
    pg_glass_wear_reset(g);
    pg_wall_wear_reset(g);
}

#define PG_EDGE_UP (PG_KEY_P1_UP | PG_KEY_P2_UP)
#define PG_EDGE_DOWN (PG_KEY_P1_DOWN | PG_KEY_P2_DOWN)
#define PG_EDGE_LEFT (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT)
#define PG_EDGE_RIGHT (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT)

static void pg_open_page(PgGame *g, int page) {
    g->menu_page = page;
    g->menu_cursor = 0;
    if (page == PG_PAGE_ARENA)
        g->arena_cursor = (g->arena_sel < 0) ? 0 : (g->arena_sel + 1);
}

static void pg_back_to_main(PgGame *g) {
    int i, from = g->menu_page;
    /* Retour hiérarchique : Figurants revient à Options (sur la ligne Figurants). */
    if (from == PG_PAGE_CAMEOS) {
        g->menu_page = PG_PAGE_OPTIONS;
        g->menu_cursor = 0;
        for (i = 0; i < PG_N(kOptions); i++)
            if (kOptions[i].kind == PG_ITEM_PAGE && kOptions[i].arg == PG_PAGE_CAMEOS) g->menu_cursor = i;
        return;
    }
    g->menu_page = PG_PAGE_MAIN;
    g->menu_cursor = 0;
    for (i = 0; i < PG_N(kMain); i++)
        if (kMain[i].kind == PG_ITEM_PAGE && kMain[i].arg == from) g->menu_cursor = i;
}

void pg_menu_open_arena(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_TITLE;
    pg_open_page(g, PG_PAGE_ARENA);
}

static int pg_title_handle(PgGame *g, uint32_t edges) {
    const PgItem *it;
    int n, cur0, arena0;
    /* Capture de touche : aucun blip, la frappe n'est pas une navigation. */
    if (g->bind_capture >= 0) return 0;
    if (!pg_page_ok(g->menu_page)) pg_menu_to_main(g);
    /* Feuilletage des arènes : une salle à la fois, jamais de liste complète. */
    if (g->menu_page == PG_PAGE_ARENA) {
        arena0 = g->arena_cursor;
        if (edges & PG_EDGE_LEFT) {
            pg_arena_step(g, -1);
            if (g->arena_cursor != arena0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
            return 1;
        }
        if (edges & PG_EDGE_RIGHT) {
            pg_arena_step(g, 1);
            if (g->arena_cursor != arena0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
            return 1;
        }
        if (edges & PG_KEY_OK) {
            pg_arena_set_choice(g, g->arena_cursor == 0 ? -1 : g->arena_cursor - 1);
            pg_back_to_main(g);
            pg_audio_ui(g, PG_AUD_MENU_OK);
            return 1;
        }
        if (edges & PG_KEY_BACK) {
            pg_back_to_main(g);
            pg_audio_ui(g, PG_AUD_MENU_BACK);
            return 1;
        }
        return 0;
    }
    n = pg_menu_count(g);
    if (g->menu_cursor < 0) g->menu_cursor = 0;
    if (g->menu_cursor >= n) g->menu_cursor = n - 1;
    cur0 = g->menu_cursor;
    if ((edges & PG_EDGE_UP) && g->menu_cursor > 0) g->menu_cursor--;
    if ((edges & PG_EDGE_DOWN) && g->menu_cursor < n - 1) g->menu_cursor++;
    it = pg_item(g, g->menu_cursor);
    if (!it) return 0;
    if (edges & (PG_EDGE_LEFT | PG_EDGE_RIGHT)) {
        int dir = (edges & PG_EDGE_RIGHT) ? 1 : -1;
        if (it->kind == PG_ITEM_PLAY) pg_opt_step(g, PG_OPT_PLAYERS, dir);
        else if (it->kind == PG_ITEM_OPTION) pg_opt_step(g, it->arg, dir);
        else if (it->kind == PG_ITEM_PAGE && it->arg == PG_PAGE_WORLD) pg_opt_step(g, PG_OPT_WORLD, dir);
        else if (it->kind == PG_ITEM_PADDLE) pg_opt_set(g, PG_OPT_PADDLE_MODEL, it->arg);
        else if (it->kind == PG_ITEM_INFO && it->arg == 10)
            pg_rank_set_sort(g, (pg_rank_sort_mode(g) + (dir > 0 ? 1 : 3)) % 4);
        else if (it->kind == PG_ITEM_IDENT && (it->arg == 1 || it->arg == 4))
            pg_lb_ident_step(g, it->arg, dir);
        else {
            /* Ligne sans valeur à régler : Gauche/Droite déplace la sélection (navigation uniforme). */
            int c = g->menu_cursor + dir;
            if (c >= 0 && c < n) g->menu_cursor = c;
            if (g->menu_cursor != cur0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
            return 0;
        }
    }
    if (edges & PG_KEY_OK) {
        switch (it->kind) {
        case PG_ITEM_PLAY:
            pg_open_page(g, PG_PAGE_IDENTITY);
            g->menu_cursor = 5; /* Confirmer : le dernier nom est déjà là */
            pg_audio_ui(g, PG_AUD_MENU_OK);
            return 0;
        case PG_ITEM_PAGE: pg_open_page(g, it->arg); break;
        case PG_ITEM_OPTION: pg_opt_step(g, it->arg, 1); break;
        case PG_ITEM_WORLD: pg_opt_set(g, PG_OPT_WORLD, it->arg); break;
        case PG_ITEM_PADDLE: pg_opt_set(g, PG_OPT_PADDLE_MODEL, it->arg); break;
        case PG_ITEM_NET:
            g->net_action = it->arg;
            if (it->arg == PG_NET_ACT_CANCEL)
                pg_net_set_role(g, PG_NET_OFF);
            break;
        case PG_ITEM_INFO:
            if (it->arg == 10) pg_rank_set_sort(g, (pg_rank_sort_mode(g) + 1) % 4);
            break;
        case PG_ITEM_BIND: pg_bind_capture_start(g, it->arg); break;
        case PG_ITEM_RESET_BINDS: pg_bind_defaults(g); break;
        case PG_ITEM_RESET_STATS: pg_stats_reset(g); break;
        case PG_ITEM_IDENT:
            if (pg_lb_ident_activate(g, it->arg)) {
                pg_audio_ui(g, PG_AUD_MENU_OK);
                return 1;
            }
            break;
        case PG_ITEM_REPLAY:
            pg_intro_start(g);
            pg_audio_ui(g, PG_AUD_MENU_OK);
            return 1;
        case PG_ITEM_TOURNAMENT: g->tournament_request = 1; break; /* écran ouvert par le client */
        case PG_ITEM_QUIT: g->quit_request = 1; break; /* confirmation ouverte par le client */
        case PG_ITEM_BACK:
            if (g->menu_page == PG_PAGE_NET && g->net_role == PG_NET_HOST) {
                /* Retour laisse l'écoute ; Annuler coupe. */
            }
            pg_back_to_main(g);
            break;
        default: break;
        }
        pg_audio_ui(g, PG_AUD_MENU_OK);
        return 0;
    }
    if ((edges & PG_KEY_BACK) && g->menu_page != PG_PAGE_MAIN) {
        pg_back_to_main(g);
        pg_audio_ui(g, PG_AUD_MENU_BACK);
        return 0;
    }
    if (g->menu_cursor != cur0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
    return 0;
}

int pg_menu_handle(PgGame *g, uint32_t edges) {
    if (!g || edges == 0) return 0;
    switch (g->phase) {
    case PG_PHASE_INTRO:
        if (pg_intro_elapsed_ms(g) < 4000) return 0;
        if (edges & (PG_KEY_OK | PG_KEY_BACK)) return pg_intro_skip(g);
        return 0;
    case PG_PHASE_TITLE:
        return pg_title_handle(g, edges);
    case PG_PHASE_SELECT:
        return pg_char_handle(g, edges);
    case PG_PHASE_ARENA:
    case PG_PHASE_BRIEFING:
    case PG_PHASE_TRANSIT:
        return pg_briefing_handle(g, edges);
    case PG_PHASE_PLAY:
        if (edges & (PG_KEY_PAUSE | PG_KEY_BACK)) {
            g->phase = PG_PHASE_PAUSE;
            g->pause_cursor = PG_PAUSE_RESUME;
            g->quit_request = 0;
            return 1;
        }
        return 0;
    case PG_PHASE_PAUSE: {
        int pause0;
        if (edges & PG_KEY_QUITMENU) {
            pg_menu_to_title(g);
            return 1;
        }
        if (edges & (PG_KEY_PAUSE | PG_KEY_BACK)) {
            g->phase = PG_PHASE_PLAY;
            pg_audio_ui(g, PG_AUD_MENU_BACK);
            return 1;
        }
        if (g->pause_cursor < 0 || g->pause_cursor >= PG_PAUSE_COUNT) g->pause_cursor = PG_PAUSE_RESUME;
        pause0 = g->pause_cursor;
        if ((edges & (PG_EDGE_UP | PG_EDGE_LEFT)) && g->pause_cursor > 0) g->pause_cursor--;
        if ((edges & (PG_EDGE_DOWN | PG_EDGE_RIGHT)) && g->pause_cursor < PG_PAUSE_COUNT - 1) g->pause_cursor++;
        if (edges & PG_KEY_OK) {
            pg_audio_ui(g, PG_AUD_MENU_OK);
            if (g->pause_cursor == PG_PAUSE_MAIN) { pg_menu_to_title(g); return 1; }
            if (g->pause_cursor == PG_PAUSE_QUIT) { g->quit_request = 1; return 0; }
            g->phase = PG_PHASE_PLAY;
            return 1;
        }
        if (g->pause_cursor != pause0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
        return 0;
    }
    case PG_PHASE_OVER:
        if ((edges & PG_KEY_OK) && pg_opt_get(g, PG_OPT_SERIES) > 1 && !g->series_done) {
            pg_menu_update_best(g);
            pg_match_start(g, 0);
            return 1;
        }
        if (edges & (PG_KEY_OK | PG_KEY_BACK | PG_KEY_QUITMENU)) {
            pg_menu_to_title(g);
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

/* ---------------- menu de pause ---------------- */

int pg_pause_cursor(const PgGame *g) { return g ? g->pause_cursor : 0; }
int pg_pause_set_cursor(PgGame *g, int i) {
    if (!g || g->phase != PG_PHASE_PAUSE || i < 0 || i >= PG_PAUSE_COUNT) return 0;
    g->pause_cursor = i;
    return 1;
}
const char *pg_pause_label(int i) {
    switch (i) {
    case PG_PAUSE_RESUME: return "Reprendre";
    case PG_PAUSE_MAIN: return "Menu principal";
    case PG_PAUSE_QUIT: return "Quitter le jeu";
    default: return "";
    }
}
int pg_menu_take_tournament_request(PgGame *g) {
    if (!g || !g->tournament_request) return 0;
    g->tournament_request = 0;
    return 1;
}
int pg_pause_take_quit_request(PgGame *g) {
    if (!g || !g->quit_request) return 0;
    g->quit_request = 0;
    return 1;
}

/* Fin de partie : même cadre que le HUD Mac (880×330 à u = H/900). */
#define PG_OVER_REF_H 900.0f
#define PG_OVER_FRAME_W 880.0f
#define PG_OVER_FRAME_H 330.0f
#define PG_OVER_TITLE 58.0f
#define PG_OVER_MARGIN 16.0f
#define PG_OVER_INSET 28.0f
#define PG_OVER_GLOW_K 0.055f
/* 1,12 em : au-dessus du plus large glyphe Audiowide des titres (œ ≈ 1,115). */
#define PG_OVER_EM 1.12f

void pg_over_layout(float W, float H, PgOverLayout *out) {
    float u, pw, ph, x, y, inset, max_w, margin;
    if (!out) return;
    if (W < 1.0f) W = 1.0f;
    if (H < 1.0f) H = 1.0f;
    u = H / PG_OVER_REF_H;
    if (u < 0.20f) u = 0.20f;
    margin = PG_OVER_MARGIN * u;
    if (margin * 2.0f > W * 0.20f) margin = W * 0.10f;
    pw = PG_OVER_FRAME_W * u;
    ph = PG_OVER_FRAME_H * u;
    if (pw > W - 2.0f * margin) pw = W - 2.0f * margin;
    if (pw < 8.0f) pw = W;
    if (ph > H - 2.0f * margin) ph = H - 2.0f * margin;
    if (ph < 8.0f) ph = H;
    if (pw < 0.0f) pw = 0.0f;
    if (ph < 0.0f) ph = 0.0f;
    x = (W - pw) * 0.5f;
    y = H * 0.34f;
    if (y + ph > H - margin) y = H - margin - ph;
    if (y < margin) y = margin;
    inset = PG_OVER_INSET * u;
    if (inset * 2.0f > pw * 0.30f) inset = pw * 0.08f;
    max_w = pw - 2.0f * inset;
    if (max_w < 4.0f) max_w = pw;
    if (max_w < 0.0f) max_w = 0.0f;
    out->u = u;
    out->x = x;
    out->y = y;
    out->w = pw;
    out->h = ph;
    out->title_size = PG_OVER_TITLE * u;
    out->title_y = y + 28.0f * u;
    out->title_max_w = max_w;
    out->glow_k = PG_OVER_GLOW_K;
}

int pg_over_title_chars(const char *s) {
    const char *p = s ? s : "";
    int n = 0;
    while (*p) {
        if (pg_utf8_next(&p) == 0) break;
        n++;
    }
    return n;
}

float pg_over_title_width_est(const char *s, float size) {
    if (size < 0.0f) size = 0.0f;
    return (float)pg_over_title_chars(s) * size * PG_OVER_EM;
}

float pg_over_fit_title_size(float size, float text_w, float max_w, float glow_k) {
    float need;
    if (size <= 0.0f) return 0.0f;
    if (glow_k < 0.0f) glow_k = 0.0f;
    if (text_w < 0.0f) text_w = 0.0f;
    need = text_w + 2.0f * size * glow_k;
    if (max_w <= 1.0f) return size * 0.20f;
    if (need <= max_w) return size;
    return size * (max_w / need);
}
