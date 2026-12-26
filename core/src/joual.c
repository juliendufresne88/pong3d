/* Easter egg : séquence de lettres SERPENT ou JOUAL. */
#include "pg_joual.h"
#include "pg_succes.h"

#include <string.h>

static int g_on;
static char g_buf[8];
static int g_n;

void pg_joual_reset(void) {
    g_on = 0;
    g_n = 0;
    g_buf[0] = 0;
}

int pg_joual_actif(void) { return g_on; }

void pg_joual_set(int on) {
    g_on = on ? 1 : 0;
    if (g_on) pg_succes_note_joual();
}

const char *pg_joual_bandeau(void) {
    return g_on ? "JOUAL EN FEU — commentateur de taverne" : "";
}

static int finit_par(const char *mot) {
    int m = (int)strlen(mot);
    if (g_n < m) return 0;
    return memcmp(g_buf + (g_n - m), mot, (size_t)m) == 0;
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
    return 0;
}
