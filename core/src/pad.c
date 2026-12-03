/* Intégration v2 (Master-Bait) — manette et souris.
 * Le client lit l'état brut (GameController, NSEvent) ; ici on le traduit en
 * actions PG_KEY_*, pour que clavier, manette et souris passent par le même chemin. */
#include "internal.h"

#include <math.h>

uint32_t pg_pad_mask(const PgGame *g, float sx, float sy, unsigned b) {
    uint32_t m = 0;
    if (!g) return 0;
    if (g->bind_capture >= 0) return 0; /* jamais pendant une réassignation */
    if (!isfinite(sx)) sx = 0.0f;
    if (!isfinite(sy)) sy = 0.0f;
    if ((b & PG_PAD_LEFT) || sx < -PG_PAD_DEADZONE) m |= PG_KEY_P1_LEFT;
    if ((b & PG_PAD_RIGHT) || sx > PG_PAD_DEADZONE) m |= PG_KEY_P1_RIGHT;
    if ((b & PG_PAD_UP) || sy > PG_PAD_DEADZONE) m |= PG_KEY_P1_UP;
    if ((b & PG_PAD_DOWN) || sy < -PG_PAD_DEADZONE) m |= PG_KEY_P1_DOWN;
    if ((m & PG_KEY_P1_LEFT) && (m & PG_KEY_P1_RIGHT)) m &= ~(uint32_t)(PG_KEY_P1_LEFT | PG_KEY_P1_RIGHT);
    if ((m & PG_KEY_P1_UP) && (m & PG_KEY_P1_DOWN)) m &= ~(uint32_t)(PG_KEY_P1_UP | PG_KEY_P1_DOWN);
    if (b & PG_PAD_A) {
        int on_bind = g->phase == PG_PHASE_TITLE && pg_menu_kind(g, pg_menu_cursor(g)) == PG_ITEM_BIND;
        if (!on_bind) m |= PG_KEY_OK;
    }
    if (b & PG_PAD_B) m |= PG_KEY_BACK;
    if (b & PG_PAD_MENU) m |= PG_KEY_PAUSE;
    if (m || (b & 0x7Fu)) m |= PG_KEY_ANY;
    return m;
}

int pg_human_side(const PgGame *g) {
    if (!g) return PG_SIDE_LEFT;
    return g->players == 1 ? pg_opt_get(g, PG_OPT_SIDE) : PG_SIDE_LEFT;
}

void pg_pointer_set(PgGame *g, int on, float x, float y) {
    if (!g) return;
    if (!on || !isfinite(x) || !isfinite(y)) {
        g->ptr_on = 0;
        return;
    }
    g->ptr_on = 1;
    g->ptr_x = x;
    g->ptr_y = y;
}

int pg_pointer_active(const PgGame *g) { return g ? g->ptr_on : 0; }

int pg_menu_set_cursor(PgGame *g, int i) {
    int prev;
    if (!g || g->phase != PG_PHASE_TITLE || g->bind_capture >= 0) return 0;
    if (i < 0 || i >= pg_menu_count(g)) return 0;
    prev = g->menu_cursor;
    g->menu_cursor = i;
    if (i != prev) pg_audio_ui(g, PG_AUD_MENU_MOVE);
    return 1;
}
