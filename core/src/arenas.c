/* Salles de ligue : 27 régions (8 États US, 5 États mexicains, 5 régions russes,
 * 9 provinces canadiennes dont le Québec). Le spec v2 n'est pas encore là :
 * les identifiants et l'atmosphère sont ceux demandés ; le rattachement
 * exact perso→région sera relu depuis v2/characters.json dès qu'il existera. */
#include "internal.h"

#include <stdio.h>
#include <string.h>

typedef struct PgArenaDef {
    int id;
    const char *name, *region, *country, *flag;
    const char *style, *condition, *lore;
    unsigned seed;
    int kit; /* palette / matériaux procéduraux */
} PgArenaDef;

enum {
    PG_KIT_ROOFTOP = 0, PG_KIT_ADOBE, PG_KIT_COAST, PG_KIT_HONKY, PG_KIT_DECO,
    PG_KIT_BRICK, PG_KIT_IVY, PG_KIT_MOUNTAIN,
    PG_KIT_LIMESTONE, PG_KIT_HACIENDA, PG_KIT_BRUTAL, PG_KIT_INDUSTRIAL, PG_KIT_COLONIAL,
    PG_KIT_SOVIET, PG_KIT_PALACE, PG_KIT_IMPERIAL, PG_KIT_ARENA, PG_KIT_FACTORY,
    PG_KIT_HOCKEY, PG_KIT_TIMBER, PG_KIT_REC, PG_KIT_PRAIRIE, PG_KIT_HALL,
    PG_KIT_MARITIME, PG_KIT_BILINGUAL, PG_KIT_GRAIN, PG_KIT_COASTAL
};

static const PgArenaDef kArenas[PG_ARENA_COUNT] = {
    /* États-Unis (8) */
    { 1, "New York", "New York", "États-Unis", "US",
      "club sur un toit de Manhattan", "lumières clignotantes, béton usé",
      "Téléportée depuis un toit de Chinatown, la salle vibre encore du métro invisible.",
      0x4E594301u, PG_KIT_ROOFTOP },
    { 2, "Arizona", "Arizona", "États-Unis", "US",
      "adobe et terre battue", "poussière, enduit craquelé",
      "Un gymnase d'adobe arraché au désert, encore chaud du soleil d'avant le portail.",
      0x415A0002u, PG_KIT_ADOBE },
    { 3, "Californie", "Californie", "États-Unis", "US",
      "loft côtier, verre et stuc", "usure salée, néons fatigués",
      "Un loft de Venice Beach glissé dans la brume toxique, odeur d'embruns et d'ozone.",
      0x43410003u, PG_KIT_COAST },
    { 4, "Texas", "Texas", "États-Unis", "US",
      "salle honky-tonk", "bois verni usé, enseignes rouillées",
      "La piste de danse d'un honky-tonk texan, portail ouvert sur un ciel d'orage rouge.",
      0x54580004u, PG_KIT_HONKY },
    { 5, "Floride", "Floride", "États-Unis", "US",
      "hall art déco humide", "coins inondés, moisissure élégante",
      "Un club art déco de Miami, l'eau encore aux chevilles, téléporté avec ses palmiers.",
      0x464C0005u, PG_KIT_DECO },
    { 6, "Illinois", "Illinois", "États-Unis", "US",
      "entrepôt de briques de Chicago", "briques écaillées, rails au sol",
      "Un entrepôt du South Side, encore taché de sel de voirie, ancré au-dessus du vide.",
      0x494C0006u, PG_KIT_BRICK },
    { 7, "Massachusetts", "Massachusetts", "États-Unis", "US",
      "gymnase de lierre et de bois", "parquet noble, un peu vrillé",
      "Le gymnase d'un collège de la Ivy League, quantum-saisi entre deux matchs de maison.",
      0x4D410007u, PG_KIT_IVY },
    { 8, "Colorado", "Colorado", "États-Unis", "US",
      "centre de loisirs de montagne", "bois brut, air raréfié",
      "Une salle de mountain town, l'air encore trop mince, face à une planète hostile.",
      0x434F0008u, PG_KIT_MOUNTAIN },
    /* Mexique (5) */
    { 9, "Yucatán", "Yucatán", "Mexique", "MX",
      "calcaire maya et stuc clair", "pierre érodée, humidité tropicale",
      "Un fronton de calcaire yucatèque, les glyphes encore lisibles sous le voile du portail.",
      0x59550009u, PG_KIT_LIMESTONE },
    {10, "Jalisco", "Jalisco", "Mexique", "MX",
      "hacienda et terre cuite", "tuiles usées, soleil conservé",
      "La cour d'une hacienda de Jalisco, téléportée avec son ombre de palmiers.",
      0x4A41000Au, PG_KIT_HACIENDA },
    {11, "Mexico", "Ville de Mexico", "Mexique", "MX",
      "complexe brutaliste", "béton coffré, graffitis, néons",
      "Un complexe sportif de la CDMX, brutaliste et sonore, arraché à l'altitude.",
      0x4D58000Bu, PG_KIT_BRUTAL },
    {12, "Nuevo León", "Nuevo León", "Mexique", "MX",
      "halle industrielle de Monterrey", "métal rouillé, baies vitrées",
      "Une halle d'acier de Monterrey, encore chaude des fours, ouverte sur le vide pourpre.",
      0x4E4C000Cu, PG_KIT_INDUSTRIAL },
    {13, "Oaxaca", "Oaxaca", "Mexique", "MX",
      "salle coloniale colorée", "stuc écaillé, pigments vifs",
      "Une salle coloniale d'Oaxaca, murs rose et or, figée au moment de la fête.",
      0x4F41000Du, PG_KIT_COLONIAL },
    /* Russie (5) */
    {14, "Sibérie", "Sibérie", "Russie", "RU",
      "palais des sports soviétique", "carrelage fatigué, radiateurs",
      "Un palais des sports sibérien, le givre encore aux vitres, jeté dans la brume toxique.",
      0x5342000Eu, PG_KIT_SOVIET },
    {15, "Moscou", "Moscou", "Russie", "RU",
      "palais olympique", "marbre usé, or terni",
      "Un palais olympique moscovite, les gradins rouges intacts, l'extérieur déjà ailleurs.",
      0x4D53000Fu, PG_KIT_PALACE },
    {16, "Saint-Pétersbourg", "Saint-Pétersbourg", "Russie", "RU",
      "club impérial", "stuc craquelé, parquet long",
      "Un club impérial de la Néva, les lustres encore allumés quand le portail s'est ouvert.",
      0x53500010u, PG_KIT_IMPERIAL },
    {17, "Tatarstan", "Tatarstan", "Russie", "RU",
      "salle d'aréna de Kazan", "sièges colorés, béton peint",
      "Une aréna de Kazan, téléportée entre deux périodes, le public encore dans les gradins.",
      0x54410011u, PG_KIT_ARENA },
    {18, "Oural", "Oural", "Russie", "RU",
      "club d'usine", "tôles, graisse, lampes jaunes",
      "Le club d'une usine de l'Oural, l'odeur d'huile coupée par l'ozone du cyber-ciel.",
      0x55520012u, PG_KIT_FACTORY },
    /* Canada (9, dont le Québec) */
    {19, "Québec", "Québec", "Canada", "CA",
      "gymnase de bois, esprit aréna", "érable usé, bancs rouges, émail",
      "Un gymnase de bois québécois, odeur de ripelle et de glace fondue, avalé par le portail.",
      0x51430013u, PG_KIT_HOCKEY },
    {20, "Colombie-Britannique", "Colombie-Britannique", "Canada", "CA",
      "pavillon de bois de l'Ouest", "cèdre, mousse, ferrures sombres",
      "Un pavillon de cèdre de Colombie-Britannique, la pluie encore sur les vitres.",
      0x42430014u, PG_KIT_TIMBER },
    {21, "Ontario", "Ontario", "Canada", "CA",
      "centre communautaire", "linoléum, casiers, fluorescents",
      "Un centre communautaire ontarien, le babillard encore accroché, dérivé dans la brume.",
      0x4F4E0015u, PG_KIT_REC },
    {22, "Alberta", "Alberta", "Canada", "CA",
      "gymnase de prairie, vestige de glace", "béton peint, traces de glace",
      "Une aréna-gymnase d'Alberta, le froid de la prairie encore dans les murs.",
      0x41420016u, PG_KIT_PRAIRIE },
    {23, "Manitoba", "Manitoba", "Canada", "CA",
      "halle des prairies", "plancher usé, tuyaux apparents",
      "Une halle de village manitobain, téléportée avec sa mosaïque de chaises pliantes.",
      0x4D420017u, PG_KIT_HALL },
    {24, "Nouvelle-Écosse", "Nouvelle-Écosse", "Canada", "CA",
      "salle maritime de bois", "bois salé, filets, rustines",
      "Une salle de bois de Nouvelle-Écosse, l'odeur d'Atlantique prise au piège du portail.",
      0x4E530018u, PG_KIT_MARITIME },
    {25, "Nouveau-Brunswick", "Nouveau-Brunswick", "Canada", "CA",
      "centre bilingue", "peinture fatiguée, drapeaux jumelés",
      "Un centre sportif bilingue, les deux langues encore sur le tableau, jeté dans le vide.",
      0x4E420019u, PG_KIT_BILINGUAL },
    {26, "Saskatchewan", "Saskatchewan", "Canada", "CA",
      "gymnase de ville céréalière", "parquet clair, poussière dorée",
      "Un gymnase de petite ville de la Saskatchewan, un silo encore visible par la baie ouverte.",
      0x534B001Au, PG_KIT_GRAIN },
    {27, "Terre-Neuve", "Terre-Neuve-et-Labrador", "Canada", "CA",
      "salle côtière", "planches usées, embruns figés",
      "Une salle de bois de Terre-Neuve, le brouillard de l'Atlantique collé aux fenêtres.",
      0x4E4C001Bu, PG_KIT_COASTAL },
};

/* Rattachement provisoire (avant le spec v2) : origine actuelle → arènes candidates. */
static const int kOriginWestUS[] = { 1, 2, 7, 3 };          /* AZ, CA, CO, TX (index 0-based) */
static const int kOriginEastUS[] = { 0, 6, 5, 4 };
static const int kOriginMX[]     = { 8, 9, 10, 11, 12 };
static const int kOriginRU[]     = { 13, 14, 15, 16, 17 };
static const int kOriginCA[]     = { 20, 21, 22, 23, 24, 25, 26 };
static const int kOriginQC[]     = { 18 };
static const int kOriginWestCA[] = { 19, 21 };

static int pg_arena_pick(const int *ids, int n, int salt) {
    if (!ids || n <= 0) return 0;
    if (salt < 0) salt = 0;
    return ids[salt % n];
}

int pg_arena_count(void) { return PG_ARENA_COUNT; }

const char *pg_arena_name(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].name;
}
const char *pg_arena_region(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].region;
}
const char *pg_arena_country(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].country;
}
const char *pg_arena_flag(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].flag;
}
const char *pg_arena_style(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].style;
}
const char *pg_arena_condition(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].condition;
}
const char *pg_arena_lore(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return "";
    return kArenas[i].lore;
}
unsigned pg_arena_seed(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return 1;
    return kArenas[i].seed;
}
int pg_arena_kit(int i) {
    if (i < 0 || i >= PG_ARENA_COUNT) return 0;
    return kArenas[i].kit;
}

float pg_arena_wear(int arena) {
    const char *cc;
    if (arena < 0 || arena >= PG_ARENA_COUNT) return 0.35f;
    cc = kArenas[arena].country;
    /* Mexique : entretien plus léger, arène un peu plus abîmée.
     * Russie : usure moyenne. États-Unis et Canada : mieux entretenus. */
    if (cc && cc[0] == 'M') return 0.74f;
    if (cc && cc[0] == 'R') return 0.46f;
    return 0.16f;
}

int pg_arena_for_char(int index) {
    const PgCharInfo *c = pg_char_get(index);
    const char *o;
    if (!c) return 0;
    /* Si le spec v2 fournit déjà une région reconnue, on l'honore. */
    if (c->region && c->region[0]) {
        int i;
        for (i = 0; i < PG_ARENA_COUNT; i++) {
            if (strcmp(c->region, kArenas[i].region) == 0 || strcmp(c->region, kArenas[i].name) == 0)
                return i;
        }
    }
    o = c->origin ? c->origin : "";
    if (strcmp(o, "Western US") == 0) return pg_arena_pick(kOriginWestUS, 4, c->id);
    if (strcmp(o, "Eastern US") == 0) return pg_arena_pick(kOriginEastUS, 4, c->id);
    if (strcmp(o, "Mexican") == 0) return pg_arena_pick(kOriginMX, 5, c->id);
    if (strcmp(o, "Russian") == 0) return pg_arena_pick(kOriginRU, 5, c->id);
    if (strcmp(o, "Canadian") == 0) return pg_arena_pick(kOriginCA, 7, c->id);
    if (strcmp(o, "Québécois") == 0) return pg_arena_pick(kOriginQC, 1, c->id);
    if (strcmp(o, "Western Canadian") == 0) return pg_arena_pick(kOriginWestCA, 2, c->id);
    return c->id % PG_ARENA_COUNT;
}

int pg_arena_choice(const PgGame *g) { return g ? g->arena_sel : -1; }

void pg_arena_set_choice(PgGame *g, int sel) {
    if (!g) return;
    if (sel < -1) sel = -1;
    if (sel >= PG_ARENA_COUNT) sel = PG_ARENA_COUNT - 1;
    g->arena_sel = sel;
    g->prefs_dirty = 1;
}

/* Agitation, sport national, effet de balle. Même ordre que kArenas (27 salles). */
static const int kMood[PG_ARENA_COUNT] = {
    PG_MOOD_LOUD, PG_MOOD_WARM, PG_MOOD_LOUD, PG_MOOD_FRENZIED, PG_MOOD_LOUD, PG_MOOD_LOUD, PG_MOOD_WARM, PG_MOOD_WARM,
    PG_MOOD_LOUD, PG_MOOD_FRENZIED, PG_MOOD_FRENZIED, PG_MOOD_LOUD, PG_MOOD_WARM,
    PG_MOOD_CALM, PG_MOOD_LOUD, PG_MOOD_WARM, PG_MOOD_WARM, PG_MOOD_LOUD,
    PG_MOOD_FRENZIED, PG_MOOD_WARM, PG_MOOD_LOUD, PG_MOOD_LOUD, PG_MOOD_WARM, PG_MOOD_WARM, PG_MOOD_WARM, PG_MOOD_CALM, PG_MOOD_LOUD
};
static const int kCulture[PG_ARENA_COUNT] = {
    PG_CULTURE_BASKET, PG_CULTURE_RODEO, PG_CULTURE_BASKET, PG_CULTURE_FOOTBALL, PG_CULTURE_FOOTBALL, PG_CULTURE_BASEBALL, PG_CULTURE_HOCKEY, PG_CULTURE_SKI,
    PG_CULTURE_SOCCER, PG_CULTURE_BOXING, PG_CULTURE_SOCCER, PG_CULTURE_SOCCER, PG_CULTURE_SOCCER,
    PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_SOCCER, PG_CULTURE_HOCKEY,
    PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_RODEO, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY, PG_CULTURE_HOCKEY
};
static const int kBallFx[PG_ARENA_COUNT] = {
    PG_BALLFX_NEON, PG_BALLFX_DUST, PG_BALLFX_OCEAN, PG_BALLFX_FIRE, PG_BALLFX_PALM, PG_BALLFX_NEON, PG_BALLFX_ICE, PG_BALLFX_SNOW,
    PG_BALLFX_PALM, PG_BALLFX_FIRE, PG_BALLFX_GOLD, PG_BALLFX_FIRE, PG_BALLFX_GOLD,
    PG_BALLFX_ICE, PG_BALLFX_SNOW, PG_BALLFX_ICE, PG_BALLFX_GOLD, PG_BALLFX_FIRE,
    PG_BALLFX_FIRE, PG_BALLFX_OCEAN, PG_BALLFX_ICE, PG_BALLFX_GOLD, PG_BALLFX_SNOW, PG_BALLFX_OCEAN, PG_BALLFX_OCEAN, PG_BALLFX_GOLD, PG_BALLFX_OCEAN
};

static int pg_prof_at(const int *t, int arena, int fallback) {
    if (!t || arena < 0 || arena >= PG_ARENA_COUNT) return fallback;
    return t[arena];
}

int pg_arena_mood(int arena) { return pg_prof_at(kMood, arena, PG_MOOD_WARM); }
int pg_arena_culture(int arena) { return pg_prof_at(kCulture, arena, PG_CULTURE_HOCKEY); }
int pg_arena_ball_fx(int arena) { return pg_prof_at(kBallFx, arena, PG_BALLFX_NEON); }

const char *pg_mood_name(int id) {
    static const char *n[PG_MOOD_COUNT] = { "Calme", "Chaleureux", "Fort", "Survolté" };
    if (id < 0 || id >= PG_MOOD_COUNT) return "";
    return n[id];
}

const char *pg_culture_name(int id) {
    static const char *n[PG_CULTURE_COUNT] = {
        "Hockey", "Baseball", "Football", "Basket", "Soccer", "Boxe", "Tennis", "Ski", "Rodéo"
    };
    if (id < 0 || id >= PG_CULTURE_COUNT) return "";
    return n[id];
}

const char *pg_ball_fx_name(int id) {
    static const char *n[PG_BALLFX_COUNT] = {
        "Néon", "Poussière", "Glace", "Feu", "Océan", "Or", "Neige", "Palmier"
    };
    if (id < 0 || id >= PG_BALLFX_COUNT) return "";
    return n[id];
}

void pg_ball_country_tint(int arena, float rgb[3]) {
    const char *cc;
    if (!rgb) return;
    rgb[0] = 0.86f; rgb[1] = 0.10f; rgb[2] = 0.13f;
    cc = pg_arena_country_code(arena);
    if (!cc || !cc[0]) return;
    /* Codes ISO2 des 27 salles, plus les alias ISO3 de la PR #9. */
    if ((cc[0] == 'U' && cc[1] == 'S') || (cc[0] == 'U' && cc[1] == 'S' && cc[2] == 'A')) {
        rgb[0] = 0.05f; rgb[1] = 0.22f; rgb[2] = 0.88f; /* bleu nuit */
    } else if ((cc[0] == 'M' && cc[1] == 'X') || (cc[0] == 'M' && cc[1] == 'E' && cc[2] == 'X')) {
        rgb[0] = 0.02f; rgb[1] = 0.68f; rgb[2] = 0.16f; /* vert */
    } else if ((cc[0] == 'R' && cc[1] == 'U') || (cc[0] == 'R' && cc[1] == 'U' && cc[2] == 'S')) {
        rgb[0] = 0.62f; rgb[1] = 0.78f; rgb[2] = 0.98f; /* bleu glacier, distinct du Canada */
    } else if ((cc[0] == 'C' && cc[1] == 'A') || (cc[0] == 'C' && cc[1] == 'A' && cc[2] == 'N')) {
        rgb[0] = 0.94f; rgb[1] = 0.06f; rgb[2] = 0.10f; /* rouge érable */
    }
}

void pg_ball_fx_tint(int arena, float rgb[3]) {
    int fx;
    if (!rgb) return;
    fx = pg_arena_ball_fx(arena);
    switch (fx) {
    case PG_BALLFX_DUST:  rgb[0] = 0.86f; rgb[1] = 0.62f; rgb[2] = 0.32f; break;
    case PG_BALLFX_ICE:   rgb[0] = 0.62f; rgb[1] = 0.88f; rgb[2] = 1.00f; break;
    case PG_BALLFX_FIRE:  rgb[0] = 1.00f; rgb[1] = 0.38f; rgb[2] = 0.12f; break;
    case PG_BALLFX_OCEAN: rgb[0] = 0.15f; rgb[1] = 0.55f; rgb[2] = 0.95f; break;
    case PG_BALLFX_GOLD:  rgb[0] = 1.00f; rgb[1] = 0.82f; rgb[2] = 0.28f; break;
    case PG_BALLFX_SNOW:  rgb[0] = 0.92f; rgb[1] = 0.95f; rgb[2] = 1.00f; break;
    case PG_BALLFX_PALM:  rgb[0] = 0.25f; rgb[1] = 0.85f; rgb[2] = 0.42f; break;
    default:              rgb[0] = 0.65f; rgb[1] = 0.35f; rgb[2] = 1.00f; break;
    }
}

int pg_arena_current(const PgGame *g) {
    int opp, side;
    if (!g) return 0;
    if (g->arena_sel >= 0 && g->arena_sel < PG_ARENA_COUNT) return g->arena_sel;
    /* Auto : région de l'adversaire (côté non humain en solo, J2 sinon). */
    side = (g->players == 1) ? (pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT ? 1 : 0)
                             : 1;
    opp = g->char_id[side];
    if (opp < 0 || opp >= PG_CHAR_COUNT) opp = 0;
    return pg_arena_for_char(opp);
}
