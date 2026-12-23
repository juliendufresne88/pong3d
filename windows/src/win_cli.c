/* Analyse des arguments de lancement. Pas de dependance Windows hors _WIN32. */
#include "win_cli.h"

#include <ctype.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

void win_cli_init(WinCli *cli) {
    if (!cli) return;
    memset(cli, 0, sizeof(*cli));
}

static int eq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (tolower(ca) != tolower(cb)) return 0;
    }
    return *a == 0 && *b == 0;
}

static int starts_flag(const char *tok, const char *flag, const char **value) {
    size_t n;
    if (!tok || !flag) return 0;
    n = strlen(flag);
    if (strncmp(tok, flag, n) != 0) return 0;
    if (tok[n] == 0) {
        if (value) *value = NULL;
        return 1;
    }
    if (tok[n] == '=') {
        if (value) *value = tok + n + 1;
        return 1;
    }
    return 0;
}

static const char *next_token(const char *p, char *out, int cap) {
    int i = 0;
    if (!p || !out || cap < 2) return p;
    out[0] = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == 0) return p;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && i < cap - 1) out[i++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && i < cap - 1) out[i++] = *p++;
    }
    out[i] = 0;
    return p;
}

static void apply_game(WinCli *cli, const char *name) {
    if (!cli || !name || !name[0]) return;
    if (eq_ci(name, "nibbles") || eq_ci(name, "nibbles3d") || eq_ci(name, "nibbles-3d"))
        cli->game = WIN_CLI_GAME_NIBBLES;
    else if (eq_ci(name, "pong") || eq_ci(name, "pong3d") || eq_ci(name, "pong-3d"))
        cli->game = WIN_CLI_GAME_PONG;
}

int win_cli_parse_a(const char *cmd, WinCli *out) {
    char tok[280];
    const char *p;
    int want_game = 0;
    int want_shot = 0;
    if (!out) return 0;
    win_cli_init(out);
    if (!cmd) return 0;
    p = cmd;
    for (;;) {
        const char *val = NULL;
        p = next_token(p, tok, (int)sizeof(tok));
        if (!tok[0]) break;

        if (want_game) {
            apply_game(out, tok);
            want_game = 0;
            continue;
        }
        if (want_shot) {
            if (tok[0] != '-') {
                strncpy(out->screenshot_path, tok, sizeof(out->screenshot_path) - 1);
                out->screenshot_path[sizeof(out->screenshot_path) - 1] = 0;
            }
            want_shot = 0;
            if (tok[0] != '-') continue;
        }

        if (starts_flag(tok, "--game", &val) || starts_flag(tok, "-game", &val)) {
            if (val && val[0]) apply_game(out, val);
            else want_game = 1;
            continue;
        }
        if (starts_flag(tok, "--screenshot", &val)) {
            out->screenshot = 1;
            if (val && val[0]) {
                strncpy(out->screenshot_path, val, sizeof(out->screenshot_path) - 1);
                out->screenshot_path[sizeof(out->screenshot_path) - 1] = 0;
            } else {
                want_shot = 1;
            }
            continue;
        }
        if (eq_ci(tok, "--from-launcher") || eq_ci(tok, "-from-launcher")) {
            out->from_launcher = 1;
            continue;
        }
        if (eq_ci(tok, "--fullscreen") || eq_ci(tok, "-fullscreen")) {
            out->fullscreen = 1;
            continue;
        }
        if (eq_ci(tok, "--no-intro") || eq_ci(tok, "--nointro") || eq_ci(tok, "-no-intro")) {
            out->no_intro = 1;
            continue;
        }
        if (eq_ci(tok, "--demo")) {
            out->demo = 1;
            continue;
        }
        if (eq_ci(tok, "--fresh")) {
            out->fresh = 1;
            continue;
        }
        if (eq_ci(tok, "--novsync")) {
            out->novsync = 1;
            continue;
        }
        if (eq_ci(tok, "--noaudio")) {
            out->noaudio = 1;
            continue;
        }
    }
    if (out->screenshot) {
        out->demo = 1;
        out->fresh = 1;
        out->novsync = 1;
        if (!out->screenshot_path[0])
            strncpy(out->screenshot_path, "pong3d-shot.bmp", sizeof(out->screenshot_path) - 1);
    }
    /* Un lanceur saute en general la cinematique. */
    if (out->from_launcher) out->no_intro = 1;
    /* La capture / demo reste Pong 3D pour ne pas casser smoke.sh. */
    if (out->demo) out->game = WIN_CLI_GAME_PONG;
    return 0;
}

#ifdef _WIN32
int win_cli_parse_w(const wchar_t *cmd, WinCli *out) {
    char buf[2048];
    int n;
    if (!out) return 0;
    win_cli_init(out);
    if (!cmd) return 0;
    n = WideCharToMultiByte(CP_UTF8, 0, cmd, -1, buf, (int)sizeof(buf), NULL, NULL);
    if (n <= 0) {
        buf[0] = 0;
        /* Repli ASCII si la conversion UTF-8 echoue. */
        {
            int i = 0;
            while (cmd[i] && i < (int)sizeof(buf) - 1) {
                wchar_t c = cmd[i];
                buf[i] = (c < 128) ? (char)c : '?';
                i++;
            }
            buf[i] = 0;
        }
    }
    return win_cli_parse_a(buf, out);
}
#endif
