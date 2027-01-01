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
    SDL_Event e;
    while (SDL_PollEvent(&e)) pg_linux_pads_event(&e);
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

    /* Axe vertical SDL : négatif = haut, positif = bas. */
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTX, 0);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTX, 0);
    SDL_JoystickSetVirtualButton(a, SDL_CONTROLLER_BUTTON_X, 0);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, -30000);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTY, 30000);
    assert(read_keys(g) == (PG_KEY_P1_UP | PG_KEY_P2_DOWN));
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, 30000);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTY, -30000);
    assert(read_keys(g) == (PG_KEY_P1_DOWN | PG_KEY_P2_UP));
    g->phase = PG_PHASE_TITLE;
    assert(read_keys(g) == (PG_KEY_P1_UP | PG_KEY_P1_DOWN)); /* deux manettes opposées dans le menu */
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTY, 0);
    assert(read_keys(g) == PG_KEY_P1_DOWN);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, -30000);
    assert(read_keys(g) == PG_KEY_P1_UP);
    g->phase = PG_PHASE_PLAY;

    g->players = 1;
    assert(read_keys(g) == PG_KEY_P1_UP);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, 30000);
    assert(read_keys(g) == PG_KEY_P1_DOWN);
    g->players = 2;
    g->net_role = PG_NET_HOST;
    assert(read_keys(g) == PG_KEY_P1_DOWN);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, -30000);
    assert(read_keys(g) == PG_KEY_P1_UP);
    g->net_role = PG_NET_CLIENT;
    assert(read_keys(g) == PG_KEY_P1_UP);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, 30000);
    assert(read_keys(g) == PG_KEY_P1_DOWN);
    g->net_role = PG_NET_OFF;

    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, 1000);
    assert(read_keys(g) == 0); /* zone morte */
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, 0);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTX, -30000);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTX, 30000);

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

    /* R2 : la gâchette reste active d'une image à l'autre, sans rouvrir la manette. */
    SDL_JoystickSetVirtualButton(a, SDL_CONTROLLER_BUTTON_X, 0);
    SDL_JoystickSetVirtualButton(b, SDL_CONTROLLER_BUTTON_X, 0);
    SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTX, 0);
    SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTX, 0);
    {
        SDL_GameController *first = pg_linux_pads[0].pad;
        int frame;
        assert(pg_linux_pad_count == 2);
        g->players = 2;
        SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        for (frame = 0; frame < 3; frame++) {
            uint32_t got = read_keys(g);
            if (got != PG_KEY_P2_SMASH)
                fprintf(stderr, "R2 J2 image %d : %x (axe %d)\n", frame, got,
                        SDL_GameControllerGetAxis(pg_linux_pads[1].pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
            assert(got == PG_KEY_P2_SMASH);
        }
        SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        assert(read_keys(g) == (PG_KEY_SMASH | PG_KEY_P2_SMASH));
        assert(read_keys(g) == (PG_KEY_SMASH | PG_KEY_P2_SMASH));

        pg_debug_begin_play(g);
        g->phase = PG_PHASE_PLAY;
        g->keys_prev = 0;
        g->ball_vel[2] = 2.0f;
        SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        pg_game_tick(g, read_keys(g), 1);
        assert(!pg_smash_armed(g, PG_SIDE_LEFT));
        assert(pg_smash_armed(g, PG_SIDE_RIGHT));

        SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
        g->net_role = PG_NET_HOST;
        assert(read_keys(g) == PG_KEY_SMASH);
        g->net_role = PG_NET_OFF;
        g->players = 1;
        assert(read_keys(g) == PG_KEY_SMASH);
        assert(pg_linux_pads[0].pad == first);
        g->players = 2;

        SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        assert(read_keys(g) == 0);

        /* Débranchement de la première : la deuxième devient la première. */
        SDL_JoystickSetVirtualAxis(b, SDL_CONTROLLER_AXIS_LEFTX, 30000);
        SDL_JoystickClose(a);
        a = NULL;
        assert(SDL_JoystickDetachVirtual(0) == 0);
        assert(read_keys(g) == PG_KEY_P1_RIGHT);
        assert(pg_linux_pad_count == 1);

        /* Une manette rebranchée prend la place du joueur 2. */
        a = attach();
        SDL_JoystickSetVirtualAxis(a, SDL_CONTROLLER_AXIS_LEFTY, -30000);
        assert(read_keys(g) == (PG_KEY_P1_RIGHT | PG_KEY_P2_UP));
        assert(pg_linux_pad_count == 2);

        pg_linux_pads_close();
        assert(pg_linux_pad_count == 0 && pg_linux_pads == NULL);
    }

    SDL_JoystickClose(a);
    SDL_JoystickClose(b);
    pg_game_destroy(g);
    SDL_Quit();
    puts("Deux manettes Linux : OK");
    return 0;
}
