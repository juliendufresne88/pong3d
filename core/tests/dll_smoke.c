/* Charge le cœur en bibliothèque partagée et vérifie trois symboles
 * que le client Windows omettait quand il compilait un sous-ensemble
 * de sources : l'intro, le tournoi, le CNO. */
#include "pong3d.h"

#include <string.h>

int main(void) {
    PgGame *g;
    PgView v;
    PgTour tour;
    const char *hint;
    int n;

    g = pg_game_create(1);
    if (!g) return 1;
    pg_view(g, &v);
    if (v.phase != PG_PHASE_INTRO) return 2;
    if (!v.intro_text || strcmp(v.intro_text, pg_intro_company()) != 0) return 3;
    if (strcmp(pg_intro_company(), "Crackheads Productions") != 0) return 4;
    hint = pg_ui(PG_UI_SKIP_HINT);
    if (!hint || hint[0] == '\0') return 5;
    pg_game_tick(g, PG_KEY_ANY, 16);
    pg_view(g, &v);
    if (v.phase == PG_PHASE_INTRO) return 6;
    pg_game_destroy(g);

    n = pg_noc_count();
    if (n <= 0) return 7;
    pg_tour_init(&tour, 8, 1, 0, 0, 1);
    if (pg_tour_series_count(&tour, 0) != 4) return 8;
    return 0;
}
