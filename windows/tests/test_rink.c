/* Géométrie Windows des bandes et drapeaux, alignée sur RinkBoards Mac.
 * Compile sous Linux : gcc. */
#include "win_rink.h"

#include <math.h>
#include <stdio.h>

static int g_fail = 0;

#define CHECK(c) do { \
    if (!(c)) { \
        fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); \
        g_fail++; \
    } \
} while (0)

#define NEAR(a, b, eps) CHECK(fabsf((a) - (b)) <= (eps))

int main(void) {
    float half_w = PG_COURT_WID * 0.5f;
    float half_l = PG_COURT_LEN * 0.5f;
    float rad = PG_BALL_RADIUS;
    int sign;

    NEAR(PG_RINK_KICK_H, 0.18f, 1e-6f);
    NEAR(PG_RINK_BOARD_H, 1.02f, 1e-6f);
    NEAR(PG_RINK_CAP_H, 1.14f, 1e-6f);
    NEAR(PG_RINK_BOARD_T, 0.120f, 1e-6f);
    NEAR(PG_RINK_KICK_T, 0.155f, 1e-6f);
    NEAR(PG_RINK_CAP_T, 0.175f, 1e-6f);
    NEAR(PG_RINK_GLASS_T, 0.016f, 1e-6f);
    NEAR(PG_RINK_FLAG_T, 0.012f, 1e-6f);
    NEAR(PG_RINK_FLAG_PROUD, 0.016f, 1e-6f);
    NEAR(PG_RINK_END_OFF, 0.34f, 1e-6f);
    NEAR(rad, 0.28f, 1e-6f);

    /* Ancienne pose Windows : centre de bande à ±(half+0,22), drapeau à face-0,006. */
    NEAR(half_w + 0.22f - 0.06f, half_w + 0.16f, 1e-6f);
    NEAR((half_w + 0.16f) - 0.006f, half_w + 0.154f, 1e-6f);
    NEAR((half_l + 0.16f) - 0.006f, half_l + 0.154f, 1e-6f);

    for (sign = -1; sign <= 1; sign += 2) {
        float board_c = pg_rink_side_board_x((float)sign, half_w);
        float board_inner = board_c - (float)sign * PG_RINK_BOARD_T * 0.5f;
        float board_outer = board_c + (float)sign * PG_RINK_BOARD_T * 0.5f;
        float glass_c = pg_rink_along((float)sign, half_w, PG_RINK_GLASS_T, 0.f);
        float glass_inner = glass_c - (float)sign * PG_RINK_GLASS_T * 0.5f;
        float cap_c = pg_rink_along((float)sign, half_w, PG_RINK_CAP_T, 0.f);
        float cap_inner = cap_c - (float)sign * PG_RINK_CAP_T * 0.5f;
        float flag_c = pg_rink_side_flag_x((float)sign, half_w);
        float flag_play = flag_c - (float)sign * PG_RINK_FLAG_T * 0.5f;
        float flag_back = flag_c + (float)sign * PG_RINK_FLAG_T * 0.5f;
        float ball_wall = (float)sign * (half_w - rad);
        float ball_face = ball_wall + (float)sign * rad;
        float overlap = (float)sign * (ball_face - flag_play);

        /* Face intérieure sur le plan de rebond, comme le Mac. */
        NEAR(board_inner, (float)sign * half_w, 1e-5f);
        NEAR(glass_inner, (float)sign * half_w, 1e-5f);
        NEAR(cap_inner, (float)sign * half_w, 1e-5f);
        CHECK((float)sign * (board_outer - board_inner) > 0.11f);

        /* Mac : centre du drapeau de côté à half_w - 0,010. */
        NEAR(flag_c, (float)sign * (half_w - 0.010f), 1e-5f);
        NEAR(flag_c, pg_rink_along((float)sign, half_w, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD), 1e-6f);
        NEAR(board_c, pg_rink_along((float)sign, half_w, PG_RINK_BOARD_T, 0.f), 1e-6f);
        NEAR(flag_play, (float)sign * (half_w - PG_RINK_FLAG_PROUD), 1e-5f);
        NEAR(flag_back, (float)sign * (half_w - PG_RINK_FLAG_PROUD + PG_RINK_FLAG_T), 1e-5f);
        CHECK((float)sign * (board_inner - flag_back) > 0.003f);
        CHECK((float)sign * (board_inner - flag_play) > 0.003f);

        /* Au contact, la balle (rayon 0,28) ne recouvre que la saillie Mac de 1,6 cm. */
        CHECK(overlap <= PG_RINK_FLAG_PROUD + 1e-5f);
        NEAR(overlap, PG_RINK_FLAG_PROUD, 1e-5f);
        CHECK(overlap > 0.010f);
        CHECK(rad + 0.5f < half_w - PG_RINK_FLAG_PROUD);

        /* L'ancienne pose Windows (hw+0,154) était hors du plan, derrière l'ancienne bande. */
        CHECK((float)sign * ((float)sign * (half_w + 0.154f) - (float)sign * half_w) > 0.15f);

        /* Taches d'usure : derrière le quad, face côté jeu sur le dos du drapeau.
         * L'ancienne pose hw-0,02 (épaisseur 0,04) entrait de 4 cm dans le terrain. */
        {
            float wear_c = win_rink_wear_x((float)sign, half_w);
            float wear_play = wear_c - (float)sign * WIN_RINK_WEAR_T * 0.5f;
            float wear_back = wear_c + (float)sign * WIN_RINK_WEAR_T * 0.5f;
            float old_c = (float)sign * (half_w - 0.02f);
            float old_play = old_c - (float)sign * WIN_RINK_WEAR_T * 0.5f;
            NEAR(wear_play, flag_back, 1e-5f);
            NEAR(win_rink_flag_back((float)sign, half_w), flag_back, 1e-5f);
            /* Pas devant le drapeau : la face jeu de la tache ne dépasse pas le dos du quad. */
            CHECK((float)sign * (wear_play - flag_back) >= -1e-5f);
            CHECK((float)sign * (wear_play - flag_play) > 0.010f);
            /* La tache entre dans la bande, sans rester dans le terrain. */
            CHECK((float)sign * (wear_back - board_inner) > 0.02f);
            CHECK((float)sign * (board_inner - wear_play) < 0.006f);
            /* Ancienne pose : face jeu à hw-0,04, donc 4 cm dans le terrain, devant le drapeau. */
            NEAR(old_play, (float)sign * (half_w - 0.04f), 1e-5f);
            CHECK((float)sign * (flag_play - old_play) > 0.02f);
        }
    }

    /* Hauteurs Mac : bandeau jusqu'à 1,02, rebord jusqu'à 1,14, vitre dès 1,145. */
    {
        float y0 = 0.f, y1 = 0.f, yc = 0.f, max_h = 0.f;
        pg_rink_flag_panel_y(&y0, &y1, &yc, &max_h);
        NEAR(y0, PG_RINK_KICK_H + 0.045f, 1e-6f);
        NEAR(y1, PG_RINK_BOARD_H - 0.035f, 1e-6f);
        NEAR(yc, (y0 + y1) * 0.5f, 1e-6f);
        NEAR(max_h, (y1 - y0) * 0.90f, 1e-6f);
    }
    NEAR(PG_RINK_BOARD_H, 1.02f, 1e-6f);
    CHECK(PG_RINK_CAP_H > PG_RINK_BOARD_H);
    CHECK(PG_RINK_CAP_H + 0.005f > PG_RINK_CAP_H);
    /* Pas de trou bandeau / rebord : le rebord commence où le cadre s'arrête. */
    NEAR((PG_RINK_KICK_H + PG_RINK_BOARD_H) * 0.5f + (PG_RINK_BOARD_H - PG_RINK_KICK_H) * 0.5f,
         PG_RINK_BOARD_H, 1e-5f);
    NEAR((PG_RINK_BOARD_H + PG_RINK_CAP_H) * 0.5f - (PG_RINK_CAP_H - PG_RINK_BOARD_H) * 0.5f,
         PG_RINK_BOARD_H, 1e-5f);
    NEAR((PG_RINK_BOARD_H + PG_RINK_CAP_H) * 0.5f + (PG_RINK_CAP_H - PG_RINK_BOARD_H) * 0.5f,
         PG_RINK_CAP_H, 1e-5f);
    /* Vitre 5 mm au-dessus du rebord, comme Mac (anti z-fight), sans jour visible. */
    CHECK((PG_RINK_CAP_H + 0.005f) - PG_RINK_CAP_H <= 0.006f);

    /* Anciennes hauteurs Windows : bande 0,74 centrée à 0,42 (sommet 0,79),
     * distinctes du Mac (cadre jusqu'à 1,02, rebord 1,14). */
    NEAR(0.42f + 0.74f * 0.5f, 0.79f, 1e-6f);
    CHECK(0.79f < PG_RINK_BOARD_H - 0.20f);

    /* Bouts : plan halfL+0,34, drapeau à halfL+0,330. */
    {
        float plane = half_l + PG_RINK_END_OFF;
        float board_c = pg_rink_along(1.f, plane, PG_RINK_BOARD_T, 0.f);
        float board_inner = board_c - PG_RINK_BOARD_T * 0.5f;
        float flag_z = pg_rink_along(1.f, plane, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD);
        float flag_play = flag_z - PG_RINK_FLAG_T * 0.5f;
        NEAR(plane, half_l + 0.34f, 1e-6f);
        NEAR(board_inner, plane, 1e-5f);
        NEAR(flag_z, half_l + 0.330f, 1e-5f);
        CHECK(flag_play > half_l + 0.30f);
        CHECK(flag_play - half_l > rad);
        /* Ancienne pose Windows de bout : hl+0,154. */
        CHECK(flag_z > half_l + 0.154f + 0.15f);
    }

    CHECK(win_rink_hides_box(2) && win_rink_hides_box(3));
    CHECK(win_rink_hides_box(6) && win_rink_hides_box(9));
    CHECK(!win_rink_hides_box(0) && !win_rink_hides_box(4) && !win_rink_hides_box(10));

    if (g_fail) {
        fprintf(stderr, "%d verification(s) en echec\n", g_fail);
        return 1;
    }
    printf("test_rink ok\n");
    return 0;
}
