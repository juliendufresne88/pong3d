#ifndef PG_LINUX_PAD_INPUT_H
#define PG_LINUX_PAD_INPUT_H
#include <stdlib.h>
#include <SDL2/SDL.h>
#include "../../core/src/pg_pad_players.h"

typedef struct {
    SDL_GameController *pad;
    SDL_JoystickID id;
} PgLinuxPad;

static PgLinuxPad *pg_linux_pads;
static int pg_linux_pad_count, pg_linux_pad_cap, pg_linux_pads_ready;

static void pg_linux_pad_open(int index) {
    SDL_GameController *pad;
    SDL_JoystickID id;
    int i;
    if (index < 0 || index >= SDL_NumJoysticks() || !SDL_IsGameController(index)) return;
    id = SDL_JoystickGetDeviceInstanceID(index);
    for (i = 0; i < pg_linux_pad_count; i++)
        if (pg_linux_pads[i].id == id) return;
    if (pg_linux_pad_count == pg_linux_pad_cap) {
        int cap = pg_linux_pad_cap ? pg_linux_pad_cap * 2 : 4;
        PgLinuxPad *grown = (PgLinuxPad *)realloc(pg_linux_pads, (size_t)cap * sizeof(*grown));
        if (!grown) return;
        pg_linux_pads = grown;
        pg_linux_pad_cap = cap;
    }
    pad = SDL_GameControllerOpen(index);
    if (!pad) return;
    pg_linux_pads[pg_linux_pad_count].pad = pad;
    pg_linux_pads[pg_linux_pad_count].id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
    pg_linux_pad_count++;
}

static void pg_linux_pads_init(void) {
    int i;
    if (pg_linux_pads_ready) return;
    pg_linux_pads_ready = 1;
    for (i = 0; i < SDL_NumJoysticks(); i++) pg_linux_pad_open(i);
}

static void pg_linux_pads_event(const SDL_Event *e) {
    int i;
    if (e->type == SDL_CONTROLLERDEVICEADDED) {
        pg_linux_pads_init();
        pg_linux_pad_open(e->cdevice.which);
    } else if (e->type == SDL_CONTROLLERDEVICEREMOVED) {
        for (i = 0; i < pg_linux_pad_count; i++) {
            if (pg_linux_pads[i].id == e->cdevice.which) {
                int j;
                SDL_GameControllerClose(pg_linux_pads[i].pad);
                for (j = i + 1; j < pg_linux_pad_count; j++) pg_linux_pads[j - 1] = pg_linux_pads[j];
                pg_linux_pad_count--;
                break;
            }
        }
    }
}

static void pg_linux_pads_close(void) {
    int i;
    for (i = 0; i < pg_linux_pad_count; i++) SDL_GameControllerClose(pg_linux_pads[i].pad);
    free(pg_linux_pads);
    pg_linux_pads = NULL;
    pg_linux_pad_count = pg_linux_pad_cap = pg_linux_pads_ready = 0;
}

static uint32_t pg_linux_pad_keys(const PgGame *g) {
    uint32_t keys = 0;
    int count, k;
    pg_linux_pads_init();
    count = pg_pad_local_two(g) ? 2 : 1;
    if (count > pg_linux_pad_count) count = pg_linux_pad_count;
    for (k = 0; k < count; k++) {
        SDL_GameController *pad = pg_linux_pads[k].pad;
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
        /* SDL : y négatif vers le haut. Cœur, XInput et macOS : y positif vers le haut. */
        keys |= pg_pad_slot_mask(g, k, sx, -sy, btn, smash);
    }
    return keys;
}
#endif
