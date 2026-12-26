/* Guides visuels Nibbles 3D — même plateau sur Metal, D3D11 et OpenGL. */
#include "pg_nibbles_guides.h"

#include <math.h>
#include <string.h>

static float clampf(float v, float a, float b) {
    return v < a ? a : (v > b ? b : v);
}

static int push_box(PgNibGuideBox *out, int cap, int *n,
                    float x, float y, float z, float sx, float sy, float sz,
                    float r, float g, float b, float a, float glow, int kind) {
    PgNibGuideBox *p;
    if (!out || *n >= cap) return 0;
    p = &out[*n];
    p->pos[0] = x; p->pos[1] = y; p->pos[2] = z;
    p->size[0] = sx; p->size[1] = sy; p->size[2] = sz;
    p->rgba[0] = r; p->rgba[1] = g; p->rgba[2] = b; p->rgba[3] = a;
    p->glow = glow;
    p->kind = kind;
    (*n)++;
    return 1;
}

void pg_nibbles_cell_world(int gx, int gy, float court_wid, float court_len, float court_ht,
                           float y_off, float out[3]) {
    float cw = court_wid > 8.f ? court_wid : 8.f;
    float cl = court_len > 14.f ? court_len : 14.f;
    float topY = (court_ht > 2.8f ? court_ht : 2.8f) + 0.05f;
    float cellW = cw / (float)PG_NIBBLES_W;
    float cellL = cl / (float)PG_NIBBLES_H;
    if (!out) return;
    out[0] = ((float)gx + 0.5f - (float)PG_NIBBLES_W * 0.5f) * cellW;
    out[1] = topY + y_off;
    out[2] = ((float)gy + 0.5f - (float)PG_NIBBLES_H * 0.5f) * cellL;
}

static void dir_delta(int dir, int *dx, int *dy) {
    *dx = 0;
    *dy = 0;
    if (dir == PG_NIB_DIR_RIGHT) *dx = 1;
    else if (dir == PG_NIB_DIR_LEFT) *dx = -1;
    else if (dir == PG_NIB_DIR_DOWN) *dy = 1;
    else if (dir == PG_NIB_DIR_UP) *dy = -1;
}

int pg_nibbles_guides(const PgNibbles *n, float court_wid, float court_len, float court_ht,
                      PgNibGuideBox *out, int cap) {
    int count = 0;
    int x, y;
    float cw, cl, topY, cellW, cellL, cellS;
    float hx, hz, tx, tz;
    int head_x, head_y, dx, dy, nx, ny;
    float pulse;

    if (!n || !out || cap <= 0) return 0;
    if (n->phase == PG_NIB_OFF || n->phase == PG_NIB_INTRO) return 0;

    cw = court_wid > 8.f ? court_wid : 8.f;
    cl = court_len > 14.f ? court_len : 14.f;
    topY = (court_ht > 2.8f ? court_ht : 2.8f) + 0.05f;
    cellW = cw / (float)PG_NIBBLES_W;
    cellL = cl / (float)PG_NIBBLES_H;
    cellS = cellW < cellL ? cellW : cellL;
    pulse = 0.55f + 0.45f * sinf(n->time_sec * 7.5f);

    /* Damier contrasté : cases lisibles, fond sombre. */
    for (y = 1; y < PG_NIBBLES_H - 1; y++) {
        for (x = 1; x < PG_NIBBLES_W - 1; x++) {
            float p[3];
            int odd = (x + y) & 1;
            if (pg_nibbles_wall_at(n->level, x, y)) continue;
            pg_nibbles_cell_world(x, y, cw, cl, court_ht, 0.008f, p);
            if (odd) {
                push_box(out, cap, &count, p[0], p[1], p[2], cellW * 0.94f, 0.010f, cellL * 0.94f,
                         0.16f, 0.22f, 0.28f, 0.92f, 0.02f, PG_NIB_GUIDE_GRID);
            } else {
                push_box(out, cap, &count, p[0], p[1], p[2], cellW * 0.94f, 0.010f, cellL * 0.94f,
                         0.07f, 0.10f, 0.14f, 0.94f, 0.00f, PG_NIB_GUIDE_GRID);
            }
        }
    }

    /* Lignes de grille fines, assez claires pour compter colonnes et rangées. */
    for (x = 0; x <= PG_NIBBLES_W; x++) {
        float lx = ((float)x - (float)PG_NIBBLES_W * 0.5f) * cellW;
        push_box(out, cap, &count, lx, topY + 0.016f, 0.f, 0.016f, 0.008f, cl * 0.98f,
                 0.55f, 0.72f, 0.82f, 0.55f, 0.08f, PG_NIB_GUIDE_GRID);
    }
    for (y = 0; y <= PG_NIBBLES_H; y++) {
        float lz = ((float)y - (float)PG_NIBBLES_H * 0.5f) * cellL;
        push_box(out, cap, &count, 0.f, topY + 0.016f, lz, cw * 0.98f, 0.008f, 0.016f,
                 0.55f, 0.72f, 0.82f, 0.55f, 0.08f, PG_NIB_GUIDE_GRID);
    }

    if (n->len <= 0) return count;
    head_x = (int)n->sx[0];
    head_y = (int)n->sy[0];
    {
        float hp[3];
        pg_nibbles_cell_world(head_x, head_y, cw, cl, court_ht, 0.022f, hp);
        hx = hp[0]; hz = hp[2];
    }

    /* Colonne et rangée exactes de la tête : bandes cyan, non opaques. */
    push_box(out, cap, &count, hx, topY + 0.020f, 0.f, cellW * 0.98f, 0.012f, cl * 0.96f,
             0.15f, 0.95f, 1.00f, 0.28f + 0.10f * pulse, 0.35f, PG_NIB_GUIDE_HEAD_COL);
    push_box(out, cap, &count, 0.f, topY + 0.021f, hz, cw * 0.96f, 0.012f, cellL * 0.98f,
             0.15f, 0.95f, 1.00f, 0.28f + 0.10f * pulse, 0.35f, PG_NIB_GUIDE_HEAD_ROW);
    push_box(out, cap, &count, hx, topY + 0.028f, hz, cellW * 1.02f, 0.016f, cellL * 1.02f,
             0.35f, 1.00f, 0.95f, 0.55f, 0.55f, PG_NIB_GUIDE_HEAD_CELL);

    /* Repères projetés sur les murs de bordure. */
    {
        float edgeN[3], edgeS[3], edgeW[3], edgeE[3];
        pg_nibbles_cell_world(head_x, 0, cw, cl, court_ht, cellS * 0.55f, edgeN);
        pg_nibbles_cell_world(head_x, PG_NIBBLES_H - 1, cw, cl, court_ht, cellS * 0.55f, edgeS);
        pg_nibbles_cell_world(0, head_y, cw, cl, court_ht, cellS * 0.55f, edgeW);
        pg_nibbles_cell_world(PG_NIBBLES_W - 1, head_y, cw, cl, court_ht, cellS * 0.55f, edgeE);
        push_box(out, cap, &count, edgeN[0], edgeN[1], edgeN[2], cellW * 0.70f, cellS * 0.95f, cellL * 0.35f,
                 0.20f, 1.00f, 1.00f, 0.85f, 0.70f, PG_NIB_GUIDE_EDGE);
        push_box(out, cap, &count, edgeS[0], edgeS[1], edgeS[2], cellW * 0.70f, cellS * 0.95f, cellL * 0.35f,
                 0.20f, 1.00f, 1.00f, 0.85f, 0.70f, PG_NIB_GUIDE_EDGE);
        push_box(out, cap, &count, edgeW[0], edgeW[1], edgeW[2], cellW * 0.35f, cellS * 0.95f, cellL * 0.70f,
                 0.20f, 1.00f, 1.00f, 0.85f, 0.70f, PG_NIB_GUIDE_EDGE);
        push_box(out, cap, &count, edgeE[0], edgeE[1], edgeE[2], cellW * 0.35f, cellS * 0.95f, cellL * 0.70f,
                 0.20f, 1.00f, 1.00f, 0.85f, 0.70f, PG_NIB_GUIDE_EDGE);
    }

    /* Cible : colonne / rangée ambre, distinctes de la tête. */
    {
        float tp[3];
        pg_nibbles_cell_world(n->bat_x, n->bat_y, cw, cl, court_ht, 0.018f, tp);
        tx = tp[0]; tz = tp[2];
    }
    if (n->phase != PG_NIB_LEVEL_CLEAR) {
        push_box(out, cap, &count, tx, topY + 0.018f, 0.f, cellW * 0.72f, 0.010f, cl * 0.94f,
                 1.00f, 0.62f, 0.12f, 0.22f, 0.28f, PG_NIB_GUIDE_TARGET_COL);
        push_box(out, cap, &count, 0.f, topY + 0.019f, tz, cw * 0.94f, 0.010f, cellL * 0.72f,
                 1.00f, 0.62f, 0.12f, 0.22f, 0.28f, PG_NIB_GUIDE_TARGET_ROW);
        /* Repères cible sur les bords, plus petits. */
        {
            float e[3];
            pg_nibbles_cell_world(n->bat_x, 0, cw, cl, court_ht, cellS * 0.28f, e);
            push_box(out, cap, &count, e[0], e[1], e[2], cellW * 0.40f, cellS * 0.40f, cellL * 0.22f,
                     1.00f, 0.70f, 0.18f, 0.80f, 0.45f, PG_NIB_GUIDE_EDGE);
            pg_nibbles_cell_world(n->bat_x, PG_NIBBLES_H - 1, cw, cl, court_ht, cellS * 0.28f, e);
            push_box(out, cap, &count, e[0], e[1], e[2], cellW * 0.40f, cellS * 0.40f, cellL * 0.22f,
                     1.00f, 0.70f, 0.18f, 0.80f, 0.45f, PG_NIB_GUIDE_EDGE);
            pg_nibbles_cell_world(0, n->bat_y, cw, cl, court_ht, cellS * 0.28f, e);
            push_box(out, cap, &count, e[0], e[1], e[2], cellW * 0.22f, cellS * 0.40f, cellL * 0.40f,
                     1.00f, 0.70f, 0.18f, 0.80f, 0.45f, PG_NIB_GUIDE_EDGE);
            pg_nibbles_cell_world(PG_NIBBLES_W - 1, n->bat_y, cw, cl, court_ht, cellS * 0.28f, e);
            push_box(out, cap, &count, e[0], e[1], e[2], cellW * 0.22f, cellS * 0.40f, cellL * 0.40f,
                     1.00f, 0.70f, 0.18f, 0.80f, 0.45f, PG_NIB_GUIDE_EDGE);
        }
    }

    /* Alignement : si même colonne ou même rangée, un trait relie tête et cible. */
    if (n->phase != PG_NIB_LEVEL_CLEAR) {
        if (head_x == n->bat_x) {
            float z0 = hz < tz ? hz : tz;
            float z1 = hz < tz ? tz : hz;
            push_box(out, cap, &count, hx, topY + 0.034f, 0.5f * (z0 + z1),
                     cellW * 0.18f, 0.018f, (z1 - z0) + cellL * 0.2f,
                     0.45f, 1.00f, 0.55f, 0.70f, 0.60f, PG_NIB_GUIDE_ALIGN);
        }
        if (head_y == n->bat_y) {
            float x0 = hx < tx ? hx : tx;
            float x1 = hx < tx ? tx : hx;
            push_box(out, cap, &count, 0.5f * (x0 + x1), topY + 0.034f, hz,
                     (x1 - x0) + cellW * 0.2f, 0.018f, cellL * 0.18f,
                     0.45f, 1.00f, 0.55f, 0.70f, 0.60f, PG_NIB_GUIDE_ALIGN);
        }
        if (head_x != n->bat_x && head_y != n->bat_y) {
            /* Coude d'alignement discret : d'abord la colonne, puis la rangée. */
            float midz = tz;
            float z0 = hz < midz ? hz : midz;
            float z1 = hz < midz ? midz : hz;
            float x0 = hx < tx ? hx : tx;
            float x1 = hx < tx ? tx : hx;
            push_box(out, cap, &count, hx, topY + 0.030f, 0.5f * (z0 + z1),
                     cellW * 0.10f, 0.012f, (z1 - z0),
                     1.00f, 0.78f, 0.22f, 0.38f, 0.25f, PG_NIB_GUIDE_ALIGN);
            push_box(out, cap, &count, 0.5f * (x0 + x1), topY + 0.030f, tz,
                     (x1 - x0), 0.012f, cellL * 0.10f,
                     1.00f, 0.78f, 0.22f, 0.38f, 0.25f, PG_NIB_GUIDE_ALIGN);
        }
    }

    /* Flèche / faisceau court vers la prochaine case. */
    dir_delta(n->next_dir, &dx, &dy);
    nx = head_x + dx;
    ny = head_y + dy;
    {
        float np[3];
        float ax, ay, az;
        pg_nibbles_cell_world(nx, ny, cw, cl, court_ht, cellS * 0.55f, np);
        ax = hx + (np[0] - hx) * 0.55f;
        ay = topY + cellS * 0.72f;
        az = hz + (np[2] - hz) * 0.55f;
        push_box(out, cap, &count, ax, ay, az,
                 dx != 0 ? cellW * 0.82f : cellW * 0.28f,
                 cellS * 0.22f,
                 dy != 0 ? cellL * 0.82f : cellL * 0.28f,
                 1.00f, 0.95f, 0.20f, 0.95f, 0.90f, PG_NIB_GUIDE_DIR);
        /* Pointe */
        push_box(out, cap, &count,
                 hx + (np[0] - hx) * 0.98f, ay + cellS * 0.04f, hz + (np[2] - hz) * 0.98f,
                 cellW * 0.36f, cellS * 0.26f, cellL * 0.36f,
                 1.00f, 1.00f, 0.35f, 0.98f, 1.00f, PG_NIB_GUIDE_DIR);
        if (nx >= 0 && ny >= 0 && nx < PG_NIBBLES_W && ny < PG_NIBBLES_H) {
            push_box(out, cap, &count, np[0], topY + 0.026f, np[2],
                     cellW * 0.88f, 0.014f, cellL * 0.88f,
                     1.00f, 0.92f, 0.30f, 0.40f, 0.40f, PG_NIB_GUIDE_NEXT);
        }
    }

    (void)clampf;
    return count;
}
