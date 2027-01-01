#ifndef PG_PAD_PLAYERS_H
#define PG_PAD_PLAYERS_H
#include "pong3d.h"

static inline int pg_pad_local_two(const PgGame *g) {
    return g && pg_players(g) == 2 && pg_net_role(g) == PG_NET_OFF;
}

/* slot : ordre parmi les manettes branchées. Hors local à deux, seule la première est lue. */
static inline uint32_t pg_pad_slot_mask(const PgGame *g, int slot, float sx, float sy, unsigned b, int smash) {
    uint32_t m;
    PgView v;
    if (!g) return 0;
    m = pg_pad_mask(g, sx, sy, b);
    if (slot == 1 && pg_pad_local_two(g)) {
        pg_view(g, &v);
        if (v.phase == PG_PHASE_PLAY) {
            m = (m & ~(uint32_t)0x0F) | ((m & (uint32_t)0x0F) << 4);
            if (m & PG_KEY_OK) {
                m &= ~(uint32_t)PG_KEY_OK;
                if (pg_opt_get(g, PG_OPT_SMASH)) m |= (uint32_t)PG_KEY_P2_SMASH;
            }
        }
        if (smash) m |= (uint32_t)PG_KEY_P2_SMASH;
        return m;
    }
    if (smash) m |= (uint32_t)PG_KEY_SMASH;
    return m;
}
#endif
