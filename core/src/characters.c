/* Généré par tools/gen_characters.py — ne pas éditer à la main.
 * Source : design/characters/characters.json (30 personnages).
 * Personnages fictifs ; traits visuels indépendants de l'origine du nom. */
#include "internal.h"
#include <stdio.h>
#include <string.h>

static const PgCharInfo kChars[PG_CHAR_COUNT] = {
    {
        1, "Wyatt Calloway", "Wyatt", "Calloway", "Western US",
        "stiff robotic", "gritted strain", "turnaround backhand", "cardigan & scarf",
        "Ouest", "États-Unis", "US", "01-Wyatt-Calloway.png",
        { 1.010f, 0.510f, 0.300f, 0.108f, 0.079f, 1.330f },
        "fedora", "long", "round", "full", 1,
        1, -0.600f,
        0x9D7BFF, 0x00F0FF, 0x860AD8
    },
    {
        2, "Jolene Brightwater", "Jolene", "Brightwater", "Western US",
        "wide-legged rolling", "worried wince", "sidestep shuffle", "cardigan & scarf",
        "Ouest", "États-Unis", "US", "02-Jolene-Brightwater.png",
        { 0.970f, 0.440f, 0.260f, 0.113f, 0.079f, 0.850f },
        "bowler", "long", "shades", "none", 1,
        0, 0.550f,
        0xFF5E5E, 0x00F0FF, 0xDB4CFF
    },
    {
        3, "Tanner Quill", "Tanner", "Quill", "Western US",
        "shuffling quick-feet", "serene calm", "forward block", "tuxedo & bow tie",
        "Ouest", "États-Unis", "US", "03-Tanner-Quill.png",
        { 0.900f, 0.500f, 0.300f, 0.127f, 0.077f, 1.180f },
        "none", "bun", "square", "goatee", 1,
        0, 0.200f,
        0xB6FF00, 0x00F0FF, 0x0CFF0C
    },
    {
        4, "Sierra Maddox", "Sierra", "Maddox", "Western US",
        "wide-legged rolling", "proud chin-up", "overhead smash", "track jacket",
        "Ouest", "États-Unis", "US", "04-Sierra-Maddox.png",
        { 1.030f, 0.520f, 0.280f, 0.106f, 0.076f, 1.090f },
        "flat cap", "short", "none", "full", 0,
        1, 0.540f,
        0x00F0FF, 0xFF2BD6, 0xD89C41
    },
    {
        5, "Prescott Delaney", "Prescott", "Delaney", "Eastern US",
        "pigeon-toed scurry", "suspicious squint", "ready crouch", "tuxedo & bow tie",
        "Est", "États-Unis", "US", "05-Prescott-Delaney.png",
        { 0.980f, 0.470f, 0.280f, 0.103f, 0.061f, 1.320f },
        "none", "bald", "none", "goatee", 0,
        0, 0.430f,
        0xFFB000, 0xB388FF, 0xFFFF0C
    },
    {
        6, "Lorraine Fitzgerald-Pike", "Lorraine", "Fitzgerald-Pike", "Eastern US",
        "bouncy on toes", "serene calm", "serve toss", "vest & suspenders",
        "Est", "États-Unis", "US", "06-Lorraine-Fitzgerald-Pike.png",
        { 1.010f, 0.490f, 0.260f, 0.116f, 0.062f, 1.160f },
        "fedora", "short", "square", "mustache", 0,
        1, -0.620f,
        0xB6FF00, 0x00F0FF, 0xFF934C
    },
    {
        7, "Winston Abernathy", "Winston", "Abernathy", "Eastern US",
        "shuffling quick-feet", "shocked O", "forward block", "bomber jacket",
        "Est", "États-Unis", "US", "07-Winston-Abernathy.png",
        { 1.010f, 0.460f, 0.280f, 0.111f, 0.077f, 1.010f },
        "headband", "bald", "round", "full", 0,
        0, 0.320f,
        0xB6FF00, 0xFFE600, 0xD80A5D
    },
    {
        8, "Dominic Kowalczyk", "Dominic", "Kowalczyk", "Eastern US",
        "wide-legged rolling", "goofy laugh", "sidestep shuffle", "suit with vest",
        "Est", "États-Unis", "US", "08-Dominic-Kowalczyk.png",
        { 0.980f, 0.480f, 0.300f, 0.111f, 0.064f, 0.850f },
        "bowler", "short", "none", "full", 0,
        0, -0.730f,
        0xFF5E5E, 0xFF6B9A, 0xFF4CFF
    },
    {
        9, "Itzel Montoya", "Itzel", "Montoya", "Mexican",
        "springy knees", "goofy laugh", "crosscourt drive", "double-breasted suit",
        "Mexique", "Mexique", "MX", "09-Itzel-Montoya.png",
        { 0.930f, 0.490f, 0.300f, 0.112f, 0.060f, 1.190f },
        "none", "bun", "shades", "none", 0,
        0, -0.210f,
        0x7DF9FF, 0xFF2BD6, 0x6D0CFF
    },
    {
        10, "Rodrigo Valdivia", "Rodrigo", "Valdivia", "Mexican",
        "long loping stride", "gritted strain", "lob scoop", "suit with vest",
        "Mexique", "Mexique", "MX", "10-Rodrigo-Valdivia.png",
        { 1.050f, 0.460f, 0.310f, 0.120f, 0.074f, 0.900f },
        "cap", "short", "round", "goatee", 0,
        1, 0.250f,
        0x7DF9FF, 0xFF2BD6, 0x5F41D8
    },
    {
        11, "Ximena Carrillo", "Ximena", "Carrillo", "Mexican",
        "wide-legged rolling", "beaming grin", "ready crouch", "long coat",
        "Mexique", "Mexique", "MX", "11-Ximena-Carrillo.png",
        { 0.900f, 0.520f, 0.320f, 0.100f, 0.079f, 0.830f },
        "none", "spiky", "none", "none", 0,
        0, 0.340f,
        0x2BFFA0, 0x6DFFB0, 0x0CFF6D
    },
    {
        12, "Emiliano Barragán", "Emiliano", "Barragán", "Mexican",
        "tiptoe glide", "playful wink", "backhand flick", "business suit",
        "Mexique", "Mexique", "MX", "12-Emiliano-Barragan.png",
        { 1.000f, 0.500f, 0.260f, 0.106f, 0.071f, 1.130f },
        "cap", "short", "shades", "mustache", 0,
        1, 0.720f,
        0xFF5E5E, 0xFF2BD6, 0x4C93FF
    },
    {
        13, "Citlali Ibarra", "Citlali", "Ibarra", "Mexican",
        "stalking low", "cheeky pout", "topspin brush", "tuxedo & bow tie",
        "Mexique", "Mexique", "MX", "13-Citlali-Ibarra.png",
        { 1.020f, 0.480f, 0.260f, 0.118f, 0.064f, 1.330f },
        "visor", "ponytail", "round", "goatee", 0,
        0, 0.270f,
        0x00F0FF, 0xB388FF, 0x0AD886
    },
    {
        14, "Yelena Voronova", "Yelena", "Voronova", "Russian",
        "long loping stride", "stoic determination", "forehand loop", "business suit",
        "Russie", "Russie", "RU", "14-Yelena-Voronova.png",
        { 1.060f, 0.450f, 0.270f, 0.091f, 0.069f, 1.130f },
        "visor", "short", "square", "goatee", 1,
        0, 0.290f,
        0x9D7BFF, 0xB388FF, 0xB7FF4C
    },
    {
        15, "Dmitri Kovalev", "Dmitri", "Kovalev", "Russian",
        "tiptoe glide", "cocked brow", "topspin brush", "long coat",
        "Russie", "Russie", "RU", "15-Dmitri-Kovalev.png",
        { 0.940f, 0.450f, 0.300f, 0.116f, 0.079f, 1.180f },
        "visor", "bald", "none", "none", 1,
        0, 0.310f,
        0xFF5E5E, 0x00F0FF, 0x0C9EFF
    },
    {
        16, "Tatyana Belova", "Tatyana", "Belova", "Russian",
        "springy knees", "sly smirk", "fishing return", "vest & suspenders",
        "Russie", "Russie", "RU", "16-Tatyana-Belova.png",
        { 1.050f, 0.490f, 0.320f, 0.112f, 0.072f, 1.330f },
        "visor", "short", "shades", "mustache", 0,
        0, -0.530f,
        0xFFB000, 0xFF8A00, 0xD8419C
    },
    {
        17, "Anatoly Sokolov", "Anatoly", "Sokolov", "Russian",
        "stiff robotic", "icy sneer", "forehand loop", "hoodie",
        "Russie", "Russie", "RU", "17-Anatoly-Sokolov.png",
        { 0.910f, 0.460f, 0.300f, 0.096f, 0.074f, 1.280f },
        "headband", "short", "shades", "none", 0,
        1, 0.430f,
        0x2BFFA0, 0x6DFFB0, 0xFF0C3D
    },
    {
        18, "Mirra Zhdanova", "Mirra", "Zhdanova", "Russian",
        "heavy marching", "beaming grin", "jump smash", "track jacket",
        "Russie", "Russie", "RU", "18-Mirra-Zhdanova.png",
        { 1.030f, 0.520f, 0.310f, 0.102f, 0.061f, 1.030f },
        "none", "short", "shades", "mustache", 0,
        1, -0.200f,
        0xFF5E5E, 0x6DFFB0, 0x4CFF70
    },
    {
        19, "Hartley Pemberton", "Hartley", "Pemberton", "Canadian",
        "stiff robotic", "deadpan", "chop backspin", "hoodie",
        "Canada", "Canada", "CA", "19-Hartley-Pemberton.png",
        { 1.020f, 0.450f, 0.310f, 0.130f, 0.058f, 0.920f },
        "none", "spiky", "shades", "none", 0,
        1, -0.730f,
        0xFF2BD6, 0xFFE600, 0x0AD8D8
    },
    {
        20, "Aisling Bannerman", "Aisling", "Bannerman", "Canadian",
        "wide-legged rolling", "stoic determination", "crosscourt drive", "bomber jacket",
        "Canada", "Canada", "CA", "20-Aisling-Bannerman.png",
        { 0.920f, 0.480f, 0.300f, 0.102f, 0.074f, 1.160f },
        "beanie", "short", "round", "goatee", 0,
        1, 0.260f,
        0x00F0FF, 0xFF6B9A, 0x4CDBFF
    },
    {
        21, "Lachlan Whitcombe", "Lachlan", "Whitcombe", "Canadian",
        "springy knees", "fierce glare", "overhead smash", "hoodie",
        "Canada", "Canada", "CA", "21-Lachlan-Whitcombe.png",
        { 1.000f, 0.480f, 0.290f, 0.122f, 0.078f, 1.340f },
        "beanie", "short", "none", "none", 0,
        1, -0.460f,
        0x00F0FF, 0xFF6B9A, 0x0CFFCE
    },
    {
        22, "Priya Sandhu-Whitlock", "Priya", "Sandhu-Whitlock", "Canadian",
        "slouched & loose", "deadpan", "lunge reach", "double-breasted suit",
        "Canada", "Canada", "CA", "22-Priya-Sandhu-Whitlock.png",
        { 0.960f, 0.470f, 0.280f, 0.096f, 0.071f, 0.870f },
        "fedora", "long", "none", "full", 0,
        1, -0.360f,
        0x2BFFA0, 0xFF2BD6, 0x415FD8
    },
    {
        23, "Étienne Lavoie", "Étienne", "Lavoie", "Québécois",
        "stalking low", "wide-eyed delight", "lob scoop", "suit with vest",
        "Québec", "Canada", "CA", "23-Etienne-Lavoie.png",
        { 0.990f, 0.460f, 0.290f, 0.123f, 0.078f, 0.990f },
        "cap", "long", "round", "none", 0,
        1, 0.410f,
        0xFF5E5E, 0xFFE600, 0x0C0CFF
    },
    {
        24, "Mélodie Bouchard", "Mélodie", "Bouchard", "Québécois",
        "wide-legged rolling", "sly smirk", "lunge reach", "long coat",
        "Québec", "Canada", "CA", "24-Melodie-Bouchard.png",
        { 1.050f, 0.510f, 0.320f, 0.106f, 0.062f, 1.240f },
        "headband", "short", "square", "goatee", 0,
        1, -0.410f,
        0xFF5E5E, 0xFF6B9A, 0xFFDB4C
    },
    {
        25, "Gaëlle Desrosiers", "Gaëlle", "Desrosiers", "Québécois",
        "slouched & loose", "wide-eyed delight", "fishing return", "vest & suspenders",
        "Québec", "Canada", "CA", "25-Gaelle-Desrosiers.png",
        { 0.920f, 0.460f, 0.320f, 0.101f, 0.070f, 0.950f },
        "beanie", "long", "round", "none", 0,
        0, 0.160f,
        0xFF5E5E, 0xB388FF, 0xD8340A
    },
    {
        26, "Thibault Fortin", "Thibault", "Fortin", "Québécois",
        "long loping stride", "cheeky pout", "serve toss", "double-breasted suit",
        "Québec", "Canada", "CA", "26-Thibault-Fortin.png",
        { 0.970f, 0.450f, 0.310f, 0.110f, 0.073f, 1.150f },
        "none", "bun", "square", "none", 0,
        1, 0.580f,
        0x00F0FF, 0xFFE600, 0xFF4C4C
    },
    {
        27, "Brynn Kowalchuk", "Brynn", "Kowalchuk", "Western Canadian",
        "heavy marching", "tongue-out focus", "turnaround backhand", "business suit",
        "Ouest canadien", "Canada", "CA", "27-Brynn-Kowalchuk.png",
        { 0.990f, 0.460f, 0.280f, 0.116f, 0.067f, 1.230f },
        "fedora", "short", "none", "none", 0,
        0, 0.350f,
        0xFFB000, 0xFF6B9A, 0x6DFF0C
    },
    {
        28, "Callum Ashdown", "Callum", "Ashdown", "Western Canadian",
        "bouncy on toes", "dreamy half-smile", "backhand flick", "track jacket",
        "Ouest canadien", "Canada", "CA", "28-Callum-Ashdown.png",
        { 0.970f, 0.460f, 0.300f, 0.093f, 0.073f, 1.100f },
        "cap", "bald", "round", "none", 0,
        1, -0.570f,
        0xFF2BD6, 0x6DFFB0, 0xD841BA
    },
    {
        29, "Tamsin Redfern", "Tamsin", "Redfern", "Western Canadian",
        "bouncy on toes", "dreamy half-smile", "jump smash", "bomber jacket",
        "Ouest canadien", "Canada", "CA", "29-Tamsin-Redfern.png",
        { 0.970f, 0.490f, 0.300f, 0.095f, 0.059f, 1.320f },
        "beanie", "short", "square", "mustache", 0,
        1, 0.510f,
        0x7DF9FF, 0xFF8A00, 0x3DFF0C
    },
    {
        30, "Marguerite Strand", "Marguerite", "Strand", "Western Canadian",
        "ramrod upright", "battle yell", "chop backspin", "cardigan & scarf",
        "Ouest canadien", "Canada", "CA", "30-Marguerite-Strand.png",
        { 1.040f, 0.520f, 0.260f, 0.110f, 0.058f, 1.240f },
        "fedora", "short", "round", "none", 1,
        0, 0.330f,
        0x00F0FF, 0xFF6B9A, 0xDBFF4C
    },
};

int pg_char_count(void) { return PG_CHAR_COUNT; }

const PgCharInfo *pg_char_get(int index) {
    if (index < 0 || index >= PG_CHAR_COUNT) return NULL;
    return &kChars[index];
}

const char *pg_char_name(int index) {
    const PgCharInfo *c = pg_char_get(index);
    return c ? c->name : "";
}

void pg_char_rgb(unsigned hex, float out[3]) {
    if (!out) return;
    out[0] = ((hex >> 16) & 0xFFu) / 255.0f;
    out[1] = ((hex >> 8) & 0xFFu) / 255.0f;
    out[2] = (hex & 0xFFu) / 255.0f;
}

int pg_char_id(const PgGame *g, int side) {
    if (!g) return 0;
    if (side == PG_SIDE_RIGHT) return g->char_id[1];
    return g->char_id[0];
}

int pg_char_cursor(const PgGame *g) { return g ? g->char_cursor : 0; }
int pg_char_picking(const PgGame *g) { return g ? g->char_pick : 0; }

int pg_char_set_cursor(PgGame *g, int i) {
    if (!g) return 0;
    if (i < 0) i = 0;
    if (i > PG_CHAR_RANDOM) i = PG_CHAR_RANDOM;
    g->char_cursor = i;
    return 1;
}

void pg_char_set(PgGame *g, int side, int index) {
    int s;
    if (!g) return;
    if (index < 0) index = 0;
    if (index >= PG_CHAR_COUNT) index = index % PG_CHAR_COUNT;
    s = (side == PG_SIDE_RIGHT) ? 1 : 0;
    g->char_id[s] = index;
    g->prefs_dirty = 1;
}

static int pg_char_roll(PgGame *g, int avoid) {
    int i, n = PG_CHAR_COUNT;
    uint32_t r = pg_rng(g) % (uint32_t)n;
    i = (int)r;
    if (avoid >= 0 && n > 1 && i == avoid) i = (i + 1) % n;
    return i;
}

void pg_char_begin_select(PgGame *g) {
    if (!g) return;
    g->phase = PG_PHASE_SELECT;
    g->char_pick = 0;
    g->char_cursor = g->char_id[0];
    if (g->char_cursor < 0 || g->char_cursor >= PG_CHAR_COUNT) g->char_cursor = 0;
}

static void pg_char_start_match(PgGame *g) {
    if (g->players == 1) {
        int ai = (pg_opt_get(g, PG_OPT_SIDE) == PG_SIDE_LEFT) ? 1 : 0;
        int hum = 1 - ai;
        g->char_id[ai] = pg_char_roll(g, g->char_id[hum]);
    }
    pg_arena_begin_pick(g);
}

int pg_char_confirm(PgGame *g) {
    int pick, id;
    if (!g || g->phase != PG_PHASE_SELECT) return 0;
    pick = g->char_pick;
    if (pick < 0) pick = 0;
    if (pick > 1) pick = 1;
    if (g->char_cursor == PG_CHAR_RANDOM) id = pg_char_roll(g, -1);
    else id = g->char_cursor;
    if (id < 0 || id >= PG_CHAR_COUNT) id = 0;
    g->char_id[pick] = id;
    g->prefs_dirty = 1;
    if (g->players == 2 && pick == 0) {
        g->char_pick = 1;
        g->char_cursor = g->char_id[1];
        if (g->char_cursor < 0 || g->char_cursor >= PG_CHAR_COUNT) g->char_cursor = 0;
        return 1;
    }
    pg_char_start_match(g);
    return 2;
}

int pg_char_handle(PgGame *g, uint32_t edges) {
    int cols = 6, max = PG_CHAR_RANDOM, c, c0;
    if (!g || g->phase != PG_PHASE_SELECT || edges == 0) return 0;
    if (edges & PG_KEY_BACK) {
        g->phase = PG_PHASE_TITLE;
        g->menu_page = PG_PAGE_MAIN;
        g->menu_cursor = 0;
        pg_audio_ui(g, PG_AUD_MENU_BACK);
        return 1;
    }
    c0 = g->char_cursor;
    c = g->char_cursor;
    if (edges & (PG_KEY_P1_LEFT | PG_KEY_P2_LEFT)) c = (c == 0) ? max : c - 1;
    if (edges & (PG_KEY_P1_RIGHT | PG_KEY_P2_RIGHT)) c = (c == max) ? 0 : c + 1;
    if (edges & (PG_KEY_P1_UP | PG_KEY_P2_UP)) {
        if (c >= cols) c -= cols;
        else if (c == max) c = 24; /* dernière rangée */
    }
    if (edges & (PG_KEY_P1_DOWN | PG_KEY_P2_DOWN)) {
        if (c == max) c = 0;
        else if (c + cols <= max) c += cols;
        else c = max;
    }
    if (c < 0) c = 0;
    if (c > max) c = max;
    g->char_cursor = c;
    if (edges & PG_KEY_OK) {
        int r = pg_char_confirm(g);
        if (r) pg_audio_ui(g, PG_AUD_MENU_OK);
        return r;
    }
    if (g->char_cursor != c0) pg_audio_ui(g, PG_AUD_MENU_MOVE);
    return 1;
}

int pg_debug_cycle_chars(PgGame *g, int *unique_names, int *unique_colors) {
    int i, j, un = 0, uc = 0;
    unsigned seen_col[PG_CHAR_COUNT];
    const char *seen_nm[PG_CHAR_COUNT];
    if (unique_names) *unique_names = 0;
    if (unique_colors) *unique_colors = 0;
    if (!g) return 0;
    for (i = 0; i < PG_CHAR_COUNT; i++) {
        const PgCharInfo *c = pg_char_get(i);
        int ok_n = 1, ok_c = 1;
        if (!c || c->id != i + 1 || !c->name || !c->name[0]) return i;
        pg_char_set(g, PG_SIDE_LEFT, i);
        if (pg_char_id(g, PG_SIDE_LEFT) != i) return i;
        for (j = 0; j < un; j++) if (strcmp(seen_nm[j], c->name) == 0) ok_n = 0;
        for (j = 0; j < uc; j++) if (seen_col[j] == c->paddle_hex) ok_c = 0;
        if (ok_n) seen_nm[un++] = c->name;
        if (ok_c) seen_col[uc++] = c->paddle_hex;
    }
    if (unique_names) *unique_names = un;
    if (unique_colors) *unique_colors = uc;
    return PG_CHAR_COUNT;
}

