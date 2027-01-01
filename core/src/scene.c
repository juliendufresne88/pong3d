/* Module réservé : La Tannante — terrain 3D, caméra, éclairage.
 *
 * Interface publique (pong3d.h), inchangée :
 *   pg_scene_init, pg_scene_camera, pg_scene_light, pg_scene_court
 *
 * Dimensions du terrain (constantes du cœur, aussi recopiées dans PgGame) :
 *   longueur Z = 20, largeur X = 12, hauteur Y = 6, origine au centre,
 *   plancher à Y = 0. Les raquettes se placent à z = ±(len/2 - 0.6).
 *
 * Caméra : vue de trois-quarts au-dessus, stable hors intro. Pendant
 * l'intro, zoom et rotation (pg_intro_*) font un travelling : plan
 * large, orbite, puis la pose exacte du menu trois-quarts (zoom 1,
 * spin 0). Distance 16 et hauteur 8 pour le terrain par défaut
 * (échelonnées sur court_len / court_ht si ces valeurs changent).
 *
 * Lumière : directionnelle chaude (1.00, 0.95, 0.88), ambient 0.18,
 * direction (0.35, 0.85, 0.40) normalisée — vers la source, comme
 * le shader Metal (dot(n, normalize(light))). L'ambiance (couleur
 * et ambient) varie selon la phase, sans modifier l'état du jeu.
 *
 * Boîtes du terrain : pg_scene_boxes (ajouté à l'intégration) exporte le
 * plancher, la ligne centrale, les deux bandes et les deux buts (6 boîtes,
 * celles que Renderer.swift dessinait en dur). Le cadre décoratif reste à faire.
 * La couleur de lumière est maintenant utilisée par le shader Metal.
 *
 * v2 (intégration) : la couleur de lumière et l'ambiant viennent du monde
 * choisi (pg_world_palette) ; quatre caméras (trois-quarts, derrière votre
 * raquette, dessus, côté) ; 16 boîtes aux couleurs du monde, avec un
 * coefficient de lueur (néons des bords, buts, lignes). Les 6 premières
 * boîtes gardent leur ordre (plancher, ligne, bandes, buts).
 */
#include "internal.h"

#include <math.h>

#define PG_LIGHT_DX  0.35f
#define PG_LIGHT_DY  0.85f
#define PG_LIGHT_DZ  0.40f
#define PG_LIGHT_CR  1.00f
#define PG_LIGHT_CG  0.95f
#define PG_LIGHT_CB  0.88f
#define PG_LIGHT_AMB 0.18f

/* Pour un terrain 20 x 12 x 6 : dist = 16, hauteur = 8. */
#define PG_CAM_DIST_OVER_LEN   0.80f
#define PG_CAM_HT_OVER_COURT   (8.0f / 6.0f)
#define PG_CAM_THREE_QUARTER   0.72f
#define PG_CAM_EZ_SCALE        1.40f
#define PG_CAM_HT_LIFT         1.90f
#define PG_CAM_FOV             50.0f
#define PG_CAM_TARGET_Y        1.2f
#define PG_CAM_ZOOM_MIN        0.15f

static void pg_v3(float *d, float x, float y, float z) {
    if (!d) return;
    d[0] = x;
    d[1] = y;
    d[2] = z;
}

static void pg_v3_norm(float v[3]) {
    float n;
    if (!v) return;
    n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n < 1e-6f) {
        pg_v3(v, PG_LIGHT_DX, PG_LIGHT_DY, PG_LIGHT_DZ);
        n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    }
    v[0] /= n;
    v[1] /= n;
    v[2] /= n;
}

void pg_scene_init(PgGame *g) {
    if (!g) return;
    g->court_len = PG_COURT_LEN;
    g->court_wid = PG_COURT_WID;
    g->court_ht = PG_COURT_HT;
    g->light_dir[0] = PG_LIGHT_DX;
    g->light_dir[1] = PG_LIGHT_DY;
    g->light_dir[2] = PG_LIGHT_DZ;
    pg_v3_norm(g->light_dir);
    g->light_color[0] = PG_LIGHT_CR;
    g->light_color[1] = PG_LIGHT_CG;
    g->light_color[2] = PG_LIGHT_CB;
    g->light_ambient = PG_LIGHT_AMB;
}

void pg_scene_court(const PgGame *g, float *length, float *width, float *height) {
    float len = PG_COURT_LEN, wid = PG_COURT_WID, ht = PG_COURT_HT;
    if (g) {
        len = g->court_len;
        wid = g->court_wid;
        ht = g->court_ht;
    }
    if (length) *length = len;
    if (width) *width = wid;
    if (height) *height = ht;
}

void pg_scene_light(const PgGame *g, float dir[3], float color[3], float *ambient) {
    float d[3] = {PG_LIGHT_DX, PG_LIGHT_DY, PG_LIGHT_DZ};
    float c[3] = {PG_LIGHT_CR, PG_LIGHT_CG, PG_LIGHT_CB};
    float amb = PG_LIGHT_AMB;
    int phase = PG_PHASE_TITLE;
    int i;

    if (g) {
        PgPalette pal;
        pg_world_palette(pg_opt_get(g, PG_OPT_WORLD), &pal);
        d[0] = g->light_dir[0];
        d[1] = g->light_dir[1];
        d[2] = g->light_dir[2];
        for (i = 0; i < 3; i++) c[i] = pal.light[i];
        amb = pal.ambient;
        phase = g->phase;
    }

    /* Variantes d'ambiance : sortie seulement, l'état du jeu ne bouge pas. */
    switch (phase) {
    case PG_PHASE_INTRO: {
        /* Balayage qui part et revient sur la lumière du menu (t = 0 et t = 1). */
        float t = pg_intro_progress(g);
        float s = sinf(3.14159265f * t);
        d[0] += 0.62f * s;
        d[2] += 0.48f * sinf(6.2831853f * t) * (1.0f - t);
        c[1] *= (1.0f - 0.04f * s);
        c[2] *= (1.0f - 0.18f * s);
        amb += 0.08f * s;
        break;
    }
    case PG_PHASE_PLAY:
        c[0] *= 0.96f;
        c[1] *= 0.98f;
        c[2] *= 1.02f;
        amb -= 0.02f;
        break;
    case PG_PHASE_PAUSE:
        c[0] *= 0.70f;
        c[1] *= 0.70f;
        c[2] *= 0.75f;
        amb = 0.10f;
        break;
    case PG_PHASE_OVER:
        c[0] = 1.00f;
        c[1] *= 0.70f;
        c[2] *= 0.55f;
        amb = 0.14f;
        break;
    default:
        break;
    }
    for (i = 0; i < 3; i++) {
        if (c[i] > 1.0f) c[i] = 1.0f;
        if (c[i] < 0.0f) c[i] = 0.0f;
    }

    pg_v3_norm(d);
    if (dir) pg_v3(dir, d[0], d[1], d[2]);
    if (color) pg_v3(color, c[0], c[1], c[2]);
    if (ambient) {
        if (amb < 0.02f) amb = 0.02f;
        if (amb > 0.80f) amb = 0.80f;
        *ambient = amb;
    }
}

void pg_scene_camera(const PgGame *g, float eye[3], float target[3], float up[3], float *fov_deg) {
    float zoom = 1.0f;
    float spin = 0.0f;
    float len = PG_COURT_LEN;
    float ht = PG_COURT_HT;
    int intro = 0, cam = PG_CAM_TROIS_QUARTS, side = PG_SIDE_LEFT;
    float dist, height, ex, ez;

    if (g) {
        if (g->court_len > 0.0f) len = g->court_len;
        if (g->court_ht > 0.0f) ht = g->court_ht;
        if (g->phase == PG_PHASE_INTRO) {
            intro = 1;
            zoom = pg_intro_zoom(g);
            spin = pg_intro_spin(g);
        } else if (g->intro_settle_ms > 0 && g->intro_settle_total > 0) {
            /* Saut d'intro : on part de la pose en cours et on se pose sur le menu. */
            float u = 1.0f - (float)g->intro_settle_ms / (float)g->intro_settle_total;
            float s = u * u * (3.0f - 2.0f * u);
            if (s < 0.0f) s = 0.0f;
            if (s > 1.0f) s = 1.0f;
            intro = 1;
            zoom = g->intro_settle_zoom + (1.0f - g->intro_settle_zoom) * s;
            spin = g->intro_settle_spin * (1.0f - s);
        }
        cam = pg_opt_get(g, PG_OPT_CAMERA);
        side = pg_opt_get(g, PG_OPT_SIDE);
    }
    if (zoom < PG_CAM_ZOOM_MIN) zoom = PG_CAM_ZOOM_MIN;

    dist = (len * PG_CAM_DIST_OVER_LEN) / zoom;
    height = (ht * PG_CAM_HT_OVER_COURT) / zoom * PG_CAM_HT_LIFT;

    if (fov_deg) *fov_deg = PG_CAM_FOV;
    if (up) pg_v3(up, 0.0f, 1.0f, 0.0f);
    if (target) pg_v3(target, 0.0f, PG_CAM_TARGET_Y, 0.0f);

    if (intro || cam == PG_CAM_TROIS_QUARTS) {
        /* Intro : grue + orbite. À zoom 1 et spin 0, même œil, même cible
         * et même champ que le trois-quarts du menu. */
        if (intro) {
            float dock = zoom;
            ex = dist * PG_CAM_THREE_QUARTER + sinf(spin) * dist * 0.92f;
            ez = cosf(spin) * dist * PG_CAM_EZ_SCALE;
            height *= (0.86f + 0.14f * dock);
            if (fov_deg) *fov_deg = 56.0f + 14.0f * (1.0f - dock);
            if (target) {
                pg_v3(target,
                      sinf(spin) * 1.35f * (1.0f - dock),
                      PG_CAM_TARGET_Y,
                      -1.5f * (1.0f - dock));
            }
        } else {
            ex = dist * PG_CAM_THREE_QUARTER;
            ez = dist * PG_CAM_EZ_SCALE;
            if (fov_deg) *fov_deg = 56.0f;
        }
        if (eye) pg_v3(eye, ex, height, ez);
        return;
    }
    if (cam == PG_CAM_DERRIERE) {
        /* Derrière votre raquette (gauche = z négatif). */
        float s = (side == PG_SIDE_LEFT) ? -1.0f : 1.0f;
        if (eye) pg_v3(eye, 0.0f, ht * 1.25f, s * (len * 0.5f + 6.0f));
        if (target) pg_v3(target, 0.0f, ht * 0.42f, -s * len * 0.10f);
        if (fov_deg) *fov_deg = 56.0f;
        return;
    }
    if (cam == PG_CAM_DESSUS) {
        /* Vue verticale au-dessus du centre. La hauteur (1,55 × longueur,
         * soit 31 pour le terrain 20) cadre toute la table, les raquettes
         * et la balle avec de la marge, et reste au-dessus du volume de
         * jeu (plafond du terrain à y = 6, toit de salle à y = 14, hors
         * de l'axe). up = (0, 0, -1) : la visée est l'axe +Y, donc un
         * up monde (0, 1, 0) annule le produit vectoriel de lookAt et
         * la matrice de vue s'effondre. -Z met le fond de la table en
         * haut de l'écran. */
        float lift = len * 1.55f;
        if (lift < ht + 18.0f) lift = ht + 18.0f;
        if (eye) pg_v3(eye, 0.0f, lift, 0.0f);
        if (target) pg_v3(target, 0.0f, 0.0f, 0.0f);
        if (up) pg_v3(up, 0.0f, 0.0f, -1.0f);
        if (fov_deg) *fov_deg = 54.0f;
        return;
    }
    /* Côté : plus haut, visée vers la tribune, pour lire le râteau de 25°. */
    if (eye) pg_v3(eye, len * 0.95f, ht * 2.15f, 0.0f);
    if (target) pg_v3(target, -10.0f, ht * 0.55f, 0.0f);
}

/* Boîtes du terrain aux couleurs du monde (voir pong3d.h). */
enum { PG_SCENE_BOX_COUNT = 16 };

static void pg_box(PgSceneBox *b, float x, float y, float z,
                   float sx, float sy, float sz, const float c[3], float a, float glow) {
    int i;
    b->pos[0] = x;  b->pos[1] = y;  b->pos[2] = z;
    b->size[0] = sx; b->size[1] = sy; b->size[2] = sz;
    for (i = 0; i < 3; i++) {
        float v = c[i];
        if (v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        b->rgba[i] = v;
    }
    b->rgba[3] = a;
    b->glow = glow;
}

float pg_rink_along(float sign, float plane, float thick, float proud) {
    float face = sign * plane - sign * proud;
    return face + sign * thick * 0.5f;
}

float pg_rink_side_board_x(float sign, float half_w) {
    return pg_rink_along(sign, half_w, PG_RINK_BOARD_T, 0.f);
}

float pg_rink_side_flag_x(float sign, float half_w) {
    return pg_rink_along(sign, half_w, PG_RINK_FLAG_T, PG_RINK_FLAG_PROUD);
}

void pg_rink_flag_panel_y(float *y0, float *y1, float *yc, float *max_h) {
    float a = PG_RINK_KICK_H + 0.045f;
    float b = PG_RINK_BOARD_H - 0.035f;
    if (y0) *y0 = a;
    if (y1) *y1 = b;
    if (yc) *yc = (a + b) * 0.5f;
    if (max_h) *max_h = (b - a) * 0.90f;
}

int pg_scene_boxes(const PgGame *g, PgSceneBox *out, int cap) {
    float cl, cw, ch, gl;
    PgSceneBox all[PG_SCENE_BOX_COUNT];
    PgPalette p;
    int i, n, k = 6;
    if (!out) return PG_SCENE_BOX_COUNT;
    if (cap <= 0) return 0;
    pg_scene_court(g, &cl, &cw, &ch);
    pg_world_palette(g ? pg_opt_get(g, PG_OPT_WORLD) : PG_WORLD_NEON, &p);
    gl = p.glow;
    /* 0 plancher, 1 ligne centrale, 2-3 bandes (translucides), 4-5 buts */
    pg_box(&all[0], 0.0f, -0.08f, 0.0f, cw, 0.16f, cl, p.floor, 1.0f, 0.0f);
    pg_box(&all[1], 0.0f, 0.02f, 0.0f, cw * 0.98f, 0.04f, 0.12f, p.line, 1.0f, gl * 0.9f);
    pg_box(&all[2], -cw * 0.5f, ch * 0.25f, 0.0f, 0.12f, ch * 0.5f, cl, p.wall, 0.45f, gl * 0.15f);
    pg_box(&all[3],  cw * 0.5f, ch * 0.25f, 0.0f, 0.12f, ch * 0.5f, cl, p.wall, 0.45f, gl * 0.15f);
    pg_box(&all[4], 0.0f, ch * 0.3f, -cl * 0.5f, cw, ch * 0.6f, 0.08f, p.goal_l, 0.20f, gl * 0.5f);
    pg_box(&all[5], 0.0f, ch * 0.3f,  cl * 0.5f, cw, ch * 0.6f, 0.08f, p.goal_r, 0.20f, gl * 0.5f);
    /* 6-9 rails lumineux en haut et en bas des bandes */
    pg_box(&all[k++], -cw * 0.5f, ch * 0.5f, 0.0f, 0.16f, 0.07f, cl, p.accent, 1.0f, gl);
    pg_box(&all[k++],  cw * 0.5f, ch * 0.5f, 0.0f, 0.16f, 0.07f, cl, p.accent, 1.0f, gl);
    pg_box(&all[k++], -cw * 0.5f, 0.03f, 0.0f, 0.18f, 0.06f, cl, p.accent2, 1.0f, gl * 0.8f);
    pg_box(&all[k++],  cw * 0.5f, 0.03f, 0.0f, 0.18f, 0.06f, cl, p.accent2, 1.0f, gl * 0.8f);
    /* 10-11 lignes de but au sol */
    pg_box(&all[k++], 0.0f, 0.02f, -cl * 0.5f + 0.05f, cw * 0.98f, 0.04f, 0.10f, p.goal_l, 1.0f, gl);
    pg_box(&all[k++], 0.0f, 0.02f,  cl * 0.5f - 0.05f, cw * 0.98f, 0.04f, 0.10f, p.goal_r, 1.0f, gl);
    /* 12-13 lignes de quart */
    pg_box(&all[k++], 0.0f, 0.015f, -cl * 0.25f, cw * 0.98f, 0.03f, 0.05f, p.line, 0.6f, gl * 0.4f);
    pg_box(&all[k++], 0.0f, 0.015f,  cl * 0.25f, cw * 0.98f, 0.03f, 0.05f, p.line, 0.6f, gl * 0.4f);
    /* 14-15 cadres lumineux au-dessus des buts */
    pg_box(&all[k++], 0.0f, ch * 0.6f, -cl * 0.5f, cw, 0.08f, 0.12f, p.goal_l, 1.0f, gl);
    pg_box(&all[k++], 0.0f, ch * 0.6f,  cl * 0.5f, cw, 0.08f, 0.12f, p.goal_r, 1.0f, gl);
    n = cap < PG_SCENE_BOX_COUNT ? cap : PG_SCENE_BOX_COUNT;
    for (i = 0; i < n; i++) out[i] = all[i];
    return n;
}
