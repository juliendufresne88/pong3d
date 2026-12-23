/* Analyse des arguments de lancement Windows (Pong 3D / Nibbles 3D).
 * Portable : compile aussi sous Linux pour les tests unitaires. */
#ifndef PONG3D_WIN_CLI_H
#define PONG3D_WIN_CLI_H

#ifdef _WIN32
#include <stddef.h>
#include <wchar.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum {
    WIN_CLI_GAME_DEFAULT = 0,
    WIN_CLI_GAME_PONG = 1,
    WIN_CLI_GAME_NIBBLES = 2
};

typedef struct WinCli {
    int game;            /* WIN_CLI_GAME_* */
    int from_launcher;
    int fullscreen;
    int no_intro;
    int demo;
    int fresh;
    int novsync;
    int noaudio;
    int screenshot;
    char screenshot_path[260];
} WinCli;

void win_cli_init(WinCli *cli);

/* Analyse une ligne d'arguments (sans le nom de l'exe, comme wWinMain).
 * Les drapeaux inconnus sont ignores. Retourne 0. */
int win_cli_parse_a(const char *cmd, WinCli *out);

#ifdef _WIN32
int win_cli_parse_w(const wchar_t *cmd, WinCli *out);
#endif

#ifdef __cplusplus
}
#endif

#endif
