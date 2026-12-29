/* Correspondance SDL -> codes clavier macOS attendus par le cœur. */
#ifndef PONG3D_LINUX_KEYS_H
#define PONG3D_LINUX_KEYS_H

#include <SDL2/SDL.h>
#include <stdint.h>

static inline int pg_linux_mac_key(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_A: return 0;
    case SDL_SCANCODE_S: return 1;
    case SDL_SCANCODE_D: return 2;
    case SDL_SCANCODE_F: return 3;
    case SDL_SCANCODE_H: return 4;
    case SDL_SCANCODE_G: return 5;
    case SDL_SCANCODE_Z: return 6;
    case SDL_SCANCODE_X: return 7;
    case SDL_SCANCODE_C: return 8;
    case SDL_SCANCODE_V: return 9;
    case SDL_SCANCODE_B: return 11;
    case SDL_SCANCODE_Q: return 12;
    case SDL_SCANCODE_W: return 13;
    case SDL_SCANCODE_E: return 14;
    case SDL_SCANCODE_R: return 15;
    case SDL_SCANCODE_Y: return 16;
    case SDL_SCANCODE_T: return 17;
    case SDL_SCANCODE_1: return 18;
    case SDL_SCANCODE_2: return 19;
    case SDL_SCANCODE_3: return 20;
    case SDL_SCANCODE_4: return 21;
    case SDL_SCANCODE_6: return 22;
    case SDL_SCANCODE_5: return 23;
    case SDL_SCANCODE_EQUALS: return 24;
    case SDL_SCANCODE_9: return 25;
    case SDL_SCANCODE_7: return 26;
    case SDL_SCANCODE_MINUS: return 27;
    case SDL_SCANCODE_8: return 28;
    case SDL_SCANCODE_0: return 29;
    case SDL_SCANCODE_RIGHTBRACKET: return 30;
    case SDL_SCANCODE_O: return 31;
    case SDL_SCANCODE_U: return 32;
    case SDL_SCANCODE_LEFTBRACKET: return 33;
    case SDL_SCANCODE_I: return 34;
    case SDL_SCANCODE_P: return 35;
    case SDL_SCANCODE_RETURN: return 36;
    case SDL_SCANCODE_L: return 37;
    case SDL_SCANCODE_J: return 38;
    case SDL_SCANCODE_APOSTROPHE: return 39;
    case SDL_SCANCODE_K: return 40;
    case SDL_SCANCODE_SEMICOLON: return 41;
    case SDL_SCANCODE_BACKSLASH: return 42;
    case SDL_SCANCODE_COMMA: return 43;
    case SDL_SCANCODE_SLASH: return 44;
    case SDL_SCANCODE_N: return 45;
    case SDL_SCANCODE_M: return 46;
    case SDL_SCANCODE_PERIOD: return 47;
    case SDL_SCANCODE_TAB: return 48;
    case SDL_SCANCODE_SPACE: return 49;
    case SDL_SCANCODE_GRAVE: return 50;
    case SDL_SCANCODE_BACKSPACE: return 51;
    case SDL_SCANCODE_ESCAPE: return 53;
    case SDL_SCANCODE_KP_ENTER: return 76;
    case SDL_SCANCODE_LEFT: return 123;
    case SDL_SCANCODE_RIGHT: return 124;
    case SDL_SCANCODE_DOWN: return 125;
    case SDL_SCANCODE_UP: return 126;
    case SDL_SCANCODE_F11: return 103;
    default: return -1;
    }
}

#endif
