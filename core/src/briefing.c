/* Briefing pré-match et transition. Texte aussi dans assets/text/briefing_fr.txt. */
#include "internal.h"

#include <stdio.h>
#include <string.h>

#define PG_TRANSIT_MS 3500
#define PG_BRIEF_PAGES 5

static const char *kMonde =
    "En l'an 2682\n\n"
    "La Terre n'est plus le centre de rien. Elle n'est qu'une adresse parmi d'autres, "
    "un quai dans un réseau de portails qui relie des univers entiers. Au milieu de ce "
    "réseau s'élève la Cité cybernétique : capitale interstellaire, et surtout capitale "
    "multiverselle, du ping-pong cosmique.\n\n"
    "On y vient pour jouer. On y vient aussi pour regarder jouer. Les tours de verre et "
    "de néon, les voies rapides où glissent les voitures-lumières, les enseignes "
    "holographiques qui crient des noms de clubs lointains : tout ça n'existe que pour "
    "une table, un filet, une balle, et deux personnes capables de se renvoyer le monde.\n\n"
    "La Cité n'appartient à personne et accueille tout le monde. C'est un carrefour. "
    "Un immense tableau d'affichage vivant. Un lieu où le score d'un match peut se lire "
    "à des années-lumière, et où un échange bien senti fait taire, le temps d'un point, "
    "la tempête d'une planète hostile juste à côté.";

static const char *kSalles =
    "Les salles de ligue\n\n"
    "Les salles officielles n'ont pas été bâties ici. Elles ont été téléportées, telles "
    "quelles, depuis leurs univers d'origine, par un saut quantique que les ingénieurs "
    "de la Cité appellent encore, sans rire, « le grand service ».\n\n"
    "Chaque pièce garde son plan, ses matériaux, ses défauts, son odeur, et surtout son "
    "public. Les partisans arrivent avec la salle. Les uns sautent, agitent des drapeaux, "
    "brandissent des affiches. Les autres somnolent déjà, la tête qui penche, comme s'ils "
    "avaient fait le voyage en avion plutôt qu'en portail.\n\n"
    "D'un côté, un mur plein : gradins, bannières, détails locaux, tout ce qui fait que "
    "Québec n'est pas le Yucatán, et que la Sibérie n'est pas un toit de Manhattan. De "
    "l'autre, la salle s'ouvre sur le vide. Derrière le filet d'énergie du portail, on "
    "voit l'atmosphère d'une planète cybernétique peu hospitalière : brume toxique, "
    "orages, éclairs, structures trop grandes pour avoir un nom honnête.\n\n"
    "La Cité, elle, défile à toute vitesse tout autour, dessinée comme un hologramme de "
    "fils de fer. Les salles flottent là-dedans, intactes, un peu miraculeuses, un peu "
    "dérangées. On n'a pas voulu les refaire. On a voulu les garder.";

static const char *kLigue =
    "La Ligue et le classement mondial\n\n"
    "Les trente personnages que vous allez choisir ne sont pas des figurants. Ce sont les "
    "trente meilleures raquettes du classement mondial, chacune avec son rang, son Elo, "
    "et ses points. Ils ont un nom, une région, un pays, une façon de marcher, un coup "
    "signature, et une couleur de raquette qu'on reconnaît de loin.\n\n"
    "Vous, vous entrez dans ce tableau à 1500 Elo, loin derrière le top 30, quelque part "
    "dans les rangs mondiaux au-delà de la 31e place. Ce n'est pas une insulte. C'est le "
    "point de départ. Chaque match contre un pro fait bouger les deux cotes : la vôtre "
    "avec un facteur K de 32, la leur avec un K de 16. Assez pour monter, assez pour les "
    "faire descendre. Assez, un jour, pour entrer dans le top 30 et pousser quelqu'un dehors.\n\n"
    "Le tableau se réécrit après chaque rencontre. On peut le consulter dans le menu "
    "Classement mondial, le trier par rang, par Elo, par points ou par nom. Sur la table, "
    "les deux cotes s'affichent. À la fin, on voit ce que le match a changé. Rien n'est "
    "figé, pas même un numéro un.";

static const char *kReglesTete =
    "Règlements officiels\n\n"
    "Le match se joue selon des règles claires, affichées ici pour qu'on n'ait pas à les "
    "chercher au moment du service.\n\n";

static const char *kReglesQueue =
    "• Le service change de côté, et c'est l'arbitre Ozzy qui met la balle en jeu, à sa "
    "manière, au bord du filet.\n"
    "• Une série peut se jouer en une, trois ou cinq manches, selon le réglage choisi "
    "avant le match.\n"
    "• L'effet est permis : le frotté, le coupé, le lift. La raquette transmet le spin. "
    "Un coup brossé n'est pas le même qu'un coup plat.\n"
    "• L'aide de visée, si elle est allumée, dessine la trajectoire probable après votre "
    "coup. C'est une aide, pas une promesse.\n"
    "• Ozzy est l'arbitre. Il a le dernier mot sur le point. Le reste, c'est vous, la "
    "table, et la balle.\n\n"
    "On peut tout régler dans les menus. Une fois la transition commencée, c'est "
    "le match qui parle.";

/* Page Règlements : le nombre de points et l'écart de 2 suivent les réglages. */
static const char *pg_brief_regles(const PgGame *g) {
    static char buf[2048];
    int pts = pg_rules_target(g);
    int n;
    if (pts < 1) pts = pg_opt_default(PG_OPT_POINTS);
    n = snprintf(buf, sizeof(buf),
                 "%s• On joue au premier qui atteint %d points.\n",
                 kReglesTete, pts);
    if (n < 0 || n >= (int)sizeof(buf)) {
        buf[sizeof(buf) - 1] = 0;
        return buf;
    }
    if (pg_opt_get(g, PG_OPT_WINBY2)) {
        int m = snprintf(buf + n, sizeof(buf) - (size_t)n,
                         "• Il faut gagner par 2 points. À %d-%d, on continue jusqu'à un écart de deux.\n",
                         pts - 1, pts - 1);
        if (m < 0 || n + m >= (int)sizeof(buf)) {
            buf[sizeof(buf) - 1] = 0;
            return buf;
        }
        n += m;
    }
    snprintf(buf + n, sizeof(buf) - (size_t)n, "%s", kReglesQueue);
    return buf;
}

static const char *pg_brief_static(int page) {
    switch (page) {
    case 0: return kMonde;
    case 1: return kSalles;
    case 2: return kLigue;
    default: return "";
    }
}
static const char *kTitle[5] = {
    "En l'an 2682", "Les salles de ligue", "La Ligue et le classement mondial",
    "Règlements officiels", "Le match du jour"
};

const char *pg_briefing_title(int page) {
    if (page < 0 || page >= PG_BRIEF_PAGES) return "";
    return kTitle[page];
}

const char *pg_briefing_page(const PgGame *g, int page) {
    if (page < 0 || page > 3) return "";
    if (page == 3) return pg_brief_regles(g);
    return pg_brief_static(page);
}

int pg_briefing_pages(void) { return PG_BRIEF_PAGES; }

const char *pg_briefing_match_text(PgGame *g) {
    static char buf[2048];
    int a, cl, cr, left_human;
    const PgCharInfo *L, *R;
    if (!g) return "";
    a = pg_arena_current(g);
    cl = g->char_id[0];
    cr = g->char_id[1];
    if (cl < 0 || cl >= PG_CHAR_COUNT) cl = 0;
    if (cr < 0 || cr >= PG_CHAR_COUNT) cr = 0;
    L = pg_char_get(cl);
    R = pg_char_get(cr);
    left_human = (g->players == 1) ? (pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT) : 1;
    buf[0] = 0;
    snprintf(buf, sizeof(buf),
        "Le match du jour\n\n"
        "À gauche : %s%s, %s, %s. Drapeau : %s. Rang mondial #%d, Elo %d, %d points.\n\n"
        "À droite : %s%s, %s, %s. Drapeau : %s. Rang mondial #%d, Elo %d, %d points.\n\n"
        "Arène : %s (%s, %s). %s\n\n"
        "La table officielle mesure 2,74 m sur 1,525 m, à 76 cm du sol, filet de 15,25 cm. "
        "Ozzy est déjà au bord du filet. Quand vous serez prêt, on plonge dans la Cité, "
        "puis dans le portail, jusqu'à la table.",
        left_human && g->players == 1 ? "" : "",
        L ? L->name : "?",
        L && L->region[0] ? L->region : (L ? L->origin : ""),
        L && L->country[0] ? L->country : "",
        L ? L->flag : "",
        pg_rank_of_char(g, cl), pg_rank_char_elo(g, cl), pg_rank_char_points(g, cl),
        (!left_human && g->players == 1) ? "" : "",
        R ? R->name : "?",
        R && R->region[0] ? R->region : (R ? R->origin : ""),
        R && R->country[0] ? R->country : "",
        R ? R->flag : "",
        pg_rank_of_char(g, cr), pg_rank_char_elo(g, cr), pg_rank_char_points(g, cr),
        pg_arena_name(a), pg_arena_region(a), pg_arena_country(a),
        pg_arena_lore(a));
    /* Pour le joueur humain en solo, préciser « Vous affrontez ». */
    if (g->players == 1) {
        int hum = pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT ? cl : cr;
        int ai = hum == cl ? cr : cl;
        const PgCharInfo *H = pg_char_get(hum), *A = pg_char_get(ai);
        snprintf(buf, sizeof(buf),
            "Le match du jour\n\n"
            "Vous affrontez %s, de %s (%s), drapeau %s. "
            "Classement : rang mondial #%d, Elo %d, %d points. "
            "Coup signature : %s.\n\n"
            "De votre côté, vous jouez sous les traits de %s, %s, %s (drapeau %s). "
            "Votre rang mondial : #%d. Votre Elo : %d (%d points).\n\n"
            "Arène du jour : %s — %s, %s.\n"
            "%s\n\n"
            "La table officielle mesure 2,74 m sur 1,525 m, à 76 cm du sol, avec un filet "
            "de 15,25 cm. Ozzy attend au bord. Quand vous serez prêt, on quitte la carte, "
            "on plonge dans la Cité holographique, on traverse le portail, et on se pose "
            "sur la table. X, Entrée ou un clic pour sauter le texte et la plongée.",
            A ? A->name : "?",
            A && A->region[0] ? A->region : (A ? A->origin : ""),
            A && A->country[0] ? A->country : "",
            A ? A->flag : "—",
            pg_rank_of_char(g, ai), pg_rank_char_elo(g, ai), pg_rank_char_points(g, ai),
            A ? A->move : "",
            H ? H->name : "?",
            H && H->region[0] ? H->region : "",
            H && H->country[0] ? H->country : "",
            H ? H->flag : "—",
            pg_rank_of_player(g), pg_rank_player_elo(g), pg_rank_player_points(g),
            pg_arena_name(a), pg_arena_region(a), pg_arena_country(a),
            pg_arena_lore(a));
    }
    return buf;
}

int pg_briefing_page_index(const PgGame *g) { return g ? g->brief_page : 0; }

void pg_briefing_begin(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_BRIEFING;
    g->brief_page = 0;
    g->brief_ms = 0;
    g->transit_ms = 0;
}

void pg_transit_begin(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_TRANSIT;
    g->transit_ms = 0;
}

void pg_briefing_finish(PgGame *g) {
    if (!g) return;
    pg_match_start(g, 1);
}

int pg_briefing_handle(PgGame *g, uint32_t edges) {
    if (!g || edges == 0) return 0;
    if (g->phase == PG_PHASE_ARENA) {
        int arena0 = g->arena_cursor;
        if (edges & (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT)) {
            pg_arena_step(g, -1);
            if (g->arena_cursor != arena0) pg_audio_ui(g, PG_AUD_BRIEF);
            return 1;
        }
        if (edges & (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT)) {
            pg_arena_step(g, 1);
            if (g->arena_cursor != arena0) pg_audio_ui(g, PG_AUD_BRIEF);
            return 1;
        }
        if (edges & PG_KEY_BACK) {
            g->phase = PG_PHASE_SELECT;
            pg_audio_ui(g, PG_AUD_MENU_BACK);
            return 1;
        }
        if (edges & PG_KEY_OK) {
            pg_arena_set_choice(g, g->arena_cursor == 0 ? -1 : g->arena_cursor - 1);
            pg_briefing_begin(g);
            pg_audio_ui(g, PG_AUD_MENU_OK);
            return 1;
        }
        return 0;
    }
    if (g->phase == PG_PHASE_BRIEFING) {
        if (edges & (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT | PG_KEY_BACK)) {
            if (g->brief_page > 0) {
                g->brief_page--;
                /* Retour : annulation. Flèche : feuilletage de page. */
                pg_audio_ui(g, (edges & PG_KEY_BACK) ? PG_AUD_MENU_BACK : PG_AUD_BRIEF);
            } else {
                g->phase = PG_PHASE_ARENA;
                pg_audio_ui(g, PG_AUD_MENU_BACK);
            }
            return 1;
        }
        if (edges & (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT | PG_KEY_OK)) {
            if (g->brief_page < PG_BRIEF_PAGES - 1) {
                g->brief_page++;
                pg_audio_ui(g, PG_AUD_BRIEF);
            } else {
                pg_transit_begin(g);
                pg_audio_ui(g, PG_AUD_MENU_OK);
            }
            return 1;
        }
        return 1;
    }
    if (g->phase == PG_PHASE_TRANSIT) {
        if (edges & (PG_KEY_OK | PG_KEY_BACK | PG_KEY_ANY)) {
            pg_briefing_finish(g);
            pg_audio_ui(g, PG_AUD_MENU_OK);
            return 1;
        }
        return 0;
    }
    return 0;
}

void pg_briefing_tick(PgGame *g, int dt_ms) {
    if (!g) return;
    if (dt_ms < 0) dt_ms = 0;
    if (g->phase == PG_PHASE_BRIEFING) {
        int page0 = g->brief_page;
        g->brief_ms += dt_ms;
        /* Défilement automatique lent : une page toutes les ~8 s, sans forcer la fin. */
        if (g->brief_ms >= 8000 && g->brief_page < PG_BRIEF_PAGES - 1) {
            g->brief_page++;
            g->brief_ms = 0;
            if (g->brief_page != page0) pg_audio_ui(g, PG_AUD_BRIEF);
        }
    } else if (g->phase == PG_PHASE_TRANSIT) {
        g->transit_ms += dt_ms;
        if (g->transit_ms >= PG_TRANSIT_MS) pg_briefing_finish(g);
    }
}

int pg_transit_ms(const PgGame *g) { return g ? g->transit_ms : 0; }
int pg_arena_cursor(const PgGame *g) { return g ? g->arena_cursor : 0; }

void pg_arena_step(PgGame *g, int dir) {
    int n;
    if (!g || dir == 0) return;
    n = PG_ARENA_COUNT + 1; /* 0 = automatique, 1..27 = salles */
    g->arena_cursor += dir;
    if (g->arena_cursor < 0) g->arena_cursor = n - 1;
    if (g->arena_cursor >= n) g->arena_cursor = 0;
}

void pg_arena_goto(PgGame *g, int cursor) {
    if (!g) return;
    if (cursor < 0) cursor = 0;
    if (cursor > PG_ARENA_COUNT) cursor = PG_ARENA_COUNT;
    g->arena_cursor = cursor;
}

void pg_arena_begin_pick(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_ARENA;
    g->arena_cursor = (g->arena_sel < 0) ? 0 : (g->arena_sel + 1);
}
