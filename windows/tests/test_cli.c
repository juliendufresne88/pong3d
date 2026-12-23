/* Tests du parseur d'arguments Windows. Compile sous Linux : gcc. */
#include "win_cli.h"

#include <stdio.h>
#include <string.h>

static int g_fail = 0;

#define CHECK(c) do { \
    if (!(c)) { \
        fprintf(stderr, "ECHEC %s:%d : %s\n", __FILE__, __LINE__, #c); \
        g_fail++; \
    } \
} while (0)

static void parse(const char *cmd, WinCli *cli) {
    win_cli_parse_a(cmd, cli);
}

int main(void) {
    WinCli c;

    parse("", &c);
    CHECK(c.game == WIN_CLI_GAME_DEFAULT);
    CHECK(!c.no_intro && !c.fullscreen && !c.from_launcher);
    CHECK(!c.demo && !c.noaudio);

    parse("--game nibbles", &c);
    CHECK(c.game == WIN_CLI_GAME_NIBBLES);

    parse("--game pong", &c);
    CHECK(c.game == WIN_CLI_GAME_PONG);

    parse("--game=nibbles", &c);
    CHECK(c.game == WIN_CLI_GAME_NIBBLES);

    parse("--game=PONG", &c);
    CHECK(c.game == WIN_CLI_GAME_PONG);

    parse("--game Nibbles3D --fullscreen", &c);
    CHECK(c.game == WIN_CLI_GAME_NIBBLES);
    CHECK(c.fullscreen);

    parse("--game unknown", &c);
    CHECK(c.game == WIN_CLI_GAME_DEFAULT);

    parse("--from-launcher", &c);
    CHECK(c.from_launcher);
    CHECK(c.no_intro);

    parse("--no-intro --fullscreen --noaudio", &c);
    CHECK(c.no_intro);
    CHECK(c.fullscreen);
    CHECK(c.noaudio);
    CHECK(c.game == WIN_CLI_GAME_DEFAULT);

    parse("--demo --game nibbles", &c);
    CHECK(c.demo);
    CHECK(c.game == WIN_CLI_GAME_PONG);

    parse("--screenshot shot.bmp", &c);
    CHECK(c.screenshot);
    CHECK(c.demo && c.fresh && c.novsync);
    CHECK(strcmp(c.screenshot_path, "shot.bmp") == 0);
    CHECK(c.game == WIN_CLI_GAME_PONG);

    parse("--screenshot=out.bmp --noaudio", &c);
    CHECK(c.screenshot);
    CHECK(strcmp(c.screenshot_path, "out.bmp") == 0);
    CHECK(c.noaudio);

    parse("--gameplay nibbles", &c);
    CHECK(c.game == WIN_CLI_GAME_DEFAULT);

    parse("  --game   nibbles  --fresh ", &c);
    CHECK(c.game == WIN_CLI_GAME_NIBBLES);
    CHECK(c.fresh);

    parse("--game \"nibbles\"", &c);
    CHECK(c.game == WIN_CLI_GAME_NIBBLES);

    parse(NULL, &c);
    CHECK(c.game == WIN_CLI_GAME_DEFAULT);

    if (g_fail == 0) printf("OK test_cli\n");
    return g_fail ? 1 : 0;
}
