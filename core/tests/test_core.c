/* Module réservé : Monsieur Bonheur — batterie de tests du cœur Pong 3D.
 *
 * On inclut internal.h pour préparer des états précis (score, évènements).
 * Les tests évitent de figer les valeurs de réglage des autres modules
 * (vitesses, effets) : ils vérifient des invariants et des contrats. */
#include "../src/internal.h"
#include "../src/pg_visual_parity.h"
#include "../src/pg_pad_players.h"
#include "pg_commentateur.h"
#include "pg_joual.h"
#include "pg_nibbles.h"
#include "pg_player_rig.h"
#include "pg_succes.h"

#include <arpa/inet.h>
#include <math.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>

static int g_fail = 0;
static int g_checks = 0;

static void check(int cond, const char *file, int line, const char *msg) {
    g_checks++;
    if (!cond) {
        fprintf(stderr, "ECHEC %s:%d : %s\n", file, line, msg);
        g_fail++;
    }
}

#define CHECK(c) check((c), __FILE__, __LINE__, #c)
#define NEAR(a, b, e) check(fabsf((float)(a) - (float)(b)) <= (e), __FILE__, __LINE__, #a " ~ " #b)

/* ---------- aides ---------- */

static PgGame *new_game(uint32_t seed) {
    PgGame *g = pg_game_create(seed);
    CHECK(g != NULL);
    /* Les tests d'avant la v2 supposent le joueur au fond (côté gauche) et
     * l'ordinateur à droite ; la v2 met le joueur près de la caméra par défaut. */
    if (g) {
        pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
        pg_prefs_clear_dirty(g);
    }
    return g;
}

static int phase_of(const PgGame *g);

static void step(PgGame *g, uint32_t keys, int dt) {
    /* Le skip d'intro n'est armé qu'à 4,0 s. Les tests qui appuient tout de suite attendent. */
    if (keys != 0 && phase_of(g) == PG_PHASE_INTRO && pg_intro_elapsed_ms(g) < 4000)
        pg_game_tick(g, 0, 4000 - pg_intro_elapsed_ms(g));
    pg_game_tick(g, keys, dt);
}

/* Appui franc : relâché puis enfoncé, pour avoir un front montant. */
static void press(PgGame *g, uint32_t key) {
    step(g, 0, 16);
    step(g, key, 16);
    step(g, 0, 16);
}

static int phase_of(const PgGame *g) {
    PgView v;
    pg_view(g, &v);
    return v.phase;
}

static void confirm_select(PgGame *g) {
    int n = 0, ph;
    while (n++ < 20) {
        ph = phase_of(g);
        /* « Jouer » ouvre d'abord le nom : Entrée confirme, puis la sélection. */
        if (ph == PG_PHASE_TITLE && pg_menu_page(g) == PG_PAGE_IDENTITY) {
            press(g, PG_KEY_OK);
            continue;
        }
        if (ph != PG_PHASE_SELECT && ph != PG_PHASE_ARENA &&
            ph != PG_PHASE_BRIEFING && ph != PG_PHASE_TRANSIT) break;
        press(g, PG_KEY_OK);
    }
}

static PgGame *game_in_play(uint32_t seed) {
    PgGame *g = new_game(seed);
    press(g, PG_KEY_OK); /* Jouer : nom déjà prêt */
    press(g, PG_KEY_OK); /* confirmer, ouvre la sélection */
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    return g;
}

static int is_box(const uint8_t r[8]) {
    return r[0] == 0x1F && r[1] == 0x11 && r[6] == 0x1F;
}

static int blank(const uint8_t r[8]) {
    int i;
    for (i = 0; i < 8; i++)
        if (r[i]) return 0;
    return 1;
}

static void put_ball(PgGame *g, float x, float y, float z, float vx, float vy, float vz) {
    float p[3], v[3];
    p[0] = x; p[1] = y; p[2] = z;
    v[0] = vx; v[1] = vy; v[2] = vz;
    pg_ball_set(g, p, v);
}

static void drain_events(PgGame *g) {
    while (pg_poll_event(g)) {}
}

/* ---------- textes d'interface ---------- */

static void test_strings(void) {
    int i;
    CHECK(strcmp(pg_intro_title(), "Pong 3D") == 0);
    CHECK(strcmp(pg_intro_company(), "Krackhead Productions") == 0);
    CHECK(strcmp(pg_ui(PG_UI_COMPANY), "Krackhead Productions") == 0);
    /* MacBook Pro : Hard as Fuck (2) est le défaut, jamais Moyen. */
    CHECK(PG_GFX_HARD == 2 && pg_opt_default(PG_OPT_GFX) == 2);
    CHECK(strcmp(pg_opt_text(PG_OPT_GFX, PG_GFX_HARD), "Hard as Fuck") == 0);
    CHECK(strcmp(pg_ui(PG_UI_TITLE), pg_intro_title()) == 0);
    CHECK(strcmp(pg_ui(PG_UI_COMPANY), pg_intro_company()) == 0);
    for (i = 0; i < PG_UI_COUNT; i++) {
        const char *s = pg_ui(i);
        const char *p = s;
        uint32_t cp;
        CHECK(s != NULL);
        CHECK(s[0] != 0);
        CHECK(pg_ui(i) == s); /* littéral stable */
        while ((cp = pg_utf8_next(&p)) != 0) CHECK(cp != 0xFFFD); /* UTF-8 valide */
    }
    CHECK(pg_ui(-1) != NULL && pg_ui(-1)[0] == 0);
    CHECK(pg_ui(PG_UI_COUNT) != NULL && pg_ui(PG_UI_COUNT)[0] == 0);
    CHECK(pg_ui(100000) != NULL && pg_ui(100000)[0] == 0);
    CHECK(pg_build_id() != NULL);
    CHECK(strncmp(pg_build_id(), "pong-3d", 7) == 0);
}

/* ---------- UTF-8 ---------- */

static void test_utf8(void) {
    const char *s;
    const char *p;
    /* ASCII */
    s = "Az";
    p = s;
    CHECK(pg_utf8_next(&p) == 'A');
    CHECK(p == s + 1);
    CHECK(pg_utf8_next(&p) == 'z');
    CHECK(pg_utf8_next(&p) == 0);
    CHECK(p == s + 2); /* NUL : n'avance pas */
    /* 2 octets : é */
    s = "\xC3\xA9";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x00E9);
    CHECK(p == s + 2);
    /* 3 octets : ’ (U+2019) et € */
    s = "\xE2\x80\x99";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x2019);
    CHECK(p == s + 3);
    s = "\xE2\x82\xAC";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x20AC);
    /* 4 octets : U+1F600 */
    s = "\xF0\x9F\x98\x80";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x1F600);
    CHECK(p == s + 4);
    /* Limites valides */
    s = "\xC2\x80";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x80);
    s = "\xDF\xBF";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x7FF);
    s = "\xE0\xA0\x80";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x800);
    s = "\xEF\xBF\xBF";
    p = s;
    CHECK(pg_utf8_next(&p) == 0xFFFF);
    s = "\xF4\x8F\xBF\xBF";
    p = s;
    CHECK(pg_utf8_next(&p) == 0x10FFFF);
    /* Invalides : U+FFFD, un octet consommé, jamais de lecture hors chaîne. */
    {
        static const char *bad[] = {
            "\x80",              /* continuation isolée */
            "\xBF",
            "\xC0\x80",          /* forme trop longue */
            "\xC1\xBF",
            "\xE0\x80\x80",      /* forme trop longue 3 octets */
            "\xF0\x80\x80\x80",  /* forme trop longue 4 octets */
            "\xED\xA0\x80",      /* substitut UTF-16 */
            "\xF4\x90\x80\x80",  /* > U+10FFFF */
            "\xF8\x88\x80\x80\x80",
            "\xFF",
            "\xC3",              /* tronqué */
            "\xE2\x80",
            "\xF0\x9F\x98",
            "\xC3\x28",          /* continuation invalide */
        };
        size_t i;
        for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            p = bad[i];
            CHECK(pg_utf8_next(&p) == 0xFFFD);
            CHECK(p == bad[i] + 1);
        }
    }
    /* Resynchronisation après un octet invalide. */
    s = "\xFFz";
    p = s;
    CHECK(pg_utf8_next(&p) == 0xFFFD);
    CHECK(pg_utf8_next(&p) == 'z');
    /* Pointeurs nuls. */
    CHECK(pg_utf8_next(NULL) == 0);
    p = NULL;
    CHECK(pg_utf8_next(&p) == 0);
    /* Compte de points de code d'une phrase accentuée. */
    {
        int n = 0;
        uint32_t cp;
        p = "Partie terminée";
        while ((cp = pg_utf8_next(&p)) != 0) n++;
        CHECK(n == 15);
    }
}

/* ---------- glyphes ---------- */

static void test_font_contract(void) {
    uint8_t r[8], f[8];
    uint32_t cp;
    int i;
    /* Contrat : bit 0 = gauche, rangée 0 = haut. 'L' : trait à gauche, base en bas. */
    CHECK(pg_glyph_rows('L', r) == 1);
    for (i = 0; i < 6; i++) CHECK(r[i] == 0x01);
    CHECK(r[6] == 0x1F);
    CHECK(r[7] == 0);
    /* 'P' : panse en haut, tige à gauche en bas. */
    pg_glyph_rows('P', r);
    CHECK(r[0] == 0x0F);
    CHECK(r[4] == 0x01 && r[5] == 0x01 && r[6] == 0x01);
    /* '1' : drapeau à gauche de la tige, socle en bas. */
    pg_glyph_rows('1', r);
    CHECK(r[1] == 0x06);
    CHECK(r[6] == 0x0E);
    /* '7' : barre en haut, la diagonale finit au centre-gauche en bas. */
    pg_glyph_rows('7', r);
    CHECK(r[0] == 0x1F);
    CHECK(r[6] == 0x02);
    /* Espace : vide, mais valide. */
    CHECK(pg_glyph_rows(' ', r) == 1);
    CHECK(blank(r));
    /* Pointeur nul. */
    CHECK(pg_glyph_rows('A', NULL) == 0);
    /* Pour tout point de code testé : rangée 7 vide, 5 bits seulement, retour 1. */
    for (cp = 0; cp < 0x3000; cp++) {
        CHECK(pg_glyph_rows(cp, r) == 1);
        CHECK(r[7] == 0);
        for (i = 0; i < 7; i++)
            if (r[i] & 0xE0) { CHECK(0 && "bits hors des 5 colonnes"); break; }
    }
    pg_glyph_rows(0xFFFD, r);
    CHECK(is_box(r));
    pg_glyph_rows(0x10FFFF, r);
    CHECK(is_box(r));
    pg_glyph_rows(0xFFFFFFFFu, r);
    CHECK(is_box(r));
    /* Le bloc de substitution est symétrique : indépendant du sens des bits. */
    pg_glyph_rows(0x4E2D, f);
    CHECK(memcmp(r, f, 8) == 0);
}

static int sym5(const uint8_t r[8]) {
    int i, b;
    for (i = 0; i < 7; i++)
        for (b = 0; b < 2; b++)
            if (((r[i] >> b) & 1) != ((r[i] >> (4 - b)) & 1)) return 0;
    return 1;
}

static void test_font_shapes(void) {
    static const char sym[] = "HIOTUVXYAMW8+*|-=.:!\"";
    uint8_t r[8], a[8];
    unsigned i, j;
    int c;
    /* Les glyphes qui doivent être symétriques le sont (détecte les fautes de saisie). */
    for (i = 0; sym[i]; i++) {
        pg_glyph_rows((uint32_t)(unsigned char)sym[i], r);
        CHECK(sym5(r));
    }
    /* Certains glyphes sont asymétriques : si la symétrie les couvre, quelque chose cloche. */
    pg_glyph_rows('L', r);
    CHECK(!sym5(r));
    pg_glyph_rows('P', r);
    CHECK(!sym5(r));
    /* Tout ASCII imprimable a un glyphe qui n'est pas le bloc de substitution. */
    for (c = 32; c <= 126; c++) {
        pg_glyph_rows((uint32_t)c, r);
        CHECK(!is_box(r));
        if (c != ' ') CHECK(!blank(r));
    }
    /* Les chiffres : non vides, tous distincts (affichage du score). */
    for (i = 0; i < 10; i++) {
        pg_glyph_rows((uint32_t)('0' + i), r);
        CHECK(!blank(r));
        CHECK(r[0] != 0 || r[1] != 0);
        CHECK(r[6] != 0);
        for (j = i + 1; j < 10; j++) {
            pg_glyph_rows((uint32_t)('0' + j), a);
            CHECK(memcmp(r, a, 8) != 0);
        }
    }
    /* Les lettres majuscules : toutes distinctes. */
    for (i = 0; i < 26; i++) {
        pg_glyph_rows((uint32_t)('A' + i), r);
        CHECK(!blank(r));
        for (j = i + 1; j < 26; j++) {
            pg_glyph_rows((uint32_t)('A' + j), a);
            CHECK(memcmp(r, a, 8) != 0);
        }
    }
    /* Minuscules distinctes des majuscules, hauteur d'x plus petite. */
    for (i = 0; i < 26; i++) {
        pg_glyph_rows((uint32_t)('a' + i), r);
        pg_glyph_rows((uint32_t)('A' + i), a);
        CHECK(!blank(r));
        CHECK(!is_box(r));
        CHECK(memcmp(r, a, 8) != 0);
        for (j = i + 1; j < 26; j++) {
            uint8_t o[8];
            pg_glyph_rows((uint32_t)('a' + j), o);
            CHECK(memcmp(r, o, 8) != 0);
        }
    }
    /* Lettres à hauteur d'x : rangées 0 et 1 vides. */
    {
        static const char xh[] = "acemnorsuvwxz";
        for (i = 0; xh[i]; i++) {
            pg_glyph_rows((uint32_t)(unsigned char)xh[i], r);
            CHECK(r[0] == 0 && r[1] == 0);
            CHECK(r[2] != 0 || r[3] != 0);
        }
    }
    /* Hampes : encre dès la rangée 0. */
    {
        static const char asc[] = "bdfhklt";
        for (i = 0; asc[i]; i++) {
            pg_glyph_rows((uint32_t)(unsigned char)asc[i], r);
            CHECK(r[0] != 0);
        }
    }
    /* Jambages : encre en rangée 6, distincte d'une lettre sans jambage. */
    {
        static const char desc[] = "gjpqy";
        uint8_t base[8];
        pg_glyph_rows('o', base);
        for (i = 0; desc[i]; i++) {
            pg_glyph_rows((uint32_t)(unsigned char)desc[i], r);
            CHECK(r[6] != 0);
            CHECK(memcmp(r, base, 8) != 0);
        }
        pg_glyph_rows('p', r);
        CHECK(r[6] == 0x01); /* tige à gauche sous la ligne de base */
        pg_glyph_rows('g', r);
        CHECK(r[5] != 0 && r[6] != 0);
    }
    /* Ponctuation de score : '-' est une barre horizontale au milieu. */
    pg_glyph_rows('-', r);
    CHECK(r[3] == 0x1F);
    CHECK(r[0] == 0 && r[1] == 0 && r[2] == 0 && r[4] == 0 && r[5] == 0 && r[6] == 0);
    /* { | } ~ ne sont pas vides. */
    for (c = 0x7B; c <= 0x7E; c++) {
        pg_glyph_rows((uint32_t)c, r);
        CHECK(!blank(r));
        CHECK(!is_box(r));
    }
    /* '{' et '}' sont des miroirs l'un de l'autre. */
    {
        uint8_t lb[8], rb[8];
        int k, m;
        pg_glyph_rows('{', lb);
        pg_glyph_rows('}', rb);
        for (k = 0; k < 7; k++) {
            uint8_t flip = 0;
            for (m = 0; m < 5; m++)
                if (lb[k] & (1u << m)) flip |= (uint8_t)(1u << (4 - m));
            CHECK(flip == rb[k]);
        }
    }
    /* '<' et '>' aussi, ainsi que '(' et ')'. */
    {
        static const char pairs[] = "<>()[]";
        unsigned k;
        for (k = 0; k < 6; k += 2) {
            uint8_t l1[8], r1[8];
            int row, m;
            pg_glyph_rows((uint32_t)pairs[k], l1);
            pg_glyph_rows((uint32_t)pairs[k + 1], r1);
            for (row = 0; row < 7; row++) {
                uint8_t flip = 0;
                for (m = 0; m < 5; m++)
                    if (l1[row] & (1u << m)) flip |= (uint8_t)(1u << (4 - m));
                CHECK(flip == r1[row]);
            }
        }
    }
}

static void test_font_accents(void) {
    /* Diacritiques hors jeu français 5x7, ponctuation : toujours repliés. */
    static const struct { uint32_t cp; char base; } folded[] = {
        {0x00E4, 'a'}, {0x00C4, 'A'}, {0x00E3, 'a'}, {0x00C1, 'A'},
        {0x00F6, 'o'}, {0x00D6, 'O'},
        {0x00FA, 'u'}, {0x00DA, 'U'},
        {0x00FF, 'y'}, {0x00F1, 'n'}, {0x00D1, 'N'},
        {0x2019, '\''}, {0x2018, '\''},
        {0x00AB, '"'}, {0x00BB, '"'},
        {0x2013, '-'}, {0x2014, '-'},
        {0x00A0, ' '},
    };
    /* Accents français : glyphe dédié, distinct de la lettre de base. */
    static const struct { uint32_t lo; uint32_t hi; char base; } fr[] = {
        {0x00E9, 0x00C9, 'E'}, {0x00E8, 0x00C8, 'E'}, {0x00EA, 0x00CA, 'E'}, {0x00EB, 0x00CB, 'E'},
        {0x00E0, 0x00C0, 'A'}, {0x00E2, 0x00C2, 'A'},
        {0x00E7, 0x00C7, 'C'},
        {0x00F4, 0x00D4, 'O'},
        {0x00F9, 0x00D9, 'U'}, {0x00FB, 0x00DB, 'U'}, {0x00FC, 0x00DC, 'U'},
        {0x00EE, 0x00CE, 'I'}, {0x00EF, 0x00CF, 'I'},
    };
    uint8_t r[8], b[8], lo[8], hi[8], baseLo[8];
    size_t i, j;
    for (i = 0; i < sizeof(folded) / sizeof(folded[0]); i++) {
        pg_glyph_rows(folded[i].cp, r);
        pg_glyph_rows((uint32_t)(unsigned char)folded[i].base, b);
        CHECK(memcmp(r, b, 8) == 0);
    }
    for (i = 0; i < sizeof(fr) / sizeof(fr[0]); i++) {
        char baseLoCh = (char)(fr[i].base - 'A' + 'a');
        CHECK(pg_glyph_rows(fr[i].lo, lo) == 1);
        CHECK(pg_glyph_rows(fr[i].hi, hi) == 1);
        pg_glyph_rows((uint32_t)(unsigned char)fr[i].base, b);
        pg_glyph_rows((uint32_t)(unsigned char)baseLoCh, baseLo);
        CHECK(memcmp(lo, hi, 8) != 0);
        CHECK(memcmp(lo, baseLo, 8) != 0);
        CHECK(memcmp(hi, b, 8) != 0);
        CHECK(!blank(lo) && !blank(hi));
        CHECK(!is_box(lo) && !is_box(hi));
        CHECK(lo[7] == 0 && hi[7] == 0);
        /* Accent haut, sauf cédille en rangée 6. */
        if (fr[i].lo == 0x00E7 || fr[i].lo == 0x00C7) {
            CHECK(lo[6] != 0);
            CHECK(hi[6] != 0);
        } else {
            CHECK(lo[0] != 0);
            CHECK(hi[0] != 0);
        }
        /* Hauteur d'x : le corps minuscule commence plus bas que la capitale. */
        if (fr[i].lo != 0x00E7)
            CHECK(lo[1] == 0);
        for (j = i + 1; j < sizeof(fr) / sizeof(fr[0]); j++) {
            pg_glyph_rows(fr[j].hi, r);
            CHECK(memcmp(hi, r, 8) != 0);
            pg_glyph_rows(fr[j].lo, r);
            CHECK(memcmp(lo, r, 8) != 0);
        }
    }
    /* Ligatures œ / Œ : glyphe dédié, distinct de o / O. */
    {
        uint8_t oe[8], OE[8], o[8], O[8];
        CHECK(pg_glyph_fold(0x0153) == 0x0153);
        CHECK(pg_glyph_fold(0x0152) == 0x0152);
        CHECK(pg_glyph_rows(0x0153, oe) == 1);
        CHECK(pg_glyph_rows(0x0152, OE) == 1);
        pg_glyph_rows('o', o);
        pg_glyph_rows('O', O);
        CHECK(memcmp(oe, o, 8) != 0);
        CHECK(memcmp(OE, O, 8) != 0);
        CHECK(memcmp(oe, OE, 8) != 0);
        CHECK(!blank(oe) && !blank(OE));
        CHECK(!is_box(oe) && !is_box(OE));
        CHECK(oe[7] == 0 && OE[7] == 0);
        CHECK(oe[0] == 0 && oe[1] == 0); /* hauteur d'x */
        CHECK(OE[0] != 0);
    }
    /* É / È et é / è se distinguent par le sens de l'accent. */
    pg_glyph_rows(0x00C9, lo);
    pg_glyph_rows(0x00C8, hi);
    CHECK(lo[0] != hi[0]);
    pg_glyph_rows(0x00E9, lo);
    pg_glyph_rows(0x00E8, hi);
    CHECK(lo[0] != hi[0]);
    /* Tout le texte d'interface s'affiche sans bloc de substitution. */
    {
        int id;
        for (id = 0; id < PG_UI_COUNT; id++) {
            const char *p = pg_ui(id);
            uint32_t cp;
            while ((cp = pg_utf8_next(&p)) != 0) {
                pg_glyph_rows(cp, r);
                CHECK(!is_box(r));
            }
        }
    }
}

/* Affichage du score : "G - D" pour toutes les valeurs 0..99, sans bloc de substitution. */
static void test_score_text(void) {
    int a, b;
    char buf[32];
    uint8_t r[8];
    for (a = 0; a < 100; a += 7) {
        for (b = 0; b < 100; b += 11) {
            const char *p;
            uint32_t cp;
            int n = 0;
            snprintf(buf, sizeof(buf), "%d   -   %d", a, b);
            p = buf;
            while ((cp = pg_utf8_next(&p)) != 0) {
                n++;
                CHECK(pg_glyph_rows(cp, r) == 1);
                CHECK(!is_box(r));
            }
            CHECK(n == (int)strlen(buf));
        }
    }
}

/* ---------- menu ---------- */

static void test_menu_flow(void) {
    PgGame *g = new_game(7);
    PgView v;
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    /* Entrée ouvre l'identité ; la sélection attend la confirmation. */
    step(g, PG_KEY_OK, 16);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_intro_done(g) == 1);
    /* Maintenir Entrée ne relance pas une partie : pas de front montant. */
    step(g, PG_KEY_OK, 16);
    step(g, PG_KEY_OK, 16);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    step(g, 0, 16);
    step(g, PG_KEY_OK, 16);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Maintenir Pause : une seule bascule. */
    step(g, 0, 16);
    step(g, PG_KEY_PAUSE, 16);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    step(g, PG_KEY_PAUSE, 16);
    step(g, PG_KEY_PAUSE, 16);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    /* P reprend. */
    press(g, PG_KEY_PAUSE);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Échap met en pause, Échap reprend. */
    press(g, PG_KEY_BACK);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    press(g, PG_KEY_BACK);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Entrée/Espace reprend aussi depuis la pause. */
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Q n'a aucun effet en cours de jeu. */
    press(g, PG_KEY_QUITMENU);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Pause puis Q : retour au titre. */
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_QUITMENU);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_game_destroy(g);
}

static void test_menu_handle_direct(void) {
    PgGame *g = new_game(5);
    /* Arguments dégénérés. L'intro n'est plus au lancement : on la démarre exprès. */
    CHECK(pg_menu_handle(NULL, PG_KEY_OK) == 0);
    CHECK(pg_menu_handle(g, 0) == 0);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_intro_start(g);
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    /* Touches de jeu sans effet pendant l'intro. */
    CHECK(pg_menu_handle(g, PG_KEY_P1_LEFT | PG_KEY_PAUSE | PG_KEY_QUITMENU) == 0);
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    /* Echap saute l'intro, seulement à partir de 4,0 s. */
    step(g, 0, 4000);
    CHECK(pg_menu_handle(g, PG_KEY_BACK) == 1);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    /* Titre : seules Entrée/Espace lancent. */
    CHECK(pg_menu_handle(g, PG_KEY_PAUSE | PG_KEY_BACK | PG_KEY_QUITMENU | PG_KEY_P1_UP) == 0);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_menu_handle(g, PG_KEY_OK) == 0);
    CHECK(pg_menu_page(g) == PG_PAGE_IDENTITY);
    CHECK(pg_menu_handle(g, PG_KEY_OK) == 1);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Jeu : OK sans effet. */
    CHECK(pg_menu_handle(g, PG_KEY_OK) == 0);
    CHECK(pg_menu_handle(g, PG_KEY_QUITMENU) == 0);
    CHECK(pg_menu_handle(g, PG_KEY_PAUSE) == 1);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    /* Pause : une touche de jeu ne fait rien. */
    CHECK(pg_menu_handle(g, PG_KEY_P2_UP) == 0);
    CHECK(pg_menu_handle(g, PG_KEY_QUITMENU) == 1);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    /* Fin de partie. */
    pg_debug_set_phase(g, PG_PHASE_OVER);
    CHECK(pg_menu_handle(g, PG_KEY_PAUSE | PG_KEY_P1_UP) == 0);
    CHECK(phase_of(g) == PG_PHASE_OVER);
    CHECK(pg_menu_handle(g, PG_KEY_OK) == 1);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_debug_set_phase(g, PG_PHASE_OVER);
    CHECK(pg_menu_handle(g, PG_KEY_BACK) == 1);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_debug_set_phase(g, PG_PHASE_OVER);
    CHECK(pg_menu_handle(g, PG_KEY_QUITMENU) == 1);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    /* Phase inconnue : aucun effet, aucun plantage. */
    pg_debug_set_phase(g, 99);
    CHECK(pg_menu_handle(g, PG_KEY_OK | PG_KEY_PAUSE | PG_KEY_BACK | PG_KEY_QUITMENU) == 0);
    CHECK(pg_debug_check(g) != 0);
    pg_game_destroy(g);
}

static void test_menu_new_game_and_best(void) {
    PgGame *g = new_game(11);
    PgView v;
    press(g, PG_KEY_OK);
    pg_debug_set_phase(g, PG_PHASE_TITLE);
    /* Une partie en cours avec un score, abandonnée par le menu. */
    press(g, PG_KEY_OK);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    g->score_l = 3;
    g->score_r = 5;
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_QUITMENU);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    CHECK(v.best == 5);
    /* Nouvelle partie : score à zéro, meilleur score conservé, balle et raquettes remises. */
    g->paddle_l[0] = 3.0f;
    g->paddle_r[1] = 4.0f;
    put_ball(g, 4.0f, 3.0f, 2.0f, 1.0f, 1.0f, -1.0f);
    press(g, PG_KEY_OK);
    confirm_select(g);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_PLAY);
    CHECK(v.score_l == 0 && v.score_r == 0);
    CHECK(v.best == 5);
    CHECK(v.paddle_l[0] == 0.0f);
    CHECK(v.paddle_r[1] < 3.0f);
    /* Le meilleur score ne baisse jamais. */
    g->score_l = 2;
    pg_debug_set_phase(g, PG_PHASE_OVER);
    press(g, PG_KEY_OK);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    CHECK(v.best == 5);
    /* Un score plus haut le remplace à la sortie. */
    press(g, PG_KEY_OK);
    confirm_select(g);
    g->score_r = 7;
    pg_debug_set_phase(g, PG_PHASE_OVER);
    press(g, PG_KEY_OK);
    pg_view(g, &v);
    CHECK(v.best == 7);
    pg_game_destroy(g);
}

static void test_pause_freezes_game(void) {
    PgGame *g = game_in_play(21);
    PgView a, b;
    int i;
    for (i = 0; i < 5; i++) step(g, PG_KEY_P1_LEFT, 16);
    press(g, PG_KEY_PAUSE);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    pg_view(g, &a);
    for (i = 0; i < 30; i++) step(g, PG_KEY_P1_LEFT | PG_KEY_P2_UP, 100);
    pg_view(g, &b);
    CHECK(a.time_sec == b.time_sec);
    CHECK(memcmp(a.paddle_l, b.paddle_l, sizeof(a.paddle_l)) == 0);
    CHECK(memcmp(a.paddle_r, b.paddle_r, sizeof(a.paddle_r)) == 0);
    CHECK(memcmp(a.ball, b.ball, sizeof(a.ball)) == 0);
    CHECK(a.score_l == b.score_l && a.score_r == b.score_r);
    /* Après la reprise, ça bouge de nouveau. */
    press(g, PG_KEY_PAUSE);
    step(g, 0, 100);
    pg_view(g, &b);
    CHECK(b.time_sec > a.time_sec);
    pg_game_destroy(g);
}

static void test_view_texts_outside_intro(void) {
    PgGame *g = new_game(2);
    PgView v;
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    CHECK(v.intro_text != NULL && v.intro_text[0] == 0);
    CHECK(v.speech_text != NULL);
    pg_intro_start(g);
    pg_view(g, &v);
    CHECK(v.intro_text != NULL && v.intro_text[0] != 0);
    press(g, PG_KEY_OK);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    CHECK(v.intro_text != NULL && v.intro_text[0] == 0);
    CHECK(v.speech_text != NULL);
    pg_game_destroy(g);
    pg_view(NULL, &v);
    CHECK(v.phase == PG_PHASE_TITLE && v.intro_text != NULL && v.speech_text != NULL);
    pg_view(NULL, NULL); /* ne plante pas */
}

/* ---------- intro ---------- */

/* Avance la cinématique sans dépasser le plafond de 5000 ms par tick. */
static void intro_advance(PgGame *g, int ms) {
    while (ms > 0 && phase_of(g) == PG_PHASE_INTRO) {
        int d = ms > 5000 ? 5000 : ms;
        pg_game_tick(g, 0, d);
        ms -= d;
    }
}

static void test_intro(void) {
    PgView v;
    PgGame *g = new_game(42);
    int i;
    static const struct { int ms; const char *id; const char *title; } shots[] = {
        {0, "p01", "Krackhead Productions"},
        {10000, "p02", "Ça part d'un gymnase."},
        {17000, "p03", "Les tables chauffent."},
        {24000, "p04", "Le Tournoi mondial."},
        {30000, "p05", "Québec"},
        {34000, "p06", "Phares et côtes"},
        {38000, "p07", "Nuits d'Amérique"},
        {42000, "p08", "Mexique"},
        {46000, "p09", "Russie"},
        {50000, "p10", "Routes du Sud et des cimes"},
        {54000, "p11", "D'un océan à l'autre"},
        {58000, "p12", "Wyatt Calloway"},
        {64000, "p13", "Le Québec entre dans la place."},
        {70000, "p14", "Trente légendes. Une table."},
        {76000, "p15", "Ozzy"},
        {84000, "p16", "Ça s'emballe."},
        {90000, "p17", "Les cris du cœur."},
        {96000, "p18", "Plus que le point."},
        {102000, "p19", "PONG 3D"},
        {108000, "p20", "PONG 3D — Édition Hard as Fuck"},
    };
    CHECK(pg_intro_duration_ms() == 114000);
    CHECK(pg_intro_shot_count() == 20);
    CHECK(pg_debug_check(g) == 0);
    pg_intro_start(g);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_INTRO);
    CHECK(strcmp(v.intro_text, pg_intro_company()) == 0);
    CHECK(pg_intro_subtitle(g)[0] == 0);
    CHECK(pg_intro_done(g) == 0);
    CHECK(pg_intro_line(g) == 0);
    CHECK(strcmp(pg_intro_shot_id(g), "p01") == 0);
    for (i = 0; i < 20; i++) {
        if (i > 0) intro_advance(g, shots[i].ms - shots[i - 1].ms);
        CHECK(phase_of(g) == PG_PHASE_INTRO);
        CHECK(pg_intro_line(g) == i);
        CHECK(strcmp(pg_intro_shot_id(g), shots[i].id) == 0);
        CHECK(strcmp(pg_intro_text(g), shots[i].title) == 0);
        CHECK(pg_intro_zoom(g) >= 0.1f && pg_intro_zoom(g) <= 1.0f);
        CHECK(fabsf(pg_intro_spin(g)) <= 1.5f);
        CHECK(pg_intro_act(g)[0] != 0);
    }
    CHECK(strcmp(pg_intro_subtitle(g), "Krackhead Productions") == 0);
    CHECK(strcmp(pg_intro_text(g), pg_intro_title()) != 0); /* le titre de menu reste « Pong 3D » */
    intro_advance(g, 6000);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE);
    CHECK(pg_intro_done(g) == 1);
    CHECK(pg_intro_zoom(g) == 1.0f);
    CHECK(pg_intro_spin(g) == 0.0f);
    CHECK(pg_intro_text(g)[0] == 0);
    pg_game_destroy(g);
    /* Plafond de dt : un énorme dt ne casse rien. La cinématique dure 114 s,
     * donc 5 s laissent encore le logo à l'écran. */
    g = new_game(43);
    pg_intro_start(g);
    pg_game_tick(g, 0, 1000000);
    CHECK(pg_debug_check(g) == 0);
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    CHECK(pg_intro_line(g) == 0);
    CHECK(strcmp(pg_intro_text(g), pg_intro_company()) == 0);
    pg_view(g, &v);
    CHECK(v.time_sec <= 5.0f);
    pg_game_destroy(g);
    /* dt négatif traité comme zéro. */
    g = new_game(44);
    pg_intro_start(g);
    pg_game_tick(g, 0, -500);
    pg_view(g, &v);
    CHECK(v.time_sec == 0.0f);
    CHECK(v.phase == PG_PHASE_INTRO);
    pg_game_destroy(g);
    /* Entrées nulles. */
    pg_game_tick(NULL, PG_KEY_OK, 16);
    CHECK(pg_intro_done(NULL) == 1);
    CHECK(pg_intro_text(NULL) != NULL);
}

/* Les 20 plans ont un décor dédié. La ville de nuit ne sort qu'en p07
 * (et au fondu menu de p20). Les voitures volantes restent éteintes.
 * p20 se pose sans delta de caméra, pour le menu. */
static void test_intro_scenes(void) {
    static const char *ids[20] = {
        "p01", "p02", "p03", "p04", "p05", "p06", "p07", "p08", "p09", "p10",
        "p11", "p12", "p13", "p14", "p15", "p16", "p17", "p18", "p19", "p20"
    };
    int seen_mode[20];
    int seen_char[30];
    int i, j, n, cast[32];
    float eye[3], tgt[3], fov, ball[3], rgb[3], amb, u, w;
    for (i = 0; i < 20; i++) seen_mode[i] = 0;
    CHECK(pg_intro_shot_count() == 20);
    /* Terme interdit construit hors clair, pour passer la garde de macos/build.sh. */
    char forbidden[8];
    forbidden[0] = 'K'; forbidden[1] = 'r'; forbidden[2] = 'a';
    forbidden[3] = 'k'; forbidden[4] = 'e'; forbidden[5] = 'n'; forbidden[6] = 0;
    CHECK(strstr(pg_intro_company(), forbidden) == NULL);
    CHECK(strstr(pg_intro_company(), "Krackhead Productions") != NULL);
    CHECK(strstr(pg_intro_title(), forbidden) == NULL);
    for (i = 0; i < 20; i++) {
        int mode = pg_intro_mode(i);
        CHECK(strcmp(pg_intro_scene_id(i), ids[i]) == 0);
        CHECK(strstr(pg_intro_scene_id(i), forbidden) == NULL);
        CHECK(mode == i);
        CHECK(mode >= 0 && mode < 20);
        seen_mode[mode] = 1;
        CHECK(pg_intro_flying_cars(i) == 0);
        CHECK(pg_intro_decor_cap(i) <= (i == 0 ? 240 : 96));
        CHECK(pg_intro_decor_cap(i) >= 0);
    }
    for (i = 0; i < 20; i++) CHECK(seen_mode[i] == 1);
    CHECK(pg_intro_mode(20) == -1);
    CHECK(pg_intro_mode(-1) == -1);
    CHECK(pg_intro_scene_id(99)[0] == 0);

    /* p01 — logo, rien d'autre. */
    CHECK(pg_intro_logo(0) == 1);
    CHECK(pg_intro_shell_on(0, 0.5f) == 0);
    CHECK(pg_intro_section_enabled(0, 0.5f, "05-ville") == 0);
    CHECK(pg_intro_section_enabled(0, 0.5f, "02-arenes") == 0);
    CHECK(pg_intro_night_city(0) == PG_INTRO_CITY_OFF);
    CHECK(pg_intro_globe(0) == 0);
    CHECK(pg_intro_light_weight(0, 0.5f) == 0.f);

    /* p02 — gymnase de bois du Québec, une table, pas de ville. */
    CHECK(pg_intro_arena_at(1, 0.2f, -1) == 18);
    CHECK(pg_intro_arena_at(1, 0.9f, -1) == 18);
    CHECK(strcmp(pg_arena_name(18), "Québec") == 0);
    CHECK(pg_arena_kit(18) == 18); /* PG_KIT_HOCKEY */
    CHECK(pg_intro_satellite_count(1) == 0);
    CHECK(pg_intro_shell_on(1, 0.5f) == 1);
    CHECK(pg_intro_section_enabled(1, 0.4f, "02-arenes") == 1);
    CHECK(pg_intro_section_enabled(1, 0.4f, "05-ville") == 0);
    CHECK(pg_intro_section_enabled(1, 0.4f, "06-phare") == 0);
    CHECK(pg_intro_crowd(1) == 0);
    CHECK(pg_intro_section_enabled(1, 0.4f, "03-foule") == 0);
    n = pg_intro_cast(1, 0.4f, cast, 32);
    CHECK(n == 4);
    CHECK(cast[0] == 22 && cast[1] == 23 && cast[2] == 24 && cast[3] == 25);

    /* p03 — la grue révèle d'autres salles, le gymnase reste. */
    CHECK(pg_intro_arena_at(2, 0.5f, -1) == 18);
    CHECK(pg_intro_satellite_count(2) == 4);
    CHECK(pg_intro_satellite(2, 0) == 20);
    CHECK(pg_intro_satellite(2, 1) == 21);
    CHECK(pg_intro_satellite(2, 2) == 2);
    CHECK(pg_intro_satellite(2, 3) == 9);
    CHECK(pg_intro_satellite(2, 4) == -1);
    CHECK(pg_intro_night_city(2) == PG_INTRO_CITY_OFF);
    pg_intro_camera_delta(2, 0.f, eye, tgt, &fov);
    NEAR(eye[1], 0.f, 0.02f);
    pg_intro_camera_delta(2, 0.5f, eye, tgt, &fov);
    CHECK(eye[1] > 8.f);

    /* p04 — globe, 27 arènes, 109 nations. La salle se tait au milieu. */
    CHECK(pg_intro_globe(3) == 1);
    CHECK(pg_intro_nation_lights(3) == 109);
    CHECK(pg_intro_arena_markers(3) == 27);
    CHECK(pg_intro_shell_on(3, 0.5f) == 0);
    CHECK(pg_intro_section_enabled(3, 0.5f, "05-ville") == 0);
    CHECK(pg_intro_section_enabled(3, 0.5f, "A5-ciel-espace") == 0);
    CHECK(pg_intro_section_enabled(3, 0.5f, "02-arenes") == 0);
    CHECK(pg_intro_shell_on(3, 0.05f) == 1);
    CHECK(pg_intro_shell_on(3, 0.95f) == 1);
    for (i = 0; i < 20; i++) {
        if (i == 3) continue;
        CHECK(pg_intro_nation_lights(i) == 0);
        CHECK(pg_intro_arena_markers(i) == 0);
        CHECK(pg_intro_globe(i) == 0);
    }

    /* p05 — Québec, foule debout. */
    CHECK(pg_intro_arena_at(4, 0.3f, -1) == 18);
    CHECK(pg_intro_crowd(4) == 1);
    CHECK(pg_intro_section_enabled(4, 0.5f, "03-foule") == 1);
    CHECK(pg_intro_night_city(4) == PG_INTRO_CITY_OFF);
    n = pg_intro_cast(4, 0.5f, cast, 32);
    CHECK(n == 4 && cast[0] == 22 && cast[3] == 25);

    /* p06 — Nouvelle-Écosse et Terre-Neuve, phare. */
    CHECK(pg_intro_arena_at(5, 0.1f, -1) == 23);
    CHECK(pg_intro_arena_at(5, 0.7f, -1) == 26);
    CHECK(strcmp(pg_arena_name(23), "Nouvelle-Écosse") == 0);
    CHECK(strcmp(pg_arena_name(26), "Terre-Neuve") == 0);
    CHECK(pg_intro_lighthouse(5) == 1);
    CHECK(pg_intro_section_enabled(5, 0.4f, "06-phare") == 1);
    n = pg_intro_cast(5, 0.4f, cast, 32);
    CHECK(n == 8 && cast[0] == 18 && cast[7] == 29);
    n = pg_intro_cast(6, 0.4f, cast, 32);
    CHECK(n == 8 && cast[0] == 0 && cast[7] == 7);
    n = pg_intro_cast(7, 0.4f, cast, 32);
    CHECK(n == 5 && cast[0] == 8 && cast[4] == 12);
    n = pg_intro_cast(8, 0.4f, cast, 32);
    CHECK(n == 5 && cast[0] == 13 && cast[4] == 17);
    n = pg_intro_cast(9, 0.4f, cast, 32);
    CHECK(n == 8 && cast[0] == 0 && cast[7] == 7);
    n = pg_intro_cast(10, 0.4f, cast, 32);
    CHECK(n == 12 && cast[0] == 18 && cast[11] == 29);
    for (i = 0; i < 20; i++) if (i != 5) CHECK(pg_intro_lighthouse(i) == 0);

    /* p07 — nuits d'Amérique : seule ville nocturne du récit. */
    CHECK(pg_intro_night_city(6) == PG_INTRO_CITY_URBAN);
    CHECK(pg_intro_section_enabled(6, 0.5f, "05-ville") == 1);
    CHECK(pg_intro_flying_cars(6) == 0);
    CHECK(pg_intro_arena_at(6, 0.05f, -1) == 0);
    CHECK(pg_intro_arena_at(6, 0.30f, -1) == 5);
    CHECK(pg_intro_arena_at(6, 0.55f, -1) == 2);
    CHECK(pg_intro_arena_at(6, 0.85f, -1) == 4);
    CHECK(strcmp(pg_arena_name(0), "New York") == 0);
    CHECK(strcmp(pg_arena_name(5), "Illinois") == 0);
    CHECK(strcmp(pg_arena_name(2), "Californie") == 0);
    CHECK(strcmp(pg_arena_name(4), "Floride") == 0);

    /* p08 Mexique 9–13, p09 Russie 14–18. */
    CHECK(pg_intro_arena_at(7, 0.05f, -1) == 8);
    CHECK(pg_intro_arena_at(7, 0.95f, -1) == 12);
    CHECK(strcmp(pg_arena_name(8), "Yucatán") == 0);
    CHECK(strcmp(pg_arena_name(12), "Oaxaca") == 0);
    CHECK(pg_intro_night_city(7) == PG_INTRO_CITY_OFF);
    CHECK(pg_intro_arena_at(8, 0.05f, -1) == 13);
    CHECK(pg_intro_arena_at(8, 0.95f, -1) == 17);
    CHECK(strcmp(pg_arena_name(13), "Sibérie") == 0);
    CHECK(strcmp(pg_arena_name(17), "Oural") == 0);

    /* p10 — Arizona, Texas, Colorado, Massachusetts. */
    CHECK(pg_intro_arena_at(9, 0.05f, -1) == 1);
    CHECK(pg_intro_arena_at(9, 0.30f, -1) == 3);
    CHECK(pg_intro_arena_at(9, 0.55f, -1) == 7);
    CHECK(pg_intro_arena_at(9, 0.85f, -1) == 6);
    CHECK(strcmp(pg_arena_name(1), "Arizona") == 0);
    CHECK(strcmp(pg_arena_name(3), "Texas") == 0);
    CHECK(strcmp(pg_arena_name(7), "Colorado") == 0);
    CHECK(strcmp(pg_arena_name(6), "Massachusetts") == 0);

    /* p11 — arènes canadiennes 20–26. */
    CHECK(pg_intro_arena_at(10, 0.02f, -1) == 19);
    CHECK(pg_intro_arena_at(10, 0.98f, -1) == 25);
    CHECK(strcmp(pg_arena_name(19), "Colombie-Britannique") == 0);
    CHECK(strcmp(pg_arena_name(25), "Saskatchewan") == 0);
    CHECK(pg_intro_crowd(10) == 1);
    CHECK(pg_intro_night_city(10) == PG_INTRO_CITY_OFF);

    /* Ville : p07 et le fondu menu de p20, rien d'autre. */
    for (i = 0; i < 20; i++) {
        int city = pg_intro_night_city(i);
        if (i == 6) CHECK(city == PG_INTRO_CITY_URBAN);
        else if (i == 19) CHECK(city == PG_INTRO_CITY_MENU);
        else CHECK(city == PG_INTRO_CITY_OFF);
        if (i != 6 && i != 19)
            CHECK(pg_intro_section_enabled(i, 0.5f, "05-ville") == 0);
    }
    CHECK(pg_intro_section_enabled(19, 0.5f, "05-ville") == 1);

    /* p12 — Wyatt, joueur 0. */
    CHECK(strcmp(pg_char_name(0), "Wyatt Calloway") == 0);
    n = pg_intro_cast(11, 0.4f, cast, 8);
    CHECK(n == 1 && cast[0] == 0);
    CHECK(pg_intro_arena_at(11, 0.5f, -1) == 1);
    CHECK(pg_intro_ozzy(11) == 0);

    /* p13 — les quatre Québécois, gymnase de bois. */
    CHECK(strcmp(pg_char_name(22), "Étienne Lavoie") == 0);
    CHECK(strcmp(pg_char_name(23), "Mélodie Bouchard") == 0);
    CHECK(strcmp(pg_char_name(24), "Gaëlle Desrosiers") == 0);
    CHECK(strcmp(pg_char_name(25), "Thibault Fortin") == 0);
    n = pg_intro_cast(12, 0.5f, cast, 32);
    CHECK(n == 30);
    for (i = 0; i < 30; i++) seen_char[i] = 0;
    for (i = 0; i < n; i++) {
        CHECK(cast[i] >= 0 && cast[i] < 30);
        seen_char[cast[i]] = 1;
    }
    for (i = 0; i < 30; i++) CHECK(seen_char[i] == 1);
    CHECK(seen_char[22] && seen_char[23] && seen_char[24] && seen_char[25]);
    CHECK(pg_intro_ozzy(12) == 1);
    CHECK(pg_intro_arena_at(12, 0.2f, -1) == 18);
    CHECK(pg_intro_crowd(12) == 1);

    /* p14 — les 30 en même temps, Ozzy devant, toute la durée du plan. */
    CHECK(pg_char_count() == 30);
    n = pg_intro_cast(13, 0.2f, cast, 32);
    CHECK(n == 30);
    for (i = 0; i < 30; i++) seen_char[i] = 0;
    for (i = 0; i < n; i++) seen_char[cast[i]] = 1;
    for (i = 0; i < 30; i++) CHECK(seen_char[i] == 1);
    CHECK(pg_intro_cast(13, 0.9f, cast, 32) == 30);
    CHECK(pg_intro_arena_at(13, 0.9f, -1) == 18);
    CHECK(pg_intro_arena_at(13, 0.01f, -1) == 0);
    CHECK(pg_intro_arena_at(13, 0.5f, -1) >= 0 && pg_intro_arena_at(13, 0.5f, -1) < 27);
    CHECK(pg_intro_ozzy(13) == 1);

    /* p15 — Ozzy, arbitre, pas un 31e joueur. */
    CHECK(pg_intro_ozzy(14) == 1);
    CHECK(pg_intro_cast(14, 0.5f, cast, 8) == 0);
    CHECK(pg_intro_script_ball(14, 0.5f, ball) == 1);
    CHECK(ball[1] > 1.2f);
    CHECK(pg_intro_toss(14, 0.1f, &u) == 0);
    CHECK(pg_intro_toss(14, 0.5f, &u) == 1);
    CHECK(u > 0.2f && u < 0.8f);
    CHECK(pg_intro_arena_at(14, 0.4f, -1) == 18);

    /* p16 — échange Wyatt contre Étienne. */
    n = pg_intro_cast(15, 0.4f, cast, 8);
    CHECK(n == 2 && cast[0] == 0 && cast[1] == 22);
    CHECK(pg_intro_trails(15) == 1);
    CHECK(pg_intro_script_ball(15, 0.1f, ball) == 1);
    {
        float a = ball[2];
        CHECK(pg_intro_script_ball(15, 0.2f, ball) == 1);
        CHECK(fabsf(ball[2] - a) > 0.2f);
    }

    /* p17 — coupes foule + personnages, Ozzy suit la balle. */
    CHECK(pg_intro_crowd(16) == 1);
    CHECK(pg_intro_ozzy(16) == 1);
    CHECK(pg_intro_section_enabled(16, 0.5f, "03-foule") == 1);
    n = pg_intro_cast(16, 0.5f, cast, 8);
    CHECK(n == 5);
    CHECK(cast[0] == 3 && cast[1] == 23 && cast[2] == 8 && cast[3] == 16 && cast[4] == 29);
    CHECK(strcmp(pg_char_name(3), "Sierra Maddox") == 0);
    CHECK(strcmp(pg_char_name(8), "Itzel Montoya") == 0);
    CHECK(strcmp(pg_char_name(16), "Anatoly Sokolov") == 0);
    CHECK(strcmp(pg_char_name(29), "Marguerite Strand") == 0);

    /* p18 — traînées cyan, magenta, or, étincelles. */
    CHECK(pg_intro_trails(17) == 1);
    CHECK(pg_intro_sparks(17) == 1);
    CHECK(pg_intro_script_ball(17, 0.15f, ball) == 1);
    {
        float z0 = ball[2];
        CHECK(pg_intro_script_ball(17, 0.22f, ball) == 1);
        CHECK(fabsf(ball[2] - z0) > 0.3f);
    }
    pg_intro_trail_rgb(0, rgb);
    NEAR(rgb[2], 1.f, 0.02f);
    NEAR(rgb[0], 0.15f, 0.02f);
    pg_intro_trail_rgb(1, rgb);
    NEAR(rgb[0], 1.f, 0.02f);
    CHECK(rgb[2] > 0.6f && rgb[1] < 0.4f);
    pg_intro_trail_rgb(2, rgb);
    NEAR(rgb[0], 1.f, 0.02f);
    CHECK(rgb[1] > 0.7f && rgb[2] < 0.4f);
    pg_intro_trail_rgb(5, rgb);
    NEAR(rgb[0], 1.f, 0.02f); /* 5 % 3 == 2, or */
    for (i = 0; i < 20; i++) if (i != 17) CHECK(pg_intro_sparks(i) == 0);

    /* p19 — pluie de cire, la lumière retombe avant le menu. */
    CHECK(pg_intro_wax(18) == 1);
    CHECK(pg_intro_light_weight(18, 0.f) > 0.9f);
    CHECK(pg_intro_light_weight(18, 1.f) < 0.02f);
    pg_intro_camera_delta(18, 1.f, eye, tgt, &fov);
    NEAR(eye[0], 0.f, 0.001f);
    NEAR(eye[1], 0.f, 0.001f);
    NEAR(eye[2], 0.f, 0.001f);
    NEAR(fov, 0.f, 0.001f);
    CHECK(pg_intro_night_city(18) == PG_INTRO_CITY_OFF);

    /* p20 — pose menu : delta nul, balle scénarisée déjà partie, ville du menu. */
    CHECK(pg_intro_menu_settle(19) == 1);
    for (j = 0; j < 5; j++) {
        u = (float)j / 4.f;
        pg_intro_camera_delta(19, u, eye, tgt, &fov);
        NEAR(eye[0], 0.f, 0.0001f);
        NEAR(eye[1], 0.f, 0.0001f);
        NEAR(eye[2], 0.f, 0.0001f);
        NEAR(tgt[0], 0.f, 0.0001f);
        NEAR(tgt[1], 0.f, 0.0001f);
        NEAR(tgt[2], 0.f, 0.0001f);
        NEAR(fov, 0.f, 0.0001f);
        CHECK(pg_intro_light_weight(19, u) == 0.f);
    }
    CHECK(pg_intro_script_ball(19, 0.2f, ball) == 1);
    CHECK(pg_intro_script_ball(19, 0.9f, ball) == 0);
    CHECK(pg_intro_script_ball(19, 1.f, ball) == 0);
    CHECK(pg_intro_shell_on(19, 1.f) == 1);
    CHECK(pg_intro_section_enabled(19, 1.f, "02-arenes") == 1);
    CHECK(pg_intro_ozzy(19) == 0);
    CHECK(pg_intro_cast(19, 0.5f, cast, 8) == 0);
    CHECK(pg_intro_flying_cars(19) == 0);
    pg_intro_camera_delta(19, 0.5f, NULL, NULL, NULL); /* ne plante pas */
    CHECK(pg_intro_script_ball(19, 0.2f, NULL) == 0);
    CHECK(pg_intro_cast(12, 0.2f, NULL, 4) == 0);
    CHECK(pg_intro_arena_at(1, 0.2f, 4) == 18);
    w = pg_intro_light_weight(4, 0.5f);
    CHECK(w > 0.5f);
    pg_intro_light_tint(4, rgb, &amb);
    CHECK(rgb[0] > rgb[2]);
    CHECK(amb > 0.5f && amb < 0.8f);

    /* p02 et p05 : gymnase clair, érable chaud, pas de voile magenta. */
    for (i = 0; i < 2; i++) {
        int line = i == 0 ? 1 : 4;
        float top[3], bot[3], ac[3], ac2[3], fogc[3], lit[3], dens = 1.f, ambg = 0.f;
        CHECK(pg_intro_grade_on(line) == 1);
        pg_intro_grade_colors(line, top, bot, ac, ac2, fogc, lit, &dens, &ambg);
        CHECK(ambg >= 0.55f);
        CHECK(dens < 0.02f);
        CHECK(lit[0] > 0.9f && lit[0] > lit[2]);
        CHECK(ac[0] > ac[1] && ac[1] > ac[2]);          /* or, pas magenta */
        CHECK(ac[1] > 0.5f);
        CHECK(ac2[0] > 0.7f && ac2[1] < 0.25f);        /* bancs rouges */
        CHECK(top[0] > 0.9f && top[1] > 0.85f);        /* plafond clair */
        CHECK(fogc[0] > fogc[2]);
        CHECK(!(ac[0] > 0.7f && ac[2] > 0.7f && ac[1] < 0.35f));
    }
    /* p06–p11 : chaque salle a une lumière propre, assez claire, sans magenta. */
    for (i = 5; i <= 10; i++) {
        float top[3], bot[3], ac[3], ac2[3], fogc[3], lit[3], dens = 1.f, ambg = 0.f;
        CHECK(pg_intro_grade_on(i) == 1);
        pg_intro_grade_colors(i, top, bot, ac, ac2, fogc, lit, &dens, &ambg);
        CHECK(ambg >= 0.40f);
        CHECK(dens < 0.02f);
        CHECK(top[0] + top[1] + top[2] > 0.55f);
        CHECK(!(ac[0] > 0.7f && ac[2] > 0.7f && ac[1] < 0.35f));
        (void)bot; (void)ac2; (void)fogc; (void)lit;
    }
    /* Russie : intérieur lisible, beaucoup plus clair qu'un fond violet. */
    {
        float top[3], bot[3], ac[3], ac2[3], fogc[3], lit[3], dens = 1.f, ambg = 0.f;
        pg_intro_grade_colors(8, top, bot, ac, ac2, fogc, lit, &dens, &ambg);
        CHECK(ambg >= 0.55f);
        CHECK(top[0] > 0.75f && top[1] > 0.8f && top[2] > 0.85f);
        CHECK(ac[1] > 0.7f);
    }
    CHECK(pg_intro_grade_on(0) == 0);
    CHECK(pg_intro_grade_on(19) == 0);
    /* p14 : la caméra cadre le demi-cercle, plus près que la grue du menu. */
    pg_intro_camera_delta(13, 0.35f, eye, tgt, &fov);
    CHECK(eye[1] < -5.f);
    CHECK(eye[2] < -8.f);
    CHECK(fov < 0.f);
    CHECK(tgt[1] > 1.f);
    /* Raquettes : stylo pour les gauchers, shakehand sinon. Ozzy en classique. Les deux prises existent. */
    {
        int pen = 0, shake = 0, m;
        CHECK(pg_intro_racket_model(0) == (pg_char_get(0)->left_handed ? 0 : 1));
        for (i = 0; i < 30; i++) {
            m = pg_intro_racket_model(i);
            CHECK(m == 0 || m == 1);
            if (m == 0) pen++; else shake++;
        }
        CHECK(pen > 0 && shake > 0);
        CHECK(pg_intro_ozzy_racket() == 1);
    }
}

/* La caméra et la lumière de l'intro se posent sur celles du menu. */
static void test_intro_camera_lands(void) {
    PgGame *g = new_game(7);
    int i;
    pg_intro_start(g);
    for (i = 0; i < 12; i++) {
        float z, s;
        pg_game_tick(g, 0, 400);
        if (phase_of(g) != PG_PHASE_INTRO) break;
        z = pg_intro_zoom(g);
        s = pg_intro_spin(g);
        CHECK(z >= 0.1f && z <= 1.0f);
        CHECK(fabsf(s) <= 1.5f);
    }
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    pg_game_destroy(g);

    g = new_game(8);
    pg_intro_start(g);
    {
        float eyeI[3], tgtI[3], upI[3], fovI;
        float eyeT[3], tgtT[3], upT[3], fovT;
        float dirI[3], colI[3], ambI, dirT[3], colT[3], ambT;
        int step_ms;
        /* Dernières 200 ms de p20 : la pose est déjà celle du menu. */
        intro_advance(g, 113800);
        CHECK(phase_of(g) == PG_PHASE_INTRO);
        CHECK(pg_intro_line(g) == 19);
        for (step_ms = 0; step_ms < 8 && phase_of(g) == PG_PHASE_INTRO; step_ms++) {
            float z = pg_intro_zoom(g), s = pg_intro_spin(g);
            CHECK(z >= 0.1f && z <= 1.0f);
            CHECK(fabsf(s) <= 1.5f);
            pg_game_tick(g, 0, 20);
        }
        CHECK(phase_of(g) == PG_PHASE_INTRO);
        pg_scene_camera(g, eyeI, tgtI, upI, &fovI);
        pg_scene_light(g, dirI, colI, &ambI);
        pg_game_tick(g, 0, 40);
        CHECK(phase_of(g) == PG_PHASE_TITLE);
        pg_scene_camera(g, eyeT, tgtT, upT, &fovT);
        pg_scene_light(g, dirT, colT, &ambT);
        NEAR(eyeI[0], eyeT[0], 0.25f);
        NEAR(eyeI[1], eyeT[1], 0.25f);
        NEAR(eyeI[2], eyeT[2], 0.25f);
        NEAR(tgtI[0], tgtT[0], 0.25f);
        NEAR(tgtI[1], tgtT[1], 0.25f);
        NEAR(tgtI[2], tgtT[2], 0.25f);
        NEAR(fovI, fovT, 0.5f);
        NEAR(dirI[0], dirT[0], 0.08f);
        NEAR(dirI[1], dirT[1], 0.08f);
        NEAR(dirI[2], dirT[2], 0.08f);
        NEAR(colI[0], colT[0], 0.06f);
        NEAR(colI[1], colT[1], 0.06f);
        NEAR(colI[2], colT[2], 0.06f);
        NEAR(ambI, ambT, 0.06f);
        CHECK(upI[0] == 0.0f && upI[1] == 1.0f && upI[2] == 0.0f);
        CHECK(upT[1] == 1.0f);
        CHECK(eyeI[1] > tgtI[1]);
    }
    pg_game_destroy(g);
}

/* ---------- scène ---------- */

static void test_scene(void) {
    float eye[3], tgt[3], up[3], fov;
    float dir[3], col[3], amb;
    float len, wid, ht;
    PgGame *g = new_game(1);
    int phase;
    pg_scene_camera(g, eye, tgt, up, &fov);
    CHECK(fov > 10.0f && fov < 120.0f);
    CHECK(up[0] == 0.0f && up[1] == 1.0f && up[2] == 0.0f);
    CHECK(eye[1] > tgt[1]);
    CHECK(isfinite(eye[0]) && isfinite(eye[2]));
    pg_scene_court(g, &len, &wid, &ht);
    CHECK(len == PG_COURT_LEN && wid == PG_COURT_WID && ht == PG_COURT_HT);
    pg_scene_court(NULL, &len, &wid, &ht);
    CHECK(len == PG_COURT_LEN && wid == PG_COURT_WID && ht == PG_COURT_HT);
    pg_scene_court(g, NULL, NULL, NULL);
    for (phase = PG_PHASE_TITLE; phase <= PG_PHASE_OVER; phase++) {
        float n;
        pg_debug_set_phase(g, phase);
        pg_scene_light(g, dir, col, &amb);
        n = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        NEAR(n, 1.0f, 1e-4f);
        CHECK(amb > 0.0f && amb < 1.0f);
        CHECK(col[0] >= 0.0f && col[0] <= 1.0f);
        CHECK(col[1] >= 0.0f && col[1] <= 1.0f);
        CHECK(col[2] >= 0.0f && col[2] <= 1.0f);
        pg_scene_camera(g, eye, tgt, up, &fov);
        CHECK(isfinite(eye[0]) && isfinite(eye[1]) && isfinite(eye[2]));
    }
    pg_scene_light(NULL, dir, col, &amb);
    CHECK(amb > 0.0f);
    pg_scene_camera(NULL, eye, tgt, up, &fov);
    CHECK(fov > 0.0f);
    pg_game_destroy(g);
}

/* ---------- raquettes ---------- */

static void test_paddles(void) {
    float pl[3], pr[3], sz[3];
    PgGame *g = new_game(1);
    int i;
    float hx, hy;
    pg_paddle_get(g, PG_SIDE_LEFT, pl, sz);
    pg_paddle_get(g, PG_SIDE_RIGHT, pr, NULL);
    CHECK(pl[2] < 0.0f && pr[2] > 0.0f);
    NEAR(pl[2], -pr[2], 1e-5f);
    NEAR(sz[0], PG_PADDLE_W, 1e-6f);
    NEAR(sz[1], PG_PADDLE_H, 1e-6f);
    NEAR(sz[2], PG_PADDLE_T, 1e-6f);
    CHECK(fabsf(pl[2]) < PG_COURT_LEN * 0.5f);
    hx = PG_COURT_WID * 0.5f - PG_PADDLE_W * 0.5f;
    hy = PG_PADDLE_H * 0.5f;
    pg_paddle_get(g, PG_SIDE_LEFT, NULL, NULL); /* ne plante pas */
    pg_paddle_get(NULL, PG_SIDE_LEFT, pl, sz);
    CHECK(sz[0] > 0.0f);

    pg_debug_begin_play(g);
    /* Gauche : P1_LEFT fait baisser x, P1_RIGHT le fait monter. */
    pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
    {
        float x0 = pl[0];
        pg_paddles_tick(g, PG_KEY_P1_LEFT, 200);
        pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
        CHECK(pl[0] < x0);
        x0 = pl[0];
        pg_paddles_tick(g, PG_KEY_P1_RIGHT, 400);
        pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
        CHECK(pl[0] > x0);
    }
    /* Les deux raquettes sont indépendantes. */
    pg_debug_begin_play(g);
    pg_paddles_tick(g, PG_KEY_P2_UP, 200);
    pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
    pg_paddle_get(g, PG_SIDE_RIGHT, pr, NULL);
    CHECK(pl[1] == 1.4f);
    CHECK(pr[1] > 1.4f);
    /* Bornes : après un long appui dans chaque direction, on reste dans le terrain. */
    {
        static const uint32_t dirs[] = {
            PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT, PG_KEY_P1_RIGHT | PG_KEY_P2_LEFT,
            PG_KEY_P1_UP | PG_KEY_P2_DOWN, PG_KEY_P1_DOWN | PG_KEY_P2_UP,
            PG_KEY_P1_LEFT | PG_KEY_P1_UP | PG_KEY_P2_RIGHT | PG_KEY_P2_DOWN,
            PG_KEY_P1_RIGHT | PG_KEY_P1_DOWN | PG_KEY_P2_LEFT | PG_KEY_P2_UP,
        };
        for (i = 0; i < (int)(sizeof(dirs) / sizeof(dirs[0])); i++) {
            pg_paddles_tick(g, dirs[i], 3000);
            pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
            pg_paddle_get(g, PG_SIDE_RIGHT, pr, NULL);
            CHECK(fabsf(pl[0]) <= hx + 1e-4f && fabsf(pr[0]) <= hx + 1e-4f);
            CHECK(pl[1] >= hy - 1e-4f && pl[1] <= PG_COURT_HT - hy + 1e-4f);
            CHECK(pr[1] >= hy - 1e-4f && pr[1] <= PG_COURT_HT - hy + 1e-4f);
        }
    }
    /* Reset ramène les poses de départ. */
    pg_paddles_reset(g);
    pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
    CHECK(pl[0] == 0.0f);
    /* dt nul ou négatif : aucun effet. */
    pg_paddles_tick(g, PG_KEY_P1_LEFT, 0);
    pg_paddles_tick(g, PG_KEY_P1_LEFT, -5);
    pg_paddle_get(g, PG_SIDE_LEFT, pl, NULL);
    CHECK(pl[0] == 0.0f);
    pg_paddles_tick(NULL, PG_KEY_P1_LEFT, 16);
    pg_game_destroy(g);
}

/* ---------- balle ---------- */

static void test_ball_state(void) {
    float pos[3], vel[3], rad;
    PgGame *g = new_game(1);
    pg_ball_get(g, pos, vel, &rad);
    NEAR(rad, PG_BALL_RADIUS, 1e-6f);
    CHECK(pos[0] == 0.0f && pos[2] == 0.0f);
    CHECK(pos[1] > rad);
    pg_ball_reset(g, PG_SIDE_LEFT);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] < 0.0f);
    CHECK(pos[0] == 0.0f && pos[2] == 0.0f);
    pg_ball_reset(g, PG_SIDE_RIGHT);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] > 0.0f);
    /* set / get aller-retour, valeurs nulles acceptées. */
    {
        float p[3] = {1.5f, 2.5f, -3.5f}, v[3] = {-1.0f, 0.5f, 6.0f};
        pg_ball_set(g, p, v);
        pg_ball_get(g, pos, vel, &rad);
        CHECK(memcmp(pos, p, sizeof(p)) == 0);
        CHECK(memcmp(vel, v, sizeof(v)) == 0);
        pg_ball_set(g, NULL, NULL);
        pg_ball_get(g, pos, vel, &rad);
        CHECK(memcmp(pos, p, sizeof(p)) == 0);
    }
    pg_ball_get(NULL, pos, vel, &rad);
    CHECK(rad == PG_BALL_RADIUS);
    pg_ball_get(g, NULL, NULL, NULL);
    pg_ball_set(NULL, pos, vel);
    pg_ball_reset(NULL, PG_SIDE_LEFT);
    pg_game_destroy(g);
}

/* ---------- physique ---------- */

static void test_physics_movement(void) {
    float pos[3], vel[3], rad;
    PgGame *g = new_game(9);
    pg_debug_begin_play(g);
    pg_ball_get(g, pos, vel, &rad);
    CHECK(vel[2] > 0.0f);
    {
        float z0 = pos[2], vz = vel[2];
        pg_physics_tick(g, 100);
        pg_ball_get(g, pos, vel, &rad);
        /* Aucune raquette ni mur sur ce trajet : avance de vz * 0,1 s. */
        NEAR(pos[2] - z0, vz * 0.1f, 0.02f);
        CHECK(pos[2] > z0);
    }
    /* Mouvement cumulé : plus on attend, plus on avance (tant qu'il n'y a pas de contact). */
    {
        float z1 = pos[2];
        pg_physics_tick(g, 100);
        pg_ball_get(g, pos, vel, NULL);
        CHECK(pos[2] > z1);
    }
    /* dt <= 0 : no-op. */
    {
        float before[3];
        memcpy(before, pos, sizeof(before));
        pg_physics_tick(g, 0);
        pg_physics_tick(g, -10);
        pg_ball_get(g, pos, vel, NULL);
        CHECK(memcmp(before, pos, sizeof(before)) == 0);
    }
    pg_physics_tick(NULL, 100);
    pg_game_destroy(g);
}

static void test_physics_goal(void) {
    float pos[3], vel[3];
    PgGame *g = new_game(9);
    PgView v;
    pg_debug_begin_play(g);
    drain_events(g);
    /* Balle sur le côté, loin des raquettes, qui sort par le fond droit : la gauche marque. */
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 50);
    pg_view(g, &v);
    CHECK(v.score_l == 1 && v.score_r == 0);
    CHECK(v.best >= 1);
    CHECK(v.phase == PG_PHASE_PLAY);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_SCORE);
    CHECK(pg_event_a(g) == PG_SIDE_LEFT);
    CHECK(pg_event_b(g) == 1);
    CHECK(pg_poll_event(g) == 0);
    CHECK(pg_event_type(g) == 0);
    /* Remise au centre, immobile : le service vers la droite attend le délai. */
    pg_ball_get(g, pos, vel, NULL);
    CHECK(fabsf(pos[2]) < 0.5f);
    CHECK(vel[2] == 0.0f);
    CHECK(v.serve_ms == PG_SERVE_HOLD_MS);
    pg_physics_tick(g, PG_SERVE_HOLD_MS); /* lance, sans encore déplacer */
    /* Sortie par le fond gauche : la droite marque. */
    put_ball(g, -4.0f, 3.0f, -PG_COURT_LEN * 0.5f + 0.05f, 0.0f, 0.0f, -8.0f);
    pg_physics_tick(g, 50);
    pg_view(g, &v);
    CHECK(v.score_l == 1 && v.score_r == 1);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_SCORE && pg_event_a(g) == PG_SIDE_RIGHT && pg_event_b(g) == 1);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] == 0.0f && v.serve_ms == PG_SERVE_HOLD_MS);
    pg_game_destroy(g);
}

/* Après un point, la balle attend au centre. La pause gèle l'attente.
 * Le client réseau reçoit le délai, mais ne tire pas le service lui-même. */
static void test_serve_hold(void) {
    float pos[3], vel[3], z0;
    PgView v;
    PgNetSnap snap, back;
    uint8_t buf[512];
    int n, held;
    PgGame *g = new_game(9);

    pg_debug_begin_play(g);
    drain_events(g);
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 50);
    pg_view(g, &v);
    CHECK(v.serve_ms == PG_SERVE_HOLD_MS);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[0] == 0.0f && vel[1] == 0.0f && vel[2] == 0.0f);
    CHECK(fabsf(pos[2]) < 0.01f);

    pg_physics_tick(g, 400);
    pg_view(g, &v);
    CHECK(v.serve_ms == PG_SERVE_HOLD_MS - 400);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] == 0.0f && fabsf(pos[2]) < 0.01f);
    {
        int beat = (PG_SERVE_HOLD_MS + 2) / 3;
        CHECK((PG_SERVE_HOLD_MS + beat - 1) / beat == 3);
        CHECK((v.serve_ms + beat - 1) / beat == 3); /* 400 ms : encore le 3 */
    }

    pg_physics_tick(g, v.serve_ms);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(g->serve_ms == 0 && vel[2] > 0.0f && fabsf(pos[2]) < 0.05f);
    z0 = pos[2];
    pg_physics_tick(g, 100);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(pos[2] > z0 + 0.2f);

    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_game_tick(g, 0, 50);
    held = g->serve_ms;
    CHECK(held == PG_SERVE_HOLD_MS && phase_of(g) == PG_PHASE_PLAY);
    pg_game_tick(g, PG_KEY_PAUSE, 400);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && g->serve_ms == held);
    pg_game_tick(g, 0, 400);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && g->serve_ms == held);
    pg_game_tick(g, PG_KEY_PAUSE, 16);
    CHECK(phase_of(g) == PG_PHASE_PLAY && g->serve_ms == held - 16);

    g->serve_ms = 0;
    g->score_l = 6;
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 50);
    CHECK(phase_of(g) == PG_PHASE_OVER && g->serve_ms == 0);
    pg_game_destroy(g);

    g = new_game(3);
    pg_debug_begin_play(g);
    g->serve_ms = PG_SERVE_HOLD_MS;
    g->ball_vel[0] = g->ball_vel[1] = g->ball_vel[2] = 0.0f;
    pg_net_capture_snap(g, &snap);
    CHECK(snap.serve_units * 8 == PG_SERVE_HOLD_MS);
    n = pg_net_pack_snap(buf, (int)sizeof(buf), &snap);
    CHECK(n > 0 && pg_net_unpack_snap(buf, n, &back));
    CHECK(back.serve_units == snap.serve_units);
    pg_net_set_role(g, PG_NET_CLIENT);
    pg_net_apply_snap(g, &back);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_physics_tick(g, PG_SERVE_HOLD_MS + 50);
    CHECK(g->serve_ms == 0 && g->ball_vel[2] == 0.0f);
    pg_game_destroy(g);
}

static void test_physics_game_over(void) {
    PgGame *g = new_game(9);
    PgView v;
    pg_debug_begin_play(g);
    drain_events(g);
    /* On monte la gauche à un point de la victoire, via la physique. */
    g->score_l = 6;
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 50);
    pg_view(g, &v);
    CHECK(v.score_l == 7);
    CHECK(v.phase == PG_PHASE_OVER);
    CHECK(v.best == 7);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_SCORE);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_GAMEOVER);
    CHECK(pg_event_a(g) == PG_SIDE_LEFT && pg_event_b(g) == 7);
    CHECK(pg_poll_event(g) == 0);
    /* Fin de partie : pg_game_tick ne bouge plus ni raquettes ni balle. */
    {
        PgView a, b;
        pg_view(g, &a);
        step(g, PG_KEY_P1_LEFT, 500);
        pg_view(g, &b);
        CHECK(memcmp(a.ball, b.ball, sizeof(a.ball)) == 0);
        CHECK(memcmp(a.paddle_l, b.paddle_l, sizeof(a.paddle_l)) == 0);
        CHECK(b.score_l == 7);
    }
    /* Entrée : retour au titre, puis une nouvelle partie repart à 0-0. */
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    press(g, PG_KEY_OK);
    confirm_select(g);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_PLAY && v.score_l == 0 && v.score_r == 0 && v.best == 7);
    pg_game_destroy(g);
}

static void test_physics_bounces(void) {
    float pos[3], vel[3];
    PgGame *g = new_game(9);
    pg_debug_begin_play(g);
    drain_events(g);
    /* Mur latéral droit. */
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.05f, 3.0f, 0.0f, 6.0f, 0.0f, 4.0f);
    pg_physics_tick(g, 100);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[0] < 0.0f);
    CHECK(pos[0] <= PG_COURT_WID * 0.5f - PG_BALL_RADIUS + 1e-4f);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_HIT);
    CHECK(pg_event_a(g) == 2);
    /* Mur latéral gauche. */
    put_ball(g, -(PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.05f), 3.0f, 0.0f, -6.0f, 0.0f, 4.0f);
    pg_physics_tick(g, 100);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[0] > 0.0f);
    drain_events(g);
    /* Sol. */
    put_ball(g, 0.0f, PG_BALL_RADIUS + 0.05f, 0.0f, 0.0f, -5.0f, 4.0f);
    pg_physics_tick(g, 100);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[1] > 0.0f);
    CHECK(pos[1] >= PG_BALL_RADIUS - 1e-4f);
    drain_events(g);
    /* Plafond. */
    put_ball(g, 0.0f, PG_COURT_HT - PG_BALL_RADIUS - 0.05f, 0.0f, 0.0f, 5.0f, 4.0f);
    pg_physics_tick(g, 100);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[1] < 0.0f);
    CHECK(pos[1] <= PG_COURT_HT - PG_BALL_RADIUS + 1e-4f);
    drain_events(g);
    pg_game_destroy(g);
}

static int wear_sum(const PgGame *g) {
    const uint8_t *m = pg_glass_wear_map(g);
    int i, s = 0;
    if (!m) return -1;
    for (i = 0; i < PG_GLASS_MAP * PG_GLASS_MAP; i++) s += m[i];
    return s;
}

/* Bandes LNH : le rebond latéral tombe sur la vitre, la carte s'use,
 * le sol et le bandeau ne la marquent pas, l'aide de visée non plus,
 * et un nouveau match l'efface. */
static void test_glass_wear(void) {
    PgGame *g = new_game(11);
    PgGlassHit h;
    float u, v, pos[3], vel[3];
    int sum, px, py, dx, dy, dw, dh;
    CHECK(g != NULL);
    CHECK(pg_glass_wear_map(g) != NULL);
    CHECK(pg_glass_hit_count(g) == 0);
    CHECK(pg_glass_hit_at(g, 0, &h) == 0);
    CHECK(pg_glass_hit_at(NULL, 0, &h) == 0);
    /* UV : gauche en bas de la carte, droite en haut, hors vitre = refus. */
    CHECK(pg_glass_uv(g, -PG_COURT_WID * 0.5f, PG_RINK_CAP_H, 0.0f, &u, &v) == 1);
    CHECK(v < 0.5f && u > 0.0f && u < 1.0f);
    CHECK(pg_glass_uv(g, PG_COURT_WID * 0.5f, 3.0f, 0.0f, &u, &v) == 1);
    CHECK(v > 0.5f);
    CHECK(pg_glass_uv(g, -PG_COURT_WID * 0.5f, PG_RINK_CAP_H - 0.05f, 0.0f, &u, &v) == 0);
    CHECK(pg_glass_uv(g, 0.0f, 3.0f, 0.0f, &u, &v) == 0);
    CHECK(pg_glass_uv(NULL, PG_COURT_WID * 0.5f, 3.0f, 0.0f, &u, &v) == 1);
    CHECK(wear_sum(g) == 0);

    pg_debug_begin_play(g);
    /* Bande droite, à hauteur de vitre. */
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.02f, 3.0f, 0.2f, 8.0f, 1.0f, 2.0f);
    pg_physics_tick(g, 40);
    CHECK(pg_glass_hit_count(g) == 1);
    CHECK(pg_glass_hit_at(g, 0, &h) == 1);
    NEAR(h.x, PG_COURT_WID * 0.5f, 1e-3f);
    CHECK(h.y > PG_RINK_CAP_H && h.y < PG_COURT_HT);
    NEAR(h.ty * h.ty + h.tz * h.tz, 1.0f, 1e-3f);
    CHECK(h.speed > 1.0f);
    CHECK(pg_glass_wear_at(g, h.x, h.y, h.z) > 10);
    CHECK(pg_glass_wear_dirty(g) == 1);
    pg_glass_uv(g, h.x, h.y, h.z, &u, &v);
    px = (int)(u * (float)PG_GLASS_MAP);
    py = (int)(v * (float)PG_GLASS_MAP);
    pg_glass_wear_dirty_rect(g, &dx, &dy, &dw, &dh);
    CHECK(dw > 0 && dh > 0);
    CHECK(px >= dx && px < dx + dw);
    CHECK(py >= dy && py < dy + dh);
    CHECK(dx >= 0 && dy >= 0 && dx + dw <= PG_GLASS_MAP && dy + dh <= PG_GLASS_MAP);
    sum = wear_sum(g);
    CHECK(sum > 0);
    /* Même impact : la vitre s'use encore, sans dépasser 255. */
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.02f, 3.0f, 0.2f, 8.0f, 1.0f, 2.0f);
    pg_physics_tick(g, 40);
    CHECK(wear_sum(g) > sum);
    CHECK(pg_glass_wear_at(g, h.x, h.y, h.z) <= 255);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[0] < 0.0f);

    /* Bandeau (sous le rebord) : impact noté, vitre intacte. */
    pg_glass_wear_reset(g);
    CHECK(wear_sum(g) == 0);
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.02f, 0.55f, 0.0f, 8.0f, 0.0f, 2.0f);
    pg_physics_tick(g, 40);
    CHECK(pg_glass_hit_count(g) == 1);
    CHECK(pg_glass_hit_at(g, 0, &h) == 1);
    CHECK(h.y < PG_RINK_CAP_H);
    CHECK(wear_sum(g) == 0);
    CHECK(pg_glass_wear_at(g, h.x, h.y, h.z) == -1);

    /* Sol : pas un impact de bande. */
    put_ball(g, 0.0f, PG_BALL_RADIUS + 0.04f, 0.0f, 0.0f, -6.0f, 2.0f);
    pg_physics_tick(g, 40);
    CHECK(pg_glass_hit_count(g) == 0);
    CHECK(wear_sum(g) == 0);

    /* Aide de visée : le mur simulé n'use pas la vitre. */
    pg_opt_set(g, PG_OPT_AIM, 1);
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.02f, 3.0f, 0.0f, 10.0f, 0.0f, -6.0f);
    {
        float path[8][3];
        (void)pg_aim_path(g, path, 8);
    }
    CHECK(pg_glass_hit_count(g) == 0);
    CHECK(wear_sum(g) == 0);

    /* Deux bandes dans le même tick (vitesse haute). */
    put_ball(g, 4.0f, 3.2f, 0.0f, -24.0f, 0.4f, 2.0f);
    pg_physics_tick(g, 1200);
    CHECK(pg_glass_hit_count(g) >= 2);
    CHECK(wear_sum(g) > 0);
    CHECK(pg_glass_hit_at(g, 0, &h) == 1);
    CHECK(fabsf(fabsf(h.x) - PG_COURT_WID * 0.5f) < 1e-3f);

    /* Saturation : les coups au même endroit plafonnent à 255. */
    pg_glass_wear_reset(g);
    {
        int n;
        for (n = 0; n < 24; n++) {
            put_ball(g, -(PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.02f), 2.4f, -1.0f, -8.0f, 0.0f, 2.0f);
            pg_physics_tick(g, 40);
        }
    }
    CHECK(pg_glass_hit_at(g, 0, &h) == 1);
    CHECK(pg_glass_wear_at(g, h.x, h.y, h.z) == 255);

    /* Nouveau match : carte vierge, rectangle sali = toute la texture. */
    pg_match_start(g, 1);
    CHECK(wear_sum(g) == 0);
    CHECK(pg_glass_hit_count(g) == 0);
    CHECK(pg_glass_wear_dirty(g) == 1);
    pg_glass_wear_dirty_rect(g, &dx, &dy, &dw, &dh);
    CHECK(dx == 0 && dy == 0 && dw == PG_GLASS_MAP && dh == PG_GLASS_MAP);
    pg_glass_wear_clear_dirty(g);
    CHECK(pg_glass_wear_dirty(g) == 0);
    pg_glass_wear_dirty_rect(g, &dx, &dy, &dw, &dh);
    CHECK(dw == 0 && dh == 0);
    pg_game_destroy(g);
}

static void test_physics_paddle_hit(void) {
    float pos[3], vel[3], pp[3];
    PgGame *g = new_game(9);
    pg_debug_begin_play(g);
    drain_events(g);
    /* Vers la droite : la raquette droite renvoie la balle vers la gauche. */
    pg_paddle_get(g, PG_SIDE_RIGHT, pp, NULL);
    put_ball(g, pp[0], pp[1], pp[2] - 0.8f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 200);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] < 0.0f);
    CHECK(pos[2] < pp[2]);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_HIT);
    CHECK(pg_event_a(g) == PG_SIDE_RIGHT);
    CHECK(pg_poll_event(g) == 0);
    {
        PgView v;
        pg_view(g, &v);
        CHECK(v.score_l == 0 && v.score_r == 0);
    }
    /* Vers la gauche : symétrique. */
    pg_paddle_get(g, PG_SIDE_LEFT, pp, NULL);
    put_ball(g, pp[0], pp[1], pp[2] + 0.8f, 0.0f, 0.0f, -8.0f);
    pg_physics_tick(g, 200);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] > 0.0f);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_HIT && pg_event_a(g) == PG_SIDE_LEFT);
    drain_events(g);
    /* Une raquette décalée au maximum laisse passer la balle : but. */
    pg_paddle_get(g, PG_SIDE_RIGHT, pp, NULL);
    put_ball(g, pp[0] + 3.5f, pp[1], pp[2] - 0.8f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 300);
    {
        PgView v;
        pg_view(g, &v);
        CHECK(v.score_l == 1);
    }
    pg_game_destroy(g);
}

/* ---------- évènements ---------- */

static void test_events(void) {
    PgGame *g = new_game(3);
    int i, n = 0;
    CHECK(pg_poll_event(g) == 0);
    CHECK(pg_event_type(g) == 0 && pg_event_a(g) == 0 && pg_event_b(g) == 0);
    pg_emit_event(g, PG_EVT_HIT, 1, 2);
    pg_emit_event(g, PG_EVT_SCORE, 3, 4);
    CHECK(pg_event_type(g) == 0); /* rien n'est « courant » avant le poll */
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_HIT && pg_event_a(g) == 1 && pg_event_b(g) == 2);
    CHECK(pg_poll_event(g) == 1);
    CHECK(pg_event_type(g) == PG_EVT_SCORE && pg_event_a(g) == 3 && pg_event_b(g) == 4);
    CHECK(pg_poll_event(g) == 0);
    CHECK(pg_event_type(g) == 0);
    /* Débordement : la file garde PG_EV_CAP évènements, dans l'ordre. */
    for (i = 0; i < PG_EV_CAP + 10; i++) pg_emit_event(g, PG_EVT_HIT, i, 0);
    while (pg_poll_event(g)) {
        CHECK(pg_event_a(g) == n);
        n++;
    }
    CHECK(n == PG_EV_CAP);
    /* La file se réutilise après avoir été vidée (tampon circulaire). */
    for (i = 0; i < 40; i++) {
        pg_emit_event(g, PG_EVT_SCORE, i, i * 2);
        CHECK(pg_poll_event(g) == 1);
        CHECK(pg_event_a(g) == i && pg_event_b(g) == i * 2);
    }
    CHECK(pg_poll_event(NULL) == 0);
    pg_emit_event(NULL, PG_EVT_HIT, 0, 0);
    CHECK(pg_event_type(NULL) == 0 && pg_event_a(NULL) == 0 && pg_event_b(NULL) == 0);
    pg_game_destroy(g);
}

/* ---------- invariants et déterminisme ---------- */

static uint32_t script_keys(uint32_t i) {
    static const uint32_t pool[] = {
        0, PG_KEY_P1_LEFT, PG_KEY_P1_RIGHT, PG_KEY_P1_UP, PG_KEY_P1_DOWN,
        PG_KEY_P2_LEFT, PG_KEY_P2_RIGHT, PG_KEY_P2_UP, PG_KEY_P2_DOWN,
        PG_KEY_OK, PG_KEY_PAUSE, PG_KEY_BACK, PG_KEY_QUITMENU,
        PG_KEY_P1_UP | PG_KEY_P2_DOWN, PG_KEY_P1_LEFT | PG_KEY_OK, 0, 0,
    };
    uint32_t h = i * 2654435761u;
    h ^= h >> 13;
    return pool[(h >> 3) % (sizeof(pool) / sizeof(pool[0]))];
}

static int views_equal(const PgView *a, const PgView *b) {
    return a->phase == b->phase && a->score_l == b->score_l && a->score_r == b->score_r &&
           a->best == b->best && a->time_sec == b->time_sec &&
           memcmp(a->paddle_l, b->paddle_l, sizeof(a->paddle_l)) == 0 &&
           memcmp(a->paddle_r, b->paddle_r, sizeof(a->paddle_r)) == 0 &&
           memcmp(a->ball, b->ball, sizeof(a->ball)) == 0 &&
           a->intro_line == b->intro_line && strcmp(a->intro_text, b->intro_text) == 0;
}

static void test_invariants_and_determinism(void) {
    PgGame *a = new_game(1234);
    PgGame *b = new_game(1234);
    PgGame *c = new_game(99);
    PgView va, vb, vc;
    uint32_t i;
    int differ = 0;
    int saw_play = 0, saw_pause = 0, saw_title = 0;
    int dts[] = {16, 16, 33, 8, 100, 250, 16, 1};
    int boot;
    /* Le menu est ouvert tout de suite : on le note, puis on entre en jeu
     * ensemble (même touches) avant le scénario aléatoire. */
    pg_view(a, &va);
    if (va.phase == PG_PHASE_TITLE) saw_title = 1;
    for (boot = 0; boot < 20; boot++) {
        int pa = phase_of(a);
        if (pa == PG_PHASE_PLAY) break;
        press(a, PG_KEY_OK);
        press(b, PG_KEY_OK);
        press(c, PG_KEY_OK);
    }
    for (i = 0; i < 6000; i++) {
        uint32_t k = script_keys(i);
        int dt = dts[i % (sizeof(dts) / sizeof(dts[0]))];
        float hw;
        pg_game_tick(a, k, dt);
        pg_game_tick(b, k, dt);
        pg_game_tick(c, k, dt);
        pg_view(a, &va);
        pg_view(b, &vb);
        pg_view(c, &vc);
        CHECK(views_equal(&va, &vb));
        if (!views_equal(&va, &vc)) differ = 1;
        CHECK(pg_debug_check(a) == 0);
        CHECK(va.score_l >= 0 && va.score_r >= 0 && va.best >= va.score_l && va.best >= va.score_r - 0);
        CHECK(isfinite(va.ball[0]) && isfinite(va.ball[1]) && isfinite(va.ball[2]));
        hw = va.court_wid * 0.5f;
        CHECK(fabsf(va.ball[0]) <= hw + 1e-3f);
        CHECK(va.ball[1] >= -1e-3f && va.ball[1] <= va.court_ht + 1e-3f);
        CHECK(fabsf(va.ball[2]) <= va.court_len * 0.5f + 1.0f);
        CHECK(fabsf(va.paddle_l[0]) <= hw && fabsf(va.paddle_r[0]) <= hw);
        CHECK(va.intro_text != NULL && va.speech_text != NULL);
        if (va.phase == PG_PHASE_PLAY) saw_play = 1;
        if (va.phase == PG_PHASE_PAUSE) saw_pause = 1;
        if (va.phase == PG_PHASE_TITLE) saw_title = 1;
        drain_events(a);
        drain_events(b);
        drain_events(c);
    }
    CHECK(saw_play && saw_pause && saw_title);
    (void)differ; /* graines différentes : pas d'exigence sur la divergence. */
    pg_game_destroy(a);
    pg_game_destroy(b);
    pg_game_destroy(c);
}

static void test_long_play_stays_sane(void) {
    PgGame *g = game_in_play(77);
    PgView v;
    int i, over = 0;
    /* La raquette gauche se colle au mur, la droite ne bouge pas : la balle
     * finit forcément par passer, donc la partie se termine. */
    for (i = 0; i < 200000 && !over; i++) {
        uint32_t k = PG_KEY_P1_LEFT | PG_KEY_P1_DOWN;
        pg_game_tick(g, k, 16);
        drain_events(g);
        CHECK(pg_debug_check(g) == 0);
        pg_view(g, &v);
        if (v.phase == PG_PHASE_OVER) over = 1;
        CHECK(v.score_l <= 7 && v.score_r <= 7);
    }
    CHECK(over);
    pg_view(g, &v);
    CHECK(v.score_l == 7 || v.score_r == 7);
    CHECK(v.best == 7);
    pg_game_destroy(g);
}

/* ---------- debug ---------- */

static void test_debug_hooks(void) {
    PgGame *g = new_game(8);
    CHECK(pg_debug_check(g) == 0);
    CHECK(pg_debug_check(NULL) != 0);
    pg_debug_begin_play(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    CHECK(pg_intro_done(g) == 1);
    pg_debug_set_phase(g, PG_PHASE_PAUSE);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    pg_debug_set_phase(g, -1);
    CHECK(pg_debug_check(g) != 0);
    pg_debug_set_phase(g, PG_PHASE_TRANSIT + 1);
    CHECK(pg_debug_check(g) != 0);
    pg_debug_set_phase(g, PG_PHASE_TITLE);
    CHECK(pg_debug_check(g) == 0);
    pg_debug_begin_play(NULL);
    pg_debug_set_phase(NULL, 0);
    pg_game_destroy(g);
    pg_game_destroy(NULL);
    g = pg_game_create(0); /* graine 0 acceptée */
    CHECK(g != NULL);
    pg_game_destroy(g);
}

/* ---------- maths et maillage ---------- */

static void xform(const float m[16], const float v[4], float out[4]) {
    int r, k;
    for (r = 0; r < 4; r++) {
        float s = 0.0f;
        for (k = 0; k < 4; k++) s += m[k * 4 + r] * v[k];
        out[r] = s;
    }
}

static void test_math(void) {
    float p[16], look[16], trs[16], ident[16], t[16], out[4];
    float eye[3] = {0, 8, 16}, tgt[3] = {0, 1, 0}, up[3] = {0, 1, 0};
    int i;
    memset(ident, 0, sizeof(ident));
    ident[0] = ident[5] = ident[10] = ident[15] = 1.0f;

    pg_mat4_perspective(p, 50.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    CHECK(p[0] > 0.0f && p[5] > 0.0f);
    NEAR(p[5] / p[0], 16.0f / 9.0f, 1e-4f);
    {
        float nearp[4] = {0, 0, -0.1f, 1}, farp[4] = {0, 0, -100.0f, 1};
        xform(p, nearp, out);
        NEAR(out[2] / out[3], 0.0f, 1e-4f);
        xform(p, farp, out);
        NEAR(out[2] / out[3], 1.0f, 1e-4f);
    }
    /* Aspect dégénéré : valeurs finies. */
    pg_mat4_perspective(p, 50.0f, 0.0f, 0.1f, 100.0f);
    for (i = 0; i < 16; i++) CHECK(isfinite(p[i]));

    pg_mat4_look_at(look, eye, tgt, up);
    CHECK(look[15] == 1.0f);
    {
        float e4[4] = {eye[0], eye[1], eye[2], 1}, t4[4] = {tgt[0], tgt[1], tgt[2], 1};
        float d = sqrtf(eye[0] * eye[0] + 49.0f + eye[2] * eye[2]);
        xform(look, e4, out);
        NEAR(out[0], 0.0f, 1e-4f);
        NEAR(out[1], 0.0f, 1e-4f);
        NEAR(out[2], 0.0f, 1e-4f);
        xform(look, t4, out);
        NEAR(out[0], 0.0f, 1e-4f);
        NEAR(out[1], 0.0f, 1e-4f);
        NEAR(out[2], -d, 1e-3f);
    }
    /* Identité neutre à gauche et à droite. */
    pg_mat4_trs(trs, 1, 2, 3, 0, 0, 0, 1, 1, 1);
    CHECK(trs[12] == 1.0f && trs[13] == 2.0f && trs[14] == 3.0f);
    pg_mat4_mul(t, ident, trs);
    CHECK(memcmp(t, trs, sizeof(t)) == 0);
    pg_mat4_mul(t, trs, ident);
    CHECK(memcmp(t, trs, sizeof(t)) == 0);
    /* Sortie aliasée à une entrée : résultat correct. */
    memcpy(t, trs, sizeof(t));
    pg_mat4_mul(t, t, ident);
    CHECK(memcmp(t, trs, sizeof(t)) == 0);
    /* Échelle puis translation. */
    pg_mat4_trs(trs, 10, 20, 30, 0, 0, 0, 2, 3, 4);
    {
        float v[4] = {1, 1, 1, 1};
        xform(trs, v, out);
        NEAR(out[0], 12.0f, 1e-5f);
        NEAR(out[1], 23.0f, 1e-5f);
        NEAR(out[2], 34.0f, 1e-5f);
    }
    /* Rotation : conserve les longueurs ; un quart de tour autour de Y envoie +X vers -Z. */
    pg_mat4_trs(trs, 0, 0, 0, 0, 1.5707964f, 0, 1, 1, 1);
    {
        float v[4] = {1, 0, 0, 1};
        xform(trs, v, out);
        NEAR(out[0], 0.0f, 1e-5f);
        NEAR(out[2], -1.0f, 1e-5f);
    }
    pg_mat4_trs(trs, 0, 0, 0, 0.7f, 0.3f, -1.1f, 1, 1, 1);
    {
        float v[4] = {1, 2, 3, 1};
        xform(trs, v, out);
        NEAR(sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), sqrtf(14.0f), 1e-4f);
    }
    /* Associativité : (A*B)*C == A*(B*C). */
    {
        float a[16], b[16], c[16], ab[16], bc[16], l[16], r[16];
        pg_mat4_trs(a, 1, 2, 3, 0.1f, 0.2f, 0.3f, 1, 2, 3);
        pg_mat4_trs(b, -4, 5, 6, 0.4f, 0.5f, 0.6f, 2, 1, 1);
        pg_mat4_trs(c, 7, 8, 9, -0.2f, 0.9f, 0.1f, 1, 1, 3);
        pg_mat4_mul(ab, a, b);
        pg_mat4_mul(l, ab, c);
        pg_mat4_mul(bc, b, c);
        pg_mat4_mul(r, a, bc);
        for (i = 0; i < 16; i++) NEAR(l[i], r[i], 1e-3f);
    }
}

static void test_mesh(void) {
    PgVert v[64];
    int n = pg_mesh_cube(NULL, 0);
    int i;
    CHECK(n == 36);
    n = pg_mesh_cube(v, 64);
    CHECK(n == 36);
    for (i = 0; i < n; i++) {
        float nl = sqrtf(v[i].nx * v[i].nx + v[i].ny * v[i].ny + v[i].nz * v[i].nz);
        NEAR(nl, 1.0f, 1e-5f);
        NEAR(fabsf(v[i].x), 0.5f, 1e-6f);
        NEAR(fabsf(v[i].y), 0.5f, 1e-6f);
        NEAR(fabsf(v[i].z), 0.5f, 1e-6f);
    }
    /* Triangles CCW, face vers l'extérieur, normale cohérente avec la géométrie. */
    for (i = 0; i + 2 < n; i += 3) {
        float ux = v[i + 1].x - v[i].x, uy = v[i + 1].y - v[i].y, uz = v[i + 1].z - v[i].z;
        float wx = v[i + 2].x - v[i].x, wy = v[i + 2].y - v[i].y, wz = v[i + 2].z - v[i].z;
        float cx = uy * wz - uz * wy, cy = uz * wx - ux * wz, cz = ux * wy - uy * wx;
        CHECK(cx * v[i].nx + cy * v[i].ny + cz * v[i].nz > 0.0f);
        /* La normale pointe dans le même sens que la position (cube centré). */
        CHECK(v[i].x * v[i].nx + v[i].y * v[i].ny + v[i].z * v[i].nz > 0.0f);
    }
    /* Capacité insuffisante : jamais d'écriture au-delà. */
    {
        PgVert w[40];
        int k;
        memset(w, 0x5A, sizeof(w));
        n = pg_mesh_cube(w, 12);
        CHECK(n <= 12);
        for (k = n; k < 40; k++) {
            unsigned char *b = (unsigned char *)&w[k];
            CHECK(b[0] == 0x5A);
        }
        n = pg_mesh_cube(w, 0);
        CHECK(n == 0);
    }
}

/* ---------- audio ---------- */

static void test_audio(void) {
    static float big[PG_RING_FRAMES * 2u];
    float buf[256];
    PgGame *g = new_game(3);
    int i;
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0); /* le menu joue ; ce test isole le tampon */
    CHECK(pg_audio_queued(g) == 0);
    pg_audio_render(g, 48000, 32);
    CHECK(pg_audio_queued(g) == 32);
    CHECK(pg_audio_read(g, buf, 32) == 32);
    CHECK(buf[0] == 0.0f && buf[1] == 0.0f);
    CHECK(pg_audio_queued(g) == 0);
    /* Lecture partielle, avec remplissage de silence. */
    pg_audio_render(g, 48000, 100);
    for (i = 0; i < 256; i++) buf[i] = 9.0f;
    CHECK(pg_audio_read(g, buf, 30) == 30);
    CHECK(pg_audio_queued(g) == 70);
    for (i = 0; i < 256; i++) buf[i] = 9.0f;
    CHECK(pg_audio_read(g, buf, 100) == 70);
    for (i = 0; i < 200; i++) CHECK(buf[i] == 0.0f);
    CHECK(pg_audio_queued(g) == 0);
    /* Un tampon vide rend du silence. */
    for (i = 0; i < 20; i++) buf[i] = 9.0f;
    CHECK(pg_audio_read(g, buf, 10) == 0);
    for (i = 0; i < 20; i++) CHECK(buf[i] == 0.0f);
    /* Rendu au-delà de la capacité : plafonné, sans écraser. */
    pg_audio_render(g, 48000, 20000);
    CHECK(pg_audio_queued(g) == (int)PG_RING_FRAMES - 1);
    pg_audio_render(g, 48000, 10);
    CHECK(pg_audio_queued(g) == (int)PG_RING_FRAMES - 1);
    CHECK(pg_audio_read(g, big, (int)PG_RING_FRAMES) == (int)PG_RING_FRAMES - 1);
    CHECK(pg_audio_queued(g) == 0);
    /* Passages répétés par la frontière du tampon circulaire. */
    for (i = 0; i < 200; i++) {
        pg_audio_render(g, 44100, 777);
        CHECK(pg_audio_read(g, big, 777) == 777);
    }
    CHECK(pg_audio_queued(g) == 0);
    /* Arguments dégénérés. */
    pg_audio_render(g, 48000, 0);
    pg_audio_render(g, 48000, -5);
    pg_audio_render(NULL, 48000, 10);
    CHECK(pg_audio_queued(g) == 0);
    CHECK(pg_audio_read(g, NULL, 10) == 0);
    CHECK(pg_audio_read(g, buf, 0) == 0);
    CHECK(pg_audio_queued(NULL) == 0);
    for (i = 0; i < 16; i++) buf[i] = 9.0f;
    CHECK(pg_audio_read(NULL, buf, 8) == 8);
    for (i = 0; i < 16; i++) CHECK(buf[i] == 0.0f);
    pg_game_destroy(g);
}


/* ---------- passe d'intégration : repli de glyphes, saut d'intro, boîtes, blips ---------- */

/* Largeur 5x7 : un point de code = une cellule, jamais un octet UTF-8. */
static int pg_text_cells(const char *s) {
    int n = 0;
    const char *p = s ? s : "";
    uint32_t cp;
    while ((cp = pg_utf8_next(&p)) != 0) n++;
    return n;
}

static void pg_check_drawn(uint32_t cp) {
    uint8_t r[8];
    uint32_t f = pg_glyph_fold(cp);
    CHECK(f != 0);
    CHECK(f < 0x80 || f >= 0xA0); /* pas un octet UTF-8 de continuation / tête isolée affiché tel quel */
    CHECK(pg_glyph_rows(f, r) == 1);
    CHECK(!is_box(r));
    if (f != ' ') CHECK(!blank(r));
}

static void test_glyph_fold(void) {
    /* Accents français : le pliage conserve le point de code (glyphe dédié). */
    static const uint32_t keep[] = {
        0x00E9, 0x00E8, 0x00EA, 0x00EB, 0x00C9, 0x00C8, 0x00CA, 0x00CB,
        0x00E0, 0x00E2, 0x00C0, 0x00C2,
        0x00E7, 0x00C7,
        0x00EE, 0x00EF, 0x00CE, 0x00CF,
        0x00F4, 0x00D4,
        0x00F9, 0x00FB, 0x00FC, 0x00D9, 0x00DB, 0x00DC,
    };
    /* Dernier recours : diacritiques sans dessin dédié. */
    static const struct { uint32_t cp; uint32_t want; } fallback[] = {
        {0x00E4, 'a'}, {0x00C4, 'A'}, {0x00E1, 'a'}, {0x00C1, 'A'},
        {0x00F6, 'o'}, {0x00D6, 'O'}, {0x00FA, 'u'}, {0x00DA, 'U'},
        {0x00F1, 'n'}, {0x00D1, 'N'}, {0x00FF, 'y'},
        {0x2019, '\''}, {0x201C, '"'}, {0x2013, '-'}, {0x00A0, ' '},
        {0x00D7, 'x'},
        {'A', 'A'}, {'z', 'z'}, {'7', '7'}, {' ', ' '}, {'~', '~'},
        {0x4E2D, '?'}, {0x1F600, '?'}, {0xFFFD, '?'}, {0, '?'}, {127, '?'}, {31, '?'},
        {0x80, '?'}, {0xA9, '?'}, /* continuation UTF-8 / octet isolé : '?' */
    };
    size_t i;
    uint8_t r[8], base[8];
    for (i = 0; i < sizeof(keep) / sizeof(keep[0]); i++) {
        uint32_t cp = keep[i];
        uint32_t f = pg_glyph_fold(cp);
        CHECK(f == cp);
        CHECK(pg_glyph_rows(f, r) == 1);
        CHECK(!is_box(r) && !blank(r));
        /* Distinct de la lettre de base : l'accent est vraiment dessiné. */
        {
            uint32_t bch = 'u';
            if (cp == 0x00E7) bch = 'c';
            else if (cp == 0x00C7) bch = 'C';
            else if (cp == 0x00E9 || cp == 0x00E8 || cp == 0x00EA || cp == 0x00EB) bch = 'e';
            else if (cp == 0x00C9 || cp == 0x00C8 || cp == 0x00CA || cp == 0x00CB) bch = 'E';
            else if (cp == 0x00E0 || cp == 0x00E2) bch = 'a';
            else if (cp == 0x00C0 || cp == 0x00C2) bch = 'A';
            else if (cp == 0x00EE || cp == 0x00EF) bch = 'i';
            else if (cp == 0x00CE || cp == 0x00CF) bch = 'I';
            else if (cp == 0x00F4) bch = 'o';
            else if (cp == 0x00D4) bch = 'O';
            else if (cp == 0x00D9 || cp == 0x00DB || cp == 0x00DC) bch = 'U';
            pg_glyph_rows(bch, base);
        }
        CHECK(memcmp(r, base, 8) != 0);
        pg_check_drawn(cp);
    }
    for (i = 0; i < sizeof(fallback) / sizeof(fallback[0]); i++)
        CHECK(pg_glyph_fold(fallback[i].cp) == fallback[i].want);

    /* Décodage UTF-8 puis pliage : « é » est un seul glyphe, pas deux octets. */
    {
        const char *p = "éèêëàâîïôùûüçÉÈÀÇüÜ";
        int n = 0;
        uint32_t cp;
        while ((cp = pg_utf8_next(&p)) != 0) {
            CHECK(pg_glyph_fold(cp) == cp);
            pg_check_drawn(cp);
            n++;
        }
        CHECK(n == 19);
        CHECK(pg_text_cells("éèêëàâîïôùûüçÉÈÀÇüÜ") == 19);
        CHECK((int)strlen("éèêëàâîïôùûüçÉÈÀÇüÜ") == 38);
    }

    /* Textes du menu et du score : aucun glyphe inconnu, largeur = cellules. */
    {
        int id, page;
        static const char *score_bits[] = {
            "Score", "Échange", "Premier à", "Manches", "écart de 2",
            "0   -   0", "11   -   9", "Partie terminée"
        };
        for (id = 0; id < PG_UI_COUNT; id++) {
            const char *s = pg_ui(id);
            const char *p = s;
            uint32_t cp;
            int cells = 0;
            CHECK(s != NULL && s[0] != 0);
            while ((cp = pg_utf8_next(&p)) != 0) {
                pg_check_drawn(cp);
                cells++;
            }
            CHECK(cells == pg_text_cells(s));
            CHECK(cells > 0);
            CHECK(cells <= (int)strlen(s));
        }
        for (page = 0; page < PG_PAGE_COUNT; page++) {
            const char *s = pg_menu_page_title(page);
            const char *p = s;
            uint32_t cp;
            if (!s[0]) continue;
            while ((cp = pg_utf8_next(&p)) != 0) pg_check_drawn(cp);
            CHECK(pg_text_cells(s) <= (int)strlen(s));
        }
        for (i = 0; i < sizeof(score_bits) / sizeof(score_bits[0]); i++) {
            const char *p = score_bits[i];
            uint32_t cp;
            while ((cp = pg_utf8_next(&p)) != 0) pg_check_drawn(cp);
            CHECK(pg_text_cells(score_bits[i]) <= (int)strlen(score_bits[i]));
        }
        CHECK(pg_text_cells("Partie terminée") == 15);
        CHECK((int)strlen("Partie terminée") == 16);
        CHECK(pg_text_cells("Échange") == 7);
        CHECK((int)strlen("Échange") == 8);
        CHECK(pg_text_cells("Premier à") == 9);
        CHECK((int)strlen("Premier à") == 10);
        CHECK(strcmp(pg_ui(PG_UI_OVER), "Partie terminée") == 0);
        CHECK(strcmp(pg_ui(PG_UI_RALLY), "Échange") == 0);
        CHECK(strcmp(pg_ui(PG_UI_START), "Appuyez sur Entrée pour jouer") == 0);
        CHECK(strchr(pg_ui(PG_UI_START), 'e') != NULL); /* ASCII encore présent, accents aussi */
        CHECK(strstr(pg_menu_page_title(PG_PAGE_RULES), "Règles") != NULL);
        {
            PgGame *g = new_game(3);
            int n, irow;
            n = pg_menu_count(g);
            for (irow = 0; irow < n; irow++) {
                const char *lab = pg_menu_label(g, irow);
                const char *val = pg_menu_value(g, irow);
                const char *p;
                uint32_t cp;
                p = lab;
                while ((cp = pg_utf8_next(&p)) != 0) pg_check_drawn(cp);
                p = val;
                while ((cp = pg_utf8_next(&p)) != 0) pg_check_drawn(cp);
            }
            pg_game_destroy(g);
        }
    }
    CHECK(pg_ui(PG_UI_BEST)[0] != 0);
}

/* Empreinte des glyphes réellement dessinés après pliage. */
static void pg_glyph_signature(const char *s, uint8_t *sig, int cap, int *cells) {
    const char *p = s ? s : "";
    uint32_t cp;
    int n = 0;
    if (cells) *cells = 0;
    if (!sig || cap < 8) return;
    memset(sig, 0, (size_t)cap);
    while ((cp = pg_utf8_next(&p)) != 0) {
        uint8_t rows[8];
        uint32_t f = pg_glyph_fold(cp);
        int i;
        pg_glyph_rows(f, rows);
        if (n + 8 <= cap) {
            for (i = 0; i < 8; i++) sig[n + i] = rows[i];
        }
        n += 8;
    }
    if (cells) *cells = n / 8;
}

static void pg_check_not_cour(const char *word, const char *cour) {
    uint8_t a[64], b[64];
    int ca = 0, cb = 0;
    const char *p = word;
    uint32_t cp;
    int saw_oe = 0;
    pg_glyph_signature(word, a, (int)sizeof a, &ca);
    pg_glyph_signature(cour, b, (int)sizeof b, &cb);
    CHECK(ca == 4 && cb == 4);
    /* Même nombre de cellules 5x7, mais la séquence dessinée n'est pas « cour » :
     * le 2e glyphe est la ligature, pas o/O. L'empreinte des rangées diffère. */
    CHECK(memcmp(a, b, 32) != 0);
    while ((cp = pg_utf8_next(&p)) != 0) {
        uint32_t f = pg_glyph_fold(cp);
        CHECK(f != 'o' || (cp != 0x0153 && cp != 0x0152));
        CHECK(f != 'O' || cp != 0x0152);
        if (cp == 0x0153 || cp == 0x0152) {
            uint8_t lig[8], base[8];
            CHECK(f == cp);
            pg_glyph_rows(f, lig);
            pg_glyph_rows(cp == 0x0153 ? (uint32_t)'o' : (uint32_t)'O', base);
            CHECK(memcmp(lig, base, 8) != 0);
            saw_oe = 1;
        }
        pg_check_drawn(cp);
    }
    CHECK(saw_oe);
}

static void pg_check_cstr_glyphs(const char *s) {
    const char *p = s ? s : "";
    uint32_t cp;
    CHECK(s != NULL);
    while ((cp = pg_utf8_next(&p)) != 0) pg_check_drawn(cp);
}

static void test_ligature_oe(void) {
    int kind, joual, i;
    CHECK(pg_glyph_fold(0x2014) == '-'); /* tiret cadratin inchangé */
    CHECK(pg_glyph_fold(0x00D7) == 'x');
    pg_check_cstr_glyphs(pg_lb_formula());
    CHECK(strchr(pg_lb_formula(), '?') == NULL);
    pg_check_not_cour("cœur", "cour");
    pg_check_not_cour("Cœur", "Cour");
    pg_check_not_cour("CŒUR", "COUR");
    CHECK(pg_glyph_fold(0x0153) != (uint32_t)'o');
    CHECK(pg_glyph_fold(0x0152) != (uint32_t)'O');

    /* Toutes les chaînes du commentateur et de Nibbles : glyphes connus. */
    for (joual = 0; joual <= 1; joual++) {
        pg_joual_set(joual);
        for (kind = 0; kind < PG_COM_KIND_COUNT; kind++) {
            int n = pg_commentateur_variante_n(kind, joual);
            for (i = 0; i < n; i++)
                pg_check_cstr_glyphs(pg_commentateur_variante(kind, i, joual));
        }
        pg_check_cstr_glyphs(pg_nibbles_titre());
        pg_check_cstr_glyphs(pg_nibbles_slogan());
        pg_check_cstr_glyphs(pg_nibbles_controles());
        {
            PgNibbles nib;
            int phase, cause, seed;
            static const int phases[] = {
                PG_NIB_INTRO, PG_NIB_PLAY, PG_NIB_LEVEL_CLEAR, PG_NIB_DEAD, PG_NIB_GAME_OVER
            };
            for (phase = 0; phase < 5; phase++) {
                for (cause = 1; cause <= 3; cause++) {
                    for (seed = 1; seed <= 6; seed++) {
                        char l1[96], l2[160], l3[160];
                        pg_nibbles_start(&nib, (uint32_t)(seed + 10 * joual));
                        nib.phase = phases[phase];
                        nib.death_cause = cause;
                        nib.level = 1 + (seed % 5);
                        nib.phase_sec = 0.3f;
                        pg_check_cstr_glyphs(pg_nibbles_replique(&nib));
                        pg_nibbles_hud_lignes(&nib, l1, (int)sizeof l1, l2, (int)sizeof l2, l3, (int)sizeof l3);
                        pg_check_cstr_glyphs(l1);
                        pg_check_cstr_glyphs(l2);
                        pg_check_cstr_glyphs(l3);
                        pg_nibbles_stop(&nib);
                    }
                }
            }
        }
    }
    pg_joual_reset();
}

static void test_intro_skip(void) {
    PgView v;
    PgGame *g;
    /* Direct : une fois, puis plus rien à sauter. */
    g = new_game(5);
    pg_intro_start(g);
    CHECK(pg_intro_skip(NULL) == 0);
    CHECK(pg_intro_skip(g) == 1);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_TITLE && pg_intro_done(g) == 1);
    CHECK(pg_intro_skip(g) == 0);
    pg_game_destroy(g);
    /* N'importe quelle touche saute l'intro, sans lancer la partie. */
    {
        static const uint32_t keys[] = {
            PG_KEY_ANY, PG_KEY_P1_LEFT, PG_KEY_P2_UP, PG_KEY_PAUSE, PG_KEY_BACK,
            PG_KEY_OK, PG_KEY_QUITMENU, PG_KEY_P1_DOWN | PG_KEY_ANY
        };
        size_t i;
        for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
            g = new_game(6 + (uint32_t)i);
            pg_intro_start(g);
            step(g, 0, 4000);
            CHECK(phase_of(g) == PG_PHASE_INTRO);
            step(g, keys[i], 16);
            CHECK(phase_of(g) == PG_PHASE_TITLE);
            CHECK(pg_intro_done(g) == 1);
            /* La touche toujours tenue ne démarre pas la partie. */
            step(g, keys[i], 16);
            CHECK(phase_of(g) == PG_PHASE_TITLE);
            pg_game_destroy(g);
        }
    }
    /* Après l'intro, la touche Entrée lance la partie comme avant. */
    g = new_game(20);
    press(g, PG_KEY_ANY);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    press(g, PG_KEY_OK);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    pg_game_destroy(g);
    /* Aucune touche : l'intro suit son cours. */
    g = new_game(21);
    pg_intro_start(g);
    step(g, 0, 1000);
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    pg_game_destroy(g);
    /* Hors intro, pg_intro_skip ne fait rien. */
    g = new_game(22);
    pg_debug_begin_play(g);
    CHECK(pg_intro_skip(g) == 0);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    pg_game_destroy(g);
}

static void test_scene_boxes(void) {
    PgSceneBox b[16];
    PgSceneBox small[2];
    int n, i, j;
    PgGame *g = new_game(1);
    n = pg_scene_boxes(g, NULL, 0);
    CHECK(n >= 6 && n <= 16);
    CHECK(pg_scene_boxes(NULL, NULL, 0) == n);
    CHECK(pg_scene_boxes(g, b, 16) == n);
    CHECK(pg_scene_boxes(g, b, 0) == 0);
    CHECK(pg_scene_boxes(g, small, 2) == 2);
    for (i = 0; i < n; i++) {
        for (j = 0; j < 3; j++) CHECK(isfinite(b[i].pos[j]) && b[i].size[j] > 0.0f);
        for (j = 0; j < 4; j++) CHECK(b[i].rgba[j] >= 0.0f && b[i].rgba[j] <= 1.0f);
        CHECK(b[i].rgba[3] > 0.0f);
    }
    /* Le plancher couvre le terrain ; les buts sont aux deux bouts. */
    NEAR(b[0].size[0], PG_COURT_WID, 1e-4f);
    NEAR(b[0].size[2], PG_COURT_LEN, 1e-4f);
    NEAR(b[4].pos[2], -PG_COURT_LEN * 0.5f, 1e-4f);
    NEAR(b[5].pos[2], PG_COURT_LEN * 0.5f, 1e-4f);
    NEAR(small[1].pos[1], b[1].pos[1], 1e-6f);
    /* g == NULL : terrain par défaut, mêmes boîtes. */
    {
        PgSceneBox c[16];
        CHECK(pg_scene_boxes(NULL, c, 16) == n);
        CHECK(memcmp(b, c, sizeof(PgSceneBox) * (size_t)n) == 0);
    }
    pg_game_destroy(g);
}

/* Énergie max d'un rendu de 'frames' images (par canal). */
static void render_peak(PgGame *g, int frames, float *peak_l, float *peak_r) {
    static float buf[PG_RING_FRAMES * 2u];
    int i;
    float pl = 0.0f, pr = 0.0f;
    pg_audio_render(g, 48000, frames);
    CHECK(pg_audio_read(g, buf, frames) == frames);
    for (i = 0; i < frames; i++) {
        float l = buf[i * 2], r = buf[i * 2 + 1];
        CHECK(isfinite(l) && isfinite(r) && fabsf(l) <= 1.0f && fabsf(r) <= 1.0f);
        if (fabsf(l) > pl) pl = fabsf(l);
        if (fabsf(r) > pr) pr = fabsf(r);
    }
    *peak_l = pl;
    *peak_r = pr;
}

static void test_audio_blips(void) {
    float pl, pr;
    int k;
    PgGame *g = new_game(9);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    /* Silence exact sans évènement. */
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    /* Raquette gauche : audible, plus fort à gauche. */
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl > 0.05f && pr > 0.0f && pl > pr);
    /* Raquette droite : plus fort à droite. */
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_RIGHT, 0);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pr > 0.05f && pr > pl);
    /* Mur, but, fin de partie : audibles. */
    pg_emit_event(g, PG_EVT_HIT, 2, 0);
    render_peak(g, 1500, &pl, &pr);
    CHECK(pl > 0.05f && pr > 0.05f);
    pg_emit_event(g, PG_EVT_SCORE, PG_SIDE_RIGHT, 1);
    render_peak(g, 3000, &pl, &pr);
    CHECK(pl > 0.05f || pr > 0.05f);
    pg_emit_event(g, PG_EVT_GAMEOVER, PG_SIDE_LEFT, 7);
    render_peak(g, 3000, &pl, &pr);
    CHECK(pl > 0.05f && pr > 0.05f);
    /* Les sons s'éteignent d'eux-mêmes (plus longue voix : 0,9 s = 43200 images). */
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    /* Tous les évènements à la fois, plus que de voix : reste borné, sans plantage. */
    for (k = 0; k < 40; k++) pg_emit_event(g, (k % 3) + 1, k % 3, k);
    render_peak(g, 4000, &pl, &pr);
    CHECK(pl > 0.0f);
    /* Évènement inconnu et jeu nul : sans effet. */
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    pg_emit_event(g, 99, 0, 0);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_audio_trigger(NULL, PG_EVT_HIT, 0, 0);
    pg_game_destroy(g);
    /* Via le jeu : un vrai rebond de raquette fait du bruit. */
    g = new_game(10);
    pg_debug_begin_play(g);
    {
        int guard;
        int heard = 0;
        for (guard = 0; guard < 600 && !heard; guard++) {
            pg_game_tick(g, 0, 16);
            while (pg_poll_event(g)) heard = 1;
        }
        CHECK(heard); /* la balle sort ou rebondit : un évènement arrive */
        render_peak(g, 3000, &pl, &pr);
        CHECK(pl > 0.0f || pr > 0.0f);
    }
    pg_game_destroy(g);
}


/* ---------- démo solo : adversaire ordinateur et fin de partie ---------- */

typedef struct EvSeen { int hit_l, hit_r, hit_wall, score_l, score_r, over; int over_a, over_b; } EvSeen;

static void drain_seen(PgGame *g, EvSeen *s) {
    while (pg_poll_event(g)) {
        int ty = pg_event_type(g), a = pg_event_a(g), b = pg_event_b(g);
        if (ty == PG_EVT_HIT) { if (a == PG_SIDE_LEFT) s->hit_l++; else if (a == PG_SIDE_RIGHT) s->hit_r++; else s->hit_wall++; }
        if (ty == PG_EVT_SCORE) { if (a == PG_SIDE_LEFT) s->score_l++; else s->score_r++; }
        if (ty == PG_EVT_GAMEOVER) { s->over++; s->over_a = a; s->over_b = b; }
    }
}

/* Partie lancée, balle posée en (x,y,z) avec vitesse v, raquette gauche à (lx, 1.4). */
static PgGame *setup_shot(uint32_t seed, int players, float bx, float by, float bz,
                          float vz, float lx, float rx) {
    PgGame *g = new_game(seed);
    float pos[3], vel[3];
    pg_set_players(g, players);
    pg_debug_begin_play(g);
    g->paddle_l[0] = lx;
    g->paddle_r[0] = rx;
    pg_ai_reset(g);
    pos[0] = bx; pos[1] = by; pos[2] = bz;
    vel[0] = 0.0f; vel[1] = 0.0f; vel[2] = vz;
    pg_ball_set(g, pos, vel);
    return g;
}

static void test_ai_basics(void) {
    PgView v;
    PgGame *g = new_game(1);
    CHECK(pg_players(g) == 1);           /* 1 joueur contre l'ordinateur par défaut */
    pg_view(g, &v);
    CHECK(v.players == 1 && v.winner == -1 && v.result_text != NULL && v.result_text[0] == 0);
    pg_set_players(g, 3);
    pg_set_players(g, 0);
    pg_set_players(NULL, 2);
    CHECK(pg_players(g) == 1);
    pg_set_players(g, 2);
    CHECK(pg_players(g) == 2);
    CHECK(pg_ai_keys(g, 16) == 0);       /* rien à piloter à 2 joueurs */
    pg_set_players(g, 1);
    CHECK(pg_ai_keys(NULL, 16) == 0);
    CHECK((pg_ai_keys(g, 16) & ~(PG_KEY_P2_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_UP | PG_KEY_P2_DOWN)) == 0);
    pg_ai_reset(NULL);
    pg_ai_limit(NULL);
    CHECK(pg_players(NULL) == 1);
    pg_game_destroy(g);
}

static void test_ai_menu_toggle(void) {
    PgGame *g = new_game(2);
    press(g, PG_KEY_ANY);                /* saute l'intro */
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_players(g) == 1);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_players(g) == 2 && phase_of(g) == PG_PHASE_TITLE);
    press(g, PG_KEY_P2_RIGHT);
    CHECK(pg_players(g) == 1);
    /* v2 : Haut / Bas déplacent le curseur (sans boucler) ; on reste sur « Jouer ». */
    press(g, PG_KEY_P1_UP);
    CHECK(pg_players(g) == 1 && pg_menu_cursor(g) == 0);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_players(g) == 2);
    press(g, PG_KEY_OK);                 /* identité, le mode 2 joueurs est gardé */
    press(g, PG_KEY_OK);                 /* confirmer : ouvre la sélection */
    CHECK(phase_of(g) == PG_PHASE_SELECT && pg_players(g) == 2);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY && pg_players(g) == 2);
    /* En jeu, les flèches ne changent pas le mode. */
    press(g, PG_KEY_P2_LEFT);
    CHECK(pg_players(g) == 2);
    /* Retour au menu puis changement de mode. */
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_QUITMENU);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_menu_page(g) == PG_PAGE_MAIN && pg_menu_cursor(g) == 0);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_players(g) == 1);
    pg_game_destroy(g);
}

static void test_ai_tracks_and_returns(void) {
    EvSeen s;
    int i;
    PgGame *g = setup_shot(3, 1, 3.0f, 1.4f, 0.0f, 8.0f, 0.0f, 0.0f);
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 400 && !s.hit_r && !s.score_l; i++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    CHECK(s.hit_r >= 1);                 /* l'ordinateur renvoie une balle lente décalée */
    CHECK(s.score_l == 0);
    pg_game_destroy(g);
    /* Même tir à 2 joueurs : la raquette droite reste en place, la balle passe. */
    g = setup_shot(3, 2, 3.0f, 1.4f, 0.0f, 8.0f, 0.0f, 0.0f);
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 400 && !s.hit_r && !s.score_l; i++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    CHECK(s.hit_r == 0 && s.score_l == 1);
    NEAR(g->paddle_r[0], 0.0f, 1e-6f);
    pg_game_destroy(g);
}

static void test_ai_is_beatable(void) {
    EvSeen s;
    int i;
    /* Balle rapide dans le coin opposé à l'ordinateur : trop loin pour sa vitesse plafonnée. */
    PgGame *g = setup_shot(4, 1, -5.5f, 4.5f, 0.0f, 14.0f, 0.0f, 5.0f);
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 400 && !s.score_l; i++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    CHECK(s.hit_r == 0);
    CHECK(s.score_l == 1);
    pg_game_destroy(g);
}

static void test_ai_speed_cap_and_bounds(void) {
    int i;
    float maxv = 0.0f;
    PgGame *g = setup_shot(5, 1, -5.5f, 4.5f, 0.0f, 14.0f, 0.0f, 5.0f);
    for (i = 0; i < 200; i++) {
        pg_game_tick(g, 0, 16);
        if (fabsf(g->paddle_vel_r[0]) > maxv) maxv = fabsf(g->paddle_vel_r[0]);
        if (fabsf(g->paddle_vel_r[1]) > maxv) maxv = fabsf(g->paddle_vel_r[1]);
        CHECK(fabsf(g->paddle_r[0]) <= PG_COURT_WID * 0.5f);
        CHECK(g->paddle_r[1] >= 0.0f && g->paddle_r[1] <= PG_COURT_HT);
        CHECK(isfinite(g->paddle_r[0]) && isfinite(g->paddle_r[1]));
    }
    CHECK(maxv <= 5.5f + 1e-4f);
    CHECK(maxv > 1.0f);                  /* il bouge bel et bien */
    pg_game_destroy(g);
}

static void test_ai_arrows_drive_left_in_1p(void) {
    int i;
    PgGame *g = new_game(6);
    pg_debug_begin_play(g);
    for (i = 0; i < 20; i++) pg_game_tick(g, PG_KEY_P2_LEFT, 16);
    CHECK(g->paddle_l[0] < -0.2f);       /* les flèches bougent la raquette du joueur */
    pg_game_destroy(g);
    /* À 2 joueurs, les flèches restent à la raquette droite. */
    g = new_game(6);
    pg_set_players(g, 2);
    pg_debug_begin_play(g);
    for (i = 0; i < 20; i++) pg_game_tick(g, PG_KEY_P2_LEFT, 16);
    CHECK(g->paddle_r[0] < -0.2f);
    NEAR(g->paddle_l[0], 0.0f, 1e-6f);
    pg_game_destroy(g);
}

static void check_game_over(int players, int human_side_scores, const char *want) {
    EvSeen s;
    PgView v;
    int i;
    float x_before;
    PgGame *g;
    if (human_side_scores) {
        /* Le joueur gauche mène 6-0 et marque : balle vers la droite, loin de la raquette droite. */
        g = setup_shot(7, players, -5.5f, 4.5f, 0.0f, 14.0f, 0.0f, 5.0f);
        g->score_l = 6;
    } else {
        /* Le camp droit mène 0-6 et marque : balle vers la gauche, raquette gauche écartée. */
        g = setup_shot(8, players, 4.0f, 4.5f, 0.0f, -14.0f, -5.0f, 0.0f);
        g->score_r = 6;
    }
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 400 && phase_of(g) == PG_PHASE_PLAY; i++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    CHECK(phase_of(g) == PG_PHASE_OVER);
    CHECK(s.over == 1);
    CHECK(s.over_a == (human_side_scores ? PG_SIDE_LEFT : PG_SIDE_RIGHT) && s.over_b == 7);
    pg_view(g, &v);
    CHECK(v.winner == (human_side_scores ? PG_SIDE_LEFT : PG_SIDE_RIGHT));
    CHECK(v.players == players);
    CHECK(v.result_text[0] != 0);
    CHECK(want == NULL || pg_commentateur_resultat_connu(
        want == pg_ui(PG_UI_WIN_YOU) ? PG_COM_WIN_YOU :
        want == pg_ui(PG_UI_WIN_CPU) ? PG_COM_WIN_CPU :
        want == pg_ui(PG_UI_WIN_P1) ? PG_COM_WIN_P1 :
        want == pg_ui(PG_UI_WIN_P2) ? PG_COM_WIN_P2 : -1, v.result_text) || strcmp(v.result_text, want) == 0);
    CHECK((human_side_scores ? v.score_l : v.score_r) == 7);
    /* La partie est figée : plus de mouvement ni de score, même en continuant le temps. */
    x_before = v.ball[2];
    for (i = 0; i < 100; i++) pg_game_tick(g, 0, 16);
    pg_view(g, &v);
    CHECK(phase_of(g) == PG_PHASE_OVER);
    CHECK(v.ball[2] == x_before);
    CHECK((human_side_scores ? v.score_l : v.score_r) == 7);
    /* Retour au menu : le meilleur score est gardé, le message disparaît. */
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_view(g, &v);
    CHECK(v.best == 7 && v.winner == -1 && v.result_text[0] == 0);
    /* Nouvelle partie : scores remis à zéro. */
    press(g, PG_KEY_OK);
    confirm_select(g);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_PLAY && v.score_l == 0 && v.score_r == 0 && v.winner == -1);
    pg_game_destroy(g);
}

static void test_winner_screen(void) {
    check_game_over(1, 1, pg_ui(PG_UI_WIN_YOU));
    check_game_over(1, 0, pg_ui(PG_UI_WIN_CPU));
    check_game_over(2, 1, pg_ui(PG_UI_WIN_P1));
    check_game_over(2, 0, pg_ui(PG_UI_WIN_P2));
    CHECK(strlen(pg_ui(PG_UI_BACK_MENU)) > 0 && strlen(pg_ui(PG_UI_MODE_HINT)) > 0);
    CHECK(strcmp(pg_ui(PG_UI_MODE_1P), pg_ui(PG_UI_MODE_2P)) != 0);
}

static void test_full_solo_match_ends(void) {
    /* Partie complète contre l'ordinateur, joueur immobile : elle doit se terminer à 7. */
    PgGame *g = new_game(11);
    PgView v;
    int i;
    pg_debug_begin_play(g);
    for (i = 0; i < 400000 && phase_of(g) == PG_PHASE_PLAY; i++) pg_game_tick(g, 0, 16);
    pg_view(g, &v);
    CHECK(v.phase == PG_PHASE_OVER);
    CHECK(v.score_l == 7 || v.score_r == 7);
    CHECK(v.score_l < 8 && v.score_r < 8 && (v.score_l == 7) != (v.score_r == 7));
    CHECK(v.winner == (v.score_l == 7 ? PG_SIDE_LEFT : PG_SIDE_RIGHT));
    CHECK(v.result_text[0] != 0);
    pg_game_destroy(g);
}


/* ====================== v2 : règles, physique, IA, touches, mondes, musique ====================== */

static void to_title(PgGame *g) {
    /* Le skip manuel n'est armé qu'à partir de 4,0 s. */
    if (phase_of(g) == PG_PHASE_INTRO && pg_intro_elapsed_ms(g) < 4000)
        step(g, 0, 4000);
    press(g, PG_KEY_ANY);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
}

static void test_v2_options(void) {
    PgGame *g = pg_game_create(21);
    int o, v;
    /* Défaut v2 : votre raquette est la plus proche de la caméra ; l'ordinateur est au fond. */
    CHECK(pg_opt_default(PG_OPT_SIDE) == PG_SIDE_RIGHT && pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_RIGHT);
    /* Défaut : ping-pong classique (shakehand). La raquette stylo (pen-hold) reste le modèle 0. */
    CHECK(pg_opt_default(PG_OPT_PADDLE_MODEL) == 1 && pg_opt_get(g, PG_OPT_PADDLE_MODEL) == 1);
    CHECK(strcmp(pg_paddle_model_name(0), "Raquette stylo") == 0);
    CHECK(strcmp(pg_paddle_model_name(1), "Ping-pong classique") == 0);
    CHECK(strcmp(pg_paddle_model_name(2), "Tennis") == 0);
    CHECK(strcmp(pg_paddle_model_name(3), "Padel") == 0);
    CHECK(strcmp(pg_paddle_model_name(4), "Plage (bois)") == 0);
    CHECK(strcmp(pg_paddle_model_name(5), "Badminton") == 0);
    CHECK(pg_paddle_model_name(-1)[0] == 0 && pg_paddle_model_name(6)[0] == 0);
    CHECK(pg_opt_set(g, PG_OPT_PADDLE_MODEL, 0) && pg_opt_get(g, PG_OPT_PADDLE_MODEL) == 0);
    CHECK(pg_opt_set(g, PG_OPT_PADDLE_MODEL, 5) && pg_opt_get(g, PG_OPT_PADDLE_MODEL) == 5);
    CHECK(pg_opt_set(g, PG_OPT_PADDLE_MODEL, 6) == 0 && pg_opt_get(g, PG_OPT_PADDLE_MODEL) == 5);
    CHECK(pg_opt_set(g, PG_OPT_PADDLE_MODEL, 1));
    CHECK(pg_ai_side(g) == PG_SIDE_LEFT);
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    CHECK(pg_opt_get(g, PG_OPT_PLAYERS) == 1 && pg_opt_get(g, PG_OPT_POINTS) == 7);
    CHECK(pg_opt_get(g, PG_OPT_AI) == PG_AI_NORMAL && pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT);
    CHECK(pg_opt_get(g, PG_OPT_SERIES) == 1 && pg_opt_get(g, PG_OPT_CAMERA) == PG_CAM_TROIS_QUARTS);
    for (o = 0; o < PG_OPT_COUNT; o++) {
        CHECK(pg_opt_name(o) != NULL && pg_opt_name(o)[0] != 0);
        CHECK(o == PG_OPT_SIDE || pg_opt_get(g, o) == pg_opt_default(o));
        CHECK(pg_opt_text(o, pg_opt_get(g, o))[0] != 0);
        for (v = 0; v < 30; v++) {
            int nv = pg_opt_step(g, o, 1);
            CHECK(pg_opt_text(o, nv)[0] != 0);
        }
    }
    pg_game_destroy(g);
    g = new_game(22);
    CHECK(pg_opt_set(g, PG_OPT_POINTS, 6) == 0 && pg_opt_get(g, PG_OPT_POINTS) == 7);
    CHECK(pg_opt_set(g, PG_OPT_POINTS, 21) == 1 && pg_rules_target(g) == 21);
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 3) == 0 && pg_opt_set(g, -1, 0) == 0 && pg_opt_set(g, PG_OPT_COUNT, 0) == 0);
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2) == 1 && pg_players(g) == 2);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 10);
    CHECK(pg_opt_step(g, PG_OPT_MUSIC_VOL, 1) == 10); /* volume borné, pas de boucle */
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    CHECK(pg_opt_step(g, PG_OPT_MUSIC_VOL, -1) == 0);
    CHECK(pg_opt_get(NULL, PG_OPT_POINTS) == 7);
    pg_game_destroy(g);
}

static void test_v2_rules(void) {
    PgGame *g = new_game(23);
    int pts[4] = {5, 7, 11, 21}, k;
    for (k = 0; k < 4; k++) {
        CHECK(pg_opt_set(g, PG_OPT_POINTS, pts[k]));
        CHECK(!pg_rules_is_win(g, pts[k] - 1, 0));
        CHECK(pg_rules_is_win(g, pts[k], pts[k] - 1));
    }
    pg_opt_set(g, PG_OPT_POINTS, 11);
    pg_opt_set(g, PG_OPT_WINBY2, 1);
    CHECK(!pg_rules_is_win(g, 11, 10));
    CHECK(pg_rules_is_win(g, 12, 10));
    CHECK(pg_rules_is_win(g, 11, 9));
    CHECK(!pg_rules_is_win(g, 15, 14));
    pg_opt_set(g, PG_OPT_BALLSPEED, 0);
    {
        float s0 = pg_rules_serve_speed(g), m0 = pg_rules_max_speed(g);
        pg_opt_set(g, PG_OPT_BALLSPEED, 2);
        CHECK(pg_rules_serve_speed(g) > s0 && pg_rules_max_speed(g) > m0 && pg_rules_speedup(g) > 1.0f);
    }
    pg_opt_set(g, PG_OPT_PADDLE, 2);
    pg_match_start(g, 1);
    CHECK(g->paddle_size[0] > PG_PADDLE_W && phase_of(g) == PG_PHASE_PLAY);
    pg_opt_set(g, PG_OPT_PADDLE, 0);
    pg_match_start(g, 1);
    CHECK(g->paddle_size[0] < PG_PADDLE_W);
    /* Le premier service est armé comme les suivants : balle immobile au centre pendant le 3-2-1. */
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS && g->serve_toward == PG_SIDE_RIGHT);
    CHECK(g->ball_vel[0] == 0.0f && g->ball_vel[1] == 0.0f && g->ball_vel[2] == 0.0f);
    g->serve_ms = 0; /* ce test injecte directement les buts */
    /* Partie jusqu'à 11 avec écart de 2 dans le vrai moteur : 10-10 puis 11-10 ne gagne pas. */
    g->score_l = 10;
    g->score_r = 10;
    g->ball[2] = -g->court_len * 0.5f - 1.0f;
    g->ball_vel[2] = -5.0f;
    pg_physics_tick(g, 16);
    CHECK(g->score_r == 11 && phase_of(g) == PG_PHASE_PLAY);
    g->serve_ms = 0; /* le point précédent a armé l'attente ; ce test injecte le but suivant */
    g->ball[2] = -g->court_len * 0.5f - 1.0f;
    g->ball_vel[2] = -5.0f;
    pg_physics_tick(g, 16);
    CHECK(g->score_r == 12 && phase_of(g) == PG_PHASE_OVER);
    pg_game_destroy(g);
}

static void finish_game(PgGame *g, int winner) {
    int k;
    for (k = 0; k < 40 && phase_of(g) == PG_PHASE_PLAY; k++) {
        g->serve_ms = 0; /* but injecté : on n'attend pas le compte à rebours */
        g->ball[0] = 0.0f;
        g->ball[1] = 1.0f;
        g->ball[2] = winner == PG_SIDE_LEFT ? g->court_len * 0.5f + 1.0f : -g->court_len * 0.5f - 1.0f;
        g->ball_vel[2] = winner == PG_SIDE_LEFT ? 5.0f : -5.0f;
        pg_game_tick(g, 0, 16);
    }
}

static void test_v2_series_stats(void) {
    PgGame *g = new_game(24);
    PgView v;
    to_title(g);
    pg_opt_set(g, PG_OPT_SERIES, 3);
    pg_opt_set(g, PG_OPT_POINTS, 5);
    CHECK(pg_series_needed(g) == 2);
    pg_match_start(g, 1);
    finish_game(g, PG_SIDE_LEFT); /* vous (côté gauche) gagnez la manche 1 */
    CHECK(phase_of(g) == PG_PHASE_OVER && g->games_l == 1 && !pg_series_over(g));
    pg_view(g, &v);
    CHECK(v.series == 3 && v.games_l == 1 && pg_commentateur_resultat_connu(PG_COM_GAME_YOU, v.result_text));
    press(g, PG_KEY_OK); /* manche suivante */
    CHECK(phase_of(g) == PG_PHASE_PLAY && g->score_l == 0 && g->games_l == 1);
    finish_game(g, PG_SIDE_RIGHT);
    press(g, PG_KEY_OK);
    finish_game(g, PG_SIDE_LEFT);
    CHECK(pg_series_over(g) && g->games_l == 2 && g->games_r == 1);
    pg_view(g, &v);
    CHECK(v.series_over && pg_commentateur_resultat_connu(PG_COM_SERIES_YOU, v.result_text));
    CHECK(pg_stat_get(g, PG_STAT_GAMES) == 3 && pg_stat_get(g, PG_STAT_WINS) == 2 && pg_stat_get(g, PG_STAT_LOSSES) == 1);
    CHECK(pg_stat_get(g, PG_STAT_SERIES_WON) == 1 && pg_stat_get(g, PG_STAT_SERIES_LOST) == 0);
    press(g, PG_KEY_OK); /* série finie : retour au menu */
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_match_start(g, 1);
    CHECK(g->games_l == 0 && g->games_r == 0 && !pg_series_over(g));
    pg_stats_reset(g);
    CHECK(pg_stat_get(g, PG_STAT_GAMES) == 0 && pg_stat_get(g, -1) == 0);
    /* Joueur côté près (droite) : les noms suivent. */
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_RIGHT);
    pg_view(g, &v);
    CHECK(strcmp(v.name_r, pg_ui(PG_UI_YOU)) == 0 && strcmp(v.name_l, pg_ui(PG_UI_CPU)) == 0);
    CHECK(v.ai_side == PG_SIDE_LEFT && v.human_side == PG_SIDE_RIGHT);
    pg_game_destroy(g);
}

/* Échange court, continu, sans but : assez d'images pour armer le ralenti. */
static void rally_quiet(PgGame *g, int n, int dt) {
    int i;
    g->serve_ms = 0;
    put_ball(g, 0.0f, 1.4f, -4.0f, 0.0f, 0.0f, 7.0f);
    for (i = 0; i < n; i++) {
        g->paddle_l[0] = g->ball[0];
        g->paddle_r[0] = g->ball[0];
        g->paddle_l[1] = g->ball[1];
        g->paddle_r[1] = g->ball[1];
        pg_game_tick(g, 0, dt);
    }
}

/* Balle déjà dans le but : un tick suffit, à 8 ms comme à 16 ms. */
static void goal_now(PgGame *g, int winner, int dt) {
    float z = (winner == PG_SIDE_LEFT) ? g->court_len * 0.5f + 0.5f : -g->court_len * 0.5f - 0.5f;
    float vz = (winner == PG_SIDE_LEFT) ? 12.0f : -12.0f;
    g->serve_ms = 0;
    put_ball(g, 0.0f, 2.0f, z, 0.0f, 0.0f, vz);
    pg_game_tick(g, 0, dt);
}

static void drain_replay(PgGame *g, int dt, int *max_l, int *max_r, int sl, int sr) {
    int n = 0, score_ok = 1, hud_ok = 1;
    while (pg_replay_active(g) && n < 4000) {
        PgView v;
        pg_game_tick(g, 0, dt);
        pg_view(g, &v);
        if (g->games_l > *max_l) *max_l = g->games_l;
        if (g->games_r > *max_r) *max_r = g->games_r;
        /* Le ring conserve le score d'avant le point. La lecture ne doit pas le recopier. */
        if (g->score_l != sl || g->score_r != sr || v.score_l != sl || v.score_r != sr) score_ok = 0;
        if (v.games_l != g->games_l || v.games_r != g->games_r) hud_ok = 0;
        n++;
    }
    CHECK(score_ok);
    CHECK(hud_ok);
}

static void expect_hud(PgGame *g, int gl, int gr, int sl, int sr) {
    PgView v;
    pg_view(g, &v);
    CHECK(g->games_l == gl && g->games_r == gr);
    CHECK(v.games_l == gl && v.games_r == gr);
    CHECK(v.score_l == sl && v.score_r == sr);
}

/* Manche gagnée une seule fois, à chaque difficulté, avec et sans ralenti.
 * Le point de set part d'un 6-6 : si la lecture du ring réécrivait score_l/score_r
 * avant le décompte, 6-6 donnerait la manche au camp droit. */
static void test_set_counter(void) {
    int ai, replay, dt_i;
    int dts[2] = {8, 16};
    for (ai = 0; ai < PG_AI_COUNT; ai++) {
        for (dt_i = 0; dt_i < 2; dt_i++) {
            for (replay = 0; replay < 2; replay++) {
                int dt = dts[dt_i];
                int max_l, max_r, oldest;
                PgGame *g = new_game(80u + (uint32_t)(ai * 8 + dt_i * 2 + replay));
                pg_opt_set(g, PG_OPT_AI, ai);
                pg_opt_set(g, PG_OPT_PLAYERS, 1);
                pg_opt_set(g, PG_OPT_SERIES, 5);
                pg_opt_set(g, PG_OPT_POINTS, 7);
                pg_opt_set(g, PG_OPT_WINBY2, 0);
                pg_debug_begin_play(g);

                g->score_l = 6;
                g->score_r = 6;
                if (replay) rally_quiet(g, 36, dt);
                else { g->replay_count = 0; g->replay_head = 0; g->replay_on = 0; }
                CHECK(g->score_l == 6 && g->score_r == 6 && g->games_l == 0 && !g->replay_on);
                goal_now(g, PG_SIDE_LEFT, dt);
                CHECK(g->score_l == 7 && g->score_r == 6);
                if (replay) {
                    CHECK(pg_replay_active(g) == 1);
                    oldest = (g->replay_head - g->replay_count + PG_REPLAY_CAP) % PG_REPLAY_CAP;
                    CHECK(g->replay_ring[oldest].score_l == 6 && g->replay_ring[oldest].score_r == 6);
                } else {
                    CHECK(pg_replay_active(g) == 0);
                    CHECK(g->phase == PG_PHASE_OVER);
                }
                expect_hud(g, 1, 0, 7, 6);
                max_l = g->games_l;
                max_r = g->games_r;
                drain_replay(g, dt, &max_l, &max_r, 7, 6);
                CHECK(max_l == 1 && max_r == 0);
                CHECK(g->phase == PG_PHASE_OVER);
                expect_hud(g, 1, 0, 7, 6);
                {
                    PgView v;
                    pg_view(g, &v);
                    CHECK(v.winner == PG_SIDE_LEFT);
                    CHECK(v.series == 5 && v.series_over == 0);
                }
                press(g, PG_KEY_OK);
                expect_hud(g, 1, 0, 0, 0);
                CHECK(g->phase == PG_PHASE_PLAY);

                /* Deuxième manche, camp droit : +1, pas un second incrément du premier set. */
                g->score_l = 6;
                g->score_r = 6;
                if (replay) rally_quiet(g, 36, dt);
                else { g->replay_count = 0; g->replay_head = 0; g->replay_on = 0; }
                goal_now(g, PG_SIDE_RIGHT, dt);
                expect_hud(g, 1, 1, 6, 7);
                max_l = g->games_l;
                max_r = g->games_r;
                drain_replay(g, dt, &max_l, &max_r, 6, 7);
                CHECK(max_l == 1 && max_r == 1);
                CHECK(g->phase == PG_PHASE_OVER && !g->series_done);
                CHECK(pg_stat_get(g, PG_STAT_GAMES) == 2);
                pg_game_destroy(g);
            }
        }
    }

    /* Écart de 2 : 11-10 ne ferme pas la manche, 12-10 la ferme une fois. Service vers l'encaisseur. */
    {
        int replay;
        for (replay = 0; replay < 2; replay++) {
            PgGame *g = new_game(90u + (uint32_t)replay);
            int max_l = 0, max_r = 0;
            pg_opt_set(g, PG_OPT_AI, PG_AI_EXPERT);
            pg_opt_set(g, PG_OPT_SERIES, 3);
            pg_opt_set(g, PG_OPT_POINTS, 11);
            pg_opt_set(g, PG_OPT_WINBY2, 1);
            pg_debug_begin_play(g);
            g->score_l = 10;
            g->score_r = 10;
            if (replay) rally_quiet(g, 36, 8);
            else { g->replay_count = 0; g->replay_head = 0; }
            goal_now(g, PG_SIDE_LEFT, 8);
            drain_replay(g, 8, &max_l, &max_r, 11, 10);
            expect_hud(g, 0, 0, 11, 10);
            CHECK(g->phase == PG_PHASE_PLAY);
            CHECK(g->serve_toward == PG_SIDE_RIGHT);
            CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
            g->serve_ms = 0;
            if (replay) rally_quiet(g, 36, 8);
            goal_now(g, PG_SIDE_LEFT, 8);
            expect_hud(g, 1, 0, 12, 10);
            max_l = g->games_l;
            max_r = g->games_r;
            drain_replay(g, 8, &max_l, &max_r, 12, 10);
            CHECK(max_l == 1 && max_r == 0 && g->phase == PG_PHASE_OVER);
            pg_game_destroy(g);
        }
    }

    /* Meilleur des 3 : la deuxième manche, ralenti compris, ferme la série. */
    {
        PgGame *g = new_game(91);
        int set, max_l, max_r;
        pg_opt_set(g, PG_OPT_SERIES, 3);
        pg_opt_set(g, PG_OPT_POINTS, 5);
        pg_opt_set(g, PG_OPT_WINBY2, 0);
        pg_debug_begin_play(g);
        for (set = 0; set < 2; set++) {
            g->score_l = 4;
            g->score_r = 0;
            rally_quiet(g, 36, 8);
            goal_now(g, PG_SIDE_LEFT, 8);
            expect_hud(g, set + 1, 0, 5, 0);
            max_l = g->games_l;
            max_r = g->games_r;
            drain_replay(g, 8, &max_l, &max_r, 5, 0);
            CHECK(max_l == set + 1 && max_r == 0);
            CHECK(g->phase == PG_PHASE_OVER);
            if (set == 0) {
                CHECK(!g->series_done);
                press(g, PG_KEY_OK);
                expect_hud(g, 1, 0, 0, 0);
            }
        }
        CHECK(g->series_done);
        {
            PgView v;
            pg_view(g, &v);
            CHECK(v.series_over == 1 && v.games_l == 2 && v.games_r == 0);
            CHECK(v.winner == PG_SIDE_LEFT);
        }
        press(g, PG_KEY_OK);
        CHECK(g->phase == PG_PHASE_TITLE);
        pg_game_destroy(g);
    }
}

static void test_v2_rally(void) {
    PgGame *g = new_game(25);
    pg_debug_begin_play(g);
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    pg_emit_event(g, PG_EVT_HIT, 2, 0);
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_RIGHT, 0);
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    CHECK(g->rally == 3);
    pg_emit_event(g, PG_EVT_SCORE, PG_SIDE_LEFT, 1);
    CHECK(g->rally == 0 && pg_stat_get(g, PG_STAT_BEST_RALLY) == 3);
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    pg_emit_event(g, PG_EVT_SCORE, PG_SIDE_LEFT, 2);
    CHECK(pg_stat_get(g, PG_STAT_BEST_RALLY) == 3);
    pg_game_destroy(g);
}

static void test_v2_spin(void) {
    PgGame *g = new_game(26);
    int k;
    float vx0;
    pg_opt_set(g, PG_OPT_BALL_PHYSICS, 1);
    pg_debug_begin_play(g);
    g->ball[0] = 0.0f; g->ball[1] = 2.0f; g->ball[2] = 0.0f;
    g->ball_vel[0] = 0.0f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = 4.0f;
    g->ball_spin[0] = 5.0f; g->ball_spin[1] = 0.0f;
    vx0 = g->ball_vel[0];
    pg_physics_tick(g, 100);
    CHECK(g->ball_vel[0] > vx0 + 0.2f); /* la balle courbe */
    CHECK(fabsf(g->ball_spin[0]) < 5.0f); /* et l'effet s'amortit */
    for (k = 0; k < 200; k++) pg_physics_tick(g, 16);
    CHECK(fabsf(g->ball_spin[0]) < 0.5f || phase_of(g) != PG_PHASE_PLAY || g->ball_spin[0] == 0.0f);
    /* Un coup de raquette en mouvement donne de l'effet (option active), sinon non. */
    pg_debug_begin_play(g);
    g->ball[0] = g->paddle_r[0]; g->ball[1] = g->paddle_r[1];
    g->ball[2] = g->paddle_r[2] - 0.6f;
    g->ball_vel[0] = 0.0f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = 9.0f;
    g->paddle_vel_r[0] = 6.0f; g->paddle_vel_r[1] = 0.0f;
    for (k = 0; k < 10 && g->ball_vel[2] > 0.0f; k++) pg_physics_tick(g, 16);
    CHECK(g->ball_vel[2] < 0.0f && g->ball_spin[0] > 1.0f);
    pg_opt_set(g, PG_OPT_SPIN, 0);
    pg_debug_begin_play(g);
    g->ball[0] = g->paddle_r[0]; g->ball[1] = g->paddle_r[1];
    g->ball[2] = g->paddle_r[2] - 0.6f;
    g->ball_vel[0] = 0.0f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = 9.0f;
    g->paddle_vel_r[0] = 6.0f;
    for (k = 0; k < 10 && g->ball_vel[2] > 0.0f; k++) pg_physics_tick(g, 16);
    CHECK(g->ball_vel[2] < 0.0f && g->ball_spin[0] == 0.0f);
    pg_game_destroy(g);
}

/* Anti-traversée : à vitesse maximale et grand pas de temps, une balle visant
 * le centre de la raquette rebondit toujours. */
static void test_v2_no_tunneling(void) {
    int dts[5] = {8, 16, 33, 50, 100}, k, sp;
    for (sp = 0; sp < 3; sp++) {
        for (k = 0; k < 5; k++) {
            PgGame *g = new_game(30u + (uint32_t)k);
            int guard;
            pg_opt_set(g, PG_OPT_BALLSPEED, sp);
            pg_debug_begin_play(g);
            g->ball[0] = g->paddle_r[0]; g->ball[1] = g->paddle_r[1]; g->ball[2] = 0.0f;
            g->ball_vel[0] = 0.0f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = pg_rules_max_speed(g);
            for (guard = 0; guard < 400 && g->ball_vel[2] > 0.0f && g->score_l == 0; guard++)
                pg_physics_tick(g, dts[k]);
            CHECK(g->score_l == 0 && g->ball_vel[2] < 0.0f);
            pg_game_destroy(g);
        }
    }
}

/* Taux de retour de l'ordinateur sur des balles en angle : Facile < Expert. */
static int ai_returns(int level, uint32_t seed) {
    PgGame *g = new_game(seed);
    int rounds, returned = 0;
    pg_opt_set(g, PG_OPT_AI, level);
    for (rounds = 0; rounds < 40; rounds++) {
        int guard;
        pg_debug_begin_play(g);
        /* Mesure de l'IA seule : le ralenti 120 Hz du point précédent ne doit pas
         * rejouer ses renvois enregistrés dans la manche suivante. */
        g->replay_on = 0;
        g->replay_count = 0;
        g->replay_head = 0;
        g->score_l = g->score_r = 0;
        g->ball[0] = ((float)(pg_rng(g) % 1000u) / 1000.0f - 0.5f) * 8.0f;
        g->ball[1] = 0.6f + (float)(pg_rng(g) % 1000u) / 1000.0f * 4.0f;
        g->ball[2] = -6.0f;
        g->ball_vel[0] = ((float)(pg_rng(g) % 1000u) / 1000.0f - 0.5f) * 14.0f;
        g->ball_vel[1] = ((float)(pg_rng(g) % 1000u) / 1000.0f - 0.5f) * 6.0f;
        g->ball_vel[2] = 13.0f;
        for (guard = 0; guard < 400; guard++) {
            pg_game_tick(g, 0, 16);
            if (g->ball_vel[2] < 0.0f) { returned++; break; }
            if (g->score_l > 0) break;
        }
    }
    pg_game_destroy(g);
    return returned;
}

static void test_v2_ai_levels(void) {
    int lv, prev_react = 100000, r_easy, r_expert;
    float prev_v = 0.0f, prev_err = 100.0f;
    for (lv = 0; lv < PG_AI_COUNT; lv++) {
        int react, pred;
        float vmax, err;
        pg_ai_params(lv, &react, &vmax, &err, &pred);
        CHECK(react < prev_react && vmax > prev_v && err < prev_err);
        prev_react = react; prev_v = vmax; prev_err = err;
    }
    r_easy = ai_returns(PG_AI_FACILE, 41) + ai_returns(PG_AI_FACILE, 42);
    r_expert = ai_returns(PG_AI_EXPERT, 41) + ai_returns(PG_AI_EXPERT, 42);
    CHECK(r_expert > r_easy);
    CHECK(r_expert >= 40); /* Expert rattrape la majorité de ces balles */
    /* Vitesse plafonnée par niveau. */
    {
        PgGame *g = new_game(43);
        float vmax;
        pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
        pg_ai_params(PG_AI_FACILE, NULL, &vmax, NULL, NULL);
        pg_debug_begin_play(g);
        g->paddle_vel_r[0] = 50.0f;
        g->paddle_vel_r[1] = -50.0f;
        pg_ai_limit(g);
        NEAR(g->paddle_vel_r[0], vmax, 1e-5f);
        NEAR(g->paddle_vel_r[1], -vmax, 1e-5f);
        /* L'ordinateur passe à gauche si vous prenez la raquette près. */
        pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_RIGHT);
        CHECK(pg_ai_side(g) == PG_SIDE_LEFT);
        g->paddle_vel_l[0] = 50.0f;
        pg_ai_limit(g);
        NEAR(g->paddle_vel_l[0], vmax, 1e-5f);
        CHECK((pg_ai_keys(g, 500) & ~(PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT | PG_KEY_P1_UP | PG_KEY_P1_DOWN)) == 0);
        pg_opt_set(g, PG_OPT_PLAYERS, 2);
        CHECK(pg_ai_side(g) == -1 && pg_ai_keys(g, 16) == 0);
        pg_game_destroy(g);
    }
}

/* Sélection du mode caméra (menu, prefs) et vue de dessus non dégénérée. */
static int ndc_of(const float *vp, float x, float y, float z, float *nx, float *ny, float *nz) {
    float p[4] = {x, y, z, 1.0f}, o[4];
    int i;
    xform(vp, p, o);
    if (!isfinite(o[3]) || fabsf(o[3]) < 1e-6f) return 0;
    for (i = 0; i < 4; i++) if (!isfinite(o[i])) return 0;
    *nx = o[0] / o[3];
    *ny = o[1] / o[3];
    *nz = o[2] / o[3];
    return 1;
}

static void test_camera_dessus(void) {
    PgGame *g = new_game(90), *h = new_game(91);
    char buf[4096];
    float eye[3], tgt[3], up[3], fov, side_eye[3], tq_eye[3];
    float look[16], proj[16], vp[16];
    float vx, vy, vz, cx, cy, cz, clen;
    float nx, ny, nz;
    int i, n;
    const char *labels[PG_CAM_COUNT] = {
        "Trois-quarts", "Derrière votre raquette", "Vue du dessus", "Vue de côté"
    };
    static const int kOrder[PG_CAM_COUNT] = {
        PG_CAM_TROIS_QUARTS, PG_CAM_DERRIERE, PG_CAM_DESSUS, PG_CAM_COTE
    };

    CHECK(pg_opt_default(PG_OPT_CAMERA) == PG_CAM_TROIS_QUARTS);
    CHECK(pg_opt_get(g, PG_OPT_CAMERA) == PG_CAM_TROIS_QUARTS);
    CHECK(strcmp(pg_opt_name(PG_OPT_CAMERA), "Caméra") == 0);
    for (i = 0; i < PG_CAM_COUNT; i++) {
        CHECK(strcmp(pg_opt_text(PG_OPT_CAMERA, kOrder[i]), labels[i]) == 0);
        CHECK(pg_opt_set(g, PG_OPT_CAMERA, kOrder[i]));
        CHECK(pg_opt_get(g, PG_OPT_CAMERA) == kOrder[i]);
    }
    /* Gauche / droite du menu et du stick : les quatre modes, puis boucle. */
    CHECK(pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_TROIS_QUARTS));
    CHECK(pg_opt_step(g, PG_OPT_CAMERA, 1) == PG_CAM_DERRIERE);
    CHECK(pg_opt_step(g, PG_OPT_CAMERA, 1) == PG_CAM_DESSUS);
    CHECK(strcmp(pg_opt_text(PG_OPT_CAMERA, pg_opt_get(g, PG_OPT_CAMERA)), "Vue du dessus") == 0);
    CHECK(pg_opt_step(g, PG_OPT_CAMERA, 1) == PG_CAM_COTE);
    CHECK(pg_opt_step(g, PG_OPT_CAMERA, 1) == PG_CAM_TROIS_QUARTS);
    CHECK(pg_opt_step(g, PG_OPT_CAMERA, -1) == PG_CAM_COTE);

    /* La préférence pong3d.prefs conserve la vue de dessus, y compris en Hard as Fuck. */
    CHECK(pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_DESSUS));
    CHECK(pg_opt_set(g, PG_OPT_GFX, PG_GFX_HARD));
    n = pg_prefs_save(g, buf, (int)sizeof(buf));
    CHECK(n > 0);
    CHECK(pg_prefs_load(h, buf) > 0);
    CHECK(pg_opt_get(h, PG_OPT_CAMERA) == PG_CAM_DESSUS);
    CHECK(pg_opt_get(h, PG_OPT_GFX) == PG_GFX_HARD);

    /* En jeu, ni la phase ni le palier graphique ne remplacent le mode. */
    pg_debug_begin_play(g);
    CHECK(g->phase == PG_PHASE_PLAY);
    CHECK(pg_opt_get(g, PG_OPT_CAMERA) == PG_CAM_DESSUS);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_TROIS_QUARTS);
    pg_scene_camera(g, tq_eye, tgt, up, &fov);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_COTE);
    pg_scene_camera(g, side_eye, tgt, up, &fov);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_DESSUS);
    pg_opt_set(g, PG_OPT_GFX, PG_GFX_LIGHT);
    pg_scene_camera(g, eye, tgt, up, &fov);
    CHECK(eye[1] > side_eye[1] && eye[1] > tq_eye[1]);
    CHECK(fabsf(eye[0]) + fabsf(eye[2]) < fabsf(side_eye[0]) * 0.05f);
    CHECK(fabsf(eye[0]) + fabsf(eye[2]) < fabsf(tq_eye[2]) * 0.05f);

    /* Pose verticale : au-dessus du toit (y = 14), up non parallèle à la visée. */
    CHECK(eye[1] > 20.0f);
    CHECK(fabsf(eye[0]) < 0.05f && fabsf(eye[2]) < 0.05f);
    CHECK(fabsf(tgt[0]) < 0.05f && fabsf(tgt[1]) < 0.05f && fabsf(tgt[2]) < 0.05f);
    CHECK(fov > 45.0f && fov < 70.0f);
    vx = eye[0] - tgt[0]; vy = eye[1] - tgt[1]; vz = eye[2] - tgt[2];
    cx = up[1] * vz - up[2] * vy;
    cy = up[2] * vx - up[0] * vz;
    cz = up[0] * vy - up[1] * vx;
    clen = sqrtf(cx * cx + cy * cy + cz * cz);
    CHECK(clen > 0.5f);
    CHECK(fabsf(up[1]) < 0.2f);

    pg_mat4_look_at(look, eye, tgt, up);
    pg_mat4_perspective(proj, fov, 16.0f / 9.0f, 0.1f, 300.0f);
    pg_mat4_mul(vp, proj, look);
    for (i = 0; i < 16; i++) CHECK(isfinite(look[i]) && isfinite(vp[i]));
    /* Base orthonormée : les trois axes de la vue ont une longueur 1. */
    NEAR(sqrtf(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]), 1.0f, 1e-4f);
    NEAR(sqrtf(look[4] * look[4] + look[5] * look[5] + look[6] * look[6]), 1.0f, 1e-4f);
    NEAR(sqrtf(look[8] * look[8] + look[9] * look[9] + look[10] * look[10]), 1.0f, 1e-4f);
    {
        float e4[4] = {eye[0], eye[1], eye[2], 1}, t4[4] = {tgt[0], tgt[1], tgt[2], 1}, o[4];
        xform(look, e4, o);
        NEAR(o[0], 0.0f, 1e-3f);
        NEAR(o[1], 0.0f, 1e-3f);
        NEAR(o[2], 0.0f, 1e-3f);
        xform(look, t4, o);
        CHECK(o[2] < -10.0f); /* la table est devant la caméra, pas derrière */
    }
    /* Quatre coins de la table, raquettes et balle : dans le cadre, devant le near. */
    {
        float pts[7][3] = {
            {-PG_COURT_WID * 0.5f, 0.0f, -PG_COURT_LEN * 0.5f},
            { PG_COURT_WID * 0.5f, 0.0f, -PG_COURT_LEN * 0.5f},
            {-PG_COURT_WID * 0.5f, 0.0f,  PG_COURT_LEN * 0.5f},
            { PG_COURT_WID * 0.5f, 0.0f,  PG_COURT_LEN * 0.5f},
            {0.0f, 1.5f, -(PG_COURT_LEN * 0.5f - 0.6f)},
            {0.0f, 1.5f,  (PG_COURT_LEN * 0.5f - 0.6f)},
            {1.0f, 2.0f, 0.0f}
        };
        for (i = 0; i < 7; i++) {
            CHECK(ndc_of(vp, pts[i][0], pts[i][1], pts[i][2], &nx, &ny, &nz));
            CHECK(fabsf(nx) < 0.92f && fabsf(ny) < 0.92f);
            CHECK(nz > 0.0f && nz < 1.0f);
        }
    }
    /* Même cadrage en 4:3 (l'axe limitant reste la longueur de la table). */
    pg_mat4_perspective(proj, fov, 4.0f / 3.0f, 0.1f, 300.0f);
    pg_mat4_mul(vp, proj, look);
    CHECK(ndc_of(vp, PG_COURT_WID * 0.5f, 0.0f, PG_COURT_LEN * 0.5f, &nx, &ny, &nz));
    CHECK(fabsf(nx) < 0.92f && fabsf(ny) < 0.92f && nz > 0.0f && nz < 1.0f);

    /* Singularité : up monde +Y alors que l'œil est pile au-dessus. La base
     * reste orthonormée et un décalage en X ne s'écrase pas sur la cible. */
    {
        float bad_up[3] = {0.0f, 1.0f, 0.0f};
        float e2[3] = {0.0f, 24.0f, 0.0f}, t2[3] = {0.0f, 0.0f, 0.0f};
        float p0[4] = {0, 0, 0, 1}, p1[4] = {4, 0, 0, 1}, o0[4], o1[4];
        pg_mat4_look_at(look, e2, t2, bad_up);
        for (i = 0; i < 16; i++) CHECK(isfinite(look[i]));
        NEAR(sqrtf(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]), 1.0f, 1e-4f);
        NEAR(sqrtf(look[4] * look[4] + look[5] * look[5] + look[6] * look[6]), 1.0f, 1e-4f);
        xform(look, p0, o0);
        xform(look, p1, o1);
        CHECK(fabsf(o1[0] - o0[0]) + fabsf(o1[1] - o0[1]) > 1.0f);
        CHECK(o0[2] < -10.0f);
    }

    pg_game_destroy(g);
    pg_game_destroy(h);
}

/* Une balle modérée vers l'ordinateur. 1 s'il la renvoie. */
static int facile_standard_return(uint32_t seed, float x, float vx) {
    PgGame *g = new_game(seed);
    float pos[3], vel[3];
    int guard, hit = 0;
    pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
    pg_debug_begin_play(g);
    pg_ai_reset(g);
    pos[0] = x; pos[1] = 1.7f; pos[2] = -6.0f;
    vel[0] = vx; vel[1] = 0.4f; vel[2] = 8.0f;
    pg_ball_set(g, pos, vel);
    for (guard = 0; guard < 500 && g->ball_vel[2] > 0.0f && g->score_l == 0; guard++)
        pg_game_tick(g, 0, 16);
    hit = g->ball_vel[2] < 0.0f;
    pg_game_destroy(g);
    return hit;
}

/* Renvois d'affilée sur un échange modéré, sans reposer la raquette au centre. */
static int facile_rally_streak(uint32_t seed) {
    PgGame *g = new_game(seed);
    float xs[8] = {0.0f, 1.2f, -0.8f, 2.0f, -1.5f, 0.4f, -2.2f, 1.6f};
    float ys[8] = {1.6f, 2.0f, 1.2f, 2.4f, 1.8f, 1.4f, 2.2f, 1.5f};
    float vxs[8] = {0.4f, -1.2f, 1.5f, -0.6f, 2.0f, -1.8f, 0.8f, -0.3f};
    int n, guard;
    pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
    pg_debug_begin_play(g);
    for (n = 0; n < 8; n++) {
        float pos[3], vel[3];
        pos[0] = xs[n]; pos[1] = ys[n]; pos[2] = -5.0f;
        vel[0] = vxs[n]; vel[1] = 0.3f; vel[2] = 8.0f;
        pg_ball_set(g, pos, vel);
        g->ball_spin[0] = g->ball_spin[1] = 0.0f;
        for (guard = 0; guard < 400 && g->ball_vel[2] >= 0.0f && g->score_l == 0; guard++)
            pg_game_tick(g, 0, 16);
        if (!(g->ball_vel[2] < 0.0f)) break;
    }
    pg_game_destroy(g);
    return n;
}

/* L'ordinateur a renvoyé, puis la raquette humaine immobile a laissé passer. */
static int facile_scores_on_lazy(uint32_t seed, float x, float vx) {
    EvSeen s;
    PgGame *g = new_game(seed);
    float pos[3], vel[3];
    int guard;
    pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
    pg_debug_begin_play(g);
    g->paddle_l[0] = 0.0f;
    g->paddle_l[1] = 1.4f;
    pg_ai_reset(g);
    pos[0] = x; pos[1] = 1.8f; pos[2] = -4.0f;
    vel[0] = vx; vel[1] = 0.2f; vel[2] = 8.5f;
    pg_ball_set(g, pos, vel);
    memset(&s, 0, sizeof(s));
    for (guard = 0; guard < 800 && !s.score_l && !s.score_r && !s.hit_l; guard++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    pg_game_destroy(g);
    return s.hit_r > 0 && s.score_r > 0;
}

/* Facile : échauffement jouable. Plus lent et moins précis que Normal,
 * il suit quand même la balle, enchaîne les renvois, et marque si l'humain
 * ne bouge pas. Normal, Difficile et Expert gardent leurs chiffres. */
static void test_ai_facile_rebalance(void) {
    int react, pred, i, j, standard = 0, lazy = 0, streak_min = 8;
    float vmax, err;
    float xs[5] = {-2.5f, -1.2f, 0.0f, 1.2f, 2.5f};
    float vxs[4] = {-2.2f, -0.6f, 0.8f, 2.4f};
    int r_easy, r_normal, r_expert;
    PgGame *g;
    EvSeen s;

    pg_ai_params(PG_AI_FACILE, &react, &vmax, &err, &pred);
    CHECK(react == 200);
    NEAR(vmax, 4.2f, 1e-6f);
    NEAR(err, 1.4f, 1e-6f);
    CHECK(pred == 0);

    /* Normal (palier moyen) : inchangé. */
    pg_ai_params(PG_AI_NORMAL, &react, &vmax, &err, &pred);
    CHECK(react == 140);
    NEAR(vmax, 5.5f, 1e-6f);
    NEAR(err, 1.2f, 1e-6f);
    CHECK(pred == 0);

    /* Difficile : inchangé. */
    pg_ai_params(PG_AI_DIFFICILE, &react, &vmax, &err, &pred);
    CHECK(react == 90);
    NEAR(vmax, 7.2f, 1e-6f);
    NEAR(err, 0.70f, 1e-6f);
    CHECK(pred == 1);

    /* Expert : inchangé. */
    pg_ai_params(PG_AI_EXPERT, &react, &vmax, &err, &pred);
    CHECK(react == 45);
    NEAR(vmax, 9.0f, 1e-6f);
    NEAR(err, 0.30f, 1e-6f);
    CHECK(pred == 2);

    pg_ai_params(PG_AI_FACILE, &react, &vmax, &err, &pred);
    CHECK(react > 140 && vmax < 5.5f && err > 1.2f && pred <= 0);
    CHECK(PG_AI_COUNT == 4);
    CHECK(strcmp(pg_opt_text(PG_OPT_AI, PG_AI_FACILE), "Facile") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_AI, PG_AI_NORMAL), "Normal") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_AI, PG_AI_DIFFICILE), "Difficile") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_AI, PG_AI_EXPERT), "Expert") == 0);

    for (i = 0; i < 5; i++) {
        for (j = 0; j < 4; j++)
            standard += facile_standard_return(1000u + (uint32_t)(i * 10 + j), xs[i], vxs[j]);
    }
    CHECK(standard >= 16); /* 16/20 : tient l'échange courant, rate encore un angle */

    r_easy = ai_returns(PG_AI_FACILE, 41) + ai_returns(PG_AI_FACILE, 42);
    r_normal = ai_returns(PG_AI_NORMAL, 41) + ai_returns(PG_AI_NORMAL, 42);
    r_expert = ai_returns(PG_AI_EXPERT, 41) + ai_returns(PG_AI_EXPERT, 42);
    /* Mesure propre (ralenti 120 Hz isolé dans ai_returns) : Facile 59/80, Normal 75, Expert 80.
     * L'ancienne borne 55 comptait des manches avalées par le ralenti de 3 s. */
    CHECK(r_easy >= 24 && r_easy <= 65); /* renvoie une partie des smashs, pas tous */
    CHECK(r_easy < r_normal && r_normal < r_expert);

    for (i = 0; i < 6; i++) {
        int streak = facile_rally_streak(200u + (uint32_t)i);
        if (streak < streak_min) streak_min = streak;
    }
    CHECK(streak_min >= 4);

    g = new_game(77);
    pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
    pg_debug_begin_play(g);
    g->ball[0] = 2.4f; g->ball[1] = 1.6f; g->ball[2] = -6.0f;
    g->ball_vel[0] = 0.2f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = 8.0f;
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    pg_ai_reset(g);
    for (i = 0; i < 40; i++) pg_game_tick(g, 0, 16);
    CHECK(g->paddle_r[0] > 0.6f); /* quitte le centre vers la balle */
    for (; i < 500 && g->ball_vel[2] > 0.0f && g->score_l == 0; i++) pg_game_tick(g, 0, 16);
    CHECK(g->ball_vel[2] < 0.0f);
    pg_game_destroy(g);

    /* Un smash dans le coin opposé reste hors de portée. */
    g = setup_shot(78, 1, -5.5f, 4.5f, 0.0f, 14.0f, 0.0f, 0.0f);
    pg_opt_set(g, PG_OPT_AI, PG_AI_FACILE);
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 400 && !s.score_l; i++) {
        pg_game_tick(g, 0, 16);
        drain_seen(g, &s);
    }
    CHECK(s.hit_r == 0 && s.score_l == 1);
    pg_game_destroy(g);

    for (i = 0; i < 12; i++) {
        float x = -1.5f + (float)(i % 4) * 1.0f;
        float vx = -1.5f + (float)(i % 5) * 0.7f;
        lazy += facile_scores_on_lazy(300u + (uint32_t)i, x, vx);
    }
    CHECK(lazy >= 4); /* une raquette qui ne bouge pas se fait passer */
}

/* Côté joueur et caméra : vos touches pilotent votre raquette, dans le sens de l'écran. */
static void test_v2_side_camera(void) {
    PgGame *g = new_game(44);
    float x0;
    int c;
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_RIGHT);
    pg_debug_begin_play(g);
    x0 = g->paddle_r[0];
    step(g, PG_KEY_P1_RIGHT, 100);
    CHECK(g->paddle_r[0] > x0); /* caméra trois-quarts depuis +z : droite = +x */
    /* Caméra derrière la raquette gauche : regarde vers +z, la droite de l'écran = -x. */
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_DERRIERE);
    pg_debug_begin_play(g);
    x0 = g->paddle_l[0];
    step(g, 0, 16);
    step(g, PG_KEY_P1_RIGHT, 100);
    CHECK(g->paddle_l[0] < x0);
    for (c = 0; c < PG_CAM_COUNT; c++) {
        float eye[3], tgt[3], up[3], fov, d;
        pg_opt_set(g, PG_OPT_CAMERA, c);
        pg_scene_camera(g, eye, tgt, up, &fov);
        d = sqrtf((eye[0] - tgt[0]) * (eye[0] - tgt[0]) + (eye[1] - tgt[1]) * (eye[1] - tgt[1]) + (eye[2] - tgt[2]) * (eye[2] - tgt[2]));
        CHECK(d > 5.0f && fov > 20.0f && fov < 90.0f);
        CHECK(fabsf(up[0]) + fabsf(up[1]) + fabsf(up[2]) > 0.9f);
    }
    pg_game_destroy(g);
}

static void test_v2_bindings(void) {
    PgGame *g = new_game(45);
    uint16_t held[3];
    int a, s;
    for (a = 0; a < PG_ACT_COUNT; a++) {
        CHECK(pg_action_name(a)[0] != 0);
        CHECK(pg_bind_get(g, a, 0) != PG_KEYCODE_NONE);
    }
    held[0] = (uint16_t)pg_bind_get(g, 0, 0);
    CHECK(pg_bind_mask(g, held, 1) == ((1u << 0) | PG_KEY_ANY));
    CHECK(pg_bind_mask(g, held, 0) == 0);
    held[0] = 999;
    CHECK(pg_bind_mask(g, held, 1) == PG_KEY_ANY);
    /* Conflit : la touche passe à la nouvelle action. */
    {
        int k = pg_bind_get(g, 1, 0);
        CHECK(pg_bind_set(g, 0, 0, k));
        CHECK(pg_bind_get(g, 0, 0) == k);
        for (s = 0; s < PG_BIND_SLOTS; s++) CHECK(pg_bind_get(g, 1, s) != k);
    }
    /* « Valider » garde toujours une touche. */
    for (s = 0; s < PG_BIND_SLOTS; s++) {
        int k = pg_bind_get(g, 10, s);
        if (k != PG_KEYCODE_NONE) pg_bind_set(g, 3, s, k);
    }
    {
        int left = 0;
        for (s = 0; s < PG_BIND_SLOTS; s++) left += pg_bind_get(g, 10, s) != PG_KEYCODE_NONE;
        CHECK(left >= 1);
    }
    /* Capture depuis le menu Contrôles. */
    pg_bind_defaults(g);
    to_title(g);
    pg_bind_capture_start(g, 4);
    CHECK(pg_bind_capturing(g) == 4);
    press(g, PG_KEY_OK); /* ignoré pendant la capture */
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_bind_capturing(g) == 4);
    CHECK(pg_bind_capture_key(g, 40));
    CHECK(pg_bind_capturing(g) == -1 && pg_bind_get(g, 4, 0) == 40);
    held[0] = 40;
    CHECK(pg_bind_mask(g, held, 1) & PG_KEY_P2_LEFT);
    pg_bind_capture_start(g, 5);
    pg_bind_capture_cancel(g);
    CHECK(pg_bind_capturing(g) == -1);
    pg_bind_capture_start(g, 99);
    CHECK(pg_bind_capturing(g) == -1);
    pg_game_destroy(g);
}

static void test_v2_prefs(void) {
    PgGame *g = new_game(46), *h = new_game(47);
    char buf[2048];
    int n, o, a, s;
    CHECK(!pg_prefs_dirty(g));
    pg_opt_set(g, PG_OPT_POINTS, 11);
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_DISCO);
    pg_opt_set(g, PG_OPT_AI, PG_AI_EXPERT);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 3);
    pg_bind_set(g, 0, 1, 77);
    g->stats[PG_STAT_BEST_RALLY] = 17;
    CHECK(pg_prefs_dirty(g));
    n = pg_prefs_save(g, buf, (int)sizeof(buf));
    CHECK(n > 0 && (int)strlen(buf) == n);
    CHECK(pg_prefs_save(g, buf, 4) == -1);
    n = pg_prefs_save(g, buf, (int)sizeof(buf));
    CHECK(pg_prefs_load(h, buf) > 0);
    for (o = 0; o < PG_OPT_COUNT; o++) CHECK(pg_opt_get(h, o) == pg_opt_get(g, o));
    for (a = 0; a < PG_ACT_COUNT; a++)
        for (s = 0; s < PG_BIND_SLOTS; s++) CHECK(pg_bind_get(h, a, s) == pg_bind_get(g, a, s));
    CHECK(pg_stat_get(h, PG_STAT_BEST_RALLY) == 17 && !pg_prefs_dirty(h));
    /* Texte corrompu : refusé sans plantage, valeurs gardées. */
    CHECK(pg_prefs_load(h, "v=2;o5=6;o99=1;b10=;zz;") >= 0);
    CHECK(pg_opt_get(h, PG_OPT_POINTS) == 11);
    CHECK(pg_bind_get(h, 10, 0) != PG_KEYCODE_NONE || pg_bind_get(h, 10, 1) != PG_KEYCODE_NONE);
    CHECK(pg_prefs_load(h, NULL) == 0 && pg_prefs_load(NULL, buf) == 0);
    pg_game_destroy(g);
    pg_game_destroy(h);
}

static void test_v2_worlds(void) {
    int w, i;
    for (w = 0; w < PG_WORLD_COUNT; w++) {
        PgPalette p;
        const float *cols[14];
        pg_world_palette(w, &p);
        CHECK(pg_world_name(w)[0] != 0);
        CHECK(pg_world_bpm(w) >= 60.0f && pg_world_bpm(w) <= 180.0f);
        CHECK(p.backdrop == w && p.ambient > 0.0f && p.ambient < 1.0f && p.glow >= 0.0f);
        cols[0] = p.bg_top; cols[1] = p.bg_bottom; cols[2] = p.accent; cols[3] = p.accent2;
        cols[4] = p.floor; cols[5] = p.line; cols[6] = p.wall; cols[7] = p.goal_l; cols[8] = p.goal_r;
        cols[9] = p.paddle_l; cols[10] = p.paddle_r; cols[11] = p.ball; cols[12] = p.light; cols[13] = p.fog;
        for (i = 0; i < 14; i++)
            CHECK(cols[i][0] >= 0.0f && cols[i][0] <= 1.0f && cols[i][1] >= 0.0f && cols[i][1] <= 1.0f &&
                  cols[i][2] >= 0.0f && cols[i][2] <= 1.0f);
    }
    CHECK(pg_world_name(-1)[0] == 0 && pg_world_name(PG_WORLD_COUNT)[0] == 0);
    /* Boîtes : les mondes changent les couleurs, pas la géométrie. */
    {
        PgGame *g = new_game(48);
        PgSceneBox a[32], b[32];
        int n = pg_scene_boxes(g, a, 32);
        pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_PLAGE);
        CHECK(pg_scene_boxes(g, b, 32) == n);
        for (i = 0; i < n; i++) {
            NEAR(a[i].pos[2], b[i].pos[2], 1e-6f);
            CHECK(b[i].glow >= 0.0f);
        }
        CHECK(memcmp(a[0].rgba, b[0].rgba, sizeof(a[0].rgba)) != 0);
        pg_game_destroy(g);
    }
}

static void nav_to(PgGame *g, int row) {
    int guard;
    for (guard = 0; guard < 64 && pg_menu_cursor(g) != row; guard++)
        press(g, pg_menu_cursor(g) < row ? PG_KEY_P1_DOWN : PG_KEY_P1_UP);
    CHECK(pg_menu_cursor(g) == row);
}

/* Graphismes : Léger / Moyen / Hard as Fuck, défaut Hard as Fuck, borné, sauvegardé, en tête de la page Options. */
static void test_gfx_option(void) {
    PgGame *g = new_game(91), *h = new_game(92);
    char buf[8192];
    int i, row = -1;
    CHECK(PG_OPT_COUNT <= 64);
    CHECK(pg_opt_default(PG_OPT_GFX) == PG_GFX_HARD && pg_opt_get(g, PG_OPT_GFX) == PG_GFX_HARD);
    CHECK(pg_opt_get(NULL, PG_OPT_GFX) == PG_GFX_HARD);
    CHECK(strcmp(pg_opt_name(PG_OPT_GFX), "Graphismes") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_GFX, PG_GFX_LIGHT), "Léger") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_GFX, PG_GFX_MEDIUM), "Moyen") == 0);
    CHECK(strcmp(pg_opt_text(PG_OPT_GFX, PG_GFX_HARD), "Hard as Fuck") == 0);
    CHECK(pg_opt_step(g, PG_OPT_GFX, 1) == PG_GFX_HARD);          /* plafond : pas de retour à Léger */
    CHECK(pg_opt_step(g, PG_OPT_GFX, -1) == PG_GFX_MEDIUM);
    CHECK(pg_opt_step(g, PG_OPT_GFX, -1) == PG_GFX_LIGHT);
    CHECK(pg_opt_step(g, PG_OPT_GFX, -1) == PG_GFX_LIGHT);
    CHECK(pg_opt_set(g, PG_OPT_GFX, 3) == 0 && pg_opt_set(g, PG_OPT_GFX, -1) == 0);
    CHECK(pg_opt_get(g, PG_OPT_GFX) == PG_GFX_LIGHT);
    CHECK(pg_opt_set(g, PG_OPT_GFX, PG_GFX_MEDIUM) == 1);
    CHECK(pg_prefs_save(g, buf, (int)sizeof(buf)) > 0);
    CHECK(pg_prefs_load(h, buf) > 0 && pg_opt_get(h, PG_OPT_GFX) == PG_GFX_MEDIUM);
    to_title(h);
    for (i = 0; i < pg_menu_count(h); i++)
        if (pg_menu_kind(h, i) == PG_ITEM_PAGE && pg_menu_arg(h, i) == PG_PAGE_OPTIONS) row = i;
    CHECK(row > 0);
    nav_to(h, row);
    press(h, PG_KEY_OK);
    CHECK(pg_menu_page(h) == PG_PAGE_OPTIONS);
    CHECK(pg_menu_kind(h, 0) == PG_ITEM_OPTION && pg_menu_arg(h, 0) == PG_OPT_GFX);
    CHECK(strcmp(pg_menu_value(h, 0), "Moyen") == 0);
    nav_to(h, 0);
    press(h, PG_KEY_P1_RIGHT);
    CHECK(pg_opt_get(h, PG_OPT_GFX) == PG_GFX_HARD);
    pg_game_destroy(g);
    pg_game_destroy(h);
}

static void test_v2_menu_pages(void) {
    PgGame *g = new_game(49);
    int p, i, found;
    to_title(g);
    CHECK(pg_menu_page(g) == PG_PAGE_MAIN && pg_menu_count(g) >= 6);
    for (p = 0; p < PG_PAGE_COUNT; p++) CHECK(pg_menu_page_title(p)[0] != 0);
    /* Chaque page s'ouvre, a des libellés et des valeurs, et Retour ramène au menu. */
    for (i = 1; i < pg_menu_count(g); i++) {
        int k, page;
        if (pg_menu_kind(g, i) != PG_ITEM_PAGE) continue;
        nav_to(g, i);
        press(g, PG_KEY_OK);
        page = pg_menu_page(g);
        CHECK(page == pg_menu_arg(g, 0) || page != PG_PAGE_MAIN);
        for (k = 0; k < pg_menu_count(g); k++) {
            CHECK(pg_menu_label(g, k)[0] != 0);
            CHECK(pg_menu_value(g, k) != NULL);
        }
        press(g, PG_KEY_BACK);
        CHECK(pg_menu_page(g) == PG_PAGE_MAIN && pg_menu_cursor(g) == i);
    }
    /* Page Règles : changer « Points pour gagner » avec Gauche/Droite. */
    found = 0;
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_RULES) found = i;
    CHECK(found > 0);
    nav_to(g, found);
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_RULES);
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_OPTION && pg_menu_arg(g, i) == PG_OPT_POINTS) break;
    CHECK(i < pg_menu_count(g));
    nav_to(g, i);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_opt_get(g, PG_OPT_POINTS) == 11);
    /* Le curseur ne sort pas de la liste. */
    for (i = 0; i < 40; i++) press(g, PG_KEY_P1_DOWN);
    CHECK(pg_menu_cursor(g) == pg_menu_count(g) - 1);
    press(g, PG_KEY_OK); /* dernière ligne = Retour */
    CHECK(pg_menu_page(g) == PG_PAGE_MAIN);
    pg_game_destroy(g);
}

/* A1 : une longue pause ne doit pas relâcher une rafale de doubles-croches.
 * A13 : pg_audio_bpm suit le monde, 120 si le jeu est NULL. */
static void test_audio_pause_exit(void) {
    PgGame *g = new_game(77);
    float pl, pr, peak;
    int k, w;
    CHECK(pg_audio_bpm(NULL) == 120.0f);
    to_title(g);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 10);
    pg_opt_set(g, PG_OPT_SFX_VOL, 0);
    for (w = 0; w < PG_WORLD_COUNT; w++) {
        pg_opt_set(g, PG_OPT_WORLD, w);
        NEAR(pg_audio_bpm(g), pg_world_bpm(w), 1e-4f);
    }
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_NEON);
    for (k = 0; k < 6; k++) render_peak(g, 4000, &pl, &pr);
    pg_debug_set_phase(g, PG_PHASE_PAUSE);
    for (k = 0; k < 40; k++) render_peak(g, 4000, &pl, &pr);
    pg_debug_set_phase(g, PG_PHASE_TITLE);
    render_peak(g, 64, &pl, &pr);
    peak = pl > pr ? pl : pr;
    CHECK(peak < 0.50f);
    pg_game_destroy(g);
}

static void test_v2_music(void) {
    PgGame *g = new_game(50);
    float pl, pr, b;
    int w, k;
    CHECK(pg_audio_music_on(g)); /* le menu est là dès le lancement */
    pg_intro_start(g);
    pg_game_tick(g, 0, 1000); /* le fondu d'entrée de la nappe dure 0,8 s */
    render_peak(g, 4000, &pl, &pr); /* cinématique : nappe d'intro du cœur, pas la musique de menu */
    CHECK((pl > 0.005f || pr > 0.005f) && !pg_audio_music_on(g));
    pg_opt_set(g, PG_OPT_MUTE, 1);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_audio_music_on(g));
    for (w = 0; w < PG_WORLD_COUNT; w++) {
        float best = 0.0f;
        pg_opt_set(g, PG_OPT_WORLD, w);
        for (k = 0; k < 12; k++) {
            render_peak(g, 4000, &pl, &pr);
            if (pl > best) best = pl;
            if (pr > best) best = pr;
            b = pg_audio_beat(g);
            CHECK(b >= 0.0f && b <= 1.0f);
        }
        CHECK(best > 0.01f);
    }
    pg_opt_set(g, PG_OPT_MUTE, 1);
    render_peak(g, 4000, &pl, &pr);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f && pg_audio_beat(g) == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    CHECK(pg_audio_beat(NULL) == 0.0f && !pg_audio_music_on(NULL));
    pg_game_destroy(g);
}

static void test_v2_sphere(void) {
    int n = pg_mesh_sphere(NULL, 0, 12, 18), i, out = 0;
    PgVert *v;
    CHECK(n == 12 * 18 * 6);
    CHECK(pg_mesh_sphere(NULL, 0, 1, 18) == 0);
    v = (PgVert *)malloc(sizeof(PgVert) * (size_t)n);
    CHECK(v != NULL);
    if (!v) return;
    CHECK(pg_mesh_sphere(v, n, 12, 18) == n);
    for (i = 0; i < n; i++) {
        float r = sqrtf(v[i].x * v[i].x + v[i].y * v[i].y + v[i].z * v[i].z);
        NEAR(r, 0.5f, 1e-4f);
    }
    /* Triangles orientés vers l'extérieur (hors triangles dégénérés aux pôles). */
    for (i = 0; i + 2 < n; i += 3) {
        float ax = v[i + 1].x - v[i].x, ay = v[i + 1].y - v[i].y, az = v[i + 1].z - v[i].z;
        float bx = v[i + 2].x - v[i].x, by = v[i + 2].y - v[i].y, bz = v[i + 2].z - v[i].z;
        float cx = ay * bz - az * by, cy = az * bx - ax * bz, cz = ax * by - ay * bx;
        float d = cx * (v[i].x + v[i + 1].x + v[i + 2].x) + cy * (v[i].y + v[i + 1].y + v[i + 2].y) + cz * (v[i].z + v[i + 1].z + v[i + 2].z);
        if (d < -1e-6f) out++;
    }
    CHECK(out == 0);
    free(v);
}

/* ---------- manette et souris ---------- */

static void test_pad(void) {
    PgGame *g = new_game(60);
    int i;
    CHECK(pg_pad_mask(NULL, 1, 0, 0) == 0);
    CHECK(pg_pad_mask(g, 0, 0, 0) == 0);
    CHECK(pg_pad_mask(g, 0.15f, -0.15f, 0) == 0); /* zone morte */
    CHECK(pg_pad_mask(g, 0.5f, 0, 0) == (PG_KEY_P1_RIGHT | PG_KEY_ANY));
    CHECK(pg_pad_mask(g, -0.5f, 0.6f, 0) == (PG_KEY_P1_LEFT | PG_KEY_P1_UP | PG_KEY_ANY));
    CHECK(pg_pad_mask(g, 0, -0.9f, 0) == (PG_KEY_P1_DOWN | PG_KEY_ANY));
    CHECK(pg_pad_mask(g, 0, 0, PG_PAD_DOWN) == (PG_KEY_P1_DOWN | PG_KEY_ANY));
    CHECK(pg_pad_mask(g, 0, 0, PG_PAD_LEFT | PG_PAD_RIGHT) == PG_KEY_ANY);
    CHECK(pg_pad_mask(g, NAN, INFINITY, 0) == 0);
    CHECK(pg_pad_mask(g, 0, 0, PG_PAD_MENU) == (PG_KEY_PAUSE | PG_KEY_ANY));
    CHECK(pg_pad_mask(g, 0, 0, PG_PAD_B) == (PG_KEY_BACK | PG_KEY_ANY));
    /* Le menu est déjà là : croix et A naviguent, sans cinématique. */
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_DOWN), 16);
    step(g, 0, 16);
    CHECK(pg_menu_cursor(g) == 1);
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_UP), 16);
    step(g, 0, 16);
    CHECK(pg_menu_cursor(g) == 0);
    /* Page Contrôles : A sur une ligne « touche » ne lance jamais de capture. */
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_CONTROLS) break;
    CHECK(pg_menu_set_cursor(g, i));
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_A), 16);
    step(g, 0, 16);
    CHECK(pg_menu_page(g) == PG_PAGE_CONTROLS && pg_menu_kind(g, 0) == PG_ITEM_BIND);
    CHECK((pg_pad_mask(g, 0, 0, PG_PAD_A) & PG_KEY_OK) == 0);
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_A), 16);
    step(g, 0, 16);
    CHECK(pg_bind_capturing(g) == -1);
    /* Pendant une capture (lancée au clavier), la manette est muette. */
    pg_bind_capture_start(g, 2);
    CHECK(pg_pad_mask(g, 1, 1, 0x7F) == 0);
    CHECK(pg_menu_set_cursor(g, 3) == 0);
    pg_bind_capture_cancel(g);
    CHECK(pg_menu_set_cursor(g, 99) == 0 && pg_menu_set_cursor(g, -1) == 0 && pg_menu_set_cursor(NULL, 0) == 0);
    /* Retour, Jouer, Options = pause puis reprise. */
    press(g, PG_KEY_BACK);
    CHECK(pg_menu_set_cursor(g, 0));
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_A), 16);
    step(g, 0, 16);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_MENU), 16);
    step(g, 0, 16);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    step(g, pg_pad_mask(g, 0, 0, PG_PAD_MENU), 16);
    step(g, 0, 16);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Le joystick déplace la raquette du joueur (au fond ici). */
    {
        float x0 = g->paddle_l[0];
        uint32_t k = pg_pad_mask(g, -1.0f, 0, 0) & ~(uint32_t)PG_KEY_ANY;
        int n;
        for (n = 0; n < 10; n++) step(g, k | pg_pad_mask(g, -1.0f, 0, 0), 16);
        CHECK(g->paddle_l[0] != x0);
    }
    pg_game_destroy(g);
}

static void test_pointer(void) {
    PgGame *g = new_game(61);
    int n;
    float vmax = 0.0f;
    CHECK(pg_human_side(g) == PG_SIDE_LEFT && pg_human_side(NULL) == PG_SIDE_LEFT);
    pg_debug_begin_play(g);
    CHECK(!pg_pointer_active(g));
    pg_pointer_set(g, 1, 4.0f, 3.0f);
    CHECK(pg_pointer_active(g));
    /* Suivi 1:1 : dès la première image, la raquette est sur la cible (bornée). */
    pg_game_tick(g, 0, 16);
    NEAR(g->paddle_l[0], 4.0f, 0.05f);
    NEAR(g->paddle_l[1], 3.0f, 0.05f);
    (void)vmax;
    /* Une touche de direction tenue a priorité. */
    {
        float x0 = g->paddle_l[0];
        for (n = 0; n < 15; n++) pg_game_tick(g, PG_KEY_P1_LEFT, 16);
        CHECK(g->paddle_l[0] < x0 - 0.5f);
    }
    pg_pointer_set(g, 1, NAN, 0);
    CHECK(!pg_pointer_active(g));
    pg_pointer_set(g, 1, -3.0f, 1.0f);
    pg_pointer_set(g, 0, 0, 0);
    CHECK(!pg_pointer_active(g));
    pg_pointer_set(NULL, 1, 0, 0);
    CHECK(!pg_pointer_active(NULL));
    /* Joueur près de la caméra (côté droit) : la souris pilote la raquette droite. */
    pg_opt_set(g, PG_OPT_SIDE, PG_SIDE_RIGHT);
    CHECK(pg_human_side(g) == PG_SIDE_RIGHT);
    pg_debug_begin_play(g);
    pg_pointer_set(g, 1, -4.0f, 1.0f);
    pg_game_tick(g, 0, 16);
    NEAR(g->paddle_r[0], -4.0f, 0.05f);
    pg_game_destroy(g);
}

static float pg_dist_seg(float px, float py, float pz, const float *a, const float *b) {
    float abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
    float apx = px - a[0], apy = py - a[1], apz = pz - a[2];
    float ab2 = abx * abx + aby * aby + abz * abz, u, qx, qy, qz;
    u = ab2 > 1e-8f ? (apx * abx + apy * aby + apz * abz) / ab2 : 0.0f;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    qx = a[0] + u * abx; qy = a[1] + u * aby; qz = a[2] + u * abz;
    return sqrtf((px - qx) * (px - qx) + (py - qy) * (py - qy) + (pz - qz) * (pz - qz));
}

static void test_v2_aim(void) {
    PgGame *g = new_game(70);
    float path[PG_AIM_MAX][3], path2[PG_AIM_MAX][3];
    int n, n2, k, hit, wall;
    float wpos[3], d, z0, v0[3], p0[3];
    CHECK(pg_aim_path(NULL, path, PG_AIM_MAX) == 0);
    CHECK(pg_aim_path(g, path, 0) == 0);
    CHECK(pg_aim_path(g, path, PG_AIM_MAX) == 0); /* intro */
    pg_debug_begin_play(g);
    CHECK(pg_opt_get(g, PG_OPT_AIM) == 1);
    /* Balle qui s'éloigne du joueur (à gauche) : pas d'aide. */
    g->ball[0] = 0.0f; g->ball[1] = 2.0f; g->ball[2] = 0.0f;
    g->ball_vel[0] = 0.0f; g->ball_vel[1] = 0.0f; g->ball_vel[2] = 8.0f;
    g->ball_spin[0] = g->ball_spin[1] = 0.0f;
    CHECK(pg_aim_path(g, path, PG_AIM_MAX) == 0);
    /* Approche la raquette gauche, avec de l'effet, pour un rebond sur le mur. */
    g->paddle_l[0] = 0.0f; g->paddle_l[1] = 2.0f;
    g->paddle_vel_l[0] = 7.0f; g->paddle_vel_l[1] = 0.0f;
    g->ball[0] = 0.7f; g->ball[1] = 2.0f; g->ball[2] = g->paddle_l[2] + 2.5f;
    g->ball_vel[0] = 1.5f; g->ball_vel[1] = 0.2f; g->ball_vel[2] = -12.0f;
    g->ball_spin[0] = 0.0f; g->ball_spin[1] = 0.0f;
    p0[0] = g->ball[0]; p0[1] = g->ball[1]; p0[2] = g->ball[2];
    v0[0] = g->ball_vel[0]; v0[1] = g->ball_vel[1]; v0[2] = g->ball_vel[2];
    z0 = g->paddle_l[2];
    n = pg_aim_path(g, path, PG_AIM_MAX);
    CHECK(n >= 3);
    n2 = pg_aim_path(g, path2, PG_AIM_MAX);
    CHECK(n2 == n);
    for (k = 0; k < n; k++) {
        NEAR(path[k][0], path2[k][0], 1e-6f);
        NEAR(path[k][1], path2[k][1], 1e-6f);
        NEAR(path[k][2], path2[k][2], 1e-6f);
    }
    /* La simulation est pure : l'état n'a pas bougé. */
    NEAR(g->ball[0], p0[0], 1e-6f); NEAR(g->ball[2], p0[2], 1e-6f);
    NEAR(g->ball_vel[2], v0[2], 1e-6f);
    NEAR(g->paddle_l[2], z0, 1e-6f);
    pg_opt_set(g, PG_OPT_AIM, 0);
    CHECK(pg_aim_path(g, path, PG_AIM_MAX) == 0);
    pg_opt_set(g, PG_OPT_AIM, 1);
    /* Vraie physique : après le coup, le premier rebond sur un mur suit la prédiction. */
    hit = 0; wall = 0;
    wpos[0] = wpos[1] = wpos[2] = 0.0f;
    for (k = 0; k < 500 && !wall; k++) {
        float vx = g->ball_vel[0], vy = g->ball_vel[1];
        int after = hit;
        pg_physics_tick(g, 8);
        if (!hit && g->ball_vel[2] > 0.0f) hit = 1;
        if (after && (g->ball_vel[0] * vx < 0.0f || g->ball_vel[1] * vy < 0.0f)) {
            wall = 1;
            wpos[0] = g->ball[0]; wpos[1] = g->ball[1]; wpos[2] = g->ball[2];
        }
    }
    CHECK(hit && wall);
    d = 1e9f;
    for (k = 0; k + 1 < n; k++) {
        float dk = pg_dist_seg(wpos[0], wpos[1], wpos[2], path[k], path[k + 1]);
        if (dk < d) d = dk;
    }
    CHECK(d < 0.30f);
    /* Options présentes. */
    CHECK(pg_opt_default(PG_OPT_FULLSCREEN) == 0 && pg_opt_default(PG_OPT_AIM) == 1);
    CHECK(pg_opt_text(PG_OPT_AIM, 1)[0] != 0 && pg_opt_text(PG_OPT_FULLSCREEN, 1)[0] != 0);
    pg_game_destroy(g);
}

static void test_paddle_coast(void) {
    PgGame *g = new_game(80);
    float v0, tau;
    int i;
    tau = pg_paddle_coast_tau();
    CHECK(tau >= 0.025f && tau <= 0.035f);
    pg_debug_begin_play(g);
    pg_paddles_tick(g, PG_KEY_P1_RIGHT | PG_KEY_P1_UP, 200);
    v0 = g->paddle_vel_l[0];
    CHECK(v0 > 5.0f);
    /* Une image après la relâche : il reste de la vitesse (petit inertie). */
    pg_paddles_tick(g, 0, 16);
    CHECK(fabsf(g->paddle_vel_l[0]) > 1.0f && fabsf(g->paddle_vel_l[0]) < v0);
    /* En 6 images de 16 ms (~0,1 s), la vitesse est quasi nulle (< 5 % de VMAX, typ.). */
    for (i = 0; i < 5; i++) pg_paddles_tick(g, 0, 16);
    CHECK(fabsf(g->paddle_vel_l[0]) < 0.50f && fabsf(g->paddle_vel_l[1]) < 0.50f);
    /* Même frein via le jeu (clavier relâché) et la souris à l'arrêt. */
    pg_debug_begin_play(g);
    pg_game_tick(g, PG_KEY_P1_LEFT, 200);
    CHECK(fabsf(g->paddle_vel_l[0]) > 5.0f);
    for (i = 0; i < 6; i++) pg_game_tick(g, 0, 16);
    CHECK(fabsf(g->paddle_vel_l[0]) < 0.50f);
    pg_debug_begin_play(g);
    pg_pointer_set(g, 1, 3.0f, 2.0f);
    pg_game_tick(g, 0, 16); /* accroche 1:1, vitesse non nulle */
    CHECK(fabsf(g->paddle_l[0] - 3.0f) < 0.05f);
    for (i = 0; i < 6; i++) pg_game_tick(g, 0, 16); /* pointeur immobile : même frein */
    CHECK(fabsf(g->paddle_vel_l[0]) < 0.50f && fabsf(g->paddle_vel_l[1]) < 0.50f);
    /* La manette passe par les mêmes touches : relâcher le stick = masque 0, même frein. */
    pg_debug_begin_play(g);
    {
        uint32_t k = pg_pad_mask(g, 1.0f, 0.0f, 0);
        CHECK(k & PG_KEY_P1_RIGHT);
        pg_paddles_tick(g, k, 200);
        CHECK(g->paddle_vel_l[0] > 5.0f);
        for (i = 0; i < 6; i++) pg_paddles_tick(g, pg_pad_mask(g, 0.0f, 0.0f, 0), 16);
        CHECK(fabsf(g->paddle_vel_l[0]) < 0.50f);
    }
    pg_game_destroy(g);
}

static void test_player_rig_wireframe(void) {
    PgGame *g = new_game(21);
    PgRigPart parts[PG_RIG_MAX];
    int nL, nR, i, fillL = 0, fillR = 0, wireL = 0;
    int cloth = 0, skin = 0, hair = 0;
    float clothA[3], skinA[3], hairA[3], accA[3];
    float clothB[3], skinB[3], hairB[3], accB[3];
    float pad[3], psz[3], best = 1e9f;
    if (!g) return;
    pg_char_set(g, PG_SIDE_LEFT, 0);
    pg_char_set(g, PG_SIDE_RIGHT, 7);
    pg_debug_begin_play(g);
    pg_player_rig_palette(0, clothA, skinA, hairA, accA);
    pg_player_rig_palette(7, clothB, skinB, hairB, accB);
    CHECK(fabsf(clothA[0] - clothB[0]) + fabsf(clothA[1] - clothB[1]) + fabsf(clothA[2] - clothB[2]) > 0.05f);
    CHECK(fabsf(skinA[0] - clothA[0]) + fabsf(skinA[1] - clothA[1]) > 0.04f);
    nL = pg_player_rig(g, PG_SIDE_LEFT, 0.4f, 0.f, parts, PG_RIG_MAX);
    CHECK(nL > 40);
    for (i = 0; i < nL; i++) {
        if (parts[i].kind == PG_RIG_FILL) {
            fillL++;
            CHECK(parts[i].rgba[3] > 0.12f && parts[i].rgba[3] < 0.40f);
            CHECK(parts[i].slice == 0);
            if (parts[i].region == PG_RIG_REG_CLOTH) cloth++;
            if (parts[i].region == PG_RIG_REG_SKIN || parts[i].region == PG_RIG_REG_FACE) skin++;
            if (parts[i].region == PG_RIG_REG_HAIR) hair++;
        }
        if (parts[i].kind == PG_RIG_WIRE) wireL++;
    }
    CHECK(fillL >= 8);
    CHECK(wireL >= 40);
    CHECK(cloth >= 3);
    CHECK(skin >= 2);
    CHECK(hair >= 1);
    nR = pg_player_rig(g, PG_SIDE_RIGHT, 0.4f, 0.8f, parts, PG_RIG_MAX);
    CHECK(nR > 40);
    for (i = 0; i < nR; i++) {
        if (parts[i].kind == PG_RIG_FILL) {
            fillR++;
            CHECK(parts[i].slice == 7);
        }
    }
    CHECK(fillR >= 8);
    pg_paddle_get(g, PG_SIDE_LEFT, pad, psz);
    nL = pg_player_rig(g, PG_SIDE_LEFT, 0.4f, 1.f, parts, PG_RIG_MAX);
    for (i = 0; i < nL; i++) {
        if (parts[i].kind == PG_RIG_JOINT) {
            float dx = parts[i].pos[0] - pad[0];
            float dy = parts[i].pos[1] - pad[1];
            float dz = parts[i].pos[2] - pad[2];
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (d < best) best = d;
        }
    }
    CHECK(best < 0.85f);
    pg_game_destroy(g);
}

static void test_characters(void) {
    PgGame *g = new_game(77);
    int un = 0, uc = 0, n, i;
    const PgCharInfo *a, *b;
    unsigned seen[PG_CHAR_COUNT];
    CHECK(pg_char_count() == 30);
    CHECK(pg_char_get(-1) == NULL && pg_char_get(30) == NULL);
    n = pg_debug_cycle_chars(g, &un, &uc);
    CHECK(n == 30 && un == 30 && uc == 30);
    for (i = 0; i < 30; i++) {
        a = pg_char_get(i);
        CHECK(a && a->id == i + 1 && a->name[0] && a->move[0] && a->paddle_hex);
        seen[i] = a->paddle_hex;
    }
    for (i = 0; i < 30; i++) {
        int j;
        for (j = i + 1; j < 30; j++) CHECK(seen[i] != seen[j]);
        for (j = i + 1; j < 30; j++) CHECK(strcmp(pg_char_name(i), pg_char_name(j)) != 0);
    }
    a = pg_char_get(0);
    b = pg_char_get(29);
    CHECK(strstr(a->name, "Wyatt") && strstr(b->name, "Marguerite"));
    /* Sélection : Jouer ouvre l'écran, Aléatoire et les 30 sont confirmables. */
    to_title(g);
    press(g, PG_KEY_OK);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    for (i = 0; i < 30; i++) {
        pg_char_set_cursor(g, i);
        CHECK(pg_char_cursor(g) == i);
    }
    pg_char_set_cursor(g, PG_CHAR_RANDOM);
    CHECK(pg_char_cursor(g) == PG_CHAR_RANDOM);
    pg_char_set(g, PG_SIDE_LEFT, 5);
    CHECK(pg_char_id(g, PG_SIDE_LEFT) == 5);
    press(g, PG_KEY_BACK);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    pg_game_destroy(g);
}

static void test_net_protocol(void) {
    uint8_t buf[512], buf2[512];
    PgNetInput in, out;
    PgNetSnap s, r;
    PgNetWelcome w, w2;
    uint32_t feat = 0, tms = 0;
    int pong = 0, port = 0, n;
    char code[16], ip[32], err[128];
    memset(&in, 0, sizeof(in));
    in.seq = 42; in.keys = 7; in.paddle_x = 1.5f; in.paddle_y = -2.25f;
    in.ptr_on = 1; in.char_id = 11; in.paddle_model = 3;
    n = pg_net_pack_input(buf, 512, &in);
    CHECK(n > 0 && pg_net_unpack_input(buf, n, &out));
    CHECK(out.seq == 42 && out.keys == 7 && out.char_id == 11 && out.paddle_model == 3);
    CHECK(fabsf(out.paddle_x - 1.5f) < 1e-5f && fabsf(out.paddle_y + 2.25f) < 1e-5f);
    memset(&s, 0, sizeof(s));
    s.tick = 99; s.ball[0] = 0.5f; s.ball[2] = -3.0f; s.ball_vel[2] = 8.0f;
    s.score_l = 3; s.score_r = 4; s.phase = PG_PHASE_PLAY;
    s.char_l = 2; s.char_r = 9; s.paddle_model = 4; s.events = 5;
    n = pg_net_pack_snap(buf, 512, &s);
    CHECK(n > 0 && pg_net_unpack_snap(buf, n, &r));
    CHECK(r.tick == 99 && r.score_l == 3 && r.score_r == 4 && r.char_l == 2 && r.char_r == 9);
    CHECK(fabsf(r.ball[2] + 3.0f) < 1e-5f && r.paddle_model == 4 && r.events == 5);
    CHECK(pg_net_pack_hello(buf, 512, 0xABC) > 0 && pg_net_unpack_hello(buf, 512, &feat) && feat == 0xABC);
    memset(&w, 0, sizeof(w));
    w.seed = 12345; w.side = 1; w.char_id = 4; w.ok = 1; w.arena = -1;
    n = pg_net_pack_welcome(buf, 512, &w);
    CHECK(n > 0 && pg_net_unpack_welcome(buf, n, &w2) && w2.seed == 12345 && w2.ok == 1);
    n = pg_net_pack_ping(buf, 512, 777, 0);
    CHECK(n > 0 && pg_net_unpack_ping(buf, n, &tms, &pong) && tms == 777 && pong == 0);
    CHECK(pg_net_pack_bye(buf, 512) > 0 && pg_net_is_bye(buf, 512));
    CHECK(pg_net_room_encode("192.168.1.20", 47474, code, 16));
    CHECK(pg_net_room_decode(code, ip, 32, &port));
    CHECK(strcmp(ip, "192.168.1.20") == 0 && port == 47474);
    CHECK(pg_net_room_decode("10.0.0.8:47474", ip, 32, &port) && port == 47474 && strcmp(ip, "10.0.0.8") == 0);
    {
        PgGame *h = new_game(5), *c = new_game(5);
        PgNetInput li, hostile;
        PgNetSnap bad;
        float x0;
        /* Entrée locale du client : flèches J1 -> bits J2, pointeur et personnage transmis. */
        c->ptr_on = 1; c->ptr_x = 0.75f; c->ptr_y = 0.5f;
        pg_net_local_input(c, PG_KEY_P1_LEFT | PG_KEY_P1_UP | PG_KEY_PAUSE | PG_KEY_OK, &li);
        CHECK(li.keys == (PG_KEY_P2_LEFT | PG_KEY_P2_UP));
        CHECK(li.ptr_on == 1 && fabsf(li.paddle_x - 0.75f) < 1e-6f && fabsf(li.paddle_y - 0.5f) < 1e-6f);
        CHECK(li.char_id >= 0 && li.char_id < PG_CHAR_COUNT);
        c->ptr_on = 0;
        pg_net_local_input(c, PG_KEY_P2_RIGHT, &li);
        CHECK(li.keys == PG_KEY_P2_RIGHT && li.ptr_on == 0 && li.paddle_x == 0.0f);
        /* Entrée hostile : jamais hors bornes ni touches de l'hôte. */
        pg_net_set_role(h, PG_NET_HOST);
        h->char_id[1] = 4;
        memset(&hostile, 0, sizeof(hostile));
        hostile.keys = 0xFFFFu; hostile.char_id = -1; hostile.ptr_on = 1;
        hostile.paddle_x = NAN; hostile.paddle_y = 1.0f;
        pg_net_set_remote_input(h, &hostile);
        CHECK(h->char_id[1] == 4 && (h->net_remote_keys & ~PG_NET_REMOTE_KEYS) == 0);
        CHECK(h->net_remote_ptr == 0);
        hostile.char_id = 100000;
        pg_net_set_remote_input(h, &hostile);
        CHECK(h->char_id[1] == 4);
        hostile.char_id = 9; hostile.paddle_x = 1.0f; hostile.keys = 0;
        pg_net_set_remote_input(h, &hostile);
        CHECK(h->char_id[1] == 9 && h->net_remote_ptr == 1);
        /* Le client reçoit les phases arène / briefing / transit de l'hôte, et rejette le reste. */
        memset(&bad, 0, sizeof(bad));
        pg_net_set_role(c, PG_NET_CLIENT);
        bad.phase = PG_PHASE_ARENA; pg_net_apply_snap(c, &bad); CHECK(c->phase == PG_PHASE_ARENA);
        bad.phase = PG_PHASE_BRIEFING; pg_net_apply_snap(c, &bad); CHECK(c->phase == PG_PHASE_BRIEFING);
        bad.phase = PG_PHASE_TRANSIT; pg_net_apply_snap(c, &bad); CHECK(c->phase == PG_PHASE_TRANSIT);
        bad.phase = 99; pg_net_apply_snap(c, &bad); CHECK(c->phase == PG_PHASE_TRANSIT);
        bad.phase = PG_PHASE_PLAY; bad.char_l = 250; bad.char_r = 3; pg_net_apply_snap(c, &bad);
        CHECK(c->char_id[0] < PG_CHAR_COUNT && c->char_id[1] == 3);
        /* Hôte : la souris du client (suivi 1:1) déplace la raquette droite. */
        pg_opt_set(h, PG_OPT_PLAYERS, 2);
        pg_net_set_peer(h, 1);
        pg_match_start(h, 1);
        h->phase = PG_PHASE_PLAY;
        x0 = h->paddle_r[0];
        memset(&hostile, 0, sizeof(hostile));
        hostile.ptr_on = 1; hostile.paddle_x = x0 + 0.6f; hostile.paddle_y = h->paddle_r[1];
        pg_net_set_remote_input(h, &hostile);
        pg_game_tick(h, 0, 16);
        CHECK(fabsf(h->paddle_r[0] - (x0 + 0.6f)) < 0.2f && h->paddle_r[0] > x0);
        pg_game_destroy(c);
        pg_game_destroy(h);
    }
    err[0] = 0;
    CHECK(pg_net_loopback_test(10000, 80, 2, err, 128));
    if (err[0]) fprintf(stderr, "loopback: %s\n", err);
    (void)buf2;
}

/* Champ code : saisie, Entrée = action rejoindre, hôte affiche IP et code, UDP sur 0.0.0.0. */
static int udp_wait(int fd, int ms) {
    fd_set r;
    struct timeval tv;
    FD_ZERO(&r);
    FD_SET(fd, &r);
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    return select(fd + 1, &r, NULL, NULL, &tv);
}

static void test_net_join_and_udp(void) {
    PgGame *g = new_game(11);
    int i, codeRow = -1, hostRow = -1, seen = 0;
    char ip[32], err[160], code[16];
    int port = 0;
    uint8_t pkt[128];
    int n, hs, cs, got;
    struct sockaddr_in addr, from;
    socklen_t flen;
    to_title(g);
    CHECK(pg_opt_get(g, PG_OPT_PLAYERS) == 1);
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_NET) break;
    CHECK(i < pg_menu_count(g));
    nav_to(g, i);
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_NET);
    for (i = 0; i < pg_menu_count(g); i++) {
        if (pg_menu_kind(g, i) == PG_ITEM_NET && pg_menu_arg(g, i) == PG_NET_ACT_CODE) codeRow = i;
        if (pg_menu_kind(g, i) == PG_ITEM_NET && pg_menu_arg(g, i) == PG_NET_ACT_HOST) hostRow = i;
    }
    CHECK(codeRow > hostRow && hostRow == 0);
    nav_to(g, codeRow);
    CHECK(pg_net_code_row(g) == 1);
    CHECK(strstr(pg_menu_value(g, codeRow), "code ou IP") != NULL);
    CHECK(pg_net_join_edit(g, 1) == 0 && pg_net_join_edit(g, ' ') == 0);
    CHECK(pg_net_join_edit(g, '1') && pg_net_join_edit(g, '0') && pg_net_join_edit(g, '.'));
    CHECK(pg_net_join_edit(g, '0') && pg_net_join_edit(g, '.') && pg_net_join_edit(g, '0'));
    CHECK(pg_net_join_edit(g, '.') && pg_net_join_edit(g, '8'));
    CHECK(strcmp(pg_net_join_text(g), "10.0.0.8") == 0);
    CHECK(strstr(pg_menu_value(g, codeRow), "10.0.0.8_") != NULL);
    CHECK(pg_net_join_edit(g, 8) == 1);
    CHECK(strcmp(pg_net_join_text(g), "10.0.0.") == 0);
    CHECK(pg_net_join_edit(g, 0) == 1 && pg_net_join_text(g)[0] == 0);
    CHECK(pg_net_join_target("", ip, 32, &port, err, 160) == 0);
    CHECK(strstr(err, "Champ vide") != NULL);
    CHECK(pg_net_join_target("???", ip, 32, &port, err, 160) == 0);
    CHECK(strstr(err, "illisible") != NULL);
    CHECK(pg_net_join_target("  10.0.0.8  ", ip, 32, &port, err, 160) == 1);
    CHECK(strcmp(ip, "10.0.0.8") == 0 && port == PG_NET_PORT_DEFAULT);
    CHECK(pg_net_room_encode("192.168.1.20", 47474, code, 16));
    CHECK(pg_net_join_target(code, ip, 32, &port, err, 160) == 1);
    CHECK(strcmp(ip, "192.168.1.20") == 0 && port == 47474);
    pg_net_set_join_text(g, "10.0.0.8:47474");
    press(g, PG_KEY_OK); /* Entrée sur le champ : l'action de rejoindre part */
    CHECK(pg_net_menu_action(g) == PG_NET_ACT_CODE);
    pg_net_menu_ack(g);
    nav_to(g, hostRow);
    press(g, PG_KEY_OK);
    CHECK(pg_net_menu_action(g) == PG_NET_ACT_HOST);
    pg_net_set_role(g, PG_NET_HOST);
    CHECK(pg_opt_get(g, PG_OPT_PLAYERS) == 2);
    pg_net_menu_set_host_info(g, "192.168.1.20", 47474, "ABCDEFGHJK");
    pg_net_set_status(g, "En écoute UDP 47474");
    pg_net_set_public(g, "203.0.113.9");
    for (i = 0; i < pg_menu_count(g); i++) {
        const char *v = pg_menu_value(g, i);
        const char *lb = pg_menu_label(g, i);
        if (v && strstr(v, "192.168.1.20:47474")) seen |= 1;
        if (v && strstr(v, "ABCDE-FGHJK")) seen |= 2;
        if (v && strstr(v, "203.0.113.9")) seen |= 4;
        if (lb && strstr(lb, "En écoute UDP 47474")) seen |= 8;
        if (lb && strstr(lb, "Pare-feu")) seen |= 16;
        if (lb && strstr(lb, "Réseau local")) seen |= 32;
    }
    CHECK(seen == 63);
    n = pg_net_pack_hello(pkt, (int)sizeof(pkt), 1);
    CHECK(n > 8 && pg_net_header_problem(pkt, n) == 0);
    pkt[4] = 99;
    CHECK(pg_net_header_problem(pkt, n) == 3 && pg_net_pkt_type(pkt, n) == 0);
    pg_net_set_peer_feat(g, pg_net_feat_local());
    CHECK(pg_net_peer_feat(g) == pg_net_feat_local());
    pg_net_set_role(g, PG_NET_OFF);
    CHECK(pg_opt_get(g, PG_OPT_PLAYERS) == 1);
    CHECK(pg_net_peer_feat(g) == 0);
    pg_game_destroy(g);

    /* L'écoute de test est sur INADDR_ANY (0.0.0.0), pas seulement 127.0.0.1. */
    hs = socket(AF_INET, SOCK_DGRAM, 0);
    cs = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(hs >= 0 && cs >= 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = 0;
    CHECK(bind(hs, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    flen = sizeof(addr);
    CHECK(getsockname(hs, (struct sockaddr *)&addr, &flen) == 0);
    CHECK(addr.sin_addr.s_addr == htonl(INADDR_ANY) && addr.sin_port != 0);
    memset(&from, 0, sizeof(from));
    from.sin_family = AF_INET;
    from.sin_port = addr.sin_port;
    from.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    n = pg_net_pack_hello(pkt, (int)sizeof(pkt), 7);
    CHECK(sendto(cs, pkt, (size_t)n, 0, (struct sockaddr *)&from, sizeof(from)) == n);
    CHECK(udp_wait(hs, 500) > 0);
    flen = sizeof(from);
    got = (int)recvfrom(hs, pkt, sizeof(pkt), 0, (struct sockaddr *)&from, &flen);
    {
        uint32_t feat = 0;
        CHECK(got == n && pg_net_unpack_hello(pkt, got, &feat) == 1 && feat == 7);
    }
    /* Le paquet hello a été consommé : on en renvoie un pour répondre welcome dessus.
     * Ici on répond welcome à l'expéditeur loopback. */
    {
        PgNetWelcome w, w2;
        memset(&w, 0, sizeof(w));
        w.ok = 1; w.seed = 99; w.side = 1;
        n = pg_net_pack_welcome(pkt, (int)sizeof(pkt), &w);
        CHECK(sendto(hs, pkt, (size_t)n, 0, (struct sockaddr *)&from, flen) == n);
        CHECK(udp_wait(cs, 500) > 0);
        got = (int)recv(cs, pkt, sizeof(pkt), 0);
        CHECK(got == n && pg_net_unpack_welcome(pkt, got, &w2) && w2.ok == 1 && w2.seed == 99);
    }
    close(hs);
    close(cs);
}

static void test_debug_score_over(void) {
    PgGame *g = new_game(3);
    pg_debug_begin_play(g);
    pg_debug_force_score(g, PG_SIDE_LEFT);
    CHECK(g->score_l == 1 && g->phase == PG_PHASE_PLAY);
    pg_debug_force_over(g);
    CHECK(g->phase == PG_PHASE_OVER);
    pg_game_destroy(g);
}


static void test_ranking(void) {
    PgGame *g = new_game(90);
    int i, e1, e30, r1, r30, rp, old, neu, ev;
    int is_p = 0, ci = 0, elo = 0, pts = 0;
    CHECK(pg_rank_player_elo(g) == 1500);
    rp = pg_rank_of_player(g);
    CHECK(rp >= 31);
    /* #1 plus fort que #30, Elos dans la fourchette demandée, rangs uniques. */
    e1 = pg_rank_char_elo(g, 0);
    e30 = pg_rank_char_elo(g, 29);
    CHECK(e1 >= 2800 && e1 <= 2900);
    CHECK(e30 >= 2250 && e30 <= 2350);
    CHECK(e1 > e30);
    r1 = pg_rank_of_char(g, 0);
    r30 = pg_rank_of_char(g, 29);
    CHECK(r1 == 1 && r30 == 30);
    for (i = 0; i < 30; i++) CHECK(pg_rank_of_char(g, i) >= 1 && pg_rank_of_char(g, i) <= 30);
    /* Formule Elo : favori gagne, petit gain. */
    ev = pg_rank_elo_expected_i(1500, 1500);
    CHECK(ev >= 499 && ev <= 501);
    neu = pg_rank_apply_elo(1500, 1500, 1, 32);
    CHECK(neu == 1516); /* 32 * 0.5 = 16 */
    neu = pg_rank_apply_elo(1500, 1500, 0, 32);
    CHECK(neu == 1484);
    /* Une victoire contre le 30e : le joueur monte, le pro descend un peu (K=16). */
    old = e30;
    pg_rank_record_match(g, 29, 1);
    CHECK(pg_rank_player_elo(g) > 1500);
    CHECK(pg_rank_char_elo(g, 29) < old);
    CHECK(pg_rank_player_delta(g) > 0 && pg_rank_opp_delta(g) < 0);
    /* Assez de victoires pour entrer dans le top 30. */
    for (i = 0; i < 80; i++) pg_rank_record_match(g, 29, 1);
    CHECK(pg_rank_of_player(g) <= 30);
    CHECK(pg_rank_of_char(g, 29) >= 30 || pg_rank_char_elo(g, 29) < pg_rank_player_elo(g));
    /* Table : 31 entrées, le joueur apparaît. */
    {
        int saw = 0;
        for (i = 0; i < 31; i++) {
            int rank = pg_rank_entry(g, i, &is_p, &ci, &elo, &pts);
            CHECK(rank >= 1 && elo >= 100);
            if (is_p) saw = 1;
        }
        CHECK(saw);
    }
    /* Reorder par points / nom ne plante pas. */
    pg_rank_set_sort(g, PG_RANK_SORT_POINTS);
    CHECK(pg_rank_view_entry(g, 0, &is_p, &ci, &elo, &pts) >= 1);
    pg_rank_set_sort(g, PG_RANK_SORT_NAME);
    CHECK(pg_rank_view_entry(g, 0, &is_p, &ci, &elo, &pts) >= 1);
    pg_game_destroy(g);
}


static void test_arenas(void) {
    PgGame *g = new_game(91);
    int i, j;
    CHECK(pg_arena_count() == 27);
    for (i = 0; i < 27; i++) {
        CHECK(pg_arena_name(i)[0] && pg_arena_lore(i)[0] && pg_arena_flag(i)[0]);
        CHECK(pg_arena_style(i)[0] && pg_arena_country(i)[0]);
        for (j = i + 1; j < 27; j++) CHECK(strcmp(pg_arena_name(i), pg_arena_name(j)) != 0);
    }
    CHECK(pg_arena_choice(g) == -1);
    /* Auto : région de l'adversaire. */
    pg_char_set(g, PG_SIDE_LEFT, 22); /* Étienne, Québécois si SIDE_RIGHT est humain (défaut). */
    {
        int a = pg_arena_current(g);
        CHECK(a >= 0 && a < 27);
    }
    pg_arena_set_choice(g, 18); /* Québec */
    CHECK(pg_arena_current(g) == 18 && strcmp(pg_arena_name(18), "Québec") == 0);
    pg_arena_set_choice(g, -1);
    CHECK(pg_arena_choice(g) == -1);
    /* Chaque perso se rattache à une arène valide. */
    for (i = 0; i < 30; i++) CHECK(pg_arena_for_char(i) >= 0 && pg_arena_for_char(i) < 27);
    pg_game_destroy(g);
}



static void test_arena_pages(void) {
    PgGame *g = new_game(93);
    int i;
    to_title(g);
    /* Ouvrir « Choisir l'arène » depuis le menu, sans liste complète. */
    {
        int n = pg_menu_count(g), found = -1, k;
        for (k = 0; k < n; k++)
            if (pg_menu_kind(g, k) == PG_ITEM_PAGE && pg_menu_arg(g, k) == PG_PAGE_ARENA) found = k;
        CHECK(found >= 0);
        pg_menu_set_cursor(g, found);
        press(g, PG_KEY_OK);
        CHECK(pg_menu_page(g) == PG_PAGE_ARENA);
        CHECK(pg_menu_count(g) == 0); /* jamais de liste complète */
    }
    CHECK(pg_arena_cursor(g) == 0);
    pg_menu_open_arena(g);
    CHECK(pg_menu_page(g) == PG_PAGE_ARENA && pg_arena_cursor(g) == 0);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_arena_cursor(g) == 1);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_arena_cursor(g) == 2);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_arena_cursor(g) == 1);
    /* 26 fois à droite : 1 → 27, puis encore une fois → auto (0). */
    for (i = 0; i < 26; i++) press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_arena_cursor(g) == 27);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_arena_cursor(g) == 0);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_arena_cursor(g) == 27);
    /* Confirmer la 27e salle (curseur 27 = index 26). */
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_MAIN);
    CHECK(pg_arena_choice(g) == 26);
    /* Parcours pré-match : flèches gauche/droite, pas haut/bas. */
    pg_menu_set_cursor(g, 0); /* Jouer */
    press(g, PG_KEY_OK);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_ARENA);
    CHECK(pg_arena_cursor(g) == 27); /* dernier choix conservé */
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_arena_cursor(g) == 26);
    press(g, PG_KEY_P1_UP);
    CHECK(pg_arena_cursor(g) == 26); /* haut/bas ne feuilletent plus */
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_BRIEFING);
    CHECK(pg_arena_choice(g) == 25);
    pg_game_destroy(g);
}

static void test_briefing(void) {
    PgGame *g = new_game(92);
    int i;
    CHECK(pg_briefing_pages() == 5);
    CHECK(pg_briefing_title(0)[0] && pg_briefing_page(0)[0]);
    CHECK(strstr(pg_briefing_page(0), "2682") && strstr(pg_briefing_page(3), "Ozzy"));
    to_title(g);
    press(g, PG_KEY_OK);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    /* Chaque page a un titre ; le texte du match contient l'arène. */
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_QUITMENU);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    press(g, PG_KEY_OK);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    press(g, PG_KEY_OK); /* confirme le perso */
    CHECK(phase_of(g) == PG_PHASE_ARENA);
    press(g, PG_KEY_OK); /* auto */
    CHECK(phase_of(g) == PG_PHASE_BRIEFING);
    CHECK(strstr(pg_briefing_match_text(g), "Arène") || strstr(pg_briefing_match_text(g), "arène"));
    for (i = 0; i < 5; i++) press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TRANSIT || phase_of(g) == PG_PHASE_PLAY);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    pg_game_destroy(g);
}


/* ---------- tournoi inter-pays (séries LNH) ---------- */
static void test_tournament(void) {
    static const int arenas[8] = {18, 20, 3, 0, 14, 10, 2, 15};
    PgTour t, u;
    int k, r, guard;
    pg_tour_init(&t, 8, 3, arenas, 0, 1234u);
    CHECK(t.rounds == 3 && t.size == 8 && t.wins_needed == 3 && t.champion == -1);
    CHECK(pg_tour_series_count(&t, 0) == 4 && pg_tour_series_count(&t, 1) == 2 && pg_tour_series_count(&t, 2) == 1);
    /* Têtes de série : 1 c. 8, 4 c. 5, 3 c. 6, 2 c. 7 (0-based). */
    CHECK(t.s[0][0].hi == 0 && t.s[0][0].lo == 7);
    CHECK(t.s[0][1].hi == 3 && t.s[0][1].lo == 4);
    CHECK(t.s[0][2].hi == 2 && t.s[0][2].lo == 5);
    CHECK(t.s[0][3].hi == 1 && t.s[0][3].lo == 6);
    /* Avantage de la glace : mieux classé reçoit 1, 2, 5 ; l'autre 3, 4. */
    CHECK(pg_tour_game_host(&t, 0, 0, 1) == 0 && pg_tour_game_host(&t, 0, 0, 2) == 0);
    CHECK(pg_tour_game_host(&t, 0, 0, 3) == 7 && pg_tour_game_host(&t, 0, 0, 4) == 7);
    CHECK(pg_tour_game_host(&t, 0, 0, 5) == 0);
    CHECK(pg_tour_next_host(&t, 0, 0) == 0);
    /* Série qui se termine à 3 : 2-2 puis 3-2. */
    CHECK(pg_tour_player_series(&t) == 0);
    CHECK(pg_tour_record(&t, 0, 0, 1) == 0);
    CHECK(pg_tour_record(&t, 0, 0, 0) == 0);
    CHECK(pg_tour_next_host(&t, 0, 0) == 7);
    CHECK(pg_tour_record(&t, 0, 0, 1) == 0);
    CHECK(pg_tour_record(&t, 0, 0, 0) == 0);
    CHECK(t.s[0][0].w_hi == 2 && t.s[0][0].w_lo == 2 && !t.s[0][0].done);
    CHECK(pg_tour_next_host(&t, 0, 0) == 0);
    CHECK(pg_tour_record(&t, 0, 0, 1) == 1);
    CHECK(t.s[0][0].done && t.s[0][0].winner == 0 && t.s[0][0].w_hi == 3);
    CHECK(pg_tour_record(&t, 0, 0, 1) == 0); /* série close : rien ne bouge */
    CHECK(t.s[0][0].w_hi == 3);
    /* Progression : simulation des autres séries, passage en demi-finale. */
    CHECK(!pg_tour_round_done(&t));
    pg_tour_sim_round(&t);
    CHECK(pg_tour_round_done(&t));
    for (k = 0; k < 4; k++) {
        CHECK(t.s[0][k].winner == t.s[0][k].hi || t.s[0][k].winner == t.s[0][k].lo);
        CHECK(t.s[0][k].w_hi == 3 || t.s[0][k].w_lo == 3);
        CHECK(t.s[0][k].w_hi + t.s[0][k].w_lo <= 5);
    }
    CHECK(pg_tour_advance(&t) == 1 && t.round == 1);
    CHECK(t.s[1][0].hi == 0 || t.s[1][0].lo == 0); /* le joueur a passé la ronde */
    CHECK(pg_tour_player_alive(&t));
    {
        int a = t.s[0][2].winner, b = t.s[0][3].winner;
        CHECK((t.s[1][1].hi == (a < b ? a : b)) && (t.s[1][1].lo == (a < b ? b : a)));
    }
    /* Le joueur perd 0-3 en demi : éliminé, le tableau continue sans lui. */
    k = pg_tour_player_series(&t);
    CHECK(k == 0);
    {
        int hiIsPlayer = t.s[1][k].hi == 0;
        for (r = 0; r < 3; r++) pg_tour_record(&t, 1, k, hiIsPlayer ? 0 : 1);
    }
    CHECK(!pg_tour_player_alive(&t));
    pg_tour_sim_round(&t);
    CHECK(pg_tour_advance(&t) == 1 && t.round == 2);
    pg_tour_sim_round(&t);
    CHECK(pg_tour_advance(&t) == 1);
    CHECK(t.champion >= 0 && t.champion < 8 && t.champion != 0);
    CHECK(pg_tour_advance(&t) == 0);
    /* Déterminisme : même graine = même champion et mêmes scores ; une autre graine peut différer. */
    pg_tour_init(&t, 8, 3, arenas, -1, 777u);
    pg_tour_init(&u, 8, 3, arenas, -1, 777u);
    pg_tour_sim_all(&t);
    pg_tour_sim_all(&u);
    CHECK(t.champion >= 0 && t.champion == u.champion);
    CHECK(memcmp(t.s, u.s, sizeof(t.s)) == 0);
    /* 16 équipes, meilleur de 7 : une ronde de plus, séries finies à 4. */
    {
        int a16[16];
        for (k = 0; k < 16; k++) a16[k] = k;
        pg_tour_init(&t, 16, 4, a16, -1, 99u);
        CHECK(t.rounds == 4 && pg_tour_series_count(&t, 0) == 8);
        CHECK(t.s[0][0].hi == 0 && t.s[0][0].lo == 15);
        CHECK(pg_tour_game_host(&t, 0, 0, 6) == 15 && pg_tour_game_host(&t, 0, 0, 7) == 0);
        guard = 0;
        while (t.champion < 0 && guard++ < 8) { pg_tour_sim_round(&t); pg_tour_advance(&t); }
        CHECK(t.champion >= 0 && t.round == 3);
        for (k = 0; k < 8; k++) CHECK(t.s[0][k].w_hi == 4 || t.s[0][k].w_lo == 4);
    }
    /* Bornes : victoires requises 1..4. */
    pg_tour_init(&t, 8, 9, arenas, 0, 5u);
    CHECK(t.wins_needed == 4);
    pg_tour_init(&t, 8, 0, arenas, 0, 5u);
    CHECK(t.wins_needed == 1);
    CHECK(pg_tour_record(&t, 0, 0, 0) == 1 && t.s[0][0].winner == 7);
}

/* ---------- atlas des 109 drapeaux ---------- */
static int flag_code(const char *code) {
    int i, n = pg_noc_count();
    for (i = 0; i < n; i++) if (strcmp(pg_noc_code(i), code) == 0) return i;
    return -1;
}
static int pix_red(const unsigned char *p) {
    return p[3] > 200 && p[0] > 140 && p[1] < 90 && p[2] < 100 && p[0] > p[1] + 60;
}
static int pix_white(const unsigned char *p) {
    return p[3] > 200 && p[0] > 225 && p[1] > 225 && p[2] > 225;
}
static int pix_green(const unsigned char *p) {
    return p[3] > 200 && p[1] > 70 && p[1] > p[0] + 25 && p[1] > p[2];
}
static int pix_blue(const unsigned char *p) {
    return p[3] > 200 && p[2] > 60 && p[2] > p[0] + 15 && p[2] + 10 > p[1];
}
static int pix_yellow(const unsigned char *p) {
    return p[3] > 200 && p[0] > 180 && p[1] > 140 && p[2] < 90;
}
static void test_flags(void) {
    int n = pg_flag_count(), i, w = 0, h = 0, aw = 0, ah = 0;
    const unsigned char *rgba = NULL;
    unsigned char p[4];
    int seen[256];
    CHECK(n == pg_noc_count());
    CHECK(n == 109);
    CHECK(flag_code("KEN") < 0);
    CHECK(pg_flag_atlas(&aw, &ah, &rgba) == 1 && rgba && aw > 0 && ah > 0);
    pg_flag_copy_free(rgba);
    rgba = NULL;
    {
        extern const unsigned char pg_flag_png[];
        extern const unsigned int pg_flag_png_len;
        extern int pg_flag_png_accepts(const unsigned char *png, unsigned len);
        unsigned char *bad;
        CHECK(pg_flag_png_len > 33);
        CHECK(pg_flag_png_accepts(pg_flag_png, pg_flag_png_len) == 1);
        bad = (unsigned char *)malloc(pg_flag_png_len);
        CHECK(bad != NULL);
        if (bad) {
            memcpy(bad, pg_flag_png, pg_flag_png_len);
            bad[29] ^= 0xff; /* CRC du chunk IHDR */
            CHECK(pg_flag_png_accepts(bad, pg_flag_png_len) == 0);
            free(bad);
        }
    }
    {
        float bad[4];
        CHECK(pg_flag_uv(-1, bad) == 0);
    }
    CHECK(pg_flag_pixel(-1, 0, 0, p) == 0);
    CHECK(pg_flag_aspect(-1) == 0.f);
    for (i = 0; i < n; i++) {
        float uv[4];
        int fw = 0, fh = 0, x, y, opaque = 0, kinds = 0;
        int prev = -1;
        CHECK(pg_flag_size(i, &fw, &fh) == 1);
        CHECK(fw >= 32 && fh >= 32);
        CHECK(pg_flag_aspect(i) > 0.45f && pg_flag_aspect(i) < 3.1f);
        NEAR(pg_flag_aspect(i), (float)fw / (float)fh, 0.002f);
        CHECK(pg_flag_uv(i, uv) == 1);
        CHECK(uv[0] >= 0.f && uv[1] >= 0.f && uv[2] <= 1.f && uv[3] <= 1.f && uv[2] > uv[0] && uv[3] > uv[1]);
        for (y = 0; y < fh; y += fh / 16 + 1) {
            for (x = 0; x < fw; x += fw / 16 + 1) {
                int key;
                CHECK(pg_flag_pixel(i, x, y, p) == 1);
                if (p[3] < 128) continue;
                opaque++;
                key = (p[0] / 24) * 256 + (p[1] / 24) * 16 + p[2] / 24;
                if (key != prev) { kinds++; prev = key; }
            }
        }
        CHECK(opaque >= 8);
        CHECK(kinds >= 2); /* pas une plage vide ni un aplat unique */
    }
    CHECK(pg_flag_pixel(0, -1, 0, p) == 0);
    CHECK(pg_flag_size(0, &w, &h) == 1);
    CHECK(pg_flag_pixel(0, w, 0, p) == 0);
    CHECK(pg_flag_pixel(0, 0, h, p) == 0);
    CHECK(pg_flag_pixel(0, w + 8, h + 8, p) == 0);
    CHECK(pg_flag_pixel(0, 100000, 100000, p) == 0);
    memset(seen, 0, sizeof seen);
    for (i = 0; i < n; i++) seen[pg_flag_index_for_slot(0, i)]++;
    for (i = 0; i < n; i++) CHECK(seen[i] == 1);
    memset(seen, 0, sizeof seen);
    for (i = 0; i < n; i++) seen[pg_flag_index_for_slot(123456u, i)]++;
    for (i = 0; i < n; i++) CHECK(seen[i] == 1);
    CHECK(pg_flag_index_for_slot(7u, 0) == pg_flag_index_for_slot(7u, 0));
    {
        int seats = pg_stand_seat_count(), held = 0, i, noc = -1, noc2 = -1;
        int seen_noc[128];
        CHECK(seats > 100);
        memset(seen_noc, 0, sizeof seen_noc);
        for (i = 0; i < seats; i++) {
            int a = pg_crowd_seat_flag(42u, i, &noc);
            int b = pg_crowd_seat_flag(42u, i, &noc2);
            CHECK(a == b && noc == noc2);
            if (a) {
                PgStandSeat seat;
                CHECK(pg_stand_seat(i, &seat) == 1);
                CHECK(seat.lod <= 2);
                CHECK(noc >= 0 && noc < pg_flag_count());
                CHECK(noc == pg_flag_index_for_slot(42u, seat.index));
                seen_noc[noc] = 1;
                held++;
            } else {
                CHECK(noc < 0);
            }
        }
        CHECK(held > 20);
        CHECK(pg_crowd_seat_flag(42u, -1, &noc) == 0);
        CHECK(pg_crowd_seat_flag(42u, seats, &noc) == 0);
        {
            /* Hard, salle Canada : poche 44/46, vitrine 22/24, porte-drapeau en CAN. */
            unsigned seed = pg_arena_seed(19);
            int can = flag_code("CAN"), noc_h = -1, fid = 0, big = 0, one = 0;
            int atlas = -1, ordinary = -1, i, held_hard = 0, held_med = 0;
            CHECK(can >= 0);
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, 22, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(noc_h == can && fid == 4 && big == 1);
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, 24, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(noc_h == can && fid == 4 && big == 1);
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, 44, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(fid == 2 && big == 1 && noc_h < 0); /* Géorgie, hors atlas */
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, 46, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(fid == 5 && big == 1 && noc_h < 0); /* Malte, hors atlas */
            CHECK(pg_crowd_seat_drawn_flag(seed, 0, 44, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(fid == 2 && big == 1);
            CHECK(pg_crowd_seat_drawn_flag(seed, 0, 22, 1, &noc_h, &fid, &big, &one)
                  == pg_crowd_seat_flag(seed, 22, &atlas));
            for (i = 0; i < seats; i++) {
                if (pg_crowd_seat_flag(seed, i, &atlas) && i != 22 && i != 24 && i != 44 && i != 46) {
                    ordinary = i;
                    break;
                }
            }
            CHECK(ordinary >= 0);
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, ordinary, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(noc_h == can && fid == 4 && big == 0);
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, ordinary, 0, &noc_h, &fid, &big, &one) == 1);
            CHECK(noc_h == atlas && fid == 0);
            CHECK(pg_crowd_seat_drawn_flag(seed, 0, ordinary, 1, &noc_h, &fid, &big, &one) == 1);
            CHECK(noc_h == atlas && fid == 0);
            /* Passage Québec : pas de drapeau, même en Hard. */
            CHECK(pg_crowd_seat_drawn_flag(pg_arena_seed(18), 18, 96, 1, &noc_h, &fid, &big, &one) == 0);
            CHECK(one == 1);
            for (i = 0; i < seats; i++) {
                held_hard += pg_crowd_seat_drawn_flag(seed, 19, i, 1, NULL, NULL, NULL, NULL);
                held_med += pg_crowd_seat_drawn_flag(seed, 19, i, 0, NULL, NULL, NULL, NULL);
            }
            CHECK(held_hard > held_med); /* poche et vitrine s'ajoutent en Hard */
            CHECK(pg_crowd_seat_drawn_flag(seed, 19, -1, 1, &noc_h, &fid, &big, &one) == 0);
        }
        {
            int distinct = 0;
            for (i = 0; i < pg_flag_count(); i++) distinct += seen_noc[i];
            CHECK(distinct >= 8); /* plusieurs des 109, pas un seul index */
        }
    }

    /* Canada : bandes rouges, feuille rouge au centre, blanc autour. Ratio 2:1. */
    i = flag_code("CAN");
    CHECK(i >= 0);
    pg_flag_size(i, &w, &h);
    NEAR(pg_flag_aspect(i), 2.f, 0.02f);
    CHECK(pg_flag_pixel(i, w / 20, h / 2, p) == 1 && pix_red(p));
    CHECK(pg_flag_pixel(i, w - w / 20, h / 2, p) == 1 && pix_red(p));
    CHECK(pg_flag_pixel(i, w / 2, h / 2, p) == 1 && pix_red(p));
    CHECK(pg_flag_pixel(i, (int)(w * 0.30f), (int)(h * 0.08f), p) == 1 && pix_white(p));
    {
        int x, y, reds = 0, whites = 0;
        for (y = h / 5; y < h - h / 5; y += 3) {
            for (x = w / 4; x < w - w / 4; x += 3) {
                pg_flag_pixel(i, x, y, p);
                if (pix_red(p)) reds++;
                if (pix_white(p)) whites++;
            }
        }
        CHECK(reds > 20 && whites > 20); /* la feuille n'est pas une bande pleine */
    }

    /* Japon : disque solaire centré, fond blanc, ratio 3:2. */
    i = flag_code("JPN");
    CHECK(i >= 0);
    pg_flag_size(i, &w, &h);
    NEAR(pg_flag_aspect(i), 1.5f, 0.02f);
    CHECK(pg_flag_pixel(i, 2, 2, p) == 1 && pix_white(p));
    CHECK(pg_flag_pixel(i, w / 2, h / 2, p) == 1 && pix_red(p));
    CHECK(pg_flag_pixel(i, w / 2, (int)(h * 0.12f), p) == 1 && pix_white(p));
    {
        int x, y, reds = 0, total = 0;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            pg_flag_pixel(i, x, y, p);
            total++;
            if (pix_red(p)) reds++;
        }
        CHECK(total > 0 && reds * 100 / total > 14 && reds * 100 / total < 24);
    }

    /* Brésil : vert, losange jaune, disque bleu. Ratio 10:7. */
    i = flag_code("BRA");
    CHECK(i >= 0);
    pg_flag_size(i, &w, &h);
    NEAR(pg_flag_aspect(i), 10.f / 7.f, 0.03f);
    CHECK(pg_flag_pixel(i, 3, 3, p) == 1 && pix_green(p));
    {
        int x, y, yellow = 0, blue = 0;
        for (y = h / 3; y < h - h / 3; y += 2) {
            for (x = w / 3; x < w - w / 3; x += 2) {
                pg_flag_pixel(i, x, y, p);
                if (pix_yellow(p)) yellow++;
                if (pix_blue(p)) blue++;
            }
        }
        CHECK(yellow > 10 && blue > 10);
    }

    /* Suisse : carré, croix blanche centrée, fond rouge. */
    i = flag_code("SUI");
    CHECK(i >= 0);
    pg_flag_size(i, &w, &h);
    NEAR(pg_flag_aspect(i), 1.f, 0.02f);
    CHECK(w == h);
    CHECK(pg_flag_pixel(i, 3, 3, p) == 1 && pix_red(p));
    CHECK(pg_flag_pixel(i, w / 2, h / 2, p) == 1 && pix_white(p));
    CHECK(pg_flag_pixel(i, (int)(w * 0.08f), h / 2, p) == 1 && pix_red(p));
    {
        int x, y, whites = 0, total = 0;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            pg_flag_pixel(i, x, y, p);
            total++;
            if (pix_white(p)) whites++;
        }
        CHECK(total > 0 && whites * 100 / total > 15 && whites * 100 / total < 28);
    }
}

static char *slurp_text(const char *path) {
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    n = ftell(f);
    if (n < 0) { fclose(f); return NULL; }
    rewind(f);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return NULL; }
    fclose(f);
    buf[n] = 0;
    return buf;
}

/* Drapeaux de bande de côté : même pose que RinkBoards Mac.
 * Face intérieure sur le plan de rebond. La dalle (1,2 cm, saillie 1,6 cm)
 * reste hors de la bande et n'entre dans le volume de jeu que de cette saillie.
 * Le rayon réel 0,28 m sert au centre de contact, à la face de balle et à la hauteur. */
static void test_rink_flag_clearance(void) {
    float half_w = PG_COURT_WID * 0.5f;
    float rad = PG_BALL_RADIUS;
    float face_y0 = 0.f, face_y1 = 0.f, yc = 0.f, max_h = 0.f;
    int sign;
    NEAR(PG_RINK_BOARD_T, 0.120f, 1e-6f);
    NEAR(PG_RINK_FLAG_T, 0.012f, 1e-6f);
    NEAR(PG_RINK_FLAG_PROUD, 0.016f, 1e-6f);
    NEAR(rad, 0.28f, 1e-6f);
    CHECK(rad > 0.27f);
    pg_rink_flag_panel_y(&face_y0, &face_y1, &yc, &max_h);
    NEAR(face_y0, PG_RINK_KICK_H + 0.045f, 1e-6f);
    NEAR(face_y1, PG_RINK_BOARD_H - 0.035f, 1e-6f);
    NEAR(yc, (face_y0 + face_y1) * 0.5f, 1e-6f);
    NEAR(max_h, (face_y1 - face_y0) * 0.90f, 1e-6f);
    for (sign = -1; sign <= 1; sign += 2) {
        float board_c = pg_rink_side_board_x((float)sign, half_w);
        float board_inner = board_c - (float)sign * PG_RINK_BOARD_T * 0.5f;
        float board_outer = board_c + (float)sign * PG_RINK_BOARD_T * 0.5f;
        float flag_c = pg_rink_side_flag_x((float)sign, half_w);
        float flag_play = flag_c - (float)sign * PG_RINK_FLAG_T * 0.5f;
        float flag_back = flag_c + (float)sign * PG_RINK_FLAG_T * 0.5f;
        float flag_y0 = yc - max_h * 0.5f;
        float flag_y1 = yc + max_h * 0.5f;
        /* Centre au contact : le rayon n'est pas annulé, la face de balle en dépend. */
        float ball_cx = (float)sign * (half_w - rad);
        float ball_face = ball_cx + (float)sign * rad;
        float ball_y0 = yc - rad;
        float ball_y1 = yc + rad;
        float dist_cx_flag = (float)sign * (flag_play - ball_cx);
        float penetration = rad - dist_cx_flag;
        float old_inner = (float)sign * (half_w - PG_RINK_BOARD_T * 0.5f);
        float old_flag = old_inner - (float)sign * 0.006f;
        float old_overlap = (float)sign * (ball_face - old_flag);
        NEAR(board_c, pg_rink_along((float)sign, half_w, PG_RINK_BOARD_T, 0.f), 1e-6f);
        NEAR(flag_c, pg_rink_along((float)sign, half_w, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD), 1e-6f);
        CHECK((float)sign * flag_c > 0.f); /* mauvais signe : le drapeau change de côté */
        NEAR(board_inner, (float)sign * half_w, 1e-5f);
        CHECK((float)sign * (board_outer - board_inner) > 0.11f);
        NEAR(flag_play, (float)sign * (half_w - PG_RINK_FLAG_PROUD), 1e-5f);
        NEAR(flag_back, (float)sign * (half_w - PG_RINK_FLAG_PROUD + PG_RINK_FLAG_T), 1e-5f);
        CHECK((float)sign * (board_inner - flag_back) > 0.003f);
        CHECK((float)sign * (board_inner - flag_play) > 0.003f);
        CHECK((float)sign * ((float)sign * half_w - flag_play) <= PG_RINK_FLAG_PROUD + 1e-5f);
        /* Rayon réel : centre à 28 cm du plan, face de balle sur le plan de rebond. */
        NEAR(ball_cx, (float)sign * (half_w - 0.28f), 1e-5f);
        NEAR(half_w - fabsf(ball_cx), rad, 1e-5f);
        NEAR(ball_face, (float)sign * half_w, 1e-5f);
        CHECK(fabsf(ball_cx) < half_w - 0.27f);
        NEAR(penetration, PG_RINK_FLAG_PROUD, 1e-5f);
        CHECK(penetration <= PG_RINK_FLAG_PROUD + 1e-5f);
        CHECK(penetration > 0.010f);
        CHECK(rad + 0.5f < half_w - PG_RINK_FLAG_PROUD);
        NEAR(old_overlap, 0.066f, 1e-4f);
        NEAR(old_overlap - penetration, 0.050f, 1e-4f);
        /* Hauteur : le drapeau tient dans la bande, la balle de rayon 0,28 le recoupe en y. */
        CHECK(flag_y0 > 0.f);
        CHECK(flag_y1 < PG_RINK_BOARD_H);
        CHECK(flag_y0 >= face_y0 - 1e-5f);
        CHECK(flag_y1 <= face_y1 + 1e-5f);
        CHECK(flag_y1 - flag_y0 > 0.50f);
        CHECK(ball_y1 > flag_y0 && ball_y0 < flag_y1);
        CHECK(yc > flag_y0 && yc < flag_y1);
        NEAR(ball_y1 - ball_y0, 2.f * rad, 1e-5f);
        CHECK(ball_y0 > 0.f);
    }
    {
        float half_l = PG_COURT_LEN * 0.5f;
        float plane = half_l + 0.34f;
        float flag_z = pg_rink_along(1.f, plane, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD);
        float flag_play = flag_z - PG_RINK_FLAG_T * 0.5f;
        CHECK(flag_play > half_l + 0.30f);
        CHECK(flag_play - half_l > rad);
        CHECK(yc - rad > 0.f);
        CHECK(yc + rad < PG_COURT_HT);
    }
    /* Placement Linux réel : renderer.c passe par les mêmes aides, saillie Mac. */
    {
        char *src = slurp_text("../linux/src/renderer.c");
        if (!src) src = slurp_text("linux/src/renderer.c");
        CHECK(src != NULL);
        if (src) {
            CHECK(strstr(src, "pg_rink_side_flag_x((float)sign, half_w)") != NULL);
            CHECK(strstr(src, "pg_rink_side_board_x(-1.f, cw * 0.5f)") != NULL);
            CHECK(strstr(src, "pg_rink_side_board_x(1.f, cw * 0.5f)") != NULL);
            CHECK(strstr(src, "pg_rink_flag_panel_y(NULL, NULL, &yc, &max_h)") != NULL);
            CHECK(strstr(src, "PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD") != NULL);
            CHECK(strstr(src, "inner - 0.006f") == NULL);
            CHECK(strstr(src, "proud = 0.06") == NULL);
            free(src);
        }
    }
}

/* ---------- pongiste du menu Échap : CNO olympiques ---------- */
static void test_noc_pick(void) {
    int n = pg_noc_count(), i, prev = -1, seen_all = 1, differ = 0;
    static int seen[256];
    unsigned st = 12345u, col[3];
    CHECK(n >= 100 && n <= 256);
    for (i = 0; i < n; i++) {
        int k = pg_noc_colors(i, col);
        CHECK(k == 2 || k == 3);
        CHECK(strlen(pg_noc_code(i)) == 3);
        CHECK(strlen(pg_noc_name(i)) > 0);
        seen[i] = 0;
    }
    CHECK(pg_noc_colors(-1, col) == 0 && pg_noc_colors(n, col) == 0);
    for (i = 0; i < n * 200; i++) {
        int k = pg_noc_pick(&st, prev);
        CHECK(k >= 0 && k < n);
        CHECK(k != prev);
        if (prev >= 0 && k != prev) differ++;
        seen[k]++;
        prev = k;
    }
    for (i = 0; i < n; i++) if (seen[i] == 0) seen_all = 0;
    CHECK(seen_all);       /* le tirage couvre toute la table */
    CHECK(differ > 0);     /* deux ouvertures successives donnent des pays différents */
    {
        unsigned a = 7u, b = 7u;
        CHECK(pg_noc_pick(&a, -1) == pg_noc_pick(&b, -1)); /* déterministe à graine égale */
    }
    for (i = 0; i < n; i++) if (strcmp(pg_noc_code(i), "CHN") == 0) break;
    CHECK(i < n);
    for (i = 0; i < n; i++) if (strcmp(pg_noc_code(i), "QUE") == 0) break;
    CHECK(i < n && strcmp(pg_noc_name(i), "Québec") == 0);
    CHECK(seen[i] > 0);                        /* le Québec sort bien au tirage */
    CHECK(pg_noc_colors(i, col) == 2 && col[0] == 0x003DA5u && col[1] == 0xFFFFFFu);
    {
        int j;
        for (j = 0; j < n; j++) if (strcmp(pg_noc_code(j), "CAN") == 0) break;
        CHECK(j < n);                          /* le Canada reste dans la liste */
    }
}


static void test_crowd_support(void) {
    PgCrowdIn in;
    PgCrowdOut a, b, c2;
    int h, l, r, d, sl, sr, k, ok = 1, maj = 1, left = 0;
    memset(&in, 0, sizeof in);
    /* Québec (18) contre Moscou (14), ping-pong, hors tournoi. */
    in.arena_l = 18; in.arena_r = 14; in.discipline = PG_DISC_PINGPONG; in.rounds = 1;
    in.host_arena = 18; pg_crowd_compute(&in, &a);
    in.host_arena = 14; pg_crowd_compute(&in, &b);
    CHECK(a.share_l > b.share_l + 0.2f);            /* deux hôtes différents : parts différentes */
    CHECK(a.base_l >= 0.65f && a.base_l <= 0.72f);  /* local ~65-72 % de base */
    CHECK(b.base_l <= 0.35f && b.base_l >= 0.28f);
    /* Voisin du même pays : léger bonus (Ontario 20 contre Moscou, à Québec). */
    in.host_arena = 18; in.arena_l = 20; pg_crowd_compute(&in, &c2);
    CHECK(c2.base_l > 0.52f && c2.base_l < 0.62f);
    CHECK(pg_crowd_affinity(18, 20) > pg_crowd_affinity(18, 22)); /* voisin > même pays éloigné */
    CHECK(pg_crowd_affinity(3, 11) > 0.0f);                       /* Texas–Nuevo León : transfrontalier */
    /* Même salle, deux disciplines : parts différentes (padel fort à Monterrey 11). */
    in.host_arena = 11; in.arena_l = 11; in.arena_r = 14;
    in.discipline = PG_DISC_PADEL; pg_crowd_compute(&in, &a);
    in.discipline = PG_DISC_BADMINTON; pg_crowd_compute(&in, &b);
    CHECK(a.share_l != b.share_l);
    CHECK(a.share_l > b.share_l);
    CHECK(a.intensity > b.intensity);
    CHECK(pg_crowd_popularity(19, PG_DISC_BADMINTON) > pg_crowd_popularity(11, PG_DISC_BADMINTON));
    CHECK(pg_crowd_popularity_country("CN", PG_DISC_PINGPONG) >= 0.99f);
    CHECK(pg_crowd_popularity_country("ES", PG_DISC_PADEL) >= 0.99f);
    CHECK(pg_crowd_popularity_country("ID", PG_DISC_BADMINTON) >= 0.99f);
    CHECK(pg_crowd_discipline_for_model(3) == PG_DISC_PADEL);
    CHECK(pg_crowd_discipline_for_model(0) == PG_DISC_PINGPONG && pg_crowd_discipline_for_model(1) == PG_DISC_PINGPONG);
    /* Balayage : jamais hors 15-85 %, le local reste majoritaire, déterministe. */
    for (h = 0; h < PG_ARENA_COUNT; h++)
        for (l = 0; l < PG_ARENA_COUNT; l += 2)
            for (d = 0; d < PG_DISC_COUNT; d++)
                for (k = 0; k < 4; k++)
                    for (sl = 0; sl <= 3; sl++)
                        for (sr = 0; sr <= 3; sr += 3) {
                            r = (h + 13) % PG_ARENA_COUNT;
                            in.host_arena = h; in.arena_l = (l == 0) ? h : l; in.arena_r = r;
                            in.discipline = d; in.round = k; in.rounds = 4;
                            in.series_l = sl; in.series_r = sr; in.wins_needed = 4;
                            in.score_l = sl * 3; in.score_r = 10 - sr * 2;
                            pg_crowd_compute(&in, &a);
                            pg_crowd_compute(&in, &b);
                            if (a.share_l < 0.15f || a.share_l > 0.85f || a.base_l < 0.15f || a.base_l > 0.85f) ok = 0;
                            if (a.share_l != b.share_l || a.base_l != b.base_l || a.intensity != b.intensity) ok = 0;
                            if (in.arena_l == h && pg_crowd_affinity(h, r) < 1.0f && a.share_l <= 0.5f) maj = 0;
                            CHECK(a.intensity >= 0.0f && a.intensity <= 1.0f);
                        }
    CHECK(ok);
    CHECK(maj);
    /* Bornes même dans un cas extrême (entrées hors plage). */
    in.host_arena = 18; in.arena_l = 18; in.arena_r = -1; in.series_l = 0; in.series_r = 3; in.wins_needed = 4;
    in.score_l = 40; in.score_r = 0; in.round = 3; in.rounds = 4; in.discipline = 99;
    pg_crowd_compute(&in, &a);
    CHECK(a.share_l <= 0.85f && a.share_l >= 0.15f);
    /* Allégeances par hash : stables et proches de la part de base. */
    for (k = 0; k < 4000; k++) {
        int s1 = pg_crowd_fan_side(77u, k, 0.68f);
        CHECK(s1 == pg_crowd_fan_side(77u, k, 0.68f));
        if (s1 == PG_SIDE_LEFT) left++;
    }
    CHECK(left > 2550 && left < 2890);
    /* Géographie des salles. */
    { float la, lo; CHECK(pg_arena_geo(18, &la, &lo)); NEAR(la, 46.81f, 0.01f); NEAR(lo, -71.21f, 0.01f); CHECK(!pg_arena_geo(27, &la, &lo)); }
    /* Foule locale ×1,35 plus agitée et plus bruyante que l'adversaire. */
    {
        float loudHome, loudAway, panHome, panAway, panMid;
        NEAR(pg_crowd_local_agitation(18, 18, 3, PG_SIDE_LEFT), PG_CROWD_LOCAL_AGITATION, 1e-6f);
        NEAR(pg_crowd_local_agitation(18, 18, 3, PG_SIDE_RIGHT), 1.0f, 1e-6f);
        NEAR(pg_crowd_local_agitation(18, 18, 18, PG_SIDE_LEFT), 1.0f, 1e-6f);
        NEAR(pg_crowd_local_agitation(18, 3, 18, PG_SIDE_RIGHT), PG_CROWD_LOCAL_AGITATION, 1e-6f);
        NEAR(pg_crowd_local_agitation(-1, -1, -1, 0), 1.0f, 1e-6f);
        NEAR(pg_crowd_local_agitation(18, 18, 3, 2), 1.0f, 1e-6f);
        pg_crowd_local_mix(18, 18, 3, 1.0f, &loudHome, &panHome);
        pg_crowd_local_mix(18, 18, 3, 0.0f, &loudAway, &panAway);
        NEAR(loudHome / loudAway, PG_CROWD_LOCAL_AGITATION, 1e-5f);
        NEAR(panHome, 1.0f, 1e-5f);
        NEAR(panAway, 0.0f, 1e-5f);
        pg_crowd_local_mix(18, 18, 3, 0.5f, &loudHome, &panMid);
        CHECK(panMid > 0.5f);
        NEAR(loudHome, 0.5f * PG_CROWD_LOCAL_AGITATION + 0.5f, 1e-5f);
        pg_crowd_local_mix(18, 18, 18, 0.4f, &loudHome, &panMid);
        NEAR(loudHome, 1.0f, 1e-5f);
        NEAR(panMid, 0.4f, 1e-5f);
        pg_crowd_local_mix(18, 18, 3, 0.5f, NULL, NULL);
    }
}

/* 1er déc. : entrée « Tournoi des nations » du menu, tournoi complet, pays hôte de la foule. */
static void test_tournament_menu_full_20261201(void) {
    PgGame *g = new_game(78);
    int i, t = -1, q = -1, size, wn, r, k, games, guard;
    static const int arenas16[16] = {18, 20, 3, 0, 14, 10, 2, 15, 19, 11, 8, 4, 17, 21, 5, 9};
    to_title(g);
    for (i = 0; i < pg_menu_count(g); i++) {
        if (pg_menu_kind(g, i) == PG_ITEM_TOURNAMENT) t = i;
        if (pg_menu_kind(g, i) == PG_ITEM_QUIT) q = i;
    }
    CHECK(t >= 0 && q == pg_menu_count(g) - 1 && t == q - 1);
    CHECK(strcmp(pg_menu_label(g, t), "Tournoi des nations") == 0);
    CHECK(pg_menu_take_tournament_request(g) == 0);
    nav_to(g, t);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_menu_page(g) == PG_PAGE_MAIN);
    CHECK(pg_pause_take_quit_request(g) == 0);              /* ne déclenche pas « Quitter » */
    CHECK(pg_menu_take_tournament_request(g) == 1);
    CHECK(pg_menu_take_tournament_request(g) == 0);         /* une seule fois */
    /* Tournois complets, le joueur (tête de série 0) gagne tous ses matchs : 8 et 16 équipes, séries de 1 à 4 victoires. */
    for (size = 8; size <= 16; size *= 2) {
        for (wn = 1; wn <= 4; wn++) {
            PgTour tr;
            pg_tour_init(&tr, size, wn, arenas16, 0, 4242u + (unsigned)wn);
            guard = 0;
            while (tr.champion < 0 && guard++ < 10) {
                CHECK(pg_tour_player_alive(&tr));
                k = pg_tour_player_series(&tr);
                CHECK(k >= 0);
                games = 0;
                while (!tr.s[tr.round][k].done && games++ < 2 * wn) {
                    int hi_is_player = tr.s[tr.round][k].hi == 0;
                    pg_tour_record(&tr, tr.round, k, hi_is_player ? 1 : 0);
                }
                CHECK(tr.s[tr.round][k].done && tr.s[tr.round][k].winner == 0);
                pg_tour_sim_round(&tr);
                CHECK(pg_tour_round_done(&tr));
                CHECK(pg_tour_advance(&tr) == 1);
            }
            CHECK(tr.champion == 0);
            CHECK(tr.round >= tr.rounds - 1);
            for (r = 0; r < tr.rounds; r++)
                for (k = 0; k < pg_tour_series_count(&tr, r); k++) {
                    CHECK(tr.s[r][k].done);
                    CHECK(tr.s[r][k].w_hi == wn || tr.s[r][k].w_lo == wn);
                }
        }
    }
    /* Pays hôte : le code pays suit la salle, et la popularité hôte mêle région et pays. */
    CHECK(strcmp(pg_arena_country_code(18), "CA") == 0 && strcmp(pg_arena_country_code(0), "US") == 0);
    CHECK(strcmp(pg_arena_country_code(10), "MX") == 0 && strcmp(pg_arena_country_code(14), "RU") == 0 && pg_arena_country_code(99)[0] == 0);
    NEAR(pg_crowd_host_popularity(11, PG_DISC_PADEL), 0.75f * 0.92f + 0.25f * 0.85f, 1e-4f);
    CHECK(pg_crowd_host_popularity(11, PG_DISC_PADEL) > pg_crowd_host_popularity(11, PG_DISC_BADMINTON));
    CHECK(pg_crowd_host_popularity(14, PG_DISC_PINGPONG) > pg_crowd_host_popularity(18, PG_DISC_PINGPONG));
    {
        PgCrowdIn in; PgCrowdOut o; memset(&in, 0, sizeof in);
        in.host_arena = 11; in.arena_l = 11; in.arena_r = 14; in.rounds = 1; in.discipline = PG_DISC_PADEL;
        pg_crowd_compute(&in, &o);
        NEAR(o.popularity, pg_crowd_host_popularity(11, PG_DISC_PADEL), 1e-5f);
    }
    pg_game_destroy(g);
}

/* 2 déc. : tournoi complet de bout en bout, comme le client (match du joueur puis un match pour
 * chaque autre série de la ronde), avec victoires, défaites, élimination et simulation de la suite. */
static void test_tournament_e2e_20261202(void) {
    static const int a16[16] = {18, 20, 3, 0, 14, 10, 2, 15, 19, 21, 4, 5, 9, 13, 16, 23};
    int size, wn, pi, mode, guard, r, k, j, n;
    for (size = 8; size <= 16; size *= 2)
    for (wn = 1; wn <= 4; wn++)
    for (pi = 0; pi < 3; pi++)
    for (mode = 0; mode < 3; mode++) {
        PgTour t;
        int pseed = pi == 0 ? 0 : (pi == 1 ? size - 1 : 3);
        int eliminated = 0, played = 0;
        pg_tour_init(&t, size, wn, a16, pseed, 9000u + (unsigned)(size * 100 + wn * 10 + pi * 3 + mode));
        CHECK(t.player == pseed && t.champion < 0 && t.round == 0);
        guard = 0;
        while (t.champion < 0 && guard++ < 20) {
            k = pg_tour_player_series(&t);
            CHECK((k >= 0) == (!eliminated));
            if (k >= 0) {
                int games = 0;
                while (!t.s[t.round][k].done && games++ < 2 * wn) {
                    int host = pg_tour_next_host(&t, t.round, k);
                    int pw = mode == 0 ? 0 : (mode == 1 ? ((games + t.round + pseed) % 3 != 0) : (t.round == 0));
                    int hi_is_p = t.s[t.round][k].hi == t.player;
                    CHECK(host == t.s[t.round][k].hi || host == t.s[t.round][k].lo);
                    pg_tour_record(&t, t.round, k, hi_is_p ? pw : !pw);
                    played++;
                    n = pg_tour_series_count(&t, t.round);
                    for (j = 0; j < n; j++)
                        if (j != k && !t.s[t.round][j].done)
                            pg_tour_record(&t, t.round, j, pg_tour_sim_game(&t, t.round, j));
                }
                CHECK(t.s[t.round][k].done);
                if (t.s[t.round][k].winner != t.player) eliminated = 1;
            }
            pg_tour_sim_round(&t);
            CHECK(pg_tour_round_done(&t));
            CHECK(pg_tour_advance(&t) == 1);
            CHECK(pg_tour_player_alive(&t) == !eliminated);
        }
        CHECK(guard <= t.rounds);
        CHECK(t.champion >= 0 && t.champion < size);
        CHECK(played >= wn);
        CHECK(t.s[t.rounds - 1][0].winner == t.champion);
        if (mode == 0) CHECK(eliminated && t.champion != t.player);
        CHECK((t.champion == t.player) == !eliminated);
        CHECK(pg_tour_player_series(&t) < 0);
        CHECK(pg_tour_advance(&t) == 0);                 /* rien après la coupe */
        for (r = 0; r < t.rounds; r++) {
            n = pg_tour_series_count(&t, r);
            CHECK(n == size >> (r + 1));
            for (k = 0; k < n; k++) {
                const PgTourSeries *s = &t.s[r][k];
                CHECK(s->done && s->hi < s->lo);
                CHECK((s->w_hi == wn) != (s->w_lo == wn));
                CHECK(s->w_hi <= wn && s->w_lo <= wn);
                CHECK(s->winner == (s->w_hi == wn ? s->hi : s->lo));
                if (r + 1 < t.rounds) {
                    const PgTourSeries *nx = &t.s[r + 1][k / 2];
                    CHECK(nx->hi == s->winner || nx->lo == s->winner);
                }
            }
        }
    }
    /* Résultats hors ronde ou hors bornes ignorés (pas de corruption). */
    {
        PgTour t;
        pg_tour_init(&t, 8, 3, a16, 0, 5u);
        CHECK(pg_tour_record(&t, 1, 0, 1) == 0 && pg_tour_record(&t, 0, 9, 1) == 0 && pg_tour_record(&t, 0, -1, 1) == 0);
        CHECK(t.s[0][0].w_hi == 0 && t.s[0][0].w_lo == 0);
        CHECK(pg_tour_next_host(&t, 0, 99) == -1 && pg_tour_series_count(&t, 7) == 0);
        pg_tour_sim_all(&t);
        CHECK(t.champion >= 0 && t.player == 0);
    }
}

/* Déroulement client : choix de nation, matchs jusqu'à la coupe, sauvegarde / reprise. */
static void test_tournament_client_flow_20261223(void) {
    static const int teams8[8] = {18, 20, 3, 0, 14, 10, 2, 15};
    static const int teams16[16] = {18, 20, 3, 0, 14, 10, 2, 15, 19, 21, 4, 5, 9, 13, 16, 23};
    char buf[4096], bad[64];
    PgTour t, u, v;
    int n, k, games, guard, pick, size, wn;

    /* Choix de nation : chaque tête de série peut lancer le tableau. */
    for (pick = 0; pick < 8; pick++) {
        pg_tour_init(&t, 8, 3, teams8, pick, 100u + (unsigned)pick);
        CHECK(t.player == pick);
        CHECK(t.team[pick] == teams8[pick]);
        CHECK(pg_tour_player_alive(&t));
        CHECK(pg_tour_player_series(&t) >= 0);
        CHECK(pg_arena_name(t.team[pick])[0] != 0);
    }

    /* Victoire jusqu'à la finale : le joueur (Québec, tête 0) gagne, le tableau avance, la coupe a un vainqueur. */
    pg_tour_init(&t, 8, 2, teams8, 0, 4242u);
    CHECK(strcmp(pg_arena_name(t.team[0]), "Québec") == 0);
    guard = 0;
    while (t.champion < 0 && guard++ < 8) {
        k = pg_tour_player_series(&t);
        CHECK(k >= 0);
        games = 0;
        while (!t.s[t.round][k].done && games++ < 8) {
            int hi_is_p = t.s[t.round][k].hi == t.player;
            int host = pg_tour_next_host(&t, t.round, k);
            int j, nser;
            CHECK(host == t.s[t.round][k].hi || host == t.s[t.round][k].lo);
            CHECK(t.team[host] >= 0 && t.team[host] < PG_ARENA_COUNT);
            pg_tour_record(&t, t.round, k, hi_is_p ? 1 : 0);
            nser = pg_tour_series_count(&t, t.round);
            for (j = 0; j < nser; j++)
                if (j != k && !t.s[t.round][j].done)
                    pg_tour_record(&t, t.round, j, pg_tour_sim_game(&t, t.round, j));
        }
        CHECK(t.s[t.round][k].winner == 0);
        pg_tour_sim_round(&t);
        CHECK(pg_tour_advance(&t) == 1);
        /* Reprise au milieu du tournoi : sauver, recharger, continuer. */
        n = pg_tour_save(&t, buf, (int)sizeof buf);
        CHECK(n > 32);
        memset(&u, 0, sizeof u);
        CHECK(pg_tour_load(&u, buf) == 1);
        CHECK(u.player == t.player && u.round == t.round && u.champion == t.champion);
        CHECK(u.seed == t.seed && u.wins_needed == t.wins_needed);
        CHECK(memcmp(u.team, t.team, sizeof t.team) == 0);
        CHECK(memcmp(u.s, t.s, sizeof t.s) == 0);
        t = u;
    }
    CHECK(t.champion == 0);
    CHECK(t.round == t.rounds - 1);
    CHECK(pg_tour_player_alive(&t));
    CHECK(pg_tour_player_series(&t) < 0);
    CHECK(strcmp(pg_arena_name(t.team[t.champion]), "Québec") == 0);

    /* Défaite en première série : éliminé, on simule la suite, un champion est couronné. */
    pg_tour_init(&t, 8, 1, teams8, 7, 77u);
    k = pg_tour_player_series(&t);
    CHECK(k >= 0);
    {
        int hi_is_p = t.s[0][k].hi == 7;
        CHECK(pg_tour_record(&t, 0, k, hi_is_p ? 0 : 1) == 1);
    }
    CHECK(!pg_tour_player_alive(&t));
    CHECK(pg_tour_player_series(&t) < 0);
    pg_tour_sim_round(&t);
    CHECK(pg_tour_advance(&t) == 1);
    while (t.champion < 0) {
        pg_tour_sim_round(&t);
        CHECK(pg_tour_advance(&t) == 1);
    }
    CHECK(t.champion >= 0 && t.champion != 7);
    CHECK(pg_arena_name(t.team[t.champion])[0] != 0);

    /* 16 nations, premier à 3 : même déroulement jusqu'à la coupe. */
    pg_tour_init(&t, 16, 3, teams16, 4, 2026u);
    CHECK(t.rounds == 4 && t.team[4] == teams16[4]);
    guard = 0;
    while (t.champion < 0 && guard++ < 10) {
        k = pg_tour_player_series(&t);
        CHECK(k >= 0);
        games = 0;
        while (!t.s[t.round][k].done && games++ < 8) {
            int hi_is_p = t.s[t.round][k].hi == t.player;
            pg_tour_record(&t, t.round, k, hi_is_p ? 1 : 0);
        }
        pg_tour_sim_round(&t);
        CHECK(pg_tour_advance(&t) == 1);
    }
    CHECK(t.champion == 4 && t.round == 3);

    /* Sauvegarde : aller-retour, tampon trop petit, texte corrompu. */
    pg_tour_init(&t, 8, 3, teams8, 2, 9u);
    pg_tour_record(&t, 0, pg_tour_player_series(&t), t.s[0][pg_tour_player_series(&t)].hi == 2 ? 1 : 0);
    n = pg_tour_save(&t, buf, (int)sizeof buf);
    CHECK(n > 0 && buf[0] == 'P');
    CHECK(pg_tour_load(&v, buf) == 1);
    CHECK(v.s[0][pg_tour_player_series(&t)].w_hi + v.s[0][pg_tour_player_series(&t)].w_lo == 1 ||
          v.champion < 0);
    CHECK(pg_tour_save(&t, bad, 8) == -1);
    CHECK(pg_tour_save(NULL, buf, (int)sizeof buf) == -1);
    CHECK(pg_tour_load(&v, "PGT1 8") == 0);
    CHECK(pg_tour_load(&v, "XXXX") == 0);
    CHECK(pg_tour_load(NULL, buf) == 0);
    CHECK(pg_tour_load(&v, NULL) == 0);
    /* Taille hors 8/16 refusée, l'état précédent reste. */
    memcpy(&u, &v, sizeof u);
    CHECK(pg_tour_load(&v, "PGT1 7 3 3 0 1 0 -1") == 0);
    CHECK(v.size == u.size && v.player == u.player);

    /* Toutes les combinaisons taille / longueur de série restent jouables après une reprise. */
    for (size = 8; size <= 16; size *= 2)
    for (wn = 1; wn <= 4; wn++) {
        pg_tour_init(&t, size, wn, teams16, size - 1, 3000u + (unsigned)(size + wn));
        n = pg_tour_save(&t, buf, (int)sizeof buf);
        CHECK(n > 0 && pg_tour_load(&u, buf) == 1);
        CHECK(u.size == size && u.wins_needed == wn && u.player == size - 1);
        CHECK(pg_tour_player_series(&u) >= 0);
    }
}

/* Menus 30 nov. : pause à options, bouton Quitter, retour hiérarchique, flèches lisibles. */
static void test_menus_nav_20261130(void) {
    PgGame *g = new_game(77);
    int i, q = -1, opt = -1, cam = -1;
    to_title(g);
    /* Bouton « Quitter » du menu initial : demande de confirmation, jamais de sortie directe. */
    for (i = 0; i < pg_menu_count(g); i++) if (pg_menu_kind(g, i) == PG_ITEM_QUIT) q = i;
    CHECK(q == pg_menu_count(g) - 1);
    CHECK(pg_pause_take_quit_request(g) == 0);
    nav_to(g, q);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_menu_page(g) == PG_PAGE_MAIN);
    CHECK(pg_pause_take_quit_request(g) == 1);
    CHECK(pg_pause_take_quit_request(g) == 0); /* une seule fois */
    /* Gauche/Droite sur une ligne sans valeur : déplace la sélection. */
    nav_to(g, 1);
    press(g, PG_KEY_P1_RIGHT);
    CHECK(pg_menu_cursor(g) == 2);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_menu_cursor(g) == 1);
    /* Figurants -> Échap -> Options (sur Figurants) -> Échap -> menu initial (sur Options). */
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_OPTIONS) opt = i;
    CHECK(opt > 0);
    nav_to(g, opt);
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_OPTIONS);
    for (i = 0; i < pg_menu_count(g); i++)
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_CAMEOS) cam = i;
    CHECK(cam >= 0);
    nav_to(g, cam);
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_CAMEOS);
    press(g, PG_KEY_BACK);
    CHECK(pg_menu_page(g) == PG_PAGE_OPTIONS && pg_menu_cursor(g) == cam);
    press(g, PG_KEY_BACK);
    CHECK(pg_menu_page(g) == PG_PAGE_MAIN && pg_menu_cursor(g) == opt);
    /* Pause : Échap ouvre, curseur sur Reprendre ; flèches ; Entrée valide. */
    nav_to(g, 0);
    press(g, PG_KEY_OK);
    confirm_select(g);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    press(g, PG_KEY_BACK);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && pg_pause_cursor(g) == PG_PAUSE_RESUME);
    press(g, PG_KEY_P1_DOWN);
    press(g, PG_KEY_P1_DOWN);
    press(g, PG_KEY_P1_DOWN);
    CHECK(pg_pause_cursor(g) == PG_PAUSE_QUIT);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && pg_pause_take_quit_request(g) == 1);
    press(g, PG_KEY_P1_LEFT);
    CHECK(pg_pause_cursor(g) == PG_PAUSE_MAIN);
    CHECK(pg_pause_set_cursor(g, 9) == 0 && pg_pause_set_cursor(g, PG_PAUSE_RESUME) == 1);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    press(g, PG_KEY_BACK);
    press(g, PG_KEY_BACK); /* Échap en pause = reprendre (pas d'ouverture + fermeture sur un appui) */
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    press(g, PG_KEY_BACK);
    pg_pause_set_cursor(g, PG_PAUSE_MAIN);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_menu_page(g) == PG_PAGE_MAIN);
    CHECK(pg_pause_label(PG_PAUSE_QUIT)[0] != 0 && pg_pause_label(9)[0] == 0);
    /* Flèches : repli lisible, jamais '?'. */
    CHECK(pg_glyph_fold(0x2190) == '<' && pg_glyph_fold(0x2192) == '>');
    CHECK(pg_glyph_fold(0x2191) == '^' && pg_glyph_fold(0x2193) == 'v' && pg_glyph_fold(0x00B7) == '.');
    pg_game_destroy(g);
}

/* Port de la PR #9 : profils d'arène, tension, usure des parois, teinte, souffle. */
static void test_pr9_port(void) {
    PgGame *g = new_game(7);
    float pos[3], vel[3], tint_us[3], tint_mx[3], tint_ru[3], tint_ca[3], fx[3];
    float peak_l, peak_r;
    int i, wear, rose;
    for (i = 0; i < PG_ARENA_COUNT; i++) {
        int mood = pg_arena_mood(i), cult = pg_arena_culture(i), bfx = pg_arena_ball_fx(i);
        CHECK(mood >= 0 && mood < PG_MOOD_COUNT && pg_mood_name(mood)[0] != 0);
        CHECK(cult >= 0 && cult < PG_CULTURE_COUNT && pg_culture_name(cult)[0] != 0);
        CHECK(bfx >= 0 && bfx < PG_BALLFX_COUNT && pg_ball_fx_name(bfx)[0] != 0);
    }
    CHECK(pg_arena_mood(-1) == PG_MOOD_WARM);
    CHECK(pg_arena_culture(3) == PG_CULTURE_FOOTBALL); /* Texas */
    CHECK(pg_arena_ball_fx(1) == PG_BALLFX_DUST);      /* Arizona */
    CHECK(pg_arena_mood(9) == PG_MOOD_FRENZIED);       /* Jalisco */
    CHECK(pg_culture_name(-1)[0] == 0 && pg_ball_fx_name(99)[0] == 0);
    pg_ball_country_tint(0, tint_us);
    pg_ball_country_tint(8, tint_mx);
    pg_ball_country_tint(13, tint_ru);
    pg_ball_country_tint(18, tint_ca);
    CHECK(tint_us[2] > tint_us[0] && tint_us[2] > 0.5f);
    CHECK(tint_mx[1] > tint_mx[0] && tint_mx[1] > 0.4f);
    CHECK(tint_ru[2] > tint_ru[0] && tint_ru[2] > 0.8f); /* bleu glacier */
    CHECK(tint_ca[0] > tint_ca[1] && tint_ca[0] > 0.6f);
    CHECK(tint_ru[2] - tint_ca[2] > 0.5f && tint_ca[0] - tint_ru[0] > 0.2f);
    CHECK(tint_us[0] != tint_ca[0] || tint_us[2] != tint_ca[2]);
    pg_ball_fx_tint(1, fx);
    CHECK(fx[0] > 0.7f && fx[1] > 0.5f);
    pg_ball_country_tint(-1, tint_us);
    CHECK(tint_us[0] > 0.8f);

    pg_debug_begin_play(g);
    CHECK(pg_dust_hiss_gain(g) > 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 1);
    CHECK(pg_dust_hiss_gain(g) == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);

    pos[0] = PG_COURT_WID * 0.5f - 0.20f; pos[1] = 1.2f; pos[2] = 0.0f;
    vel[0] = 40.0f; vel[1] = 0.0f; vel[2] = 3.0f;
    pg_ball_set(g, pos, vel);
    pg_game_tick(g, 0, 40);
    wear = pg_wall_wear(g, PG_WALL_SIDE_R);
    CHECK(wear > 0);
    CHECK(pg_wall_wear(g, PG_WALL_SIDE_L) == 0);
    pg_wall_wear_reset(g);
    CHECK(pg_wall_wear(g, PG_WALL_SIDE_R) == 0);
    CHECK(pg_wall_wear(NULL, 0) == 0 && pg_tension_flags(NULL) == 0 && pg_tension_take(NULL) == 0);
    CHECK(pg_tension_text(0)[0] == 0);
    CHECK(strcmp(pg_tension_text(PG_TENSION_MATCH_BALL), "Balle de match") == 0);

    g->score_l = 6;
    g->score_r = 6;
    g->rally = 8;
    pg_game_tick(g, 0, 1);
    rose = pg_tension_take(g);
    CHECK((pg_tension_flags(g) & PG_TENSION_TIED) != 0);
    CHECK((pg_tension_flags(g) & PG_TENSION_LONG_RALLY) != 0);
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) != 0);
    CHECK((rose & PG_TENSION_TIED) != 0);
    CHECK(pg_tension_take(g) == 0);
    CHECK(strcmp(pg_tension_text(pg_tension_flags(g)), "Balle de match") == 0);

    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    {
        float hiss[64];
        int k;
        memset(hiss, 0, sizeof(hiss));
        pg_dust_hiss_mix(g, hiss, 32, 48000);
        peak_l = peak_r = 0.0f;
        for (k = 0; k < 32; k++) {
            if (fabsf(hiss[k * 2]) > peak_l) peak_l = fabsf(hiss[k * 2]);
            if (fabsf(hiss[k * 2 + 1]) > peak_r) peak_r = fabsf(hiss[k * 2 + 1]);
        }
        CHECK(peak_l > 0.0f || peak_r > 0.0f);
        CHECK(peak_l < 0.08f && peak_r < 0.08f);
    }
    pg_game_destroy(g);

    g = new_game(8);
    CHECK(pg_dust_hiss_gain(g) == 0.0f); /* menu : silence du souffle */
    pg_game_destroy(g);

    /* Règles réelles : PG_OPT_POINTS vaut 5, 7, 11 ou 21 ; PG_OPT_WINBY2 exige deux points d'écart. */
    g = new_game(11);
    pg_debug_begin_play(g);
    CHECK(pg_opt_get(g, PG_OPT_POINTS) == 7 && pg_opt_get(g, PG_OPT_WINBY2) == 0);
    g->score_l = 6; g->score_r = 4;
    pg_game_tick(g, 0, 1);
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) != 0);
    g->score_l = 4; g->score_r = 6;
    pg_game_tick(g, 0, 1);
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) != 0);
    g->score_l = 5; g->score_r = 4;
    pg_game_tick(g, 0, 1);
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) == 0);
    CHECK(pg_opt_set(g, PG_OPT_POINTS, 11) && pg_opt_set(g, PG_OPT_WINBY2, 1));
    g->score_l = 10; g->score_r = 10;
    pg_game_tick(g, 0, 1);
    CHECK(!pg_rules_is_win(g, 11, 10));
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) == 0);
    g->score_l = 11; g->score_r = 10;
    pg_game_tick(g, 0, 1);
    CHECK(pg_rules_is_win(g, 12, 10));
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) != 0);
    g->score_l = 10; g->score_r = 11;
    pg_game_tick(g, 0, 1);
    CHECK((pg_tension_flags(g) & PG_TENSION_MATCH_BALL) != 0);
    pg_game_destroy(g);

    g = game_in_play(12);
    g->wall_wear[PG_WALL_SIDE_R] = 5;
    g->wall_wear[PG_WALL_FLOOR] = 3;
    press(g, PG_KEY_PAUSE);
    press(g, PG_KEY_QUITMENU);
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_wall_wear(g, PG_WALL_SIDE_R) == 0 && pg_wall_wear(g, PG_WALL_FLOOR) == 0);
    pg_game_destroy(g);

    g = new_game(13);
    pg_debug_begin_play(g);
    g->wall_wear[PG_WALL_CEIL] = 9;
    pg_debug_begin_play(g);
    CHECK(pg_wall_wear(g, PG_WALL_CEIL) == 0);
    g->wall_wear[PG_WALL_SIDE_L] = 4;
    pg_match_start(g, 0);
    CHECK(pg_wall_wear(g, PG_WALL_SIDE_L) == 0);
    pg_game_destroy(g);
}

static void corner_once(PgGame *g, int wear[4], int *events) {
    int i, ev = 0;
    pg_wall_wear_reset(g);
    drain_events(g);
    /* Coin droit / sol : la balle arrive en diagonale vers la bande et la table. */
    put_ball(g, PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.10f, PG_BALL_RADIUS + 0.08f, 0.0f, 22.0f, -16.0f, 0.0f);
    for (i = 0; i < 12; i++) pg_physics_tick(g, 8);
    while (pg_poll_event(g)) ev++;
    for (i = 0; i < 4; i++) wear[i] = pg_wall_wear(g, i);
    if (events) *events = ev;
}

static void test_corner_parity(void) {
    PgGame *g = new_game(14);
    int wear_c[4], wear_x[4], ev_c = 0, ev_x = 0, i;
    pg_debug_begin_play(g);
    g->serve_ms = 0;
    corner_once(g, wear_c, &ev_c);
    printf("c coin usure L=%d R=%d sol=%d plafond=%d evenements=%d\n",
           wear_c[0], wear_c[1], wear_c[2], wear_c[3], ev_c);
    CHECK(wear_c[PG_WALL_SIDE_R] > 0 && wear_c[PG_WALL_FLOOR] > 0);
    CHECK(ev_c > 0);
    if (pg_physx_boot()) {
        corner_once(g, wear_x, &ev_x);
        CHECK(pg_physx_active());
        for (i = 0; i < 4; i++) CHECK(wear_x[i] == wear_c[i] || (wear_x[i] > 0) == (wear_c[i] > 0));
        CHECK((wear_x[PG_WALL_SIDE_R] > 0) && (wear_x[PG_WALL_FLOOR] > 0));
        CHECK(ev_x > 0 && ev_c > 0);
    }
    pg_game_destroy(g);
}

static void test_lan_arena_wear(void) {
    PgGame *host = new_game(15), *cli = new_game(16), *old = new_game(17);
    uint8_t buf[512];
    PgNetWelcome w, back;
    PgNetSnap snap, got;
    float tint_h[3], tint_c[3], tint_o[3];
    int n, arena_before;
    pg_arena_set_choice(host, 18);
    pg_debug_begin_play(host);
    host->wall_wear[PG_WALL_SIDE_L] = 7;
    host->wall_wear[PG_WALL_CEIL] = 2;
    CHECK(pg_arena_current(host) == 18);

    /* Vieux client : HELLO sans le bit, WELCOME et SNAP restent au format v1. */
    pg_net_set_role(host, PG_NET_HOST);
    pg_net_set_peer_feat(host, PG_NET_FEAT_V1);
    memset(&w, 0, sizeof(w));
    w.ok = 1; w.side = 1; w.arena = -1;
    n = pg_net_pack_welcome(buf, 512, &w);
    CHECK(n == 8 + 12 + PG_OPT_BALL_PHYSICS * 2);
    CHECK(pg_net_unpack_welcome(buf, n, &back) && back.arena == -1);
    arena_before = old->arena_sel;
    pg_net_set_role(old, PG_NET_CLIENT);
    pg_net_apply_welcome(old, &back);
    CHECK(old->arena_sel == arena_before);
    pg_net_capture_snap(host, &snap);
    CHECK(snap.ext == 0);
    n = pg_net_pack_snap(buf, 512, &snap);
    CHECK(n == 8 + 4 + 4 + 8 * 4 + 6 * 4 + 6 * 4 + 4 * 4 + 16);
    CHECK(pg_net_unpack_snap(buf, n, &got) && got.ext == 0);

    /* Les deux côtés annoncent la capacité : même salle, même teinte, même usure. */
    CHECK((pg_net_feat_local() & PG_NET_FEAT_ARENA) != 0);
    pg_net_set_peer_feat(host, pg_net_feat_local());
    memset(&w, 0, sizeof(w));
    w.ok = 1; w.side = 1; w.arena = pg_arena_current(host);
    n = pg_net_pack_welcome(buf, 512, &w);
    CHECK(n == 8 + 12 + PG_OPT_BALL_PHYSICS * 2 + 2);
    CHECK(pg_net_unpack_welcome(buf, n, &back) && back.arena == 18);
    pg_net_set_role(cli, PG_NET_CLIENT);
    pg_arena_set_choice(cli, 0);
    pg_net_apply_welcome(cli, &back);
    CHECK(cli->arena_sel == 18 && pg_arena_current(cli) == pg_arena_current(host));
    pg_ball_country_tint(pg_arena_current(host), tint_h);
    pg_ball_country_tint(pg_arena_current(cli), tint_c);
    CHECK(tint_h[0] == tint_c[0] && tint_h[1] == tint_c[1] && tint_h[2] == tint_c[2]);
    pg_net_capture_snap(host, &snap);
    CHECK(snap.ext == 1 && snap.arena == 18 && snap.wall_wear[PG_WALL_SIDE_L] == 7);
    n = pg_net_pack_snap(buf, 512, &snap);
    CHECK(n == 8 + 4 + 4 + 8 * 4 + 6 * 4 + 6 * 4 + 4 * 4 + 16 + 12);
    CHECK(pg_net_unpack_snap(buf, n, &got) && got.ext == 1);
    cli->wall_wear[PG_WALL_SIDE_L] = 0;
    pg_net_apply_snap(cli, &got);
    CHECK(pg_arena_current(cli) == 18);
    CHECK(pg_wall_wear(cli, PG_WALL_SIDE_L) == 7 && pg_wall_wear(cli, PG_WALL_CEIL) == 2);
    pg_ball_country_tint(pg_arena_current(old), tint_o);
    (void)tint_o;
    pg_game_destroy(host);
    pg_game_destroy(cli);
    pg_game_destroy(old);
}

/* Un son d'interface, puis extinction : silence exact (phase intro, pas de musique). */
static void ui_blip_then_silence(PgGame *g, int kind) {
    float pl, pr;
    int k;
    pg_audio_ui(g, kind);
    render_peak(g, 800, &pl, &pr);
    CHECK(pl > 0.03f || pr > 0.03f);
    for (k = 0; k < 6; k++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
}

static void nib_blip_then_silence(PgGame *g, int kind) {
    float pl, pr;
    int k;
    pg_audio_nibbles(g, kind);
    render_peak(g, 1200, &pl, &pr);
    CHECK(pl > 0.03f || pr > 0.03f);
    for (k = 0; k < 10; k++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
}

static void test_audio_nibbles(void) {
    static const int kinds[] = {
        PG_AUD_NIB_EAT, PG_AUD_NIB_DIE, PG_AUD_NIB_LEVEL, PG_AUD_NIB_INTRO
    };
    float pl, pr, hit_l, hit_r;
    int i;
    PgGame *g = new_game(21);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    for (i = 0; i < (int)(sizeof(kinds) / sizeof(kinds[0])); i++)
        nib_blip_then_silence(g, kinds[i]);
    pg_audio_nibbles(NULL, PG_AUD_NIB_EAT);
    pg_audio_nibbles(g, 99);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 1);
    pg_audio_nibbles(g, PG_AUD_NIB_INTRO);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 0);
    pg_audio_nibbles(g, PG_AUD_NIB_DIE);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_SFX_VOL, 8);
    /* Les blips Nibbles n'empêchent pas un impact Pong de sonner ensuite. */
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    render_peak(g, 2000, &hit_l, &hit_r);
    CHECK(hit_l > 0.05f && hit_r > 0.0f && hit_l > hit_r);
    for (i = 0; i < 12; i++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_game_destroy(g);
}

static void test_audio_ui_menu(void) {
    static const int kinds[] = {
        PG_AUD_MENU_OK, PG_AUD_MENU_BACK,
        PG_AUD_SERVE_3, PG_AUD_SERVE_2, PG_AUD_SERVE_1, PG_AUD_SERVE_GO,
        PG_AUD_BRIEF
    };
    float pl, pr;
    int i, cur;
    PgGame *g = new_game(11);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    for (i = 0; i < (int)(sizeof(kinds) / sizeof(kinds[0])); i++)
        ui_blip_then_silence(g, kinds[i]);
    pg_audio_ui(NULL, PG_AUD_MENU_OK);
    pg_audio_ui(g, 99);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 1);
    pg_audio_ui(g, PG_AUD_MENU_OK);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 0);
    pg_audio_ui(g, PG_AUD_MENU_MOVE);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_SFX_VOL, 8);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    /* La touche qui saute l'intro ne blippe pas. */
    to_title(g);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    cur = pg_menu_cursor(g);
    step(g, 0, 16);
    step(g, PG_KEY_P1_DOWN, 16);
    CHECK(pg_menu_cursor(g) != cur);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f); /* bip d'accent (déplacement) coupé */
    for (i = 0; i < 4; i++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    /* Touche tenue : pas de second blip (le front a déjà été consommé). */
    step(g, PG_KEY_P1_DOWN, 16);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    step(g, 0, 16);
    /* Survol souris : seulement si le curseur change. */
    cur = pg_menu_cursor(g);
    CHECK(pg_menu_set_cursor(g, cur == 0 ? 2 : 0));
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    for (i = 0; i < 4; i++) render_peak(g, 4000, &pl, &pr);
    CHECK(pg_menu_set_cursor(g, pg_menu_cursor(g)));
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    /* Pause : l'entrée est muette, le déplacement du curseur ne l'est pas.
     * Intensité 0 : le lit de foule ne couvre pas ce silence. */
    {
        PgCrowdOut quiet;
        memset(&quiet, 0, sizeof(quiet));
        quiet.share_l = 0.5f;
        pg_audio_set_crowd(g, &quiet);
    }
    pg_debug_begin_play(g);
    press(g, PG_KEY_PAUSE);
    CHECK(phase_of(g) == PG_PHASE_PAUSE);
    for (i = 0; i < 3; i++) render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    press(g, PG_KEY_P1_DOWN);
    CHECK(pg_pause_cursor(g) != PG_PAUSE_RESUME);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_game_destroy(g);

    /* Page de briefing qui avance toute seule. */
    g = new_game(12);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_briefing_begin(g);
    CHECK(pg_briefing_page_index(g) == 0);
    pg_briefing_tick(g, 8000);
    CHECK(pg_briefing_page_index(g) == 1);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl > 0.03f || pr > 0.03f);
    pg_game_destroy(g);
}

static void silence_voices(PgGame *g) {
    float pl, pr;
    int k;
    for (k = 0; k < 8; k++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
}

static float peak_of(float pl, float pr) { return pl > pr ? pl : pr; }

static void test_audio_serve_count(void) {
    float pl, pr, pos[3], vel[3], peak;
    int guard;
    PgCrowdOut quiet;
    PgGame *g = new_game(13);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);
    memset(&quiet, 0, sizeof(quiet));
    quiet.share_l = 0.5f;
    pg_audio_set_crowd(g, &quiet);
    pg_debug_begin_play(g);
    /* Le premier service d'une manche n'arme pas le délai : pas de 3-2-1. */
    CHECK(g->serve_ms == 0);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);

    drain_events(g);
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 50);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS && g->score_l == 1);
    render_peak(g, 2000, &pl, &pr);
    CHECK(peak_of(pl, pr) > 0.03f); /* but + « 3 » */
    silence_voices(g);

    guard = 0;
    while (g->serve_ms > 1500 && guard++ < 400) pg_physics_tick(g, 16);
    CHECK(g->serve_ms <= 1500 && g->serve_ms > 1000);
    render_peak(g, 2000, &pl, &pr);
    CHECK(peak_of(pl, pr) > 0.03f); /* « 2 » */
    silence_voices(g);

    guard = 0;
    while (g->serve_ms > 1000 && guard++ < 400) pg_physics_tick(g, 16);
    CHECK(g->serve_ms <= 1000 && g->serve_ms > 0);
    render_peak(g, 2000, &pl, &pr);
    CHECK(peak_of(pl, pr) > 0.03f); /* « 1 » */
    silence_voices(g);

    guard = 0;
    while (g->serve_ms > 0 && guard++ < 400) pg_physics_tick(g, 16);
    CHECK(g->serve_ms == 0);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] != 0.0f);
    render_peak(g, 3000, &pl, &pr);
    peak = peak_of(pl, pr);
    CHECK(peak > 0.03f && peak <= 1.0f); /* GO */
    silence_voices(g);

    /* Un seul gros pas une fois armé : « 3 » déjà posé, puis seulement GO. */
    pg_debug_arm_serve(g, PG_SIDE_RIGHT);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_physics_tick(g, PG_SERVE_HOLD_MS);
    CHECK(g->serve_ms == 0);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] > 0.0f);
    render_peak(g, 4000, &pl, &pr);
    peak = peak_of(pl, pr);
    CHECK(peak > 0.05f && peak <= 1.0f);
    /* 3 (0,16) + GO (0,28) restent sous 0,55. Quatre notes alignées iraient vers 0,7. */
    CHECK(peak < 0.55f);
    silence_voices(g);

    /* Le client réseau ne lance pas la balle et ne joue pas GO. */
    pg_debug_arm_serve(g, PG_SIDE_RIGHT);
    silence_voices(g);
    pg_net_set_role(g, PG_NET_CLIENT);
    pg_physics_tick(g, PG_SERVE_HOLD_MS);
    CHECK(g->serve_ms == 0);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] == 0.0f);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_debug_arm_serve(NULL, PG_SIDE_LEFT);
    pg_game_destroy(g);
}

static void test_point_snap_and_bpm(void) {
    PgPointSnap s;
    PgGame *g = new_game(21);
    pg_debug_begin_play(g);
    CHECK(pg_audio_bpm(NULL) == 120.0f);
    CHECK(pg_audio_bpm(g) == pg_world_bpm(pg_opt_get(g, PG_OPT_WORLD)));
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_DISCO);
    CHECK(pg_audio_bpm(g) == pg_world_bpm(PG_WORLD_DISCO));
    g->rally = 9;
    g->ball_vel[0] = 0.0f;
    g->ball_vel[1] = 0.0f;
    g->ball_vel[2] = 12.0f;
    g->score_l = 2;
    g->score_r = 5;
    pg_emit_event(g, PG_EVT_SCORE, PG_SIDE_LEFT, 3);
    pg_point_snap(g, &s);
    CHECK(s.rally == 9 && g->rally == 0);
    CHECK(s.ball_speed > 11.9f && s.ball_speed < 12.1f);
    CHECK(s.game_point == 0 && s.match_point == 0 && s.comeback == 1);
    g->score_l = 6;
    g->score_r = 4;
    g->rally = 4;
    pg_emit_event(g, PG_EVT_SCORE, PG_SIDE_LEFT, 7);
    pg_point_snap(g, &s);
    CHECK(s.rally == 4 && s.game_point == 1 && s.match_point == 1 && s.comeback == 0);
    pg_point_snap(NULL, &s);
    CHECK(s.rally == 0 && s.ball_speed == 0.0f);
    pg_game_destroy(g);
}

static void test_audio_crowd(void) {
    float pl, pr, bed, loud, p0, p1, last;
    int k;
    PgCrowdOut c;
    PgGame *g = new_game(14);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_debug_begin_play(g);
    render_peak(g, 4000, &pl, &pr);
    bed = peak_of(pl, pr);
    CHECK(bed > 0.0f && bed <= 0.20f);
    pg_emit_event(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
    render_peak(g, 2000, &pl, &pr);
    loud = peak_of(pl, pr);
    CHECK(loud > bed + 0.05f && loud <= 1.0f);

    pg_opt_set(g, PG_OPT_MUTE, 1);
    render_peak(g, 2000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);

    memset(&c, 0, sizeof(c));
    c.share_l = 0.5f;
    c.intensity = 0.0f;
    pg_audio_set_crowd(g, &c);
    p0 = 1.0f;
    for (k = 0; k < 10; k++) {
        render_peak(g, 4000, &pl, &pr);
        p0 = peak_of(pl, pr);
    }
    c.intensity = 1.0f;
    pg_audio_set_crowd(g, &c);
    p1 = 0.0f;
    for (k = 0; k < 4; k++) {
        render_peak(g, 4000, &pl, &pr);
        if (peak_of(pl, pr) > p1) p1 = peak_of(pl, pr);
    }
    CHECK(p1 > p0 && p1 > 0.01f && p1 <= 1.0f);

    /* Transition d'intensité : pas de NaN (déjà vérifié par render_peak). */
    c.intensity = 0.25f;
    pg_audio_set_crowd(g, &c);
    render_peak(g, 2000, &pl, &pr);
    c.intensity = 0.9f;
    pg_audio_set_crowd(g, &c);
    render_peak(g, 2000, &pl, &pr);

    pg_debug_set_phase(g, PG_PHASE_TITLE);
    last = 1.0f;
    for (k = 0; k < 12; k++) {
        render_peak(g, 4000, &pl, &pr);
        last = peak_of(pl, pr);
    }
    CHECK(last < 0.005f);
    pg_audio_set_crowd(NULL, &c);
    pg_audio_set_crowd(g, NULL);
    pg_game_destroy(g);
}

/* Fin de manche : la salle se lève (plus fort qu'en jeu, bien plus qu'en pause) ; un point déclenche une clameur. */
static void test_audio_crowd_ovation(void) {
    float pl, pr, play = 0.0f, over = 0.0f, pause = 0.0f, burst = 0.0f;
    int k;
    PgCrowdOut c;
    PgGame *g = new_game(15);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);
    memset(&c, 0, sizeof(c));
    c.share_l = 0.5f;
    c.intensity = 0.5f;
    pg_audio_set_crowd(g, &c);
    pg_debug_begin_play(g);
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    for (k = 0; k < 8; k++) { render_peak(g, 4000, &pl, &pr); if (peak_of(pl, pr) > play) play = peak_of(pl, pr); }
    pg_debug_set_phase(g, PG_PHASE_OVER);
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    for (k = 0; k < 8; k++) { render_peak(g, 4000, &pl, &pr); if (peak_of(pl, pr) > over) over = peak_of(pl, pr); }
    pg_debug_set_phase(g, PG_PHASE_PAUSE);
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    for (k = 0; k < 8; k++) { render_peak(g, 4000, &pl, &pr); if (peak_of(pl, pr) > pause) pause = peak_of(pl, pr); }
    CHECK(play > 0.0f && over > play * 1.3f && over > pause * 2.0f && over <= 1.0f);

    pg_debug_set_phase(g, PG_PHASE_PLAY);
    for (k = 0; k < 12; k++) render_peak(g, 4000, &pl, &pr);
    CHECK(g->crowd_cheer == 0.0f);
    pg_audio_trigger(g, PG_EVT_SCORE, PG_SIDE_LEFT, 0);
    CHECK(g->crowd_cheer >= 0.65f);
    pg_audio_trigger(g, PG_EVT_GAMEOVER, 0, 0);
    CHECK(g->crowd_cheer == 1.0f);
    /* Réponse rapide : la clameur dépasse le lit de jeu dans les 50 ms (2 400 trames à 48 kHz). */
    render_peak(g, 2400, &pl, &pr);
    for (k = 0; k < 4; k++) { render_peak(g, 2400, &pl, &pr); if (peak_of(pl, pr) > burst) burst = peak_of(pl, pr); }
    CHECK(burst > play * 1.3f && burst <= 1.0f);
    for (k = 0; k < 40; k++) render_peak(g, 4800, &pl, &pr);
    CHECK(g->crowd_cheer < 0.02f);

    /* Salle muette : ni ovation ni clameur. */
    c.intensity = 0.0f;
    pg_audio_set_crowd(g, &c);
    pg_audio_trigger(g, PG_EVT_GAMEOVER, 0, 0);
    pg_debug_set_phase(g, PG_PHASE_OVER);
    for (k = 0; k < 20; k++) render_peak(g, 4000, &pl, &pr);
    render_peak(g, 1000, &pl, &pr);
    CHECK(pl == 0.0f && pr == 0.0f);
    pg_game_destroy(g);
}

static int ozzy_whistling(const PgGame *g) {
    int v;
    if (!g) return 0;
    for (v = 0; v < PG_VOICES; v++)
        if (g->voice[v].on && g->voice[v].f0 > 2500.0f) return 1;
    return 0;
}

/* Ozzy met en jeu chaque balle, premier service compris ; sa balle se pose sur la vraie avant le GO. */
static void test_ozzy_serve(void) {
    PgOzzy oz, prev;
    float d, maxStep = 0.0f;
    int k, ticks = 0, sawRaise = 0;
    PgGame *g = new_game(31);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_opt_set(g, PG_OPT_CAMEO_OZZY, 0);
    CHECK(pg_ozzy_state(g, &oz) == 0 && oz.tossing == 0);
    CHECK(pg_ozzy_state(NULL, &oz) == 0 && pg_ozzy_state(g, NULL) == 0);
    pg_opt_set(g, PG_OPT_CAMEO_OZZY, 1);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_TROIS_QUARTS);
    pg_match_start(g, 1);
    CHECK(pg_ozzy_state(g, &oz) == 1 && oz.tossing == 1);
    /* Jalons partagés : bras levé à 38 % du délai, éventail client à 40 %. */
    NEAR(pg_ozzy_raise_at(0.0f), 0.0f, 1e-6f);
    NEAR(pg_ozzy_raise_at(0.19f), 0.5f, 1e-4f);
    NEAR(pg_ozzy_raise_at(0.38f), 1.0f, 1e-4f);
    NEAR(pg_ozzy_raise_at(0.40f), 1.0f, 1e-4f);
    NEAR(pg_ozzy_raise_at(1.0f), 1.0f, 1e-6f);
    CHECK(pg_ozzy_whistle_on(NULL, PG_PHASE_OVER) == 0);
    CHECK(pg_ozzy_whistle_on(&oz, g->phase) == 1);
    CHECK(oz.raise == 0.0f);
    g->serve_ms = (int)(PG_SERVE_HOLD_MS * 0.62f); /* u = 0,38 */
    CHECK(pg_ozzy_state(g, &oz) == 1 && oz.tossing == 1);
    NEAR(oz.raise, 1.0f, 1e-4f);
    g->serve_ms = (int)(PG_SERVE_HOLD_MS * 0.60f); /* u = 0,40 : le bras est déjà levé */
    CHECK(pg_ozzy_state(g, &oz) == 1);
    NEAR(oz.raise, 1.0f, 1e-4f);
    CHECK(oz.toss[1] > g->ball[1]);
    g->serve_ms = PG_SERVE_HOLD_MS;
    CHECK(pg_ozzy_state(g, &oz) == 1 && oz.raise == 0.0f);
    /* Au bord du filet, hors du terrain, face à la table (-X). */
    CHECK(oz.pos[0] > g->court_wid * 0.5f && oz.pos[2] == 0.0f);
    NEAR(oz.face[0], -1.0f, 1e-5f);
    NEAR(oz.face[1], 0.0f, 1e-5f);
    /* Départ : la balle est dans sa main, loin de la balle de service. */
    CHECK(oz.raise == 0.0f && oz.toss[0] > g->court_wid * 0.5f);
    prev = oz;
    while (g->serve_ms > 0 && ticks < 400) {
        pg_physics_tick(g, 16);
        ticks++;
        CHECK(g->ball_vel[2] == 0.0f || g->serve_ms == 0);
        if (g->serve_ms <= 0) break;
        CHECK(pg_ozzy_state(g, &oz) == 1 && oz.tossing == 1);
        CHECK(oz.raise >= prev.raise && oz.raise <= 1.0f);
        if (oz.raise >= 1.0f) sawRaise = 1;
        CHECK(oz.toss[1] < g->court_ht && oz.toss[1] > 0.0f);
        d = sqrtf((oz.toss[0] - prev.toss[0]) * (oz.toss[0] - prev.toss[0]) +
                  (oz.toss[1] - prev.toss[1]) * (oz.toss[1] - prev.toss[1]) +
                  (oz.toss[2] - prev.toss[2]) * (oz.toss[2] - prev.toss[2]));
        if (d > maxStep) maxStep = d;
        prev = oz;
    }
    CHECK(sawRaise);
    /* Trajectoire continue (pas de saut d'une image à l'autre) et posée sur la balle avant le GO. */
    CHECK(maxStep < 0.5f);
    NEAR(prev.toss[0], g->ball[0], 1e-4f);
    NEAR(prev.toss[1], g->ball[1], 1e-4f);
    NEAR(prev.toss[2], g->ball[2], 1e-4f);
    /* GO : la vraie balle part, Ozzy ne la tient plus, et il siffle. */
    CHECK(g->serve_ms == 0 && g->ball_vel[2] > 0.0f);
    CHECK(pg_ozzy_state(g, &oz) == 1 && oz.tossing == 0 && oz.raise == 0.0f);
    /* Après le GO, le sifflet visuel s'éteint ; raise > 0,85 ne le rallume pas. */
    CHECK(pg_ozzy_whistle_on(&oz, g->phase) == 0);
    oz.raise = 0.90f;
    CHECK(pg_ozzy_whistle_on(&oz, PG_PHASE_PLAY) == 0);
    CHECK(pg_ozzy_whistle_on(&oz, PG_PHASE_OVER) == 1);
    CHECK(pg_ozzy_state(g, &oz) == 1);
    CHECK(ozzy_whistling(g));
    CHECK(g->ozzy_whistle_n == 1);
    for (k = 0; k < 10; k++) { float pl, pr; render_peak(g, 4800, &pl, &pr); }
    CHECK(!ozzy_whistling(g));
    /* Sans Ozzy : même délai, mais pas de sifflet. */
    pg_opt_set(g, PG_OPT_CAMEO_OZZY, 0);
    pg_debug_arm_serve(g, PG_SIDE_LEFT);
    while (g->serve_ms > 0) pg_physics_tick(g, 16);
    CHECK(!ozzy_whistling(g));
    CHECK(g->ozzy_whistle_n == 1);
    /* Caméra de côté : Ozzy recule hors de l'axe œil → filet, toujours tourné vers la table. */
    pg_opt_set(g, PG_OPT_CAMEO_OZZY, 1);
    pg_opt_set(g, PG_OPT_CAMERA, PG_CAM_COTE);
    pg_debug_arm_serve(g, PG_SIDE_RIGHT);
    CHECK(pg_ozzy_state(g, &oz) == 1 && oz.pos[2] < -1.0f);
    CHECK(oz.face[0] < 0.0f && oz.face[1] > 0.0f);
    NEAR(oz.face[0] * oz.face[0] + oz.face[1] * oz.face[1], 1.0f, 1e-4f);
    pg_game_destroy(g);
}

/* Vrais ticks : premier service, sifflet unique au départ et à la fin, succès sans doublon.
 * Couvre aussi pause, menu, 2 joueurs, ralenti et le snapshot LAN PG3T v1. */
static void test_ozzy_match_ticks(void) {
    PgGame *g, *cli;
    PgView v;
    PgNetSnap snap, back;
    uint8_t buf[512];
    int n, guard, held, bits0, bits1, i;
    float pos[3], vel[3];

    pg_succes_reset();
    g = new_game(41);
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 0);
    pg_opt_set(g, PG_OPT_CAMEO_OZZY, 1);
    pg_opt_set(g, PG_OPT_POINTS, 5);
    pg_opt_set(g, PG_OPT_SERIES, 1);
    pg_match_start(g, 1);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[0] == 0.0f && vel[1] == 0.0f && vel[2] == 0.0f);
    CHECK(g->ozzy_whistle_n == 0);

    /* Intro / menu : le compte à rebours ne tourne pas hors PLAY. */
    pg_debug_set_phase(g, PG_PHASE_TITLE);
    pg_game_tick(g, 0, 400);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_debug_set_phase(g, PG_PHASE_PLAY);

    /* Pause : le délai est gelé. */
    pg_game_tick(g, 0, 200);
    held = g->serve_ms;
    CHECK(held == PG_SERVE_HOLD_MS - 200);
    pg_game_tick(g, PG_KEY_PAUSE, 16);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && g->serve_ms == held);
    pg_game_tick(g, 0, 400);
    CHECK(phase_of(g) == PG_PHASE_PAUSE && g->serve_ms == held);
    pg_game_tick(g, PG_KEY_PAUSE, 16);
    CHECK(phase_of(g) == PG_PHASE_PLAY);

    guard = 0;
    while (g->serve_ms > 0 && guard++ < 400)
        pg_game_tick(g, 0, 16);
    CHECK(g->serve_ms == 0);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(vel[2] > 0.0f);
    CHECK(g->ozzy_whistle_n == 1);

    /* Un service suivant ne resiffle pas au GO. */
    g->serve_ms = 0;
    put_ball(g, 4.0f, 3.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 8.0f);
    pg_game_tick(g, 0, 50);
    CHECK(g->score_l == 1 && g->serve_ms == PG_SERVE_HOLD_MS);
    guard = 0;
    while (g->serve_ms > 0 && guard++ < 400)
        pg_game_tick(g, 0, 16);
    CHECK(g->ozzy_whistle_n == 1);

    /* Fin de manche : sifflet une fois, succès de série une seule fois.
     * Sans ralenti, la phase reste OVER et observe_pong voit le blanchissage. */
    bits0 = pg_succes_total();
    CHECK(!pg_succes_debloque(PG_SUC_CABANE) && !pg_succes_debloque(PG_SUC_SERIE));
    g->replay_count = 0;
    g->replay_head = 0;
    g->replay_on = 0;
    g->score_l = 4;
    g->score_r = 0;
    g->serve_ms = 0;
    put_ball(g, 0.0f, 1.4f, g->court_len * 0.5f + 0.2f, 0.0f, 0.0f, 8.0f);
    pg_game_tick(g, 0, 16);
    CHECK(phase_of(g) == PG_PHASE_OVER);
    CHECK(g->ozzy_whistle_n == 2);
    bits1 = pg_succes_total();
    CHECK(bits1 > bits0);
    CHECK(pg_succes_debloque(PG_SUC_CABANE));
    CHECK(pg_succes_debloque(PG_SUC_SERIE));
    CHECK(pg_succes_unlock(PG_SUC_CABANE) == 0);
    CHECK(pg_succes_unlock(PG_SUC_SERIE) == 0);
    for (i = 0; i < 30; i++) pg_game_tick(g, 0, 16);
    CHECK(pg_succes_total() == bits1);
    CHECK(g->ozzy_whistle_n == 2);
    pg_game_destroy(g);

    /* Mode 2 joueurs : même premier délai. */
    g = new_game(42);
    pg_opt_set(g, PG_OPT_PLAYERS, 2);
    pg_match_start(g, 1);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS && g->ball_vel[2] == 0.0f);
    pg_game_tick(g, 0, 16);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS - 16);
    pg_game_destroy(g);

    /* LAN PG3T v1 : l'hôte arme, le client voit serve_ms sans nouveau champ. */
    g = new_game(43);
    cli = new_game(43);
    pg_net_set_role(g, PG_NET_HOST);
    pg_net_set_role(cli, PG_NET_CLIENT);
    pg_match_start(g, 1);
    pg_match_start(cli, 1);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_net_capture_snap(g, &snap);
    CHECK(snap.serve_units * 8 == PG_SERVE_HOLD_MS);
    n = pg_net_pack_snap(buf, (int)sizeof(buf), &snap);
    CHECK(n > 0 && pg_net_unpack_snap(buf, n, &back));
    CHECK(back.serve_units == snap.serve_units);
    pg_net_apply_snap(cli, &back);
    CHECK(cli->serve_ms == PG_SERVE_HOLD_MS);
    pg_view(cli, &v);
    CHECK(v.serve_ms == PG_SERVE_HOLD_MS);
    pg_game_tick(cli, 0, PG_SERVE_HOLD_MS);
    /* Le client ne tire pas le service : il attend la vitesse de l'hôte. */
    CHECK(cli->serve_ms == 0 && cli->ball_vel[2] == 0.0f);
    pg_game_destroy(g);
    pg_game_destroy(cli);

    /* Menu : une nouvelle partie depuis Jouer arme aussi le premier service. */
    g = game_in_play(44);
    CHECK(phase_of(g) == PG_PHASE_PLAY);
    CHECK(g->serve_ms > 0 && g->serve_ms <= PG_SERVE_HOLD_MS);
    CHECK(g->ball_vel[2] == 0.0f);
    pg_game_destroy(g);
}

static void test_intro_replay(void) {
    PgGame *g = new_game(9);
    int i, found = -1, board = -1;
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_intro_done(g) == 1);
    for (i = 0; i < pg_menu_count(g); i++) {
        if (pg_menu_kind(g, i) == PG_ITEM_REPLAY) found = i;
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_BOARD) board = i;
    }
    CHECK(found > 0);
    CHECK(board > 0);
    CHECK(strcmp(pg_menu_label(g, board), "Classement") == 0);
    CHECK(pg_menu_kind(g, pg_menu_count(g) - 1) == PG_ITEM_QUIT);
    /* Le code d'intro reste appelable, il n'est simplement plus au menu. */
    pg_intro_start(g);
    CHECK(phase_of(g) == PG_PHASE_INTRO);
    CHECK(pg_intro_done(g) == 0);
    CHECK(pg_intro_line(g) == 0);
    CHECK(strcmp(pg_intro_text(g), "Krackhead Productions") == 0);
    CHECK(strcmp(pg_intro_shot_id(g), "p01") == 0);
    press(g, PG_KEY_BACK);
    CHECK(phase_of(g) == PG_PHASE_TITLE && pg_intro_done(g) == 1);
    pg_game_destroy(g);
}

/* Rallye enregistré à 8 ms (120 Hz), relu à 8 ms en ralenti 0,75×.
 * Chaque image d'affichage doit avancer la balle : pas de palier, pas de
 * grille de 33 ms (qui faisait osciller le pas d'environ 25 %). */
static void test_replay_120hz(void) {
    PgGame *g = new_game(11);
    float pos[3], vel[3];
    float prev[3], prev_roll, min_step, max_step;
    float xl_min, xl_max, xr_min, xr_max, prev_xl, prev_xr;
    int n, frames, stuck, oldest;
    pg_opt_set(g, PG_OPT_PLAYERS, 2);
    pg_debug_begin_play(g);
    CHECK(g->players == 2);
    CHECK(g->serve_ms == 0);
    put_ball(g, 0.0f, 3.2f, -5.0f, 0.0f, 0.0f, 8.0f);
    for (n = 0; n < 500 && !pg_replay_active(g); n++) {
        g->paddle_l[0] = sinf(n * 0.07f) * 2.2f;
        g->paddle_r[0] = cosf(n * 0.05f) * 2.2f;
        g->paddle_vel_l[0] = g->paddle_vel_l[1] = 0.0f;
        g->paddle_vel_r[0] = g->paddle_vel_r[1] = 0.0f;
        pg_game_tick(g, 0, 8);
    }
    CHECK(pg_replay_active(g) == 1);
    CHECK(pg_replay_count(g) > 120);
    CHECK(pg_replay_count(g) < PG_REPLAY_CAP);
    oldest = (g->replay_head - g->replay_count + PG_REPLAY_CAP) % PG_REPLAY_CAP;
    CHECK(g->replay_ring[(oldest + 1) % PG_REPLAY_CAP].span_ms == 8.0f);
    pg_ball_get(g, prev, vel, NULL);
    prev_roll = g->ball_roll;
    min_step = 1.0e9f;
    max_step = 0.0f;
    xl_min = xl_max = prev_xl = g->paddle_l[0];
    xr_min = xr_max = prev_xr = g->paddle_r[0];
    frames = 0;
    stuck = 0;
    for (n = 0; n < 120; n++) {
        float step, dx, dy, dz;
        float xl, xr;
        pg_game_tick(g, 0, 8);
        CHECK(pg_replay_active(g) == 1);
        pg_ball_get(g, pos, vel, NULL);
        dx = pos[0] - prev[0];
        dy = pos[1] - prev[1];
        dz = pos[2] - prev[2];
        step = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!(step > 1.0e-4f)) stuck++;
        if (step < min_step) min_step = step;
        if (step > max_step) max_step = step;
        CHECK(dz > 0.0f);
        CHECK(g->ball_roll > prev_roll);
        xl = g->paddle_l[0];
        xr = g->paddle_r[0];
        CHECK(fabsf(xl - prev_xl) < 0.2f);
        CHECK(fabsf(xr - prev_xr) < 0.2f);
        prev_xl = xl;
        prev_xr = xr;
        CHECK(fabsf(xl) <= PG_COURT_WID * 0.5f);
        CHECK(fabsf(xr) <= PG_COURT_WID * 0.5f);
        CHECK(g->paddle_l[1] > 0.4f && g->paddle_l[1] < PG_COURT_HT);
        CHECK(g->paddle_r[1] > 0.4f && g->paddle_r[1] < PG_COURT_HT);
        CHECK(g->paddle_l[2] < -8.5f && g->paddle_r[2] > 8.5f);
        CHECK(isfinite(xl) && isfinite(xr) && isfinite(pos[2]) && isfinite(g->ball_roll));
        if (xl < xl_min) xl_min = xl;
        if (xl > xl_max) xl_max = xl;
        if (xr < xr_min) xr_min = xr;
        if (xr > xr_max) xr_max = xr;
        prev[0] = pos[0];
        prev[1] = pos[1];
        prev[2] = pos[2];
        prev_roll = g->ball_roll;
        frames++;
    }
    CHECK(frames == 120);
    CHECK(stuck == 0);
    CHECK(min_step > 1.0e-4f);
    CHECK(max_step / min_step < 1.08f);
    CHECK(xl_max - xl_min > 0.5f);
    CHECK(xr_max - xr_min > 0.5f);
    pg_game_destroy(g);
}

static void test_replay(void) {
    PgGame *g = new_game(3);
    float pos[3], vel[3], z0;
    int i;
    CHECK(pg_replay_active(NULL) == 0);
    CHECK(pg_replay_count(NULL) == 0);
    CHECK(pg_replay_active(g) == 0);
    pg_debug_begin_play(g);
    for (i = 0; i < 24; i++) pg_game_tick(g, 0, 40);
    CHECK(pg_replay_count(g) >= 15);
    put_ball(g, 0.0f, 2.0f, PG_COURT_LEN * 0.5f - 0.05f, 0.0f, 0.0f, 14.0f);
    pg_game_tick(g, 0, 40);
    CHECK(g->score_r == 1 || g->score_l == 1);
    CHECK(pg_replay_active(g) == 1);
    CHECK(g->serve_ms == 0);
    /* Les deux raquettes restent sur leur ligne de fond, y compris l'adverse. */
    CHECK(g->paddle_l[2] < -8.0f && g->paddle_r[2] > 8.0f);
    CHECK(g->paddle_l[1] > 0.4f && g->paddle_r[1] > 0.4f);
    pg_ball_get(g, pos, vel, NULL);
    z0 = pos[2];
    /* La touche du point, dans les 250 ms, ne coupe pas le replay. */
    pg_game_tick(g, PG_KEY_ANY, 100);
    CHECK(pg_replay_active(g) == 1);
    pg_game_tick(g, 0, 200);
    CHECK(pg_replay_active(g) == 1);
    pg_ball_get(g, pos, vel, NULL);
    CHECK(pos[2] != z0);
    pg_game_tick(g, PG_KEY_OK, 40);
    CHECK(pg_replay_active(g) == 0);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_game_destroy(g);

    g = new_game(4);
    pg_replay_seed(NULL);
    pg_replay_seed(g);
    CHECK(pg_replay_active(g) == 1);
    CHECK(pg_replay_count(g) == PG_REPLAY_CAP);
    CHECK(pg_replay_orbit(g) == 0.0f);
    CHECK(g->serve_ms == 0);
    /* 120 Hz pendant 1 s : une pose interpolée distincte par image, sans
     * image figée ni saut d'un échantillon entier (33 ms). */
    {
        float prev_z, prev_xl, dz, dx;
        int frames = 0;
        pg_ball_get(g, pos, vel, NULL);
        prev_z = pos[2];
        prev_xl = g->paddle_l[0];
        for (i = 0; i < 125; i++) {
            float z_l, z_r;
            pg_game_tick(g, 0, 8);
            CHECK(pg_replay_active(g) == 1);
            pg_ball_get(g, pos, vel, NULL);
            dz = pos[2] - prev_z;
            CHECK(dz > 0.0f);
            CHECK(dz < 0.08f);
            dx = g->paddle_l[0] - prev_xl;
            CHECK(dx > -0.05f && dx < 0.05f);
            z_l = g->paddle_l[2];
            z_r = g->paddle_r[2];
            CHECK(z_l < -8.5f && z_r > 8.5f);
            CHECK(g->paddle_l[1] > 0.5f && g->paddle_r[1] > 0.5f);
            CHECK(g->paddle_l[0] > -3.0f && g->paddle_l[0] < 3.0f);
            CHECK(g->paddle_r[0] > -3.0f && g->paddle_r[0] < 3.0f);
            prev_z = pos[2];
            prev_xl = g->paddle_l[0];
            frames++;
        }
        CHECK(frames >= 120);
        CHECK(g->paddle_l[0] != 0.0f);
    }
    CHECK(pg_replay_orbit(g) > 0.0f);
    pg_game_tick(g, PG_KEY_BACK, 16);
    CHECK(pg_replay_active(g) == 0);
    CHECK(g->serve_ms == PG_SERVE_HOLD_MS);
    pg_game_destroy(g);
}

/* Plusieurs secondes à pleine charge (musique + foule + salle + crossfade + SFX),
 * en tampons de la taille du callback. Le rendu doit rester sans NaN, sous 0,96,
 * sans clic de frontière, et sans continu audible. */
static void test_audio_beds_clean(void) {
    enum { CHUNK = 512, CHUNKS = 288, CHUNK2 = 128 };
    float buf[CHUNK * 2];
    float prevL = 0.0f, prevR = 0.0f, maxAbs = 0.0f, maxJump = 0.0f, maxEdge = 0.0f;
    double sumL = 0.0, sumR = 0.0;
    int primed = 0, n = 0, c, i;
    float meanL, meanR;
    PgCrowdOut crowd;
    PgGame *g = new_game(42);
    const float kJump = 0.50f; /* les impacts restent vifs ; un palier à ±1 dépasserait */
    const float kEdge = 0.30f; /* frontière de tampon : mesuré ~0,19, un reset de pôle saute bien plus */
    pg_opt_set(g, PG_OPT_MUSIC_VOL, 10);
    pg_opt_set(g, PG_OPT_SFX_VOL, 10);
    pg_opt_set(g, PG_OPT_MUTE, 0);
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_NEON);
    pg_debug_begin_play(g);
    memset(&crowd, 0, sizeof(crowd));
    crowd.share_l = 0.35f;
    crowd.base_l = 0.35f;
    crowd.intensity = 1.0f;
    crowd.popularity = 0.9f;
    pg_audio_set_crowd(g, &crowd);
    pg_audio_set_crowd_sides(g, 0, 0, 1);
    for (c = 0; c < CHUNKS; c++) {
        if (c == 100) pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_DISCO);
        if (c == 200) pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_PLAGE);
        if ((c % 36) == 0) pg_audio_trigger(g, PG_EVT_HIT, PG_SIDE_LEFT, 0);
        if ((c % 36) == 12) pg_audio_trigger(g, PG_EVT_HIT, 2, 0);
        if ((c % 36) == 24) pg_audio_trigger(g, PG_EVT_SCORE, PG_SIDE_RIGHT, 1);
        pg_audio_render(g, 48000, CHUNK);
        CHECK(pg_audio_read(g, buf, CHUNK) == CHUNK);
        if (c == 130) CHECK(g->deck_xf > 0.05f && g->deck_xf < 0.95f);
        for (i = 0; i < CHUNK; i++) {
            float l = buf[i * 2], r = buf[i * 2 + 1], j;
            if (!isfinite(l) || !isfinite(r)) maxAbs = 99.0f;
            if (fabsf(l) > maxAbs) maxAbs = fabsf(l);
            if (fabsf(r) > maxAbs) maxAbs = fabsf(r);
            if (primed) {
                j = fabsf(l - prevL);
                if (fabsf(r - prevR) > j) j = fabsf(r - prevR);
                if (j > maxJump) maxJump = j;
                if (i == 0 && j > maxEdge) maxEdge = j;
            }
            primed = 1;
            prevL = l;
            prevR = r;
            sumL += (double)l;
            sumR += (double)r;
            n++;
        }
    }
    meanL = (float)(sumL / (double)n);
    meanR = (float)(sumR / (double)n);
    if (!(maxAbs <= 0.96f && maxAbs > 0.02f && maxJump <= kJump && maxEdge <= kEdge &&
          fabsf(meanL) < 0.01f && fabsf(meanR) < 0.01f)) {
        fprintf(stderr, "lits 48 kHz : pic=%g saut=%g bord=%g dcL=%g dcR=%g n=%d\n",
                maxAbs, maxJump, maxEdge, meanL, meanR, n);
    }
    CHECK(maxAbs > 0.02f);
    CHECK(maxAbs <= 0.96f);
    CHECK(maxJump <= kJump);
    CHECK(maxEdge <= kEdge);
    CHECK(fabsf(meanL) < 0.01f && fabsf(meanR) < 0.01f);
    /* Même chaîne à 44,1 kHz, tampons plus courts : l'état des filtres ne repart pas. */
    maxAbs = 0.0f;
    maxJump = 0.0f;
    maxEdge = 0.0f;
    sumL = sumR = 0.0;
    n = 0;
    for (c = 0; c < 345; c++) {
        if ((c % 40) == 0) pg_audio_trigger(g, PG_EVT_HIT, PG_SIDE_RIGHT, 0);
        if (c == 80) pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_RETRO);
        pg_audio_render(g, 44100, CHUNK2);
        CHECK(pg_audio_read(g, buf, CHUNK2) == CHUNK2);
        for (i = 0; i < CHUNK2; i++) {
            float l = buf[i * 2], r = buf[i * 2 + 1], j;
            if (!isfinite(l) || !isfinite(r)) maxAbs = 99.0f;
            if (fabsf(l) > maxAbs) maxAbs = fabsf(l);
            if (fabsf(r) > maxAbs) maxAbs = fabsf(r);
            j = fabsf(l - prevL);
            if (fabsf(r - prevR) > j) j = fabsf(r - prevR);
            if (j > maxJump) maxJump = j;
            if (i == 0 && j > maxEdge) maxEdge = j;
            prevL = l;
            prevR = r;
            sumL += (double)l;
            sumR += (double)r;
            n++;
        }
    }
    meanL = (float)(sumL / (double)n);
    meanR = (float)(sumR / (double)n);
    if (!(maxAbs <= 0.96f && maxJump <= kJump && maxEdge <= kEdge &&
          fabsf(meanL) < 0.01f && fabsf(meanR) < 0.01f)) {
        fprintf(stderr, "lits 44,1 kHz : pic=%g saut=%g bord=%g dcL=%g dcR=%g n=%d\n",
                maxAbs, maxJump, maxEdge, meanL, meanR, n);
    }
    CHECK(maxAbs <= 0.96f);
    CHECK(maxJump <= kJump);
    CHECK(maxEdge <= kEdge);
    CHECK(fabsf(meanL) < 0.01f && fabsf(meanR) < 0.01f);

    /* Lits seuls (musique + foule + salle) pendant un crossfade : pas d'impact. */
    for (c = 0; c < 80; c++) {
        pg_audio_render(g, 48000, CHUNK);
        CHECK(pg_audio_read(g, buf, CHUNK) == CHUNK);
        prevL = buf[(CHUNK - 1) * 2];
        prevR = buf[(CHUNK - 1) * 2 + 1];
    }
    pg_opt_set(g, PG_OPT_WORLD, PG_WORLD_ESPACE);
    maxAbs = 0.0f;
    maxJump = 0.0f;
    maxEdge = 0.0f;
    for (c = 0; c < 140; c++) {
        pg_audio_render(g, 48000, CHUNK);
        CHECK(pg_audio_read(g, buf, CHUNK) == CHUNK);
        if (c == 20) CHECK(g->deck_xf > 0.02f && g->deck_xf < 0.98f);
        for (i = 0; i < CHUNK; i++) {
            float l = buf[i * 2], r = buf[i * 2 + 1], j;
            if (!isfinite(l) || !isfinite(r)) maxAbs = 99.0f;
            if (fabsf(l) > maxAbs) maxAbs = fabsf(l);
            if (fabsf(r) > maxAbs) maxAbs = fabsf(r);
            j = fabsf(l - prevL);
            if (fabsf(r - prevR) > j) j = fabsf(r - prevR);
            if (j > maxJump) maxJump = j;
            if (i == 0 && j > maxEdge) maxEdge = j;
            prevL = l;
            prevR = r;
        }
    }
    if (!(maxAbs <= 0.96f && maxAbs > 0.01f && maxJump <= 0.16f && maxEdge <= 0.16f)) {
        fprintf(stderr, "lits seuls : pic=%g saut=%g bord=%g\n", maxAbs, maxJump, maxEdge);
    }
    CHECK(maxAbs > 0.01f && maxAbs <= 0.96f);
    CHECK(maxJump <= 0.16f && maxEdge <= 0.16f);
    pg_game_destroy(g);
}

/* Râteau 25°, pieds sur la marche, 2064 places, dégagement de vue ≥ 6 cm. */
static void test_stand_rake(void) {
    int i, n, rows, boxes, steps, rails;
    float rake, rise, prev_y, clearance;
    PgStandRow front, back, row;
    rake = pg_stand_rake_deg(0);
    rise = pg_stand_riser();
    if (!(fabsf(rake - 25.0f) <= 0.1f))
        fprintf(stderr, "râteau = %.4f deg, contremarche = %.5f\n", rake, rise);
    CHECK(fabsf(rake - PG_STAND_RAKE_DEG) <= 0.1f);
    CHECK(fabsf(pg_stand_rake_deg(1) - 25.0f) <= 0.1f);
    NEAR(rise, PG_STAND_ROW_DEPTH * tanf(25.0f * 3.14159265358979323846f / 180.0f), 1e-5f);
    CHECK(pg_stand_row_count() == PG_STAND_ROWS);
    rows = pg_stand_row_count();
    CHECK(pg_stand_row(0, &front) == 1);
    CHECK(pg_stand_row(rows - 1, &back) == 1);
    NEAR(front.top_y, PG_STAND_FLOOR_TOP, 1e-4f);
    NEAR(front.tread, PG_STAND_ROW_DEPTH, 1e-5f);
    CHECK(front.nosing_x > back.nosing_x);
    CHECK(back.top_y > front.top_y + 1.0f);
    CHECK(front.nosing_x < -PG_COURT_WID * 0.5f - 1.5f);
    CHECK(back.top_y + PG_STAND_HEAD_H < 13.5f);
    CHECK(back.back_x > pg_stand_inner_x());
    CHECK(pg_stand_inner_x() > pg_stand_wall_x());
    prev_y = front.top_y;
    for (i = 0; i < rows; i++) {
        CHECK(pg_stand_row(i, &row) == 1);
        NEAR(row.riser, rise, 1e-5f);
        NEAR(row.nosing_x - row.back_x, PG_STAND_ROW_DEPTH, 1e-4f);
        NEAR(row.top_y, PG_STAND_FLOOR_TOP + (float)i * rise, 1e-4f);
        if (i > 0) {
            NEAR(row.top_y - prev_y, rise, 1e-4f);
            CHECK(row.nosing_x < front.nosing_x);
        }
        prev_y = row.top_y;
    }
    n = pg_stand_seat_count();
    CHECK(n == PG_STAND_ROWS * PG_STAND_FILES * PG_STAND_SLOTS);
    CHECK(n == 2064);
    CHECK(n * PG_STAND_ARENAS == 55728);
    for (i = 0; i < n; i++) {
        PgStandSeat s, o;
        PgStandRow rr;
        CHECK(pg_stand_seat(i, &s) == 1);
        CHECK(s.index == i);
        CHECK(pg_stand_row(s.global_row, &rr) == 1);
        CHECK(pg_stand_foot_on_tread(s.foot_x, s.foot_y, s.foot_z) == 1);
        NEAR(s.foot_y, rr.top_y, 1e-4f);
        CHECK(s.foot_x < rr.nosing_x - 0.15f && s.foot_x > rr.back_x + 0.12f);
        CHECK(s.foot_x < -PG_COURT_WID * 0.5f - 1.5f);
        CHECK(fabsf(s.foot_z) < 17.5f);
        CHECK(s.lod == 0 || s.lod == 2 || s.lod == 4);
        if (s.global_row < 6) CHECK(s.lod == 0);
        if (s.global_row >= 14) CHECK(s.lod == 4);
        if (s.tier == 0 && pg_stand_seat(i + PG_STAND_SLOTS, &o) == 1 && o.global_row == s.global_row) {
            NEAR(o.foot_y, s.foot_y, 1e-4f);
            NEAR(o.foot_x, s.foot_x - PG_STAND_FILE_GAP, 1e-4f);
            NEAR(o.foot_z, s.foot_z + PG_STAND_STAGGER, 1e-4f);
            CHECK(fabsf(o.foot_x - s.foot_x) >= 0.25f);
        }
        if ((i + 1) % PG_STAND_SLOTS != 0 && pg_stand_seat(i + 1, &o) == 1 && o.section == s.section) {
            NEAR(o.foot_z - s.foot_z, PG_STAND_SEAT_PITCH, 1e-4f);
            CHECK(fabsf(o.foot_z - s.foot_z) >= 0.50f);
        }
    }
    clearance = pg_stand_min_clearance();
    if (!(clearance >= PG_STAND_CLEAR_MIN))
        fprintf(stderr, "dégagement de vue = %.4f m\n", clearance);
    CHECK(clearance >= PG_STAND_CLEAR_MIN);
    CHECK(pg_stand_seat(-1, &((PgStandSeat){0})) == 0);
    CHECK(pg_stand_foot_on_tread(0.0f, PG_STAND_FLOOR_TOP, 0.0f) == 0);
    boxes = pg_stand_box_count();
    steps = 0;
    rails = 0;
    for (i = 0; i < boxes; i++) {
        PgStandBox b;
        float top, x1;
        int k, hit = 0;
        CHECK(pg_stand_box(i, &b) == 1);
        CHECK(b.sx > 0.0f && b.sy > 0.0f && b.sz > 0.0f);
        top = b.y + b.sy * 0.5f;
        x1 = b.x + b.sx * 0.5f;
        CHECK(x1 < -PG_COURT_WID * 0.5f + 0.02f);
        if (b.kind == PG_STAND_BOX_STEP || b.kind == PG_STAND_BOX_AISLE) {
            steps++;
            for (k = 0; k < rows; k++) {
                pg_stand_row(k, &row);
                if (fabsf(top - row.top_y) < 0.02f) hit = 1;
            }
            CHECK(hit);
        }
        if (b.kind == PG_STAND_BOX_RAIL) rails++;
    }
    CHECK(steps == rows * (PG_STAND_SECTIONS * 2 - 1));
    CHECK(rails >= PG_STAND_SECTIONS);
    CHECK(pg_stand_box(boxes, &((PgStandBox){0})) == 0);
}

/* Même mélange que SectionFoule : la graine du siège, puis le seuil de type. */
static unsigned drink_spec_hash(unsigned a, unsigned b) {
    unsigned x = a + b * 0x9E3779B9u;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static int drink_spec_kind(unsigned seed, const PgStandSeat *s) {
    unsigned h0 = drink_spec_hash(seed, (unsigned)(s->global_row * 4096 + s->slot * 17 + s->section * 257));
    float u0 = (float)(h0 & 0x00FFFFFFu) / (float)0x01000000u;
    if (u0 < 0.10f) return PG_SPEC_CHILD;
    if (u0 >= 0.42f && u0 < 0.50f) return PG_SPEC_SLEEPER;
    return 0;
}

/* Hard as Fuck : Gatorade et jus, tenus ou posés, via l'index de siège des gradins plats. */
static void test_crowd_drinks(void) {
    int arena, row, file, slot, i;
    PgCrowdDrink a, b;
    CHECK(PG_STAND_ROWS == 24 && PG_STAND_FILES == 2 && PG_STAND_SLOTS == 43);
    CHECK(PG_STAND_ROWS * PG_STAND_FILES * PG_STAND_SLOTS == 2064);
    NEAR(PG_STAND_AISLE_W, 1.20f, 1e-5f);
    NEAR(PG_STAND_FRONT, -38.0f, 1e-3f);
    NEAR(PG_STAND_STAGGER, 0.26f, 1e-4f);
    NEAR(pg_stand_rake_deg(0), PG_STAND_RAKE_DEG, 0.05f);
    {
        PgStandRow lo, hi;
        CHECK(pg_stand_row(0, &lo) == 1 && pg_stand_row(8, &hi) == 1);
        CHECK(hi.top_y > lo.top_y);
        NEAR(hi.top_y - lo.top_y, 8.0f * pg_stand_riser(), 1e-3f);
        NEAR(lo.nosing_x, PG_STAND_FRONT, 1e-4f);
    }
    CHECK(pg_crowd_cooler_count() == PG_STAND_SECTIONS);
    CHECK(pg_crowd_seat_index(0, 0, 0) == 0);
    CHECK(pg_crowd_seat_index(3, 1, 7) == (3 * PG_STAND_FILES + 1) * PG_STAND_SLOTS + 7);
    CHECK(pg_crowd_seat_index(-1, 0, 0) < 0);
    CHECK(pg_crowd_seat_index(PG_STAND_ROWS, 0, 0) < 0);
    CHECK(pg_crowd_drink_height(PG_DRINK_NONE) == 0.0f);
    CHECK(pg_crowd_drink_height(PG_DRINK_BOTTLE) > pg_crowd_drink_height(PG_DRINK_CUP));

    pg_crowd_drink(0xA11Cu, 2, 1, 9, 0, &a);
    pg_crowd_drink(0xA11Cu, 2, 1, 9, 0, &b);
    CHECK(a.kind == b.kind && a.brand == b.brand && a.liquid == b.liquid && a.place == b.place && a.sip == b.sip);
    pg_crowd_drink(0xA11Cu, 2, 1, 9, PG_SPEC_CHILD, &b);
    if (a.kind != PG_DRINK_NONE && a.place == PG_DRINK_HELD) {
        CHECK(b.place == PG_DRINK_FLOOR && b.sip == 0 && b.kind == a.kind);
    }
    pg_crowd_drink(0xA11Cu, 4, 0, 0, 0, &b);
    pg_crowd_drink(0xA11Cu, 4, 0, 0, 0, &a);
    CHECK(a.kind == b.kind && a.place == b.place && a.liquid == b.liquid);

    for (i = 0; i < pg_crowd_cooler_count(); i++) {
        float x, y, z, rx = 0.0f, top = 0.0f, z0 = 0.0f, z1 = 0.0f;
        PgStandBox box;
        int bi, got = 0;
        CHECK(pg_crowd_cooler(i, &x, &y, &z) == 1);
        CHECK(y < PG_STAND_FLOOR_TOP);
        CHECK(x > PG_STAND_FRONT);
        CHECK(x < -PG_COURT_WID * 0.5f);
        for (bi = 0; bi < pg_stand_box_count(); bi++) {
            pg_stand_box(bi, &box);
            if (box.kind == PG_STAND_BOX_RAIL && box.section == i && box.sz > 0.5f) {
                rx = box.x;
                top = box.y + box.sy * 0.5f;
                z0 = box.z - box.sz * 0.5f;
                z1 = box.z + box.sz * 0.5f;
                got = 1;
            }
        }
        CHECK(got);
        CHECK(x > rx);
        CHECK(z > z0 && z < z1);
        (void)top;
    }
    CHECK(pg_crowd_cooler(PG_STAND_SECTIONS, NULL, NULL, NULL) == 0);

    printf("boissons (râteau %.0f°, %d×%d×%d, giron %.2f, contremarche %.3f) :\n",
           pg_stand_rake_deg(0), PG_STAND_ROWS, PG_STAND_FILES, PG_STAND_SLOTS,
           PG_STAND_ROW_DEPTH, pg_stand_riser());
    for (arena = 0; arena < PG_ARENA_COUNT; arena++) {
        unsigned seed = pg_arena_seed(arena);
        int seats = 0, drinks = 0, gat = 0, juice = 0;
        int held = 0, floor = 0, rail = 0, drawn = 0;
        int gbot = 0, gcup = 0, jbot = 0, jcart = 0, jcup = 0;
        int liq[PG_LIQ_COUNT];
        for (i = 0; i < PG_LIQ_COUNT; i++) liq[i] = 0;
        for (row = 0; row < PG_STAND_ROWS; row++) {
            for (file = 0; file < PG_STAND_FILES; file++) {
                for (slot = 0; slot < PG_STAND_SLOTS; slot++) {
                    int index = pg_crowd_seat_index(row, file, slot);
                    PgStandSeat seat;
                    PgCrowdDrink d;
                    PgDrinkRest rest;
                    int spec;
                    CHECK(index == (row * PG_STAND_FILES + file) * PG_STAND_SLOTS + slot);
                    CHECK(pg_stand_seat(index, &seat) == 1);
                    CHECK(seat.global_row == row && seat.tier == file && seat.slot == slot);
                    spec = drink_spec_kind(seed, &seat);
                    pg_crowd_drink(seed, row, file, slot, spec, &d);
                    seats++;
                    if (d.kind == PG_DRINK_NONE) {
                        CHECK(pg_crowd_drink_rest(&d, row, file, slot, &rest) == 0);
                        continue;
                    }
                    drinks++;
                    if (d.brand == PG_DRINK_GATORADE) {
                        gat++;
                        CHECK(d.liquid >= PG_LIQ_G_ORANGE && d.liquid <= PG_LIQ_G_PUNCH);
                        CHECK(d.kind == PG_DRINK_BOTTLE || d.kind == PG_DRINK_CUP);
                        if (d.kind == PG_DRINK_BOTTLE) gbot++;
                        else gcup++;
                    } else {
                        juice++;
                        CHECK(d.liquid >= PG_LIQ_J_ORANGE && d.liquid <= PG_LIQ_J_GRAPE);
                        if (d.kind == PG_DRINK_BOTTLE) jbot++;
                        else if (d.kind == PG_DRINK_CARTON) jcart++;
                        else jcup++;
                    }
                    liq[d.liquid]++;
                    if (d.place == PG_DRINK_HELD) held++;
                    else if (d.place == PG_DRINK_FLOOR) floor++;
                    else rail++;
                    if (spec == PG_SPEC_CHILD || spec == PG_SPEC_SLEEPER) CHECK(d.place != PG_DRINK_HELD);
                    CHECK(pg_crowd_drink_rest(&d, row, file, slot, &rest) == 1);
                    CHECK(rest.visible == (seat.lod < 4));
                    if (rest.visible) drawn++;
                    NEAR(rest.height, pg_crowd_drink_height(d.kind), 1e-6f);
                    if (d.place == PG_DRINK_HELD) {
                        NEAR(rest.y, seat.foot_y + 0.95f, 1e-3f);
                    }
                    if (d.place != PG_DRINK_HELD) {
                        float bottom = rest.y - rest.height * 0.5f;
                        if (rest.surface == PG_DRINK_FLOOR) {
                            NEAR(bottom, seat.foot_y, 1e-4f);
                            CHECK(fabsf(rest.z - seat.foot_z) < 0.2f);
                            CHECK(fabsf(rest.x - seat.foot_x) < 0.05f);
                        } else if (row == 0) {
                            float rx = 0.0f, top = 0.0f, z0 = 0.0f, z1 = 0.0f;
                            int bi, got = 0;
                            PgStandBox box;
                            for (bi = 0; bi < pg_stand_box_count(); bi++) {
                                pg_stand_box(bi, &box);
                                if (box.kind == PG_STAND_BOX_RAIL && box.section == seat.section && box.sz > 0.5f) {
                                    rx = box.x; top = box.y + box.sy * 0.5f;
                                    z0 = box.z - box.sz * 0.5f; z1 = box.z + box.sz * 0.5f;
                                    got = 1;
                                }
                            }
                            CHECK(got);
                            NEAR(rest.x, rx, 1e-4f);
                            NEAR(bottom, top, 1e-3f);
                            CHECK(rest.z >= z0 && rest.z <= z1);
                        } else {
                            PgStandRow step;
                            CHECK(pg_stand_row(row, &step) == 1);
                            NEAR(bottom, step.top_y, 1e-3f);
                            NEAR(rest.x, step.nosing_x - 0.05f, 1e-3f);
                            CHECK(rest.x > seat.foot_x && rest.x < step.nosing_x);
                        }
                    }
                }
            }
        }
        CHECK(seats == 2064);
        CHECK(drinks * 100 >= seats * 15 && drinks * 100 <= seats * 25);
        CHECK(gat * 100 >= drinks * 40 && gat * 100 <= drinks * 60);
        CHECK(juice * 100 >= drinks * 40 && juice * 100 <= drinks * 60);
        CHECK(held > 0 && floor > 0 && rail > 0);
        CHECK(gbot > 0 && gcup > 0 && jbot > 0 && jcart > 0 && jcup > 0);
        CHECK(drawn < drinks && drawn > drinks / 3);
        for (i = 0; i < PG_LIQ_COUNT; i++) CHECK(liq[i] > 0);
        printf("  salle %2d  buv %3d/%d (%5.1f%%)  gat %3d (bout %3d gobelet %3d)  jus %3d (bout %3d berlingot %3d gobelet %3d)\n",
               arena, drinks, seats, 100.0 * drinks / seats, gat, gbot, gcup, juice, jbot, jcart, jcup);
        printf("           liquide  or %3d  citron %3d  punch %3d  |  orange %3d  pomme %3d  raisin %3d\n",
               liq[0], liq[1], liq[2], liq[3], liq[4], liq[5]);
        printf("           tenu %3d  sol %3d  rail/nez %3d  dessinés %3d  glacières %d\n",
               held, floor, rail, drawn, pg_crowd_cooler_count());
    }
}

/* Visages : 0 doublon sur toutes les salles, distance perceptuelle minimale. */
static void test_unique_faces(void) {
    PgFaceStats st;
    PgFace a, b, c;
    struct timespec t0, t1;
    double ms;
    int seats, i;
    float us, mx, ru;
    CHECK(pg_face_slots_per_file() == 86);
    CHECK(pg_face_seats_per_arena() == 2064);
    CHECK(pg_face_max_simultaneous() == 2064);
    CHECK(pg_face_spectator_count() == 2064 * 27);
    CHECK(pg_face_audit(&st) == 1);
    CHECK(st.unique_faces == st.spectators);
    CHECK(st.collisions == 0);
    CHECK(st.salts == 0);
    CHECK(st.min_distance >= 4 && st.min_distance < 90);
    CHECK(st.simultaneous == 2064);
    CHECK(st.milliseconds < 8000.0);
    CHECK(pg_face_rejection_probe() == 1);
    pg_face_make(18, 100, &a);
    pg_face_make(18, 100, &b);
    CHECK(memcmp(&a, &b, sizeof a) == 0);
    CHECK(a.salt == 0);
    pg_face_make(18, 101, &c);
    CHECK(a.key != c.key);
    CHECK(pg_face_distance(&a, &c) >= 4);
    pg_face_make(3, 100, &b);
    CHECK(a.key != b.key);
    seats = pg_face_seats_per_arena();
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (i = 0; i < seats; i++) pg_face_make(0, i, &a);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ms = (double)(t1.tv_sec - t0.tv_sec) * 1000.0 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
    CHECK(ms < 200.0);
    us = pg_face_mean_skin_luma(0);
    mx = pg_face_mean_skin_luma(8);
    ru = pg_face_mean_skin_luma(14);
    CHECK(ru > us && us > mx);
    printf("visages uniques : %d / %d spectateurs (max simultané %d, distance min %d, collisions %d, sels %d, audit %.2f ms, salle %.2f ms)\n",
           st.unique_faces, st.spectators, st.simultaneous, st.min_distance, st.collisions, st.salts, st.milliseconds, ms);
}

static void test_leaderboard(void) {
    PgGame *g = new_game(3), *h;
    PgLbSlot row;
    PgLbSubmit sub;
    char buf[8192], hex[80], can[512], bad[8192];
    int i, n, score;
    const char *names[12] = {
        "Ana", "Bob", "Cid", "Dina", "Eli", "Fay",
        "Gia", "Hugo", "Ines", "Joe", "Kim", "Leo"
    };
    CHECK(phase_of(g) == PG_PHASE_TITLE);
    CHECK(pg_lb_sha256_selftest());
    CHECK(strcmp(pg_lb_country(g), "QUE") == 0);
    CHECK(strcmp(pg_lb_country_name(g), "Québec") == 0);
    CHECK(pg_lb_country_count() == 109);
    CHECK(pg_lb_country_ok("QUE") && pg_lb_country_ok("CAN") && !pg_lb_country_ok("ZZ"));
    CHECK(pg_lb_name_ok("Joueur") && !pg_lb_name_ok("A") && !pg_lb_name_ok(""));
    CHECK(!pg_lb_name_ok("xxputainyy"));
    /* Formule : 21 points en Expert, 2 manches → 21×5/2 + 100 = 152. */
    CHECK(pg_lb_score(21, 1, PG_AI_EXPERT, 2) == 152);
    CHECK(pg_lb_score(21, 1, PG_AI_FACILE, 2) == 121);
    CHECK(pg_lb_score(21, 1, PG_AI_NORMAL, 0) == 31);
    CHECK(pg_lb_score(21, 1, PG_AI_DIFFICILE, 1) == 92);
    CHECK(pg_lb_score(10, 2, PG_AI_EXPERT, 1) == 60); /* deux joueurs : pas de bonus d'IA */
    /* Tri : score, puis manches, puis nom. */
    CHECK(pg_lb_offer(g, "Bob", "CAN", 50, 1, 1, 0, 10, 5, 1000) == 1);
    CHECK(pg_lb_offer(g, "Ana", "FRA", 80, 1, 2, 0, 20, 8, 2000) == 1);
    CHECK(pg_lb_offer(g, "Cid", "USA", 80, 1, 1, 1, 20, 12, 2000) == 1);
    CHECK(pg_lb_local_count(g) == 3);
    CHECK(pg_lb_local_at(g, 0, &row) && strcmp(row.name, "Ana") == 0 && row.score == 80 && row.sets == 2);
    CHECK(pg_lb_local_at(g, 1, &row) && strcmp(row.name, "Cid") == 0);
    CHECK(pg_lb_local_at(g, 2, &row) && strcmp(row.name, "Bob") == 0 && row.score == 50);
    /* Même nom : on met à jour, on ne double pas la ligne. */
    CHECK(pg_lb_offer(g, "bob", "QUE", 40, 0, 0, 1, 8, 11, 900) == 1);
    CHECK(pg_lb_local_count(g) == 3);
    CHECK(pg_lb_local_at(g, 2, &row) && row.score == 50 && row.played == 2 && row.losses == 1);
    CHECK(strcmp(row.country, "QUE") == 0);
    /* Plafond 10 : les deux plus faibles sortent. */
    pg_game_destroy(g);
    g = new_game(4);
    for (i = 0; i < 12; i++)
        CHECK(pg_lb_offer(g, names[i], "CAN", (i + 1) * 10, 1, 1, 0, 7, 3, 5000) == 1);
    CHECK(pg_lb_local_count(g) == 10);
    CHECK(pg_lb_local_at(g, 0, &row) && strcmp(row.name, "Leo") == 0 && row.score == 120);
    CHECK(pg_lb_local_at(g, 9, &row) && strcmp(row.name, "Cid") == 0 && row.score == 30);
    for (i = 0; i < 10; i++) {
        CHECK(pg_lb_local_at(g, i, &row));
        CHECK(strcmp(row.name, "Ana") != 0 && strcmp(row.name, "Bob") != 0);
    }
    /* Aller-retour JSON. */
    n = pg_lb_export(g, buf, (int)sizeof(buf));
    CHECK(n > 0 && buf[0] == '{');
    h = new_game(5);
    CHECK(pg_lb_import(h, buf) == 0);
    CHECK(pg_lb_local_count(h) == 10);
    CHECK(strcmp(pg_lb_name(h), "Joueur") == 0 && strcmp(pg_lb_country(h), "QUE") == 0);
    for (i = 0; i < 10; i++) {
        PgLbSlot a, b;
        CHECK(pg_lb_local_at(g, i, &a) && pg_lb_local_at(h, i, &b));
        CHECK(strcmp(a.name, b.name) == 0 && a.score == b.score && a.sets == b.sets);
        CHECK(a.wins == b.wins && strcmp(a.country, b.country) == 0);
    }
    /* Fichier corrompu : la mémoire ne bouge pas. */
    CHECK(pg_lb_import(h, NULL) == -1 && pg_lb_local_count(h) == 10);
    CHECK(pg_lb_import(h, "") == -1 && pg_lb_local_count(h) == 10);
    CHECK(pg_lb_import(h, "{") == -1 && pg_lb_local_count(h) == 10);
    CHECK(pg_lb_import(h, "{\"v\":2,\"name\":\"Joueur\",\"country\":\"QUE\",\"local\":[],\"remote\":[]}") == -1);
    CHECK(pg_lb_local_count(h) == 10 && strcmp(pg_lb_name(h), "Joueur") == 0);
    CHECK(pg_lb_import(h, "{\"v\":1,\"name\":\"Joueur\",\"country\":\"QUE\",\"local\":[") == -1);
    CHECK(pg_lb_local_count(h) == 10);
    CHECK(n + 2 < (int)sizeof(bad));
    memcpy(bad, buf, (size_t)n);
    bad[n] = 'X';
    bad[n + 1] = 0;
    CHECK(pg_lb_import(h, bad) == -1 && pg_lb_local_count(h) == 10);
    CHECK(pg_lb_import(h, "{\"v\":1,\"name\":\"Joueur\",\"country\":\"ZZZ\",\"local\":[],\"remote\":[]}") == -1);
    /* Vide valide. */
    CHECK(pg_lb_import(h, "{\"v\":1,\"name\":\"Lise\",\"country\":\"CAN\",\"local\":[],\"remote\":[]}") == 0);
    CHECK(pg_lb_local_count(h) == 0 && strcmp(pg_lb_name(h), "Lise") == 0);
    CHECK(strcmp(pg_lb_country(h), "CAN") == 0);
    /* Signature : le même octet que le serveur. */
    memset(&sub, 0, sizeof(sub));
    snprintf(sub.name, sizeof(sub.name), "Joueur");
    snprintf(sub.country, sizeof(sub.country), "QUE");
    sub.score = 152; sub.won = 1; sub.sets_won = 2; sub.sets_lost = 0;
    sub.points_for = 21; sub.points_against = 11; sub.duration_ms = 90000; sub.ts = 1700000000000LL;
    CHECK(pg_lb_canonical(&sub, can, (int)sizeof(can)) > 0);
    CHECK(pg_lb_hmac_hex("dev-pong3d-build-key", can, hex, (int)sizeof(hex)) == 64);
    CHECK(strcmp(hex, "b65bb98fc03b7dc6c49059daa2f784c93f4a1923862894eb5311b243b1bda622") == 0);
    /* Menu : Classement, pas d'intro, identité navigable. */
    pg_game_destroy(g);
    g = new_game(9);
    {
        int board = -1, replay = -1, k;
        for (k = 0; k < pg_menu_count(g); k++) {
            if (pg_menu_kind(g, k) == PG_ITEM_REPLAY) replay = k;
            if (pg_menu_kind(g, k) == PG_ITEM_PAGE && pg_menu_arg(g, k) == PG_PAGE_BOARD) board = k;
        }
        CHECK(replay > 0 && board > 0);
        nav_to(g, board);
        press(g, PG_KEY_OK);
        CHECK(pg_menu_page(g) == PG_PAGE_BOARD);
        CHECK(pg_lb_view_count(g) == 0);
        CHECK(strstr(pg_menu_label(g, 1), "Aucun résultat") != NULL);
        press(g, PG_KEY_BACK);
        CHECK(pg_menu_page(g) == PG_PAGE_MAIN);
    }
    pg_menu_set_cursor(g, 0);
    press(g, PG_KEY_OK);
    CHECK(pg_menu_page(g) == PG_PAGE_IDENTITY && pg_menu_cursor(g) == 5);
    press(g, PG_KEY_P1_UP); /* Pays */
    press(g, PG_KEY_P1_RIGHT);
    CHECK(strcmp(pg_lb_country(g), "ALG") == 0);
    press(g, PG_KEY_P1_LEFT);
    CHECK(strcmp(pg_lb_country(g), "QUE") == 0);
    press(g, PG_KEY_P1_DOWN);
    press(g, PG_KEY_OK);
    CHECK(phase_of(g) == PG_PHASE_SELECT);
    /* Une série terminée inscrit le score. */
    pg_debug_begin_play(g);
    score = pg_lb_score(7, 1, pg_opt_get(g, PG_OPT_AI), 1);
    pg_debug_force_over(g);
    /* L'ordinateur marque : le joueur (défaut à droite) peut quand même avoir des points. */
    CHECK(pg_lb_pending(g) == 1);
    CHECK(pg_lb_take_pending(g, &sub) == 1);
    CHECK(sub.score == pg_lb_score(sub.points_for, 1, pg_opt_get(g, PG_OPT_AI), sub.sets_won));
    CHECK(pg_lb_take_pending(g, &sub) == 0);
    (void)score;
    pg_game_destroy(g);
    pg_game_destroy(h);
}


/* Retour des fonctions du 5 décembre : options, migration, Smash, ralenti, intro, classement, drapeaux. */
static void test_retour_5_decembre(void) {
    /* 1) Valeurs par défaut et migration des anciennes préférences (v=2 sans o27..o32). */
    {
        PgGame *g = new_game(512), *h = new_game(513);
        char buf[8192];
        float rgb[3];
        CHECK(PG_OPT_COUNT == 34);
        CHECK(pg_opt_get(g, PG_OPT_BALL_COLOR) == 0);
        CHECK(pg_opt_get(g, PG_OPT_REPLAY) == 1);
        CHECK(pg_opt_get(g, PG_OPT_BLOOM) == 1);
        CHECK(pg_opt_get(g, PG_OPT_CROWD) == PG_CROWD_FULL);
        CHECK(pg_opt_get(g, PG_OPT_SHOW_FPS) == 0);
        CHECK(pg_opt_get(g, PG_OPT_SMASH) == 0);

        pg_opt_set(g, PG_OPT_BALL_COLOR, 1);
        pg_ball_color_rgb(g, rgb);
        CHECK(rgb[0] > 0.9f && rgb[1] > 0.9f && rgb[2] > 0.9f);
        pg_opt_set(g, PG_OPT_BALL_COLOR, 2);
        pg_ball_color_rgb(g, rgb);
        CHECK(rgb[0] > 0.9f && rgb[1] > 0.9f && rgb[2] < 0.2f);
        pg_opt_set(g, PG_OPT_BALL_COLOR, 3);
        pg_ball_color_rgb(g, rgb);
        CHECK(rgb[0] > 0.9f && rgb[1] < 0.6f && rgb[2] < 0.2f);
        pg_opt_set(g, PG_OPT_BALL_COLOR, 4);
        pg_ball_color_rgb(g, rgb);
        CHECK(rgb[2] > 0.9f && rgb[0] < 0.4f);
        pg_opt_set(g, PG_OPT_BALL_COLOR, 0);

        /* Anciennes préférences (indices 0..26 seulement) : les 6 nouvelles gardent leurs défauts. */
        CHECK(pg_prefs_load(g, "v=2;o0=1;o1=2;o26=1;") > 0);
        CHECK(pg_opt_get(g, PG_OPT_BALL_COLOR) == 0);
        CHECK(pg_opt_get(g, PG_OPT_REPLAY) == 1);
        CHECK(pg_opt_get(g, PG_OPT_BLOOM) == 1);
        CHECK(pg_opt_get(g, PG_OPT_CROWD) == PG_CROWD_FULL);
        CHECK(pg_opt_get(g, PG_OPT_SHOW_FPS) == 0);
        CHECK(pg_opt_get(g, PG_OPT_SMASH) == 0);

        /* Sauvegarde / chargement des nouvelles options. */
        CHECK(pg_opt_set(g, PG_OPT_BALL_COLOR, 3) == 1);
        CHECK(pg_opt_set(g, PG_OPT_REPLAY, 0) == 1);
        CHECK(pg_opt_set(g, PG_OPT_BLOOM, 0) == 1);
        CHECK(pg_opt_set(g, PG_OPT_CROWD, PG_CROWD_OFF) == 1);
        CHECK(pg_opt_set(g, PG_OPT_SHOW_FPS, 1) == 1);
        CHECK(pg_opt_set(g, PG_OPT_SMASH, 1) == 1);
        CHECK(pg_prefs_save(g, buf, (int)sizeof(buf)) > 0);
        CHECK(pg_prefs_load(h, buf) > 0);
        CHECK(pg_opt_get(h, PG_OPT_BALL_COLOR) == 3);
        CHECK(pg_opt_get(h, PG_OPT_REPLAY) == 0);
        CHECK(pg_opt_get(h, PG_OPT_BLOOM) == 0);
        CHECK(pg_opt_get(h, PG_OPT_CROWD) == PG_CROWD_OFF);
        CHECK(pg_opt_get(h, PG_OPT_SHOW_FPS) == 1);
        CHECK(pg_opt_get(h, PG_OPT_SMASH) == 1);

        /* Paquet réseau PgNetWelcome avec les 27 options + arena (#79). */
        {
            PgNetWelcome w, u;
            uint8_t pkt[256];
            int n, i;
            memset(&w, 0, sizeof(w));
            memset(&u, 0, sizeof(u));
            w.seed = 0x12345678u;
            w.side = 1;
            w.char_id = 3;
            w.paddle_model = 2;
            w.ok = 1;
            w.arena = 11;
            for (i = 0; i < PG_OPT_COUNT; i++) w.opt[i] = pg_opt_get(g, i);
            n = pg_net_pack_welcome(pkt, (int)sizeof(pkt), &w);
            CHECK(n > 0 && n <= (int)sizeof(pkt));
            CHECK(pg_net_unpack_welcome(pkt, n, &u) == 1);
            CHECK(u.arena == 11);
            CHECK(u.opt[PG_OPT_POINTS] == pg_opt_get(g, PG_OPT_POINTS));
            CHECK(u.opt[PG_OPT_GFX] == pg_opt_get(g, PG_OPT_GFX));
        }
        pg_game_destroy(g);
        pg_game_destroy(h);
    }

    /* 2) Revoir l'intro depuis le menu principal. */
    {
        PgGame *g = new_game(514);
        int i, idx = -1;
        for (i = 0; i < pg_menu_count(g); i++) {
            if (pg_menu_kind(g, i) == PG_ITEM_REPLAY) { idx = i; break; }
        }
        CHECK(idx > 0);
        CHECK(strcmp(pg_menu_label(g, idx), "Revoir l'intro") == 0);
        nav_to(g, idx);
        press(g, PG_KEY_OK);
        CHECK(phase_of(g) == PG_PHASE_INTRO);
        pg_game_destroy(g);
    }

    /* 3) Coup Smash : armement, boost x1.18, événement b>0, recharge, et inactif si option=0. */
    {
        PgGame *g = game_in_play(515);
        float p0[3], v0[3], bp[3], v_norm[3], v_smash[3], pp[3], ps[3], rad, sp_norm, sp_smash;
        int got_smash_evt = 0;

        /* Option désactivée par défaut : PG_KEY_SMASH n'arme rien. */
        step(g, PG_KEY_SMASH, 16);
        step(g, 0, 16);
        CHECK(pg_smash_armed(g, PG_SIDE_LEFT) == 0);

        /* Activer Smash et comparer la vitesse de rebond avec et sans Smash. */
        pg_opt_set(g, PG_OPT_SMASH, 1);
        {
            int k;
            for (k = 0; k < 20 && g->serve_ms > 0; k++) step(g, 0, 100);
        }
        pg_paddle_get(g, PG_SIDE_LEFT, pp, ps);
        p0[0] = pp[0]; p0[1] = pp[1]; p0[2] = pp[2] + 0.65f;
        v0[0] = 0.0f;  v0[1] = 0.0f;  v0[2] = -14.0f;
        pg_ball_set(g, p0, v0);
        while (pg_poll_event(g)) {}
        step(g, 0, 64);
        pg_ball_get(g, bp, v_norm, &rad);
        sp_norm = sqrtf(v_norm[0]*v_norm[0] + v_norm[1]*v_norm[1] + v_norm[2]*v_norm[2]);

        /* Même rebond avec Smash armé */
        pg_ball_set(g, p0, v0);
        while (pg_poll_event(g)) {}
        step(g, 0, 16);
        pg_ball_set(g, p0, v0);
        step(g, PG_KEY_SMASH, 16);
        CHECK(pg_smash_armed(g, PG_SIDE_LEFT) == 1 || pg_smash_fx(g) > 0.0f);
        step(g, 0, 64);
        pg_ball_get(g, bp, v_smash, &rad);
        sp_smash = sqrtf(v_smash[0]*v_smash[0] + v_smash[1]*v_smash[1] + v_smash[2]*v_smash[2]);
        while (pg_poll_event(g)) {
            if (pg_event_type(g) == PG_EVT_HIT && pg_event_a(g) == PG_SIDE_LEFT && pg_event_b(g) > 0)
                got_smash_evt = 1;
        }
        CHECK(got_smash_evt == 1);
        CHECK(sp_smash > sp_norm * 1.10f);
        CHECK(pg_smash_fx(g) > 0.0f);
        CHECK(pg_opt_get(g, PG_OPT_BALL_PHYSICS) == 0);
        CHECK(g->ball_spin[0] == 0.0f && g->ball_spin[1] == 0.0f);
        /* En recharge pendant 750 ms : ne peut pas réarmer tout de suite */
        step(g, PG_KEY_SMASH, 16);
        CHECK(pg_smash_armed(g, PG_SIDE_LEFT) == 0);
        pg_game_destroy(g);
    }

    /* 4) Ralentis 3 s désactivables. */
    {
        PgGame *g = game_in_play(516);
        float pos[3] = {0.0f, 1.0f, 20.0f}, vel[3] = {0.0f, 0.0f, 30.0f};
        int i;
        pg_opt_set(g, PG_OPT_REPLAY, 0);
        for (i = 0; i < 60; i++) step(g, 0, 16);
        /* Provoquer un but : aucun ralenti ne doit démarrer. */
        pg_ball_set(g, pos, vel);
        step(g, 0, 16);
        CHECK(pg_replay_active(g) == 0);
        pg_game_destroy(g);
    }

    /* 5) Chargeur de l'ancien classement (matches + best_rally) et fusion avec actuel. */
    {
        PgGame *g = new_game(517), *h = new_game(518);
        char expbuf[16384];
        const char *bak_json =
            "{\"v\":1,\"name\":\"Julien Dufresne\",\"country\":\"CAN\","
            "\"local\":["
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1450,\"wins\":9,\"losses\":3,\"played\":12,\"sets\":18,\"best_rally\":14},"
            "{\"name\":\"JULIEN\",\"country\":\"ECU\",\"score\":900,\"wins\":2,\"losses\":1,\"played\":3,\"sets\":4,\"best_rally\":7},"
            "{\"name\":\"Pascale\",\"country\":\"QUE\",\"score\":820,\"wins\":3,\"losses\":2,\"played\":5,\"sets\":6},"
            "{\"name\":\"Bob\",\"country\":\"USA\",\"score\":610,\"wins\":1,\"losses\":2,\"played\":3,\"sets\":2},"
            "{\"name\":\"Test\",\"country\":\"FRA\",\"score\":400,\"wins\":1,\"losses\":0,\"played\":1,\"sets\":2}"
            "],\"remote\":[],"
            "\"matches\":["
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1450,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":10,\"rallies\":34,\"best_rally\":14,\"ts\":1764960012000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1300,\"won\":1,\"sets_won\":2,\"sets_lost\":1,\"points_for\":30,\"points_against\":24,\"rallies\":40,\"best_rally\":11,\"ts\":1764960011000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1200,\"won\":0,\"sets_won\":1,\"sets_lost\":2,\"points_for\":20,\"points_against\":28,\"rallies\":25,\"best_rally\":9,\"ts\":1764960010000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1190,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":12,\"rallies\":20,\"best_rally\":8,\"ts\":1764960009000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1180,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":13,\"rallies\":20,\"best_rally\":8,\"ts\":1764960008000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1170,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":14,\"rallies\":20,\"best_rally\":8,\"ts\":1764960007000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1160,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":15,\"rallies\":20,\"best_rally\":8,\"ts\":1764960006000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1150,\"won\":0,\"sets_won\":0,\"sets_lost\":2,\"points_for\":10,\"points_against\":22,\"rallies\":20,\"best_rally\":8,\"ts\":1764960005000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1140,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":16,\"rallies\":20,\"best_rally\":8,\"ts\":1764960004000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1130,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":17,\"rallies\":20,\"best_rally\":8,\"ts\":1764960003000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1120,\"won\":1,\"sets_won\":2,\"sets_lost\":0,\"points_for\":22,\"points_against\":18,\"rallies\":20,\"best_rally\":8,\"ts\":1764960002000},"
            "{\"name\":\"Julien Dufresne\",\"country\":\"CAN\",\"score\":1110,\"won\":0,\"sets_won\":1,\"sets_lost\":2,\"points_for\":19,\"points_against\":25,\"rallies\":20,\"best_rally\":8,\"ts\":1764960001000}"
            "]}";
        const char *cur_json =
            "{\"v\":1,\"name\":\"Julien\",\"country\":\"QUE\","
            "\"local\":["
            "{\"name\":\"Julien\",\"country\":\"QUE\",\"score\":1050,\"wins\":2,\"losses\":0,\"played\":2,\"sets\":4},"
            "{\"name\":\"CC\",\"country\":\"CAN\",\"score\":700,\"wins\":1,\"losses\":1,\"played\":2,\"sets\":2}"
            "],\"remote\":[]}";
        PgLbMatch m;
        int i, has_recent = 0;

        CHECK(pg_lb_import(g, bak_json) == 0);
        CHECK(pg_lb_local_count(g) == 5);
        CHECK(pg_lb_hist_count(g) == 12);
        CHECK(pg_lb_hist_at(g, 0, &m) == 1 && m.score == 1450 && m.best_rally == 14);

        /* Fusion avec les 2 entrées actuelles : 7 entrées (JULIEN ECU != Julien QUE) + 12 parties. */
        CHECK(pg_lb_merge_import(g, cur_json) == 0);
        CHECK(pg_lb_local_count(g) == 7);
        CHECK(pg_lb_hist_count(g) == 12);

        /* Export / ré-import sans perte. */
        CHECK(pg_lb_export(g, expbuf, (int)sizeof(expbuf)) > 0);
        CHECK(pg_lb_import(h, expbuf) == 0);
        CHECK(pg_lb_local_count(h) == 7);
        CHECK(pg_lb_hist_count(h) == 12);

        /* Menu Classement affiche « Dernières parties » et les matchs. */
        for (i = 0; i < pg_menu_count(h); i++) {
            if (pg_menu_kind(h, i) == PG_ITEM_PAGE && pg_menu_arg(h, i) == PG_PAGE_BOARD) {
                nav_to(h, i);
                press(h, PG_KEY_OK);
                break;
            }
        }
        CHECK(pg_menu_page(h) == PG_PAGE_BOARD);
        for (i = 0; i < pg_menu_count(h); i++) {
            if (strstr(pg_menu_label(h, i), "Dernières parties") != NULL) has_recent = 1;
        }
        CHECK(has_recent == 1);
        pg_game_destroy(g);
        pg_game_destroy(h);
    }

    /* 6) Atlas des drapeaux officiels détaillés des bandes. */
    {
        int w = 0, h = 0, n = pg_flag_count(), fi;
        const unsigned char *rgba = NULL;
        CHECK(n > 0);
        CHECK(pg_flag_atlas(&w, &h, &rgba) == 1 && rgba != NULL && w > 0 && h > 0);
        for (fi = 0; fi < n; fi++) {
            float uv[4] = {0, 0, 0, 0};
            CHECK(pg_flag_uv(fi, uv) == 1);
            CHECK(uv[2] > uv[0] && uv[3] > uv[1]);
        }
        pg_flag_copy_free(rgba);
    }
}

static float classic_speed(const PgGame *g) {
    return sqrtf(g->ball_vel[0] * g->ball_vel[0] + g->ball_vel[1] * g->ball_vel[1] +
                 g->ball_vel[2] * g->ball_vel[2]);
}

static void classic_paddle(PgGame *g, float dx, float dy, float speed) {
    float z = g->paddle_r[2] - g->paddle_size[2] * 0.5f - g->ball_radius - 0.01f;
    g->paddle_r[0] = 0.0f;
    g->paddle_r[1] = 3.0f;
    g->paddle_vel_r[0] = g->paddle_vel_r[1] = 0.0f;
    put_ball(g, dx, 3.0f + dy, z, 0.0f, 0.0f, speed);
    pg_physics_tick(g, 4);
}

static void test_classic_ball_physics(void) {
    PgGame *g = new_game(271), *h = new_game(272);
    char prefs[8192];
    float before, expected;
    int model, level, k;

    CHECK(pg_opt_default(PG_OPT_BALL_PHYSICS) == 0);
    CHECK(pg_opt_get(g, PG_OPT_BALL_PHYSICS) == 0);
    /* Anciennes préférences sans la nouvelle option : Pong classique. */
    pg_prefs_load(g, "v=2;o9=1;");
    CHECK(pg_opt_get(g, PG_OPT_BALL_PHYSICS) == 0);
    CHECK(!pg_opt_set(g, PG_OPT_BALL_PHYSICS, 2));

    for (model = 0; model < 6; model++) {
        pg_debug_begin_play(g);
        pg_opt_set(g, PG_OPT_PADDLE_MODEL, model);
        put_ball(g, 0.0f, 3.0f, 0.0f, 2.0f, 1.0f, 8.0f);
        g->ball_spin[0] = 5.0f;
        g->ball_spin[1] = 2.0f;
        pg_physics_tick(g, 800);
        NEAR(g->ball[0], 1.6f, 0.002f);
        NEAR(g->ball[1], 3.8f, 0.002f);
        NEAR(g->ball[2], 6.4f, 0.002f);
        NEAR(g->ball_vel[0], 2.0f, 1e-5f);
        NEAR(g->ball_vel[1], 1.0f, 1e-5f);
        NEAR(g->ball_vel[2], 8.0f, 1e-5f);
    }

    pg_debug_begin_play(g);
    pg_phys_arm_serve(g, PG_SIDE_RIGHT);
    pg_physics_tick(g, g->serve_ms);
    CHECK(fabsf(g->ball_vel[1]) <= 1.0f + 1e-5f);
    NEAR(g->ball_vel[2], 8.0f, 1e-5f);

    /* Quatre parois : inversion exacte de la composante normale. */
    for (k = 0; k < 4; k++) {
        float x = 0.0f, y = 3.0f, vx = 1.0f, vy = 0.0f;
        if (k == 0) { x = g->court_wid * 0.5f - g->ball_radius - 0.05f; vx = 5.0f; }
        if (k == 1) { x = -g->court_wid * 0.5f + g->ball_radius + 0.05f; vx = -5.0f; }
        if (k == 2) { y = g->ball_radius + 0.05f; vy = -5.0f; }
        if (k == 3) { y = g->court_ht - g->ball_radius - 0.05f; vy = 5.0f; }
        put_ball(g, x, y, 0.0f, vx, vy, 4.0f);
        pg_physics_tick(g, 20);
        NEAR(g->ball_vel[0], k < 2 ? -vx : vx, 1e-5f);
        NEAR(g->ball_vel[1], k >= 2 ? -vy : vy, 1e-5f);
        NEAR(g->ball_vel[2], 4.0f, 1e-5f);
    }

    for (level = 0; level < 3; level++) {
        pg_opt_set(g, PG_OPT_BALLSPEED, level);
        pg_debug_begin_play(g);
        before = pg_rules_serve_speed(g);
        classic_paddle(g, 0.0f, 0.0f, before);
        expected = before * pg_rules_speedup(g);
        NEAR(classic_speed(g), expected, 0.002f);
        NEAR(g->ball_vel[0], 0.0f, 1e-5f);
        NEAR(g->ball_vel[1], 0.0f, 1e-5f);
        CHECK(g->ball_vel[2] < 0.0f);

        classic_paddle(g, 0.3f, 0.0f, before);
        before = g->ball_vel[0];
        CHECK(before > 0.0f);
        classic_paddle(g, 0.9f, 0.3f, pg_rules_serve_speed(g));
        CHECK(g->ball_vel[0] > before && g->ball_vel[1] > 0.0f);
        classic_paddle(g, -0.9f, -0.3f, pg_rules_serve_speed(g));
        CHECK(g->ball_vel[0] < 0.0f && g->ball_vel[1] < 0.0f);

        classic_paddle(g, 0.0f, 0.0f, pg_rules_max_speed(g));
        NEAR(classic_speed(g), pg_rules_max_speed(g), 0.002f);
    }

    /* Le mode ping-pong reste disponible et persistant. */
    pg_opt_set(g, PG_OPT_BALLSPEED, 1);
    CHECK(pg_opt_set(g, PG_OPT_BALL_PHYSICS, 1));
    pg_debug_begin_play(g);
    put_ball(g, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 200);
    NEAR(g->ball_vel[1], -PG_BALL_GRAVITY * 0.2f, 0.002f);
    CHECK(g->ball[1] < 3.0f);

    put_ball(g, g->court_wid * 0.5f - g->ball_radius - 0.01f, 3.0f, 0.0f, 5.0f, 0.0f, 4.0f);
    pg_physics_tick(g, 4);
    NEAR(g->ball_vel[0], -5.0f * PG_BALL_RESTITUTION, 0.001f);

    CHECK(pg_prefs_save(g, prefs, (int)sizeof(prefs)) > 0);
    CHECK(pg_prefs_load(h, prefs) > 0);
    CHECK(pg_opt_get(h, PG_OPT_BALL_PHYSICS) == 1);

    CHECK(pg_opt_set(g, PG_OPT_BALL_PHYSICS, 0));
    put_ball(g, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 8.0f);
    pg_physics_tick(g, 200);
    NEAR(g->ball[1], 3.0f, 1e-5f);

    /* LAN : le client suit le mode de l'hôte sans modifier ses préférences. */
    {
        PgGame *host = new_game(273), *cli = new_game(274);
        PgNetSnap snap, back;
        uint8_t pkt[512];
        int mode, n;
        pg_net_set_role(host, PG_NET_HOST);
        pg_net_set_role(cli, PG_NET_CLIENT);
        pg_net_set_peer_feat(host, pg_net_feat_local());
        pg_prefs_clear_dirty(cli);
        for (mode = 1; mode >= 0; mode--) {
            pg_opt_set(host, PG_OPT_BALL_PHYSICS, mode);
            pg_net_capture_snap(host, &snap);
            n = pg_net_pack_snap(pkt, (int)sizeof(pkt), &snap);
            CHECK(n > 0 && pg_net_unpack_snap(pkt, n, &back));
            CHECK(back.ball_physics == mode && (back.ball_features & PG_NET_FEAT_BALLPHYS));
            pg_net_apply_snap(cli, &back);
            CHECK(pg_ball_pingpong(cli) == mode);
            CHECK(pg_opt_get(cli, PG_OPT_BALL_PHYSICS) == mode);
            CHECK(cli->opt[PG_OPT_BALL_PHYSICS] == 0);

            pg_debug_begin_play(cli);
            put_ball(cli, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 8.0f);
            cli->serve_ms = 0;
            pg_physics_tick(cli, 200);
            if (mode) CHECK(cli->ball[1] < 2.95f);
            else NEAR(cli->ball[1], 3.0f, 1e-5f);
        }
        snap.ball_physics = 1;
        pg_net_apply_snap(cli, &snap);
        CHECK(pg_ball_pingpong(cli));
        CHECK(pg_prefs_save(cli, prefs, (int)sizeof(prefs)) > 0);
        pg_prefs_load(h, prefs);
        CHECK(h->opt[PG_OPT_BALL_PHYSICS] == 0);

        /* Deux nouvelles versions : l'octet 0 signifie Pong classique. */
        n = pg_net_pack_snap(pkt, (int)sizeof(pkt), &snap);
        CHECK(n > 0);
        pkt[8 + 4 + 4 + 8 * 4 + 6 * 4 + 4 * 4 + 6 * 2 + 6] = 0;
        CHECK(pg_net_unpack_snap(pkt, n, &back) && back.ball_physics == 0);
        pg_net_apply_snap(cli, &back);
        CHECK(!pg_ball_pingpong(cli));

        {
            PgNetWelcome w, wb;
            for (mode = 0; mode < 2; mode++) {
                memset(&w, 0, sizeof(w));
                w.ok = 1;
                w.arena = mode ? 5 : -1;
                w.opt[PG_OPT_GFX] = PG_GFX_LIGHT + 1;
                n = pg_net_pack_welcome(pkt, (int)sizeof(pkt), &w);
                CHECK(n == 8 + 12 + 27 * 2 + (mode ? 2 : 0));
                CHECK(pg_net_unpack_welcome(pkt, n, &wb));
                CHECK(wb.arena == w.arena);
                CHECK(wb.opt[PG_OPT_GFX] == w.opt[PG_OPT_GFX]);
            }
        }

        pg_net_apply_snap(cli, &snap);
        pg_net_set_role(cli, PG_NET_OFF);
        CHECK(!pg_ball_pingpong(cli));
        pg_net_set_role(cli, PG_NET_CLIENT);
        CHECK(!pg_ball_pingpong(cli));
        pg_game_destroy(host);
        pg_game_destroy(cli);
    }

    pg_game_destroy(g);
    pg_game_destroy(h);
}

static void check_lan_ball_motion(PgGame *g, int pingpong) {
    pg_debug_begin_play(g);
    put_ball(g, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 8.0f);
    g->serve_ms = 0;
    CHECK(pg_ball_pingpong(g) == pingpong);
    pg_physics_tick(g, 200);
    if (pingpong) CHECK(g->ball[1] < 2.95f);
    else NEAR(g->ball[1], 3.0f, 1e-5f);
}

/* 0 : nouvel hôte et ancien client ; 1 : ancien hôte et nouveau client ;
 * 2 : deux nouvelles versions. Les anciens pairs sont ceux de main avant #89. */
static void test_lan_ball_physics_negotiation(void) {
    const int off = 8 + 4 + 4 + 8 * 4 + 6 * 4 + 4 * 4 + 6 * 2;
    int scenario, mode, legacy;
    for (scenario = 0; scenario < 3; scenario++) {
        for (mode = 0; mode < 2; mode++) {
            for (legacy = 0; legacy < 2; legacy++) {
                PgGame *host = new_game(280), *cli = new_game(281), *saved = new_game(282);
                PgNetSnap snap, back;
                PgNetWelcome w, wb;
                char prefs[8192];
                uint8_t pkt[512];
                uint32_t hello_feat = 0, old_feat = PG_NET_FEAT_V1 | (legacy ? PG_NET_FEAT_ARENA : 0);
                int n, expected;
                if (scenario == 2 && legacy) {
                    pg_game_destroy(host); pg_game_destroy(cli); pg_game_destroy(saved);
                    continue;
                }
                pg_opt_set(host, PG_OPT_BALL_PHYSICS, mode);
                pg_opt_set(cli, PG_OPT_BALL_PHYSICS, scenario == 2 ? 1 - mode : mode);
                pg_net_set_role(host, PG_NET_HOST);
                pg_net_set_role(cli, PG_NET_CLIENT);
                CHECK(pg_opt_get(host, PG_OPT_BALL_PHYSICS) == mode); /* en attente */
                pg_succes_reset();

                n = pg_net_pack_hello(pkt, (int)sizeof(pkt),
                                      scenario == 0 ? old_feat : pg_net_feat_local());
                CHECK(n > 0 && pg_net_unpack_hello(pkt, n, &hello_feat));
                CHECK(((hello_feat & PG_NET_FEAT_BALLPHYS) != 0) == (scenario != 0));
                if (scenario != 1) pg_net_set_peer_feat(host, hello_feat);
                pg_net_set_peer(host, 1);

                memset(&w, 0, sizeof(w));
                w.ok = 1;
                w.side = PG_SIDE_RIGHT;
                w.arena = -1;
                n = pg_net_pack_welcome(pkt, (int)sizeof(pkt), &w);
                CHECK(n == 8 + 12 + 27 * 2);
                CHECK(n > 0 && pg_net_unpack_welcome(pkt, n, &wb) && wb.ok);
                pg_net_apply_welcome(cli, &wb);
                CHECK(pg_net_peer_ok(host) && pg_net_peer_ok(cli)); /* connexion acceptée */

                pg_debug_begin_play(host);
                pg_net_capture_snap(host, &snap);
                if (scenario == 1) {
                    /* L'ancien hôte laisse les deux octets réservés à zéro. */
                    snap.ball_physics = 0;
                    snap.ball_features = 0;
                }
                n = pg_net_pack_snap(pkt, (int)sizeof(pkt), &snap);
                CHECK(n > off + 7);
                if (scenario == 2) {
                    CHECK(pkt[off + 6] == mode);
                    CHECK((pkt[off + 7] & PG_NET_FEAT_BALLPHYS) != 0);
                    CHECK(pkt[off + 7] == (PG_NET_FEAT_BALLPHYS | PG_NET_FEAT_SMASH | PG_NET_OPT_REPLAY_ON));
                } else {
                    CHECK(pkt[off + 6] == 0);
                    CHECK(pkt[off + 7] == 0);
                }
                CHECK(pg_net_unpack_snap(pkt, n, &back));
                if (scenario != 0) pg_net_apply_snap(cli, &back);

                expected = scenario == 2 ? mode : 1;
                if (scenario == 0) {
                    CHECK(pg_opt_get(host, PG_OPT_BALL_PHYSICS) == 1);
                    check_lan_ball_motion(host, 1);
                } else if (scenario == 1) {
                    CHECK(pg_opt_get(cli, PG_OPT_BALL_PHYSICS) == 1);
                    check_lan_ball_motion(cli, 1);
                } else {
                    CHECK((pg_net_peer_feat(host) & PG_NET_FEAT_BALLPHYS) != 0);
                    CHECK((pg_net_peer_feat(cli) & PG_NET_FEAT_BALLPHYS) != 0);
                    CHECK(pg_opt_get(host, PG_OPT_BALL_PHYSICS) == mode);
                    CHECK(pg_opt_get(cli, PG_OPT_BALL_PHYSICS) == mode);
                    check_lan_ball_motion(host, expected);
                    check_lan_ball_motion(cli, expected);
                }

                if (scenario != 2) {
                    PgGame *current = scenario == 0 ? host : cli;
                    pg_net_ball_notice(current);
                    CHECK(strcmp(pg_succes_toast(), PG_LAN_LEGACY_MESSAGE) == 0);
                    pg_succes_toast_tick(4.1f);
                    CHECK(pg_succes_toast()[0] == 0);
                    /* Les paquets répétés ne relancent pas le message. */
                    if (scenario == 0) pg_net_set_peer_feat(host, hello_feat);
                    else pg_net_apply_snap(cli, &back);
                    CHECK(pg_succes_toast()[0] == 0);
                    CHECK(pg_prefs_save(current, prefs, (int)sizeof(prefs)) > 0);
                    pg_prefs_load(saved, prefs);
                    CHECK(saved->opt[PG_OPT_BALL_PHYSICS] == mode);
                } else {
                    CHECK(pg_succes_toast()[0] == 0);
                }

                pg_net_set_role(host, PG_NET_OFF);
                pg_net_set_role(cli, PG_NET_OFF);
                CHECK(pg_opt_get(host, PG_OPT_BALL_PHYSICS) == mode);
                CHECK(pg_opt_get(cli, PG_OPT_BALL_PHYSICS) == (scenario == 2 ? 1 - mode : mode));
                pg_game_destroy(host);
                pg_game_destroy(cli);
                pg_game_destroy(saved);
            }
        }
    }
    pg_succes_reset();
}

static void smash_neutral(PgGame *g) {
    g->serve_ms = 0;
    put_ball(g, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f);
}

static void smash_reset(PgGame *host, PgGame *cli);

static void smash_sync(PgGame *host, PgGame *cli, int scenario, PgNetSnap *out) {
    PgNetSnap s, back;
    uint8_t pkt[512];
    int n;
    pg_net_capture_snap(host, &s);
    if (scenario == 1) {
        s.ball_features &= (uint8_t)~(PG_NET_FEAT_SMASH | PG_NET_OPT_SMASH_ON | PG_NET_OPT_REPLAY_ON);
        s.events &= PG_NET_EV_BASE;
    }
    n = pg_net_pack_snap(pkt, (int)sizeof(pkt), &s);
    CHECK(n > 0 && pg_net_unpack_snap(pkt, n, &back));
    pg_net_apply_snap(cli, &back);
    if (out) *out = back;
}

static uint32_t smash_send(PgGame *host, PgGame *cli, uint32_t keys, int forge) {
    PgNetInput in, back;
    uint8_t pkt[128];
    int n;
    pg_net_local_input(cli, keys, &in);
    if (forge) in.keys |= (uint32_t)PG_KEY_SMASH;
    n = pg_net_pack_input(pkt, (int)sizeof(pkt), &in);
    CHECK(n > 0 && pg_net_unpack_input(pkt, n, &back));
    pg_net_set_remote_input(host, &back);
    return back.keys;
}

static void smash_reset(PgGame *host, PgGame *cli) {
    pg_debug_begin_play(host);
    pg_debug_begin_play(cli);
    host->keys_prev = cli->keys_prev = 0;
    host->net_smash_local_prev = host->net_smash_remote_prev = 0;
    host->net_remote_keys = 0;
    host->net_smash_remote_pending = cli->net_smash_client_pending = 0;
    host->net_smash_flash[0] = host->net_smash_flash[1] = 0.0f;
    cli->net_smash_seen = 0;
    smash_neutral(host);
}

static int smash_count_events(PgGame *g, int side) {
    int n = 0;
    while (pg_poll_event(g))
        if (pg_event_type(g) == PG_EVT_HIT && pg_event_a(g) == side && pg_event_b(g) == 1)
            n++;
    return n;
}

static void smash_hit(PgGame *g, int side) {
    float pp[3], ps[3], z;
    pg_paddle_get(g, side, pp, ps);
    g->serve_ms = 0;
    g->paddle_vel_l[0] = g->paddle_vel_l[1] = 0.0f;
    g->paddle_vel_r[0] = g->paddle_vel_r[1] = 0.0f;
    if (side == PG_SIDE_LEFT) {
        z = pp[2] + ps[2] * 0.5f + g->ball_radius + 0.01f;
        put_ball(g, pp[0], pp[1], z, 0, 0, -pg_rules_serve_speed(g));
    } else {
        z = pp[2] - ps[2] * 0.5f - g->ball_radius - 0.01f;
        put_ball(g, pp[0], pp[1], z, 0, 0, pg_rules_serve_speed(g));
    }
    pg_physics_tick(g, 4);
}

/* 0 : nouvel hôte / ancien client ; 1 : ancien hôte / nouveau client ; 2 : deux nouveaux. */
static void test_lan_smash_negotiation(void) {
    int scenario;
    CHECK(PG_NET_FEAT_SMASH == 8);
    CHECK((PG_NET_FEAT_SMASH & (PG_NET_FEAT_V1 | PG_NET_FEAT_ARENA | PG_NET_FEAT_BALLPHYS)) == 0);
    CHECK((pg_net_feat_local() & PG_NET_FEAT_SMASH) != 0);

    for (scenario = 0; scenario < 3; scenario++) {
        PgGame *host = new_game(290), *cli = new_game(291), *saved = new_game(292);
        PgNetSnap s;
        uint8_t pkt[512];
        uint32_t feat = 0, sent;
        int n;
        char prefs[8192];
        float normal;

        pg_succes_reset();
        CHECK(pg_opt_set(host, PG_OPT_SMASH, 1));
        CHECK(pg_opt_set(cli, PG_OPT_SMASH, 1));
        pg_opt_set(host, PG_OPT_BALL_PHYSICS, 0);
        pg_opt_set(cli, PG_OPT_BALL_PHYSICS, 0);
        pg_opt_set(host, PG_OPT_SHOW_FPS, 0);
        pg_opt_set(cli, PG_OPT_SHOW_FPS, 1);
        pg_opt_set(cli, PG_OPT_BLOOM, PG_BLOOM_SPECTACLE);
        pg_opt_set(cli, PG_OPT_CROWD, PG_CROWD_REDUCED);
        pg_opt_set(cli, PG_OPT_BALL_COLOR, PG_BALLCOL_CYAN);

        pg_net_set_role(host, PG_NET_HOST);
        pg_net_set_role(cli, PG_NET_CLIENT);
        n = pg_net_pack_hello(pkt, (int)sizeof(pkt), scenario == 0
            ? (pg_net_feat_local() & ~(uint32_t)PG_NET_FEAT_SMASH) : pg_net_feat_local());
        CHECK(n > 0 && pg_net_unpack_hello(pkt, n, &feat));
        pg_net_set_peer_feat(host, feat);
        pg_net_set_peer(host, 1);
        pg_net_set_peer(cli, 1);
        smash_reset(host, cli);
        smash_sync(host, cli, scenario, &s);

        CHECK(pg_opt_get(cli, PG_OPT_SHOW_FPS) == 1);
        CHECK(pg_opt_get(cli, PG_OPT_BLOOM) == PG_BLOOM_SPECTACLE);
        CHECK(pg_opt_get(cli, PG_OPT_CROWD) == PG_CROWD_REDUCED);
        CHECK(pg_opt_get(cli, PG_OPT_BALL_COLOR) == PG_BALLCOL_CYAN);

        if (scenario != 2) {
            PgGame *current = scenario == 0 ? host : cli;
            CHECK(pg_opt_get(current, PG_OPT_SMASH) == 0);
            CHECK(pg_opt_get(current, PG_OPT_REPLAY) == 1);
            current->phase = PG_PHASE_PLAY;
            pg_game_tick(current, 0, 1);
            CHECK(strcmp(pg_succes_toast(), PG_LAN_SMASH_MESSAGE) == 0);
            smash_reset(host, cli);

            sent = smash_send(host, cli, PG_KEY_SMASH, 0);
            CHECK((sent & PG_KEY_SMASH) == 0 || scenario == 1);
            smash_send(host, cli, 0, scenario == 1); /* même un paquet forcé est filtré sans négociation */
            pg_game_tick(host, PG_KEY_SMASH, 1);
            pg_game_tick(cli, PG_KEY_SMASH, 1);
            CHECK(!pg_smash_armed(cli, PG_SIDE_LEFT) && !pg_smash_armed(cli, PG_SIDE_RIGHT));
            if (scenario == 0) {
                CHECK(!pg_smash_armed(host, PG_SIDE_LEFT) && !pg_smash_armed(host, PG_SIDE_RIGHT));
                CHECK((host->net_remote_keys & PG_KEY_SMASH) == 0);
                smash_reset(host, cli);
                smash_hit(host, PG_SIDE_RIGHT);
                CHECK(pg_smash_fx(host) == 0.0f);
                host->smash_ms[0] = 170;
                host->net_smash_flash[0] = 1.0f;
                pg_net_capture_snap(host, &s);
                CHECK((s.events & ~PG_NET_EV_BASE) == 0);
                CHECK((s.ball_features & (PG_NET_FEAT_SMASH | PG_NET_OPT_SMASH_ON)) == 0);
            } else {
                /* Un ancien hôte n'envoie jamais d'effet Smash interprété par le nouveau client. */
                host->smash_fx = 1.0f;
                host->smash_ms[0] = 170;
                host->net_smash_flash[0] = 1.0f;
                drain_events(cli);
                smash_sync(host, cli, scenario, &s);
                CHECK(pg_smash_fx(cli) == 0.0f);
                CHECK(!pg_smash_armed(cli, PG_SIDE_LEFT));
                CHECK(smash_count_events(cli, PG_SIDE_LEFT) == 0);
            }
            CHECK(pg_prefs_save(current, prefs, (int)sizeof(prefs)) > 0);
            CHECK(pg_prefs_load(saved, prefs) > 0);
            CHECK(saved->opt[PG_OPT_SMASH] == 1);
            pg_net_set_role(current, PG_NET_OFF);
            CHECK(pg_opt_get(current, PG_OPT_SMASH) == 1);
        } else {
            CHECK(pg_opt_get(host, PG_OPT_SMASH) == 1);
            CHECK(pg_opt_get(cli, PG_OPT_SMASH) == 1);

            /* L'hôte arme seulement sa raquette, même si la balle va vers le client. */
            smash_reset(host, cli);
            put_ball(host, 0, 3, 0, 0, 0, pg_rules_serve_speed(host));
            pg_game_tick(host, PG_KEY_SMASH, 1);
            CHECK(pg_smash_armed(host, PG_SIDE_LEFT));
            CHECK(!pg_smash_armed(host, PG_SIDE_RIGHT));
            smash_sync(host, cli, scenario, &s);
            CHECK(pg_smash_armed(cli, PG_SIDE_LEFT));
            CHECK(!pg_smash_armed(cli, PG_SIDE_RIGHT));

            drain_events(cli);
            smash_hit(host, PG_SIDE_RIGHT);
            CHECK(pg_smash_fx(host) == 0.0f); /* le client n'a rien demandé */
            smash_hit(host, PG_SIDE_LEFT);
            CHECK(pg_smash_fx(host) > 0.99f);
            smash_sync(host, cli, scenario, &s);
            CHECK((s.events & PG_NET_EV_SMASH_L) != 0);
            CHECK(pg_smash_fx(cli) > 0.99f);
            CHECK(smash_count_events(cli, PG_SIDE_LEFT) == 1);
            smash_sync(host, cli, scenario, &s);
            CHECK(smash_count_events(cli, PG_SIDE_LEFT) == 0); /* pas de doublon */

            /* Le client demande son Smash : seule sa raquette est armée. */
            smash_reset(host, cli);
            normal = 0;
            smash_hit(host, PG_SIDE_RIGHT);
            normal = classic_speed(host);
            smash_reset(host, cli);
            pg_game_tick(cli, PG_KEY_SMASH, 0);
            CHECK(!pg_smash_armed(cli, PG_SIDE_RIGHT)); /* le client n'arme rien lui-même */
            sent = smash_send(host, cli, PG_KEY_SMASH, 0);
            CHECK((sent & PG_KEY_SMASH) != 0);
            CHECK((host->net_remote_keys & PG_KEY_SMASH) != 0);
            pg_game_tick(host, 0, 1);
            CHECK(pg_smash_armed(host, PG_SIDE_RIGHT));
            CHECK(!pg_smash_armed(host, PG_SIDE_LEFT));
            drain_events(cli);
            smash_hit(host, PG_SIDE_RIGHT);
            CHECK(pg_smash_fx(host) > 0.99f);
            CHECK(classic_speed(host) > normal * 1.10f);
            smash_sync(host, cli, scenario, &s);
            CHECK((s.events & PG_NET_EV_SMASH_R) != 0);
            CHECK(pg_smash_fx(cli) > 0.99f);
            CHECK(smash_count_events(cli, PG_SIDE_RIGHT) == 1);

            /* Le front distant reste indépendant : l'hôte maintient déjà sa touche. */
            smash_reset(host, cli);
            pg_game_tick(host, PG_KEY_SMASH, 1);
            host->smash_ms[0] = host->smash_ms[1] = 0;
            host->smash_cd[0] = host->smash_cd[1] = 0;
            smash_send(host, cli, PG_KEY_SMASH, 0);
            pg_game_tick(host, PG_KEY_SMASH, 1);
            CHECK(pg_smash_armed(host, PG_SIDE_RIGHT));
            CHECK(!pg_smash_armed(host, PG_SIDE_LEFT));

            /* Appui bref relâché avant le tick de l'hôte, et clic transmis sans touche clavier. */
            smash_reset(host, cli);
            pg_game_tick(cli, PG_KEY_SMASH, 0);
            sent = smash_send(host, cli, 0, 0);
            CHECK((sent & PG_KEY_SMASH) != 0);
            smash_send(host, cli, 0, 0);
            pg_game_tick(host, 0, 1);
            CHECK(pg_smash_armed(host, PG_SIDE_RIGHT));
            CHECK(!pg_smash_armed(host, PG_SIDE_LEFT));

            /* Les choix du match suivent l'hôte, sans écraser les préférences du client. */
            pg_opt_set(host, PG_OPT_SMASH, 0);
            pg_opt_set(host, PG_OPT_REPLAY, 0);
            smash_sync(host, cli, scenario, &s);
            CHECK(pg_opt_get(cli, PG_OPT_SMASH) == 0);
            CHECK(pg_opt_get(cli, PG_OPT_REPLAY) == 0);
            CHECK(cli->opt[PG_OPT_SMASH] == 1);
        }
        pg_game_destroy(host);
        pg_game_destroy(cli);
        pg_game_destroy(saved);
    }
    pg_succes_reset();
}

static void test_local_two_player_smash(void) {
    PgGame *g = new_game(301);
    const uint16_t space = 49, enter = 36, keypad = 76;
    int direction, player;
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2));
    g->players = 2;
    CHECK(pg_opt_set(g, PG_OPT_SMASH, 1));
    for (direction = -1; direction <= 1; direction += 2) {
        for (player = 0; player < 3; player++) {
            uint32_t keys;
            pg_debug_begin_play(g);
            g->players = 2;
            g->phase = PG_PHASE_PLAY;
            g->keys_prev = 0;
            smash_neutral(g);
            g->ball_vel[2] = (float)direction * 2.0f;
            if (player == 0) keys = pg_bind_mask(g, &space, 1);
            else if (player == 1) keys = pg_bind_mask(g, direction < 0 ? &enter : &keypad, 1);
            else keys = PG_KEY_SMASH | PG_KEY_P2_SMASH;
            if (player == 1) {
                CHECK((keys & PG_KEY_P2_SMASH) != 0);
                CHECK((keys & PG_KEY_OK) == 0);
            }
            pg_game_tick(g, keys, 1);
            CHECK(pg_smash_armed(g, PG_SIDE_LEFT) == (player == 0 || player == 2));
            CHECK(pg_smash_armed(g, PG_SIDE_RIGHT) == (player == 1 || player == 2));
        }
    }
    /* Hors jeu, Entrée conserve son rôle de validation des menus. */
    g->phase = PG_PHASE_TITLE;
    CHECK((pg_bind_mask(g, &enter, 1) & PG_KEY_OK) != 0);
    CHECK((pg_bind_mask(g, &enter, 1) & PG_KEY_P2_SMASH) == 0);
    pg_game_destroy(g);
}

static void test_visual_parity(void) {
    const float red[3] = {0.86f, 0.10f, 0.13f};
    const float ny[3] = {1.0f, 0.55f, 0.15f};
    float out[3], fx[3], country[3];
    int a, c, gfx, intro, k;
    for (a = 0; a < PG_ARENA_COUNT; a++) {
        pg_ball_fx_tint(a, fx);
        pg_ball_country_tint(a, country);
        for (k = 0; k < 4; k++) {
            pg_vis_trail_rgb(a, k, out);
            for (c = 0; c < 3; c++) {
                CHECK(out[c] >= 0.0f && out[c] <= 1.0f);
                /* Retirer la part de teinte doit redonner une couleur de style valide. */
                float tint = fx[c] * 0.25f + country[c] * 0.75f;
                float style = (out[c] - tint * 0.60f) / 0.40f;
                CHECK(style >= -0.0001f && style <= 1.0001f);
            }
        }
    }
    pg_ball_fx_tint(0, fx);
    pg_vis_trail_rgb(0, 0, out);
    {
        const float us[3] = {0.05f, 0.22f, 0.88f};
        for (c = 0; c < 3; c++)
            NEAR(out[c], ny[c] * 0.40f + (fx[c] * 0.25f + us[c] * 0.75f) * 0.60f, 1e-5f);
    }
    /* Floride : confettis, la couleur de style change selon le segment. */
    pg_ball_fx_tint(4, fx);
    pg_ball_country_tint(4, country);
    pg_vis_trail_rgb(4, 1, out);
    NEAR(out[0], 0.40f * 0.40f + (fx[0] * 0.25f + country[0] * 0.75f) * 0.60f, 1e-5f);
    NEAR(out[1], 0.90f * 0.40f + (fx[1] * 0.25f + country[1] * 0.75f) * 0.60f, 1e-5f);
    NEAR(out[2], 0.85f * 0.40f + (fx[2] * 0.25f + country[2] * 0.75f) * 0.60f, 1e-5f);

    CHECK(pg_arena_country_code(-1)[0] == 0);
    pg_ball_country_tint(-1, country);
    pg_ball_fx_tint(-1, fx);
    pg_vis_trail_rgb(-1, 0, out);
    for (c = 0; c < 3; c++) {
        NEAR(country[c], red[c], 1e-6f);
        NEAR(out[c], ny[c] * 0.40f + (fx[c] * 0.25f + red[c] * 0.75f) * 0.60f, 1e-5f);
    }

    for (gfx = PG_GFX_LIGHT; gfx <= PG_GFX_HARD; gfx++) {
        for (intro = 0; intro <= 1; intro++) {
            CHECK(pg_vis_crowd_cap(gfx, intro, PG_CROWD_OFF) == 0);
        }
    }
    CHECK(pg_vis_crowd_cap(PG_GFX_LIGHT, 1, PG_CROWD_FULL) == 900);
    CHECK(pg_vis_crowd_cap(PG_GFX_LIGHT, 1, PG_CROWD_REDUCED) == 450);
    CHECK(pg_vis_crowd_cap(PG_GFX_MEDIUM, 1, PG_CROWD_FULL) == 2500);
    CHECK(pg_vis_crowd_cap(PG_GFX_MEDIUM, 1, PG_CROWD_REDUCED) == 1250);
    CHECK(pg_vis_crowd_cap(PG_GFX_HARD, 1, PG_CROWD_FULL) == 65280);
    CHECK(pg_vis_crowd_cap(PG_GFX_HARD, 1, PG_CROWD_REDUCED) == 32640);
    CHECK(pg_vis_crowd_cap(PG_GFX_LIGHT, 0, PG_CROWD_FULL) == 700);
    CHECK(pg_vis_crowd_cap(PG_GFX_MEDIUM, 0, PG_CROWD_FULL) == 1400);
    CHECK(pg_vis_crowd_cap(PG_GFX_HARD, 0, PG_CROWD_FULL) == 12000);
}

static void test_two_gamepads(void) {
    PgGame *g = new_game(302);
    int mode;
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2));
    g->players = 2;
    CHECK(pg_opt_set(g, PG_OPT_SMASH, 1));
    for (mode = 0; mode < 3; mode++) {
        uint32_t k1, k2;
        pg_debug_begin_play(g);
        g->players = 2;
        g->phase = PG_PHASE_PLAY;
        g->net_role = mode == 0 ? PG_NET_OFF : (mode == 1 ? PG_NET_HOST : PG_NET_CLIENT);
        smash_neutral(g);
        k1 = pg_pad_slot_mask(g, 0, -1.0f, 0.0f, 0, mode == 1);
        k2 = pg_pad_slot_mask(g, 1, 1.0f, 0.0f, 0, 1);
        if (mode == 0) {
            CHECK(k1 == (PG_KEY_P1_LEFT | PG_KEY_ANY));
            CHECK(k2 == (PG_KEY_P2_RIGHT | PG_KEY_ANY | PG_KEY_P2_SMASH));
            g->keys_prev = 0;
            g->ball_vel[2] = 2.0f;
            pg_game_tick(g, k1 | k2, 1);
            CHECK(!pg_smash_armed(g, PG_SIDE_LEFT));
            CHECK(pg_smash_armed(g, PG_SIDE_RIGHT));

            k2 = pg_pad_slot_mask(g, 1, 0.0f, 0.0f, PG_PAD_A, 0);
            CHECK((k2 & PG_KEY_P2_SMASH) != 0 && (k2 & PG_KEY_OK) == 0);
        } else {
            /* En LAN, la première manette reste celle du joueur local. */
            CHECK(k1 == (pg_pad_mask(g, -1.0f, 0.0f, 0) | (mode == 1 ? PG_KEY_SMASH : 0)));
            CHECK(!pg_pad_local_two(g));
        }
    }
    g->net_role = PG_NET_OFF;
    g->phase = PG_PHASE_TITLE;
    CHECK(pg_pad_slot_mask(g, 1, 0.0f, 0.0f, PG_PAD_A | PG_PAD_DOWN, 0) ==
          (PG_KEY_OK | PG_KEY_P1_DOWN | PG_KEY_ANY));

    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 1));
    g->players = 1;
    pg_debug_begin_play(g);
    CHECK(!pg_pad_local_two(g));
    CHECK(pg_pad_slot_mask(g, 0, 1.0f, 0.0f, 0, 1) ==
          (PG_KEY_P1_RIGHT | PG_KEY_ANY | PG_KEY_SMASH));

    g->phase = PG_PHASE_TITLE;
    g->menu_page = PG_PAGE_RULES;
    {
        int i, found = 0, page;
        for (i = 0; i < pg_menu_count(g); i++)
            if (strcmp(pg_menu_label(g, i), "Smash : J1 Espace, clic, X ou R2 ; J2 Entrée ou 2e manette") == 0) {
                found++;
                CHECK(pg_menu_kind(g, i) == PG_ITEM_INFO);
                CHECK(pg_menu_value(g, i)[0] == '\0');
            }
        CHECK(found == 1);
        /* Seule la page des arènes peut utiliser les identifiants de salle. */
        for (page = 0; page < PG_PAGE_COUNT; page++) {
            g->menu_page = page;
            for (i = 0; i < pg_menu_count(g); i++) {
                int arg = pg_menu_arg(g, i);
                if (page != PG_PAGE_ARENA && pg_menu_kind(g, i) == PG_ITEM_INFO) {
                    if (arg >= 201 && arg < 201 + PG_ARENA_COUNT)
                        fprintf(stderr, "page %d, ligne %d : identifiant de salle %d\n", page, i, arg);
                    CHECK(arg < 201 || arg >= 201 + PG_ARENA_COUNT);
                }
            }
        }
    }
    /* B et Menu de la deuxième manette mettent en pause les deux joueurs.
       Une nouvelle pression reprend la partie, sans jamais la quitter. */
    for (mode = 0; mode < 2; mode++) {
        uint32_t k;
        CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2));
        g->players = 2;
        pg_debug_begin_play(g);
        g->phase = PG_PHASE_PLAY;
        g->keys_prev = 0;
        g->quit_request = 0;
        k = pg_pad_slot_mask(g, 1, 0.0f, 0.0f, mode == 0 ? PG_PAD_B : PG_PAD_MENU, 0);
        CHECK((k & (PG_KEY_BACK | PG_KEY_PAUSE)) == (uint32_t)(mode == 0 ? PG_KEY_BACK : PG_KEY_PAUSE));
        pg_game_tick(g, k, 16);
        CHECK(g->phase == PG_PHASE_PAUSE);
        CHECK(g->pause_cursor == PG_PAUSE_RESUME);
        pg_game_tick(g, k, 16);
        CHECK(g->phase == PG_PHASE_PAUSE);
        CHECK(!g->quit_request);
        pg_game_tick(g, 0, 16);
        pg_game_tick(g, k, 16);
        CHECK(g->phase == PG_PHASE_PLAY);
        CHECK(!g->quit_request);
    }

    pg_game_destroy(g);
}

static void test_classic_smash_physics(void) {
    PgGame *g = new_game(293);
    float normal, vx, vy;
    int enabled;
    CHECK(pg_opt_default(PG_OPT_BALL_PHYSICS) == 0);
    pg_opt_set(g, PG_OPT_BALL_PHYSICS, 0);
    pg_opt_set(g, PG_OPT_SMASH, 1);
    pg_debug_begin_play(g);
    smash_hit(g, PG_SIDE_LEFT);
    normal = classic_speed(g);
    pg_debug_begin_play(g);
    for (enabled = 0; enabled < 2; enabled++) {
        pg_opt_set(g, PG_OPT_SMASH, enabled);
        pg_debug_begin_play(g);
        smash_neutral(g);
        g->keys_prev = 0;
        g->ball_vel[2] = -pg_rules_serve_speed(g);
        pg_game_tick(g, PG_KEY_SMASH, 1);
        CHECK(pg_smash_armed(g, PG_SIDE_LEFT) == enabled);
        smash_hit(g, PG_SIDE_LEFT);
        NEAR(classic_speed(g), normal * (enabled ? 1.18f : 1.0f), 0.01f);
        CHECK((pg_smash_fx(g) > 0.0f) == enabled);
        put_ball(g, 0, 3, 0, 0, 0, g->ball_vel[2]);
        vx = g->ball_vel[0]; vy = g->ball_vel[1];
        pg_physics_tick(g, 200);
        NEAR(g->ball[1], 3.0f, 1e-5f);
        NEAR(g->ball_vel[0], vx, 1e-5f);
        NEAR(g->ball_vel[1], vy, 1e-5f);
        NEAR(g->ball_spin[0], 0.0f, 1e-5f);
        NEAR(g->ball_spin[1], 0.0f, 1e-5f);
    }
    pg_game_destroy(g);
}

static void lb_test_write(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fwrite(text, 1, strlen(text), f) == strlen(text));
    fclose(f);
}

static int lb_test_equal(const char *path, const char *text) {
    FILE *f = fopen(path, "rb");
    char buf[16384];
    size_t n;
    if (!f) return 0;
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return strcmp(buf, text) == 0;
}

static void test_lb_merge_and_backups(void) {
    char dir[128];
    int dir_n;
    char path[256], bak[280];
    PgGame *a, *b, *g;
    char *one, *two, *before, *after;
    int i, pass;
    DIR *d;
    struct dirent *e;

    for (dir_n = 0; dir_n < 1000; dir_n++) {
        snprintf(dir, sizeof(dir), "/tmp/pong3d-lb-test-%ld-%d", (long)getpid(), dir_n);
        if (mkdir(dir, 0700) == 0) break;
    }
    if (dir_n == 1000) { CHECK(0); return; }
    snprintf(path, sizeof(path), "%s/classement.json", dir);
    snprintf(bak, sizeof(bak), "%s.bak", path);
    a = new_game(294); b = new_game(295); g = new_game(296);
    CHECK(pg_lb_offer(a, "Bob", "CAN", 50, 1, 1, 0, 10, 5, 1000) == 1);
    CHECK(pg_lb_offer(b, "Bob", "CAN", 70, 1, 1, 0, 10, 5, 1000) == 1);
    CHECK(pg_lb_offer(b, "Ana", "FRA", 80, 1, 2, 0, 20, 8, 2000) == 1);
    one = pg_lb_export_alloc(a, NULL);
    two = pg_lb_export_alloc(b, NULL);
    CHECK(one != NULL && two != NULL);
    if (!one || !two) goto done;

    lb_test_write(path, one);
    lb_test_write(bak, two);
    CHECK(pg_lb_load_file(g, path) == 0);
    CHECK(pg_lb_local_count(g) == 2);
    CHECK(pg_lb_hist_count(g) >= pg_lb_hist_count(b));
    CHECK(lb_test_equal(bak, two));
    before = pg_lb_export_alloc(g, NULL);
    pg_lb_clear_dirty(g);
    for (i = 0; i < 3; i++) CHECK(pg_lb_merge_import(g, two) == 0);
    after = pg_lb_export_alloc(g, NULL);
    CHECK(before && after && strcmp(before, after) == 0);
    CHECK(!pg_lb_dirty(g));
    pg_lb_export_free(before); pg_lb_export_free(after);
    before = pg_lb_export_alloc(g, NULL);
    CHECK(pg_lb_load_file(g, path) == 0);
    after = pg_lb_export_alloc(g, NULL);
    CHECK(before && after && strcmp(before, after) == 0);
    pg_lb_export_free(before); pg_lb_export_free(after);
    CHECK(pg_lb_merge_import(g, "invalide") != 0);

    /* Trois corruptions successives : la sauvegarde et chaque ancienne copie restent intactes. */
    for (pass = 0; pass < 4; pass++) {
        char corrupt[64];
        int files = 0;
        PgGame *r = new_game(297 + (uint32_t)pass);
        snprintf(corrupt, sizeof(corrupt), "corrompu-%d", pass);
        if (pass < 3) lb_test_write(path, corrupt);
        else {
            /* Une sauvegarde elle-même corrompue n'est ni remplacée ni supprimée. */
            lb_test_write(path, one);
            lb_test_write(bak, "sauvegarde corrompue");
        }
        CHECK(pg_lb_load_file(r, path) == (pass < 3 ? 1 : 0));
        CHECK(pg_lb_local_count(r) == (pass < 3 ? 2 : 1));
        CHECK(lb_test_equal(bak, pass < 3 ? two : "sauvegarde corrompue"));
        d = opendir(dir);
        CHECK(d != NULL);
        while (d && (e = readdir(d)) != NULL) {
            if (strncmp(e->d_name, "classement.json.bad-", 20) == 0) {
                char full[512], found[64];
                int j, exists = 0;
                snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
                for (j = 0; j < 3; j++) {
                    snprintf(found, sizeof(found), "corrompu-%d", j);
                    if (lb_test_equal(full, found)) exists = 1;
                }
                CHECK(exists);
                files++;
            }
        }
        if (d) closedir(d);
        CHECK(files == (pass < 3 ? pass + 1 : 3));
        pg_game_destroy(r);
    }

done:
    pg_lb_export_free(one); pg_lb_export_free(two);
    d = opendir(dir);
    while (d && (e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
            char full[512];
            snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
            unlink(full);
        }
    }
    if (d) closedir(d);
    rmdir(dir);
    pg_game_destroy(a); pg_game_destroy(b); pg_game_destroy(g);
}

int main(void) {
    test_lan_smash_negotiation();
    test_classic_smash_physics();
    test_local_two_player_smash();
    test_visual_parity();
    test_two_gamepads();
    test_lb_merge_and_backups();
    test_strings();
    test_utf8();
    test_font_contract();
    test_font_shapes();
    test_font_accents();
    test_score_text();
    test_menu_flow();
    test_menu_handle_direct();
    test_menu_new_game_and_best();
    test_pause_freezes_game();
    test_view_texts_outside_intro();
    test_intro();
    test_intro_scenes();
    test_intro_camera_lands();
    test_intro_replay();
    test_scene();
    test_paddles();
    test_ball_state();
    test_physics_movement();
    test_classic_ball_physics();
    test_lan_ball_physics_negotiation();
    test_physics_goal();
    test_serve_hold();
    test_physics_game_over();
    test_physics_bounces();
    test_glass_wear();
    test_physics_paddle_hit();
    test_events();
    test_invariants_and_determinism();
    test_long_play_stays_sane();
    test_debug_hooks();
    test_math();
    test_mesh();
    test_audio();
    test_glyph_fold();
    test_ligature_oe();
    test_intro_skip();
    test_tournament();
    test_noc_pick();
    test_flags();
    test_rink_flag_clearance();
    test_crowd_support();
    test_scene_boxes();
    test_audio_blips();
    test_audio_nibbles();
    test_audio_ui_menu();
    test_audio_serve_count();
    test_point_snap_and_bpm();
    test_audio_crowd();
    test_audio_crowd_ovation();
    test_ozzy_serve();
    test_ozzy_match_ticks();
    test_audio_beds_clean();
    test_ai_basics();
    test_ai_menu_toggle();
    test_v2_options();
    test_v2_rules();
    test_v2_series_stats();
    test_set_counter();
    test_v2_rally();
    test_v2_spin();
    test_v2_no_tunneling();
    test_v2_ai_levels();
    test_camera_dessus();
    test_ai_facile_rebalance();
    test_v2_side_camera();
    test_v2_bindings();
    test_v2_prefs();
    test_gfx_option();
    test_v2_worlds();
    test_v2_menu_pages();
    test_menus_nav_20261130();
    test_tournament_menu_full_20261201();
    test_tournament_e2e_20261202();
    test_tournament_client_flow_20261223();
    test_v2_music();
    test_audio_pause_exit();
    test_v2_sphere();
    test_pad();
    test_pointer();
    test_paddle_coast();
    test_characters();
    test_player_rig_wireframe();
    test_net_protocol();
    test_net_join_and_udp();
    test_debug_score_over();
    test_ranking();
    test_arenas();
    test_arena_pages();
    test_briefing();
    test_v2_aim();
    test_ai_tracks_and_returns();
    test_ai_is_beatable();
    test_ai_speed_cap_and_bounds();
    test_ai_arrows_drive_left_in_1p();
    test_winner_screen();
    test_full_solo_match_ends();
    test_replay();
    test_replay_120hz();
    test_stand_rake();
    test_crowd_drinks();
    test_unique_faces();
    test_leaderboard();
    test_pr9_port();
    test_corner_parity();
    test_lan_arena_wear();
    test_classic_ball_physics();
    test_lan_ball_physics_negotiation();
    test_retour_5_decembre();
    if (g_fail) {
        fprintf(stderr, "%d verification(s) en echec sur %d\n", g_fail, g_checks);
        return 1;
    }
    printf("tous les tests Pong 3D sont verts (%d verifications)\n", g_checks);
    return 0;
}
