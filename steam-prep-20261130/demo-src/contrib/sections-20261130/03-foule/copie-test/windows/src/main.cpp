/* Intégration / cœur : Master-Bait — ébauche Windows (non compilée sur Mac). */
#include "pong3d.h"
#include "platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)inst;
    (void)prev;
    (void)cmd;
    (void)show;
    /* TODO : créer la fenêtre, initialiser D3D11, boucle de frame
     * identique au Mac : pg_game_create, pg_game_tick, pg_view, dessin. */
    MessageBoxW(nullptr, L"Pong 3D — squelette Windows encore à implémenter.", L"Pong 3D", MB_OK);
    return 0;
}
