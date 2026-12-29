/* Chemins assets/audio pour Windows et Linux. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "pg_audio_fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

int pg_audio_file_exists(const char *path) {
    FILE *f;
    if (!path || !path[0]) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

int pg_audio_exe_dir(char *out, int cap) {
    char buf[1024];
    char *slash;
    if (!out || cap < 2) return 0;
    out[0] = 0;
#ifdef _WIN32
    {
        DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)sizeof(buf));
        if (n == 0 || n >= sizeof(buf)) return 0;
    }
#else
    {
        ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n <= 0) return 0;
        buf[n] = 0;
    }
#endif
    slash = strrchr(buf, '/');
#ifdef _WIN32
    {
        char *bslash = strrchr(buf, '\\');
        if (bslash && (!slash || bslash > slash)) slash = bslash;
    }
#endif
    if (!slash) return 0;
    *slash = 0;
    snprintf(out, (size_t)cap, "%s", buf);
    return out[0] != 0;
}

static int try_path(char *out, int cap, const char *dir, const char *rel) {
    char path[768];
    if (!dir || !dir[0] || !rel) return 0;
    snprintf(path, sizeof(path), "%s/%s", dir, rel);
    if (!pg_audio_file_exists(path)) return 0;
    snprintf(out, (size_t)cap, "%s", path);
    return 1;
}

int pg_audio_find(const char *rel, char *out, int cap) {
    char exe[512];
    char cand[640];
    const char *home;
    const char *prefix;
    static const char *cwd_dirs[] = {
        "assets/audio",
        "../assets/audio",
        "../../assets/audio",
        ".",
        "audio"
    };
    int i;
    if (!rel || !out || cap < 2) return 0;
    for (i = 0; i < (int)(sizeof(cwd_dirs) / sizeof(cwd_dirs[0])); i++) {
        if (try_path(out, cap, cwd_dirs[i], rel)) return 1;
    }
    if (pg_audio_exe_dir(exe, (int)sizeof(exe))) {
        snprintf(cand, sizeof(cand), "%s/assets/audio", exe);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/audio", exe);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/../assets/audio", exe);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/../share/assets/audio", exe);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/../share/pong3d/assets/audio", exe);
        if (try_path(out, cap, cand, rel)) return 1;
    }
    prefix = getenv("PONG3D_PREFIX");
    if (prefix && prefix[0]) {
        snprintf(cand, sizeof(cand), "%s/assets/audio", prefix);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/bin/assets/audio", prefix);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/share/assets/audio", prefix);
        if (try_path(out, cap, cand, rel)) return 1;
    }
    home = getenv("HOME");
    if (home && home[0]) {
        snprintf(cand, sizeof(cand), "%s/.local/share/krackhead-productions/assets/audio", home);
        if (try_path(out, cap, cand, rel)) return 1;
        snprintf(cand, sizeof(cand), "%s/.local/share/krackhead-productions/bin/assets/audio", home);
        if (try_path(out, cap, cand, rel)) return 1;
    }
    return 0;
}

int pg_audio_have_intro_bed(void) {
    char path[768];
    return pg_audio_find("intro-bed.wav", path, (int)sizeof(path));
}
