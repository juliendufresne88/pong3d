#ifndef PG_LINUX_PAD_INPUT_H
#define PG_LINUX_PAD_INPUT_H
#include <SDL2/SDL.h>
#include "../../core/src/pg_pad_players.h"

static uint32_t pg_linux_pad_keys(const PgGame *g) {
    uint32_t keys = 0;
    SDL_GameController *pads[2] = {NULL, NULL};
    int count = 0, limit, ji, k;
    if (SDL_NumJoysticks() <= 0) return 0;
    limit = pg_pad_local_two(g) ? 2 : 1;
    for (ji = 0; ji < SDL_NumJoysticks() && count < limit; ji++) {
        if (SDL_IsGameController(ji)) {
            SDL_GameController *opened = SDL_GameControllerOpen(ji);
            if (opened) pads[count++] = opened;
        }
    }
    for (k = 0; k < count; k++) {
        SDL_GameController *pad = pads[k];
        float sx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
        float sy = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
        unsigned btn = 0;
        int smash;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP) || sy < -PG_PAD_DEADZONE)
            btn |= PG_PAD_UP;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || sy > PG_PAD_DEADZONE)
            btn |= PG_PAD_DOWN;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || sx < -PG_PAD_DEADZONE)
            btn |= PG_PAD_LEFT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || sx > PG_PAD_DEADZONE)
            btn |= PG_PAD_RIGHT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) btn |= PG_PAD_A;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) btn |= PG_PAD_B;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) btn |= PG_PAD_MENU;
        smash = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X) ||
                SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 10000;
        keys |= pg_pad_slot_mask(g, k, sx, sy, btn, smash);
        SDL_GameControllerClose(pad);
    }
    return keys;
}
#endif
