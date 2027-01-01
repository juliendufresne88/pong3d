#include <assert.h>
#include <stdio.h>
#include "../../core/src/internal.h"
#include "../src/pad_input.h"

static SDL_Joystick *attach(void) {
    int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                          SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    char guid[33], mapping[1024];
    SDL_Joystick *j;
    assert(index >= 0);
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof(guid));
    snprintf(mapping, sizeof(mapping),
             "%s,Manette virtuelle,a:b0,b:b1,x:b2,y:b3,start:b6,leftx:a0,lefty:a1,"
             "righttrigger:a5,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,%s",
             guid, "platform:Linux,");
    assert(SDL_GameControllerAddMapping(mapping) >= 0);
    j = SDL_JoystickOpen(index);
    assert(j);
    assert(SDL_IsGameController(index));
    SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    SDL_JoystickSetVirtualAxis(j, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
    return j;
}

static uint32_t read_keys(PgGame *g) {
    SDL_JoystickUpdate();
    SDL_GameControllerUpdate();
    return pg_linux_pad_keys(g) & ~(uint32_t)PG_KEY_ANY;
}

int main(void) {
    PgGame *g;
    SDL_Joystick *a, *b;
    assert(SDL_Init(SDL_INIT_GAMECONTROLLER) == 0);
    g = pg_game_create(1);
    assert(g);
    assert(pg_opt_set(g, PG_OPT_PLAYERS, 2));
    g->players = 2;
    assert(pg_opt_set(g, PG_OPT_SMASH, 1));
    pg_debug_begin_play(g);
    g->players = 2;
    g->phase = PG_PHASE_PLAY;

    a = attach();
    b = attach();
    assert(SDL_NumJoysticks() == 2);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTX, -30000);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTX, 30000);
    SDL_JoystickSetVirtualButton(b, SDL_CONTROLLER_BUTTON_X, 1);
    assert(read_keys(g) == (PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT | PG_KEY_P2_SMASH));

    SDL_JoystickSetVirtualButton(a, SDL_CONTROLLER_BUTTON_X, 1);
    assert(read_keys(g) == (PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT | PG_KEY_SMASH | PG_KEY_P2_SMASH));
    SDL_JoystickSetVirtualButton(b, SDL_CONTROLLER_BUTTON_X, 0);
    assert(read_keys(g) == (PG_KEY_P1_LEFT | PG_KEY_P2_RIGHT | PG_KEY_SMASH));

    /* Solo et LAN : seulement la première manette, pour le joueur local. */
    SDL_JoystickSetVirtualButton(a, SDL_CONTROLLER_BUTTON_X, 0);
    SDL_JoystickSetVirtualButton(b, SDL_CONTROLLER_BUTTON_X, 1);
    g->net_role = PG_NET_HOST;
    assert(read_keys(g) == PG_KEY_P1_LEFT);
    g->net_role = PG_NET_CLIENT;
    assert(read_keys(g) == PG_KEY_P1_LEFT);
    g->net_role = PG_NET_OFF;
    g->players = 1;
    assert(read_keys(g) == PG_KEY_P1_LEFT);
    SDL_JoystickSetVirtualButton(a, SDL_CONTROLLER_BUTTON_X, 1);
    assert(read_keys(g) == (PG_KEY_P1_LEFT | PG_KEY_SMASH));

    SDL_JoystickClose(a);
    SDL_JoystickClose(b);
    pg_game_destroy(g);
    SDL_Quit();
    puts("Deux manettes Linux : OK");
    return 0;
}
