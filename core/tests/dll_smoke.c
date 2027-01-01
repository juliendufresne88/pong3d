/* Charge pong3d_core dynamiquement (dlopen / LoadLibrary), résout
 * quelques fonctions clés, joue une mini-partie Pong 3D et quelques
 * ticks de Nibbles 3D, puis vérifie le résultat.
 *
 * Le binaire n'est pas lié à la bibliothèque : le chargeur du système
 * doit trouver les symboles publics des en-têtes de core/include/. */
#include "pg_nibbles.h"
#include "pong3d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HMODULE PgLib;
#else
#include <dlfcn.h>
typedef void *PgLib;
#endif

static int g_fails;

static void fail(const char *msg) {
    fprintf(stderr, "dll_smoke: %s\n", msg);
    g_fails++;
}

static PgLib lib_open(const char *path) {
#ifdef _WIN32
    return LoadLibraryA(path);
#else
    return dlopen(path, RTLD_NOW);
#endif
}

static void lib_close(PgLib lib) {
    if (!lib) return;
#ifdef _WIN32
    FreeLibrary(lib);
#else
    dlclose(lib);
#endif
}

static void *lib_sym(PgLib lib, const char *name) {
#ifdef _WIN32
    return (void *)GetProcAddress(lib, name);
#else
    return dlsym(lib, name);
#endif
}

static const char *lib_error(void) {
#ifdef _WIN32
    static char buf[128];
    snprintf(buf, sizeof buf, "erreur Windows %lu", (unsigned long)GetLastError());
    return buf;
#else
    const char *e = dlerror();
    return e ? e : "dlopen/dlsym a échoué";
#endif
}

static void *need(PgLib lib, const char *name) {
    void *p = lib_sym(lib, name);
    if (!p) {
        fprintf(stderr, "dll_smoke: symbole absent : %s (%s)\n", name, lib_error());
        g_fails++;
    }
    return p;
}

#ifdef _WIN32
static int file_exists(const char *path) {
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}
#else
static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
#endif

static const char *default_lib_name(void) {
#ifdef _WIN32
    return "pong3d_core.dll";
#elif defined(__APPLE__)
    return "libpong3d_core.dylib";
#else
    return "libpong3d_core.so";
#endif
}

static int pick_library(int argc, char **argv, char *out, size_t cap) {
    const char *name = default_lib_name();
    const char *candidates[6];
    int n = 0, i;

    if (argc > 1 && argv[1] && argv[1][0]) {
        snprintf(out, cap, "%s", argv[1]);
        return 1;
    }
    candidates[n++] = name;
#ifdef _WIN32
    candidates[n++] = ".\\pong3d_core.dll";
#else
    candidates[n++] = "./libpong3d_core.so";
    candidates[n++] = "build/libpong3d_core.so";
    candidates[n++] = "./libpong3d_core.dylib";
    candidates[n++] = "build/libpong3d_core.dylib";
#endif
    for (i = 0; i < n; i++) {
        if (file_exists(candidates[i])) {
            snprintf(out, cap, "%s", candidates[i]);
            return 1;
        }
    }
    snprintf(out, cap, "%s", name);
    return 1;
}

typedef PgGame *(*fn_game_create)(uint32_t);
typedef void (*fn_game_destroy)(PgGame *);
typedef void (*fn_game_tick)(PgGame *, uint32_t, int);
typedef void (*fn_view)(const PgGame *, PgView *);
typedef const char *(*fn_str0)(void);
typedef const char *(*fn_ui)(int);
typedef void (*fn_intro_start)(PgGame *);
typedef void (*fn_debug_begin_play)(PgGame *);
typedef int (*fn_debug_check)(const PgGame *);
typedef void (*fn_ball_get)(const PgGame *, float[3], float[3], float *);
typedef int (*fn_noc_count)(void);
typedef void (*fn_tour_init)(PgTour *, int, int, const int *, int, unsigned);
typedef int (*fn_tour_series_count)(const PgTour *, int);
typedef const char *(*fn_nib_titre)(void);
typedef void (*fn_nib_start)(PgNibbles *, uint32_t);
typedef void (*fn_nib_action)(PgNibbles *);
typedef void (*fn_nib_tick)(PgNibbles *, float);
typedef const char *(*fn_build_id)(void);

int main(int argc, char **argv) {
    char path[1024];
    PgLib lib;
    fn_game_create game_create;
    fn_game_destroy game_destroy;
    fn_game_tick game_tick;
    fn_view view;
    fn_str0 intro_company;
    fn_str0 intro_title;
    fn_ui ui;
    fn_intro_start intro_start;
    fn_debug_begin_play debug_begin_play;
    fn_debug_check debug_check;
    fn_ball_get ball_get;
    fn_noc_count noc_count;
    fn_tour_init tour_init;
    fn_tour_series_count tour_series_count;
    fn_nib_titre nib_titre;
    fn_nib_start nib_start;
    fn_nib_action nib_action;
    fn_nib_tick nib_tick;
    fn_build_id build_id;
    PgGame *g;
    PgView v;
    PgTour tour;
    PgNibbles nib;
    float pos[3], vel[3], radius = 0.0f;
    float t0;
    int i;
    const char *company;
    const char *title;
    const char *hint;
    const char *bid;

    pick_library(argc, argv, path, sizeof path);
    lib = lib_open(path);
    if (!lib) {
        fprintf(stderr, "dll_smoke: impossible de charger %s (%s)\n", path, lib_error());
        return 1;
    }

    game_create = (fn_game_create)need(lib, "pg_game_create");
    game_destroy = (fn_game_destroy)need(lib, "pg_game_destroy");
    game_tick = (fn_game_tick)need(lib, "pg_game_tick");
    view = (fn_view)need(lib, "pg_view");
    intro_company = (fn_str0)need(lib, "pg_intro_company");
    intro_title = (fn_str0)need(lib, "pg_intro_title");
    ui = (fn_ui)need(lib, "pg_ui");
    intro_start = (fn_intro_start)need(lib, "pg_intro_start");
    debug_begin_play = (fn_debug_begin_play)need(lib, "pg_debug_begin_play");
    debug_check = (fn_debug_check)need(lib, "pg_debug_check");
    ball_get = (fn_ball_get)need(lib, "pg_ball_get");
    noc_count = (fn_noc_count)need(lib, "pg_noc_count");
    tour_init = (fn_tour_init)need(lib, "pg_tour_init");
    tour_series_count = (fn_tour_series_count)need(lib, "pg_tour_series_count");
    nib_titre = (fn_nib_titre)need(lib, "pg_nibbles_titre");
    nib_start = (fn_nib_start)need(lib, "pg_nibbles_start");
    nib_action = (fn_nib_action)need(lib, "pg_nibbles_action");
    nib_tick = (fn_nib_tick)need(lib, "pg_nibbles_tick");
    build_id = (fn_build_id)need(lib, "pg_build_id");
    {
        static const char *const returned[] = {
            "pg_ball_color_rgb", "pg_smash_fx", "pg_smash_armed",
            "pg_lb_hist_count", "pg_lb_hist_at", "pg_lb_merge_import",
            "pg_lb_load_file", "pg_lb_export_alloc", "pg_lb_export_free"
        };
        size_t k;
        for (k = 0; k < sizeof(returned) / sizeof(returned[0]); k++)
            (void)need(lib, returned[k]);
    }
    if (g_fails) {
        lib_close(lib);
        return 2;
    }

    title = intro_title();
    company = intro_company();
    hint = ui(PG_UI_SKIP_HINT);
    bid = build_id();
    if (!title || strcmp(title, "Pong 3D") != 0) fail("titre attendu : Pong 3D");
    if (!company || strcmp(company, "Krackhead Productions") != 0)
        fail("entreprise attendue : Krackhead Productions");
    if (!hint || hint[0] == '\0') fail("pg_ui(PG_UI_SKIP_HINT) vide");
    if (!bid || strncmp(bid, "pong-3d", 7) != 0) fail("pg_build_id inattendu");

    g = game_create(1);
    if (!g) {
        fail("pg_game_create a renvoyé NULL");
        lib_close(lib);
        return 3;
    }
    view(g, &v);
    if (v.phase != PG_PHASE_TITLE) fail("phase initiale : titre attendu");
    intro_start(g);
    view(g, &v);
    if (v.phase != PG_PHASE_INTRO) fail("pg_intro_start n'a pas lancé l'intro");
    if (!v.intro_text || strcmp(v.intro_text, company) != 0)
        fail("texte d'intro distinct de Krackhead Productions");

    /* Mini-partie : entrée en jeu, puis assez de ticks pour que la balle bouge. */
    debug_begin_play(g);
    view(g, &v);
    if (v.phase != PG_PHASE_PLAY) fail("pg_debug_begin_play n'a pas lancé la partie");
    t0 = v.time_sec;
    ball_get(g, pos, vel, &radius);
    if (radius <= 0.0f) fail("rayon de balle invalide avant les ticks");
    for (i = 0; i < 180; i++)
        game_tick(g, 0, 16);
    view(g, &v);
    ball_get(g, pos, vel, &radius);
    if (v.phase != PG_PHASE_PLAY && v.phase != PG_PHASE_OVER)
        fail("phase inattendue après la mini-partie");
    if (v.time_sec <= t0) fail("le temps de jeu n'a pas avancé");
    if (radius <= 0.0f) fail("rayon de balle invalide après les ticks");
    if (debug_check(g) != 0) fail("pg_debug_check a signalé un état incohérent");
    if (v.court_len <= 0.0f || v.court_wid <= 0.0f) fail("dimensions de terrain invalides");
    {
        typedef char *(*fn_lb_export)(const PgGame *, int *);
        typedef void (*fn_lb_free)(char *);
        fn_lb_export lb_export = (fn_lb_export)need(lib, "pg_lb_export_alloc");
        fn_lb_free lb_free = (fn_lb_free)need(lib, "pg_lb_export_free");
        if (lb_export && lb_free) {
            int len = 0;
            char *json = lb_export(g, &len);
            if (!json || len <= 0 || (int)strlen(json) != len) fail("export du classement invalide");
            lb_free(json);
            lb_free(NULL);
        }
    }
    game_destroy(g);

    if (noc_count() <= 0) fail("pg_noc_count doit être positif");
    tour_init(&tour, 8, 1, NULL, 0, 1);
    if (tour_series_count(&tour, 0) != 4) fail("un tableau à 8 joueurs a 4 séries en ronde 0");

    if (!nib_titre() || strcmp(nib_titre(), "Nibbles 3D") != 0)
        fail("titre attendu : Nibbles 3D");
    nib_start(&nib, 0xC0FFEEu);
    if (nib.phase != PG_NIB_INTRO) fail("Nibbles 3D doit démarrer en intro");
    /* Le saut d'intro n'est armé qu'après 0,6 s. */
    for (i = 0; i < 45; i++)
        nib_tick(&nib, 1.0f / 60.0f);
    nib_action(&nib);
    for (i = 0; i < 90; i++)
        nib_tick(&nib, 1.0f / 60.0f);
    if (nib.phase != PG_NIB_PLAY && nib.phase != PG_NIB_INTRO &&
        nib.phase != PG_NIB_LEVEL_CLEAR && nib.phase != PG_NIB_DEAD)
        fail("phase Nibbles 3D inattendue après les ticks");
    if (nib.len <= 0) fail("serpent Nibbles 3D sans segment");
    if (nib.time_sec <= 0.0f && nib.phase == PG_NIB_PLAY)
        fail("le temps Nibbles 3D n'a pas avancé");

    lib_close(lib);
    if (g_fails) {
        fprintf(stderr, "dll_smoke: %d échec(s) avec %s\n", g_fails, path);
        return 4;
    }
    printf("dll_smoke ok (%s)\n", path);
    return 0;
}
