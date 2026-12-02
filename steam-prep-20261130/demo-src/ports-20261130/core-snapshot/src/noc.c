/* Comités nationaux olympiques (CNO) ayant aligné au moins un pongiste aux Jeux olympiques, 1988 à 2024.
 * Source : Wikipédia (en), « Table tennis at the Summer Olympics », tableau « Number of athletes by nation »
 * (d'après Olympedia), consulté le 30 nov. 2026. Exclus : Athlètes olympiques indépendants (1992),
 * Équipe unifiée (1992) et ROC (2020), sans drapeau national propre. Ajout hors CIO : Québec (QUE). Couleurs : drapeau ou maillot olympique, sRGB. */
#include "pong3d.h"

typedef struct { const char *code; const char *name; int n; unsigned rgb[3]; } PgNoc;
static const PgNoc NOCS[] = {
    {"ALG", "Algérie", 3, {0x006233, 0xFFFFFF, 0xD21034}},
    {"ARG", "Argentine", 3, {0x74ACDF, 0xFFFFFF, 0xF6B40E}},
    {"AUS", "Australie", 2, {0x00843D, 0xFFCD00, 0}},
    {"AUT", "Autriche", 2, {0xED2939, 0xFFFFFF, 0}},
    {"BLR", "Biélorussie", 3, {0xC8313E, 0x4AA657, 0xFFFFFF}},
    {"BEL", "Belgique", 3, {0x000000, 0xFDDA24, 0xEF3340}},
    {"BIH", "Bosnie-Herzégovine", 3, {0x002395, 0xFECB00, 0xFFFFFF}},
    {"BRA", "Brésil", 3, {0x009C3B, 0xFFDF00, 0x002776}},
    {"BUL", "Bulgarie", 3, {0xFFFFFF, 0x00966E, 0xD62612}},
    {"CMR", "Cameroun", 3, {0x007A5E, 0xCE1126, 0xFCD116}},
    {"CAN", "Canada", 2, {0xD80621, 0xFFFFFF, 0}},
    {"QUE", "Québec", 2, {0x003DA5, 0xFFFFFF, 0}}, /* ajout demandé par Julien : pas un CNO, même poids que les autres */
    {"CHI", "Chili", 3, {0x0039A6, 0xFFFFFF, 0xD52B1E}},
    {"CHN", "Chine", 2, {0xDE2910, 0xFFDE00, 0}},
    {"TPE", "Taipei chinois", 3, {0xFFFFFF, 0x0033A0, 0xD80621}},
    {"COL", "Colombie", 3, {0xFCD116, 0x003893, 0xCE1126}},
    {"CGO", "République du Congo", 3, {0x009543, 0xFBDE4A, 0xDC241F}},
    {"COD", "République démocratique du Congo", 3, {0x007FFF, 0xF7D618, 0xCE1021}},
    {"CRO", "Croatie", 3, {0xFF0000, 0xFFFFFF, 0x171796}},
    {"CUB", "Cuba", 3, {0x002A8F, 0xFFFFFF, 0xCF142B}},
    {"CZE", "Tchéquie", 3, {0x11457E, 0xFFFFFF, 0xD7141A}},
    {"TCH", "Tchécoslovaquie", 3, {0x11457E, 0xFFFFFF, 0xD7141A}},
    {"DEN", "Danemark", 2, {0xC8102E, 0xFFFFFF, 0}},
    {"DJI", "Djibouti", 3, {0x6AB2E7, 0x12AD2B, 0xFFFFFF}},
    {"DOM", "République dominicaine", 3, {0x002D62, 0xFFFFFF, 0xCE1126}},
    {"ECU", "Équateur", 3, {0xFFD100, 0x0072CE, 0xEF3340}},
    {"EGY", "Égypte", 3, {0xCE1126, 0xFFFFFF, 0x000000}},
    {"EST", "Estonie", 3, {0x0072CE, 0x000000, 0xFFFFFF}},
    {"FIJ", "Fidji", 3, {0x68BFE5, 0xFFFFFF, 0xCF142B}},
    {"FIN", "Finlande", 2, {0xFFFFFF, 0x002F6C, 0}},
    {"FRA", "France", 3, {0x002654, 0xFFFFFF, 0xED2939}},
    {"GER", "Allemagne", 3, {0x000000, 0xDD0000, 0xFFCE00}},
    {"GHA", "Ghana", 3, {0xCE1126, 0xFCD116, 0x006B3F}},
    {"GBR", "Grande-Bretagne", 3, {0x012169, 0xFFFFFF, 0xC8102E}},
    {"GRE", "Grèce", 2, {0x0D5EAF, 0xFFFFFF, 0}},
    {"GUY", "Guyana", 3, {0x009E49, 0xFCD116, 0xCE1126}},
    {"HON", "Honduras", 2, {0x0073CF, 0xFFFFFF, 0}},
    {"HKG", "Hong Kong", 2, {0xDE2910, 0xFFFFFF, 0}},
    {"HUN", "Hongrie", 3, {0xCD2A3E, 0xFFFFFF, 0x436F4D}},
    {"IND", "Inde", 3, {0xFF9933, 0xFFFFFF, 0x138808}},
    {"INA", "Indonésie", 2, {0xFF0000, 0xFFFFFF, 0}},
    {"IRI", "Iran", 3, {0x239F40, 0xFFFFFF, 0xDA0000}},
    {"IRQ", "Irak", 3, {0xCE1126, 0xFFFFFF, 0x000000}},
    {"ISR", "Israël", 2, {0xFFFFFF, 0x0038B8, 0}},
    {"ITA", "Italie", 3, {0x0064AA, 0xFFFFFF, 0x009246}},
    {"JAM", "Jamaïque", 3, {0x009B3A, 0xFED100, 0x000000}},
    {"JPN", "Japon", 2, {0xFFFFFF, 0xBC002D, 0}},
    {"JOR", "Jordanie", 3, {0x000000, 0xFFFFFF, 0x007A3D}},
    {"KAZ", "Kazakhstan", 2, {0x00AFCA, 0xFEC50C, 0}},
    {"KUW", "Koweït", 3, {0x007A3D, 0xFFFFFF, 0xCE1126}},
    {"LAT", "Lettonie", 2, {0x9E3039, 0xFFFFFF, 0}},
    {"LBN", "Liban", 3, {0xED1C24, 0xFFFFFF, 0x00A651}},
    {"LBA", "Libye", 3, {0xE70013, 0x000000, 0x239E46}},
    {"LTU", "Lituanie", 3, {0xFDB913, 0x006A44, 0xC1272D}},
    {"LUX", "Luxembourg", 3, {0xEF3340, 0xFFFFFF, 0x00A3E0}},
    {"MAD", "Madagascar", 3, {0xFFFFFF, 0xFC3D32, 0x007E3A}},
    {"MAS", "Malaisie", 3, {0x010066, 0xCC0001, 0xFFCC00}},
    {"MDV", "Maldives", 3, {0xD21034, 0x007E3A, 0xFFFFFF}},
    {"MRI", "Maurice", 3, {0xEA2839, 0x1A206D, 0xFFD500}},
    {"MEX", "Mexique", 3, {0x006847, 0xFFFFFF, 0xCE1126}},
    {"MDA", "Moldavie", 3, {0x0046AE, 0xFFD200, 0xCC092F}},
    {"MON", "Monaco", 2, {0xCE1126, 0xFFFFFF, 0}},
    {"MGL", "Mongolie", 3, {0xC4272F, 0x015197, 0xF9CF02}},
    {"MAR", "Maroc", 2, {0xC1272D, 0x006233, 0}},
    {"NEP", "Népal", 3, {0xDC143C, 0x003893, 0xFFFFFF}},
    {"NED", "Pays-Bas", 3, {0xFF6600, 0xFFFFFF, 0x21468B}},
    {"NZL", "Nouvelle-Zélande", 2, {0x000000, 0xFFFFFF, 0}},
    {"NGR", "Nigeria", 2, {0x008751, 0xFFFFFF, 0}},
    {"PRK", "Corée du Nord", 3, {0x024FA2, 0xED1C27, 0xFFFFFF}},
    {"PAK", "Pakistan", 2, {0x01411C, 0xFFFFFF, 0}},
    {"PAR", "Paraguay", 3, {0xD52B1E, 0xFFFFFF, 0x0038A8}},
    {"PER", "Pérou", 2, {0xD91023, 0xFFFFFF, 0}},
    {"PHI", "Philippines", 3, {0x0038A8, 0xCE1126, 0xFCD116}},
    {"POL", "Pologne", 2, {0xFFFFFF, 0xDC143C, 0}},
    {"POR", "Portugal", 3, {0x006600, 0xFF0000, 0xFFCC00}},
    {"PUR", "Porto Rico", 3, {0xED0000, 0xFFFFFF, 0x0050F0}},
    {"QAT", "Qatar", 2, {0x8A1538, 0xFFFFFF, 0}},
    {"ROU", "Roumanie", 3, {0x002B7F, 0xFCD116, 0xCE1126}},
    {"RUS", "Russie", 3, {0xFFFFFF, 0x0039A6, 0xD52B1E}},
    {"KSA", "Arabie saoudite", 2, {0x006C35, 0xFFFFFF, 0}},
    {"SEN", "Sénégal", 3, {0x00853F, 0xFDEF42, 0xE31B23}},
    {"SRB", "Serbie", 3, {0xC6363C, 0x0C4076, 0xFFFFFF}},
    {"SCG", "Serbie-et-Monténégro", 3, {0x0C4076, 0xFFFFFF, 0xC6363C}},
    {"SGP", "Singapour", 2, {0xEF3340, 0xFFFFFF, 0}},
    {"SVK", "Slovaquie", 3, {0xFFFFFF, 0x0B4EA2, 0xEE1C25}},
    {"SLO", "Slovénie", 3, {0xFFFFFF, 0x005CE5, 0xED1C24}},
    {"RSA", "Afrique du Sud", 3, {0x007749, 0xFFB81C, 0x001489}},
    {"KOR", "Corée du Sud", 3, {0xFFFFFF, 0xCD2E3A, 0x0047A0}},
    {"URS", "Union soviétique", 2, {0xCC0000, 0xFFD700, 0}},
    {"ESP", "Espagne", 2, {0xAA151B, 0xF1BF00, 0}},
    {"SUD", "Soudan", 3, {0xD21034, 0xFFFFFF, 0x007229}},
    {"SWE", "Suède", 2, {0x006AA7, 0xFECC00, 0}},
    {"SUI", "Suisse", 2, {0xDA291C, 0xFFFFFF, 0}},
    {"SYR", "Syrie", 3, {0xCE1126, 0xFFFFFF, 0x000000}},
    {"THA", "Thaïlande", 3, {0xA51931, 0xF4F5F8, 0x2D2A4A}},
    {"TOG", "Togo", 3, {0x006A4E, 0xFFCE00, 0xD21034}},
    {"TTO", "Trinité-et-Tobago", 3, {0xCE1126, 0xFFFFFF, 0x000000}},
    {"TUN", "Tunisie", 2, {0xE70013, 0xFFFFFF, 0}},
    {"TUR", "Turquie", 2, {0xE30A17, 0xFFFFFF, 0}},
    {"TKM", "Turkménistan", 3, {0x00843D, 0xFFFFFF, 0xD22630}},
    {"UGA", "Ouganda", 3, {0x000000, 0xFCDC04, 0xD90000}},
    {"UKR", "Ukraine", 2, {0x0057B7, 0xFFD700, 0}},
    {"USA", "États-Unis", 3, {0x0A3161, 0xFFFFFF, 0xB31942}},
    {"UZB", "Ouzbékistan", 3, {0x0099B5, 0xFFFFFF, 0x1EB53A}},
    {"VAN", "Vanuatu", 3, {0xD21034, 0x009543, 0xFDCE12}},
    {"VEN", "Venezuela", 3, {0xFFCC00, 0x00247D, 0xCF142B}},
    {"VIE", "Viêt Nam", 2, {0xDA251D, 0xFFFF00, 0}},
    {"FRG", "Allemagne de l'Ouest", 3, {0x000000, 0xDD0000, 0xFFCE00}},
    {"YUG", "Yougoslavie", 3, {0x0C4076, 0xFFFFFF, 0xDE0000}},
};
#define NOC_N ((int)(sizeof(NOCS) / sizeof(NOCS[0])))

int pg_noc_count(void) { return NOC_N; }
const char *pg_noc_code(int i) { return (i >= 0 && i < NOC_N) ? NOCS[i].code : ""; }
const char *pg_noc_name(int i) { return (i >= 0 && i < NOC_N) ? NOCS[i].name : ""; }
int pg_noc_colors(int i, unsigned out[3]) {
    int k;
    if (i < 0 || i >= NOC_N) return 0;
    for (k = 0; k < 3; k++) if (out) out[k] = NOCS[i].rgb[k];
    return NOCS[i].n;
}
/* Tirage uniforme dans toute la table ; jamais deux fois de suite le même pays. */
int pg_noc_pick(unsigned *state, int prev) {
    unsigned x;
    int i, tries = 0;
    if (!state) return 0;
    do {
        x = *state ? *state : 0x9E3779B9u;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        *state = x;
        i = (int)(x % (unsigned)NOC_N);
    } while (i == prev && NOC_N > 1 && ++tries < 64);
    if (i == prev && NOC_N > 1) i = (i + 1) % NOC_N;
    return i;
}
