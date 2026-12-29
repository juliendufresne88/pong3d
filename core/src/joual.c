/* Easter egg : séquence de lettres SERPENT ou JOUAL.
 * Lot 2 : CABANE et OZZY allument un bandeau farfelu, sans toucher au joual. */
#include "pg_joual.h"
#include "pg_succes.h"

#include <string.h>

#define PG_JOUAL_EGG_HOLD 3.6f /* même durée que le toast de succès */

static int g_on;
static int g_egg; /* 0 aucun, 1 cabane, 2 ozzy */
static float g_egg_t;
static char g_buf[8];
static int g_n;

void pg_joual_reset(void) {
    g_on = 0;
    g_egg = 0;
    g_egg_t = 0.0f;
    g_n = 0;
    g_buf[0] = 0;
}

int pg_joual_actif(void) { return g_on; }

void pg_joual_set(int on) {
    g_on = on ? 1 : 0;
    if (g_on) pg_succes_note_joual();
}

void pg_joual_tick(float dt) {
    if (dt < 0.0f) dt = 0.0f;
    if (g_egg_t > 0.0f) {
        g_egg_t -= dt;
        if (g_egg_t <= 0.0f) {
            g_egg_t = 0.0f;
            g_egg = 0;
        }
    }
}

const char *pg_joual_bandeau(void) {
    /* File simple : le bandeau farfelu passe devant JOUAL le temps de son affichage. */
    if (g_egg == 1 && g_egg_t > 0.0f) return "CABANE À SUCRE : sirop sur la table, gang !";
    if (g_egg == 2 && g_egg_t > 0.0f) return "OZZY A FAIM : le serpent demande un biscuit !";
    if (g_on) return "JOUAL EN FEU — commentateur de taverne";
    return "";
}

static int finit_par(const char *mot) {
    int m = (int)strlen(mot);
    if (g_n < m) return 0;
    return memcmp(g_buf + (g_n - m), mot, (size_t)m) == 0;
}

static void allumer_egg(int egg) {
    if (g_egg == egg && g_egg_t > 0.0f) {
        g_egg = 0;
        g_egg_t = 0.0f;
        return;
    }
    g_egg = egg;
    g_egg_t = PG_JOUAL_EGG_HOLD;
}

int pg_joual_feed(int ch) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < 'A' || ch > 'Z') return 0;
    if (g_n < 7) {
        g_buf[g_n++] = (char)ch;
    } else {
        memmove(g_buf, g_buf + 1, 6);
        g_buf[6] = (char)ch;
        g_n = 7;
    }
    g_buf[g_n] = 0;
    if (finit_par("SERPENT") || finit_par("JOUAL")) {
        g_on = !g_on;
        g_n = 0;
        g_buf[0] = 0;
        if (g_on) pg_succes_note_joual();
        return 1;
    }
    if (finit_par("CABANE")) {
        allumer_egg(1);
        g_n = 0;
        g_buf[0] = 0;
        return 1;
    }
    if (finit_par("OZZY")) {
        allumer_egg(2);
        g_n = 0;
        g_buf[0] = 0;
        return 1;
    }
    return 0;
}
