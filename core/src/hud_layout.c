/* Layout HUD de partie, référence Mac : trophée et joual en haut, tableau dessous. */
#include "pg_hud_layout.h"

#include <string.h>

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int utf8_cells(const char *s) {
    int n = 0;
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    while (*p) {
        if ((*p & 0xC0) != 0x80) n++;
        p++;
    }
    return n;
}

static void rect_clear(PgHudRect *r) {
    r->x = r->y = r->w = r->h = 0.0f;
}

void pg_play_hud_layout(float W, float H, int joual_on, const char *toast,
                        PgPlayHudLayout *out) {
    float u, gap, cursor, score_w, score_h, toast_w, joual_w, joual_h;
    int toast_on;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (W < 1.0f) W = 1.0f;
    if (H < 1.0f) H = 1.0f;
    u = H / 900.0f;
    if (u < 0.35f) u = 0.35f;
    out->u = u;
    gap = 8.0f * u;
    joual_on = joual_on ? 1 : 0;
    toast_on = (toast && toast[0]) ? 1 : 0;
    out->joual_on = joual_on;
    out->toast_on = toast_on;

    /* Tableau Mac : 720 x 128, centré. Largeur bornée dans une fenêtre étroite. */
    score_w = 720.0f * u;
    if (score_w > W - 24.0f * u) score_w = W - 24.0f * u;
    if (score_w < 160.0f * u) score_w = clampf(W - 16.0f, 80.0f, W);
    score_h = 128.0f * u;
    out->score.w = score_w;
    out->score.h = score_h;
    out->score.x = (W - score_w) * 0.5f;

    cursor = 8.0f * u;
    joual_h = 18.0f * u;
    out->joual_text_size = 14.0f * u;
    out->joual_text_y = 8.0f * u;
    if (joual_on) {
        /* Bandeau Mac : texte centré en haut, sans panneau. */
        joual_w = (float)utf8_cells("CABANE À SUCRE : sirop sur la table, gang !") *
                  out->joual_text_size * 0.62f;
        if (joual_w < 280.0f * u) joual_w = 280.0f * u;
        if (joual_w > W - 24.0f * u) joual_w = W - 24.0f * u;
        out->joual.w = joual_w;
        out->joual.h = joual_h;
        out->joual.x = (W - joual_w) * 0.5f;
        out->joual.y = cursor;
        out->joual_text_y = cursor;
        cursor = out->joual.y + out->joual.h + 2.0f * u;
    } else {
        rect_clear(&out->joual);
    }

    out->toast_text_size = 18.0f * u;
    if (toast_on) {
        /* Panneau Mac : min(W - 40u, 640u) x 40u. */
        toast_w = W - 40.0f * u;
        if (toast_w > 640.0f * u) toast_w = 640.0f * u;
        if (toast_w < 80.0f) toast_w = clampf(W - 16.0f, 64.0f, W);
        out->toast.w = toast_w;
        out->toast.h = 40.0f * u;
        out->toast.x = (W - toast_w) * 0.5f;
        /* 28u quand le joual occupe déjà le haut, comme l'empilement Mac voulu. */
        if (!joual_on && cursor < 12.0f * u) cursor = 12.0f * u;
        out->toast.y = cursor;
        out->toast_text_y = out->toast.y + 10.0f * u;
        cursor = out->toast.y + out->toast.h + gap;
    } else {
        rect_clear(&out->toast);
        out->toast_text_y = 0.0f;
    }

    if (joual_on && !toast_on)
        cursor = out->joual.y + out->joual.h + gap;

    /* Sans trophée ni joual : tableau à 18u, disposition Mac d'origine. */
    if (!joual_on && !toast_on)
        out->score.y = 18.0f * u;
    else
        out->score.y = cursor;

    if (out->score.y + out->score.h > H - 8.0f * u)
        out->score.y = clampf(H - 8.0f * u - out->score.h, 0.0f, H);
}

int pg_hud_rect_overlap(const PgHudRect *a, const PgHudRect *b, float tol) {
    if (!a || !b) return 0;
    if (tol < 0.0f) tol = 0.0f;
    if (a->w <= tol || a->h <= tol || b->w <= tol || b->h <= tol) return 0;
    if (a->x + a->w <= b->x + tol) return 0;
    if (b->x + b->w <= a->x + tol) return 0;
    if (a->y + a->h <= b->y + tol) return 0;
    if (b->y + b->h <= a->y + tol) return 0;
    return 1;
}
