#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include "../src/xinput_pads.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Échec ligne %d : %s (0x%x)\n", __LINE__, #x, (unsigned)k); return 1; } } while (0)

static XINPUT_STATE states[4] = {};
static bool connected[4] = {};
static DWORD WINAPI fake_get(DWORD i, XINPUT_STATE *out) {
    if (i >= 4 || !connected[i]) return ERROR_DEVICE_NOT_CONNECTED;
    *out = states[i];
    return ERROR_SUCCESS;
}

int main() {
    uint32_t k = 0;
    PgGame *g = pg_game_create(1);
    CHECK(g);
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2));
    CHECK(pg_opt_set(g, PG_OPT_SMASH, 1));
    pg_debug_begin_play(g);
    pg_debug_set_phase(g, PG_PHASE_PLAY);
    CHECK(pg_players(g) == 2);
    g_xinput = fake_get;
    k = xinput_mask(g);
    CHECK(k == 0);

    /* Emplacement 0 vide : la première manette branchée reste le joueur 1. */
    connected[1] = connected[3] = true;
    states[1].Gamepad.sThumbLX = -30000;
    states[3].Gamepad.sThumbLX = 30000;
    states[3].Gamepad.bRightTrigger = 255;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_SMASH));

    states[1].Gamepad.wButtons = XINPUT_GAMEPAD_X;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT | PG_KEY_SMASH | PG_KEY_P2_SMASH));
    states[3].Gamepad.bRightTrigger = 0;
    states[3].Gamepad.sThumbLX = 0;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_LEFT | PG_KEY_SMASH));

    states[1].Gamepad.wButtons = 0;
    states[3].Gamepad.sThumbLX = 30000;
    states[3].Gamepad.wButtons = XINPUT_GAMEPAD_X;
    pg_net_set_role(g, PG_NET_HOST);
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == PG_KEY_P1_LEFT);
    pg_net_set_role(g, PG_NET_CLIENT);
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == PG_KEY_P1_LEFT);
    pg_net_set_role(g, PG_NET_OFF);
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 1));
    CHECK(pg_players(g) == 1);
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == PG_KEY_P1_LEFT);
    states[1].Gamepad.wButtons = XINPUT_GAMEPAD_X;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_LEFT | PG_KEY_SMASH));

    /* XInput : y positif vers le haut. */
    CHECK(pg_opt_set(g, PG_OPT_PLAYERS, 2));
    pg_net_set_role(g, PG_NET_OFF);
    pg_debug_begin_play(g);
    states[1].Gamepad = {};
    states[3].Gamepad = {};
    states[1].Gamepad.sThumbLY = 30000;
    states[3].Gamepad.sThumbLY = -30000;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_UP | PG_KEY_P2_DOWN));
    states[1].Gamepad.sThumbLY = -30000;
    states[3].Gamepad.sThumbLY = 30000;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == (PG_KEY_P1_DOWN | PG_KEY_P2_UP));
    pg_net_set_role(g, PG_NET_HOST);
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == PG_KEY_P1_DOWN);
    states[1].Gamepad.sThumbLY = 30000;
    k = xinput_mask(g) & ~(uint32_t)PG_KEY_ANY;
    CHECK(k == PG_KEY_P1_UP);

    pg_game_destroy(g);
    std::puts("Deux manettes Windows : OK");
    return 0;
}
