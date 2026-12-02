/* Limites de la démo Steam — fichier propre à steam-prep-20261130/demo-src, pas le dépôt de travail. */
#ifndef PONG_DEMO_H
#define PONG_DEMO_H
#include <stdlib.h>

/* Curseur 0 = automatique ; 9 = Yucatán, 19 = Québec, 24 = Nouvelle-Écosse. */
static inline int pg_demo_on(void)
{
#ifdef PONG3D_DEMO
    const char *e = getenv("PONG3D_DEMO_UNLOCK");
    return !(e && e[0] == '1' && e[1] == '\0');
#else
    return 0;
#endif
}

static inline int pg_demo_cursor_ok(int cur)
{
    return cur == 0 || cur == 9 || cur == 19 || cur == 24;
}

static inline int pg_demo_cursor_step(int cur, int dir)
{
    static const int k[] = {0, 9, 19, 24};
    int i, n = 4;
    if (dir == 0) return cur;
    for (i = 0; i < n; i++) if (k[i] == cur) break;
    if (i == n) i = 0;
    if (dir > 0) i = (i + 1) % n;
    else i = (i + n - 1) % n;
    return k[i];
}

static inline int pg_demo_arena_ok(int a)
{
    return a == 8 || a == 18 || a == 23;
}

static inline int pg_demo_clamp_arena(int a)
{
    return pg_demo_arena_ok(a) ? a : 18;
}

#endif
