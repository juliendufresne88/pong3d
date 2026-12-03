/* Soutien de la foule (crowdSupport) : part des fans par camp, intensité.
 * Entièrement déterministe (aucun aléa, aucune horloge).
 * Facteurs : pays/région hôte (affinité), discipline (popularité régionale),
 * ronde du tournoi, état de la série, score. Bornes 15 %…85 %. */
#include "internal.h"

/* Disciplines : 0 ping-pong, 1 tennis, 2 padel, 3 plage (raquette de bois), 4 badminton. */
int pg_crowd_discipline_for_model(int model) {
    switch (model) {
    case 0: case 1: return PG_DISC_PINGPONG;
    case 2: return PG_DISC_TENNIS;
    case 3: return PG_DISC_PADEL;
    case 4: return PG_DISC_PLAGE;
    case 5: return PG_DISC_BADMINTON;
    default: return PG_DISC_PINGPONG;
    }
}

/* Popularité 0…1 par salle (ordre de pg_arena_*) et discipline.
 * Valeurs d'ambiance (pas une statistique officielle) : tennis fort aux É.-U. et en Floride,
 * padel très fort au Mexique (Monterrey, Mexico, Guadalajara), plage en Californie/Floride/Yucatán,
 * tennis de table plus fort en Russie, à New York et dans les grandes villes canadiennes
 * (Ontario, C.-B.), badminton fort en C.-B. et dans l'Ouest canadien. */
static const float kPop[PG_ARENA_COUNT][PG_DISC_COUNT] = {
    /* pp    ten   pad   pla   bad */
    {0.55f,0.80f,0.35f,0.45f,0.35f}, /* New York */
    {0.30f,0.75f,0.40f,0.40f,0.25f}, /* Arizona */
    {0.45f,0.85f,0.45f,0.90f,0.40f}, /* Californie */
    {0.30f,0.80f,0.40f,0.55f,0.25f}, /* Texas */
    {0.35f,0.90f,0.55f,0.85f,0.25f}, /* Floride */
    {0.40f,0.70f,0.30f,0.45f,0.30f}, /* Illinois */
    {0.40f,0.75f,0.30f,0.50f,0.35f}, /* Massachusetts */
    {0.30f,0.70f,0.30f,0.35f,0.30f}, /* Colorado */
    {0.30f,0.50f,0.80f,0.85f,0.20f}, /* Yucatán */
    {0.35f,0.55f,0.85f,0.60f,0.20f}, /* Jalisco */
    {0.45f,0.60f,0.90f,0.45f,0.25f}, /* Ville de Mexico */
    {0.35f,0.60f,0.92f,0.40f,0.20f}, /* Nuevo León */
    {0.30f,0.45f,0.70f,0.70f,0.20f}, /* Oaxaca */
    {0.55f,0.55f,0.20f,0.20f,0.40f}, /* Sibérie */
    {0.65f,0.80f,0.35f,0.30f,0.50f}, /* Moscou */
    {0.65f,0.75f,0.30f,0.35f,0.50f}, /* Saint-Pétersbourg */
    {0.60f,0.60f,0.20f,0.25f,0.45f}, /* Tatarstan */
    {0.60f,0.55f,0.20f,0.20f,0.45f}, /* Oural */
    {0.50f,0.75f,0.30f,0.30f,0.60f}, /* Québec */
    {0.60f,0.70f,0.30f,0.55f,0.80f}, /* Colombie-Britannique */
    {0.60f,0.75f,0.30f,0.40f,0.65f}, /* Ontario */
    {0.40f,0.60f,0.25f,0.25f,0.65f}, /* Alberta */
    {0.40f,0.55f,0.20f,0.25f,0.55f}, /* Manitoba */
    {0.35f,0.55f,0.20f,0.40f,0.45f}, /* Nouvelle-Écosse */
    {0.35f,0.55f,0.20f,0.35f,0.45f}, /* Nouveau-Brunswick */
    {0.35f,0.50f,0.20f,0.25f,0.55f}, /* Saskatchewan */
    {0.30f,0.45f,0.15f,0.30f,0.40f}, /* Terre-Neuve */
};

/* Références hors des salles actuelles (pour de futures salles « pays ») : code ISO à 2 lettres. */
typedef struct { const char *cc; float p[PG_DISC_COUNT]; } PgPopRef;
static const PgPopRef kPopWorld[] = {
    {"CN", {1.00f,0.60f,0.10f,0.30f,0.85f}}, {"ES", {0.40f,0.85f,1.00f,0.70f,0.45f}},
    {"JP", {0.85f,0.70f,0.30f,0.40f,0.75f}}, {"KR", {0.80f,0.60f,0.20f,0.30f,0.75f}},
    {"ID", {0.40f,0.40f,0.20f,0.40f,1.00f}}, {"MY", {0.45f,0.40f,0.20f,0.40f,0.95f}},
    {"IN", {0.55f,0.55f,0.20f,0.30f,0.85f}}, {"DK", {0.40f,0.60f,0.45f,0.30f,0.80f}},
    {"SE", {0.70f,0.70f,0.80f,0.30f,0.40f}}, {"DE", {0.75f,0.75f,0.40f,0.40f,0.50f}},
    {"FR", {0.55f,0.85f,0.55f,0.50f,0.45f}}, {"IT", {0.40f,0.80f,0.80f,0.80f,0.30f}},
    {"AR", {0.35f,0.75f,0.90f,0.50f,0.20f}}, {"BR", {0.50f,0.60f,0.60f,1.00f,0.30f}},
    {"TW", {0.85f,0.55f,0.20f,0.30f,0.80f}}, {"SG", {0.75f,0.50f,0.30f,0.30f,0.75f}},
    {"US", {0.40f,0.80f,0.40f,0.60f,0.30f}}, {"MX", {0.40f,0.55f,0.85f,0.60f,0.20f}},
    {"RU", {0.60f,0.65f,0.25f,0.25f,0.45f}}, {"CA", {0.50f,0.65f,0.25f,0.35f,0.60f}},
};

float pg_crowd_popularity(int arena, int disc) {
    if (disc < 0 || disc >= PG_DISC_COUNT) disc = PG_DISC_PINGPONG;
    if (arena < 0 || arena >= PG_ARENA_COUNT) return 0.4f;
    return kPop[arena][disc];
}

float pg_crowd_popularity_country(const char *cc, int disc) {
    unsigned i;
    if (!cc || disc < 0 || disc >= PG_DISC_COUNT) return 0.4f;
    for (i = 0; i < sizeof kPopWorld / sizeof kPopWorld[0]; i++)
        if (cc[0] == kPopWorld[i].cc[0] && cc[1] == kPopWorld[i].cc[1]) return kPopWorld[i].p[disc];
    return 0.4f;
}

/* Voisins proches (même pays ou de part et d'autre d'une frontière). */
static const unsigned char kNear[][2] = {
    {0, 6}, {1, 2}, {1, 7}, {3, 11}, {0, 18}, {0, 20}, {5, 20},
    {9, 10}, {10, 12}, {8, 12}, {14, 15}, {14, 16}, {16, 17}, {17, 13},
    {18, 20}, {18, 24}, {23, 24}, {18, 26}, {19, 21}, {21, 25}, {25, 22}, {22, 20},
};

static int pg_crowd_near(int a, int b) {
    unsigned i;
    for (i = 0; i < sizeof kNear / sizeof kNear[0]; i++) {
        if ((kNear[i][0] == a && kNear[i][1] == b) || (kNear[i][0] == b && kNear[i][1] == a)) return 1;
    }
    return 0;
}

static int pg_crowd_land(int a) {
    if (a < 8) return 0;   /* États-Unis */
    if (a < 13) return 1;  /* Mexique */
    if (a < 18) return 2;  /* Russie */
    return 3;              /* Canada */
}

/* Pays de la salle (code ISO) : États-Unis, Mexique, Russie, Canada. */
const char *pg_arena_country_code(int arena) {
    static const char *const cc[4] = {"US", "MX", "RU", "CA"};
    if (arena < 0 || arena >= PG_ARENA_COUNT) return "";
    return cc[pg_crowd_land(arena)];
}

/* Popularité de la discipline dans la salle hôte : 75 % région, 25 % pays hôte. */
float pg_crowd_host_popularity(int arena, int disc) {
    if (arena < 0 || arena >= PG_ARENA_COUNT) return pg_crowd_popularity(arena, disc);
    return 0.75f * pg_crowd_popularity(arena, disc) + 0.25f * pg_crowd_popularity_country(pg_arena_country_code(arena), disc);
}

float pg_crowd_affinity(int host, int arena) {
    int same;
    if (host < 0 || host >= PG_ARENA_COUNT || arena < 0 || arena >= PG_ARENA_COUNT) return 0.0f;
    if (host == arena) return 1.0f;
    same = pg_crowd_land(host) == pg_crowd_land(arena);
    if (same && pg_crowd_near(host, arena)) return 0.40f;   /* voisin du même pays */
    if (same) return 0.30f;                                 /* même pays */
    if (pg_crowd_near(host, arena)) return 0.20f;           /* voisin transfrontalier */
    {
        int lh = pg_crowd_land(host), la = pg_crowd_land(arena);
        /* pays voisins (É.-U.–Canada, É.-U.–Mexique) */
        if ((lh == 0 && (la == 1 || la == 3)) || (la == 0 && (lh == 1 || lh == 3))) return 0.08f;
    }
    return 0.0f;
}

static float clampf_(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void pg_crowd_compute(const PgCrowdIn *in, PgCrowdOut *out) {
    float al, ar, p, gap, rk = 0.0f, base, mom, inten;
    int decisive = 0, dl, ds;
    if (!out) return;
    out->share_l = out->base_l = 0.5f;
    out->intensity = 0.3f;
    out->popularity = 0.4f;
    if (!in) return;
    al = pg_crowd_affinity(in->host_arena, in->arena_l);
    ar = pg_crowd_affinity(in->host_arena, in->arena_r);
    p = pg_crowd_host_popularity(in->host_arena, in->discipline);
    if (in->rounds > 1) rk = clampf_((float)in->round / (float)(in->rounds - 1), 0.0f, 1.0f);
    /* Écart local / étranger : 65 % (discipline peu suivie) … 72 % (discipline reine), +8 % en finale. */
    gap = (0.15f + 0.07f * p) * (1.0f + 0.08f * rk);
    base = 0.5f + (al - ar) * gap;
    /* Série : sympathie pour le camp mené (1,5 % par match de retard, max 4 %). */
    if (in->wins_needed > 0) {
        ds = in->series_r - in->series_l;
        base += clampf_(0.015f * (float)ds, -0.04f, 0.04f);
        decisive = in->series_l == in->wins_needed - 1 && in->series_r == in->wins_needed - 1;
        if (decisive && al != ar) base += (al > ar ? 0.02f : -0.02f);
    }
    out->base_l = clampf_(base, 0.15f, 0.85f);
    /* Score : effet d'entraînement vers le camp qui mène (0,6 % par point, max 3 %). */
    dl = in->score_l - in->score_r;
    mom = clampf_(0.006f * (float)dl, -0.03f, 0.03f);
    out->share_l = clampf_(out->base_l + mom, 0.15f, 0.85f);
    inten = 0.25f + 0.45f * p + 0.15f * rk + (decisive ? 0.12f : 0.0f);
    if ((in->score_l + in->score_r) > 0 && (dl >= -1 && dl <= 1)) inten += 0.08f;
    out->intensity = clampf_(inten, 0.0f, 1.0f);
    out->popularity = p;
}

static unsigned pg_crowd_hash(unsigned a, unsigned b) {
    unsigned x = a + b * 0x9E3779B9u;
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return x;
}

int pg_crowd_fan_side(unsigned seed, int index, float base_l) {
    unsigned h = pg_crowd_hash(seed ^ 0xFA75u, (unsigned)index);
    float u = (float)(h & 0x00FFFFFFu) / 16777216.0f;
    return u < base_l ? PG_SIDE_LEFT : PG_SIDE_RIGHT;
}

float pg_crowd_local_agitation(int host, int arena_l, int arena_r, int side) {
    float al, ar;
    if (side != PG_SIDE_LEFT && side != PG_SIDE_RIGHT) return 1.0f;
    al = pg_crowd_affinity(host, arena_l);
    ar = pg_crowd_affinity(host, arena_r);
    if (al == ar) return 1.0f;
    if (side == PG_SIDE_LEFT) return (al > ar) ? PG_CROWD_LOCAL_AGITATION : 1.0f;
    return (ar > al) ? PG_CROWD_LOCAL_AGITATION : 1.0f;
}

void pg_crowd_local_mix(int host, int arena_l, int arena_r, float share_l, float *loud, float *pan_share) {
    float gL, gR, s, wL, wR, sum;
    gL = pg_crowd_local_agitation(host, arena_l, arena_r, PG_SIDE_LEFT);
    gR = pg_crowd_local_agitation(host, arena_l, arena_r, PG_SIDE_RIGHT);
    s = share_l;
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    wL = s * gL;
    wR = (1.0f - s) * gR;
    sum = wL + wR;
    if (loud) *loud = (sum > 0.0f) ? sum : 1.0f;
    if (pan_share) *pan_share = (sum > 0.0f) ? (wL / sum) : 0.5f;
}

/* Coordonnées réelles (degrés) de la ville de chaque salle, pour la vue planète. */
static const float kGeo[PG_ARENA_COUNT][2] = {
    {40.71f,-74.01f}, {33.45f,-112.07f}, {34.05f,-118.24f}, {29.76f,-95.37f}, {25.79f,-80.13f},
    {41.88f,-87.63f}, {42.36f,-71.06f}, {39.74f,-104.99f}, {20.97f,-89.62f}, {20.67f,-103.35f},
    {19.43f,-99.13f}, {25.69f,-100.32f}, {17.07f,-96.73f}, {55.03f,82.92f}, {55.76f,37.62f},
    {59.94f,30.31f}, {55.79f,49.12f}, {56.84f,60.61f}, {46.81f,-71.21f}, {49.28f,-123.12f},
    {43.65f,-79.38f}, {51.05f,-114.07f}, {49.90f,-97.14f}, {44.49f,-63.75f}, {45.96f,-66.64f},
    {52.13f,-106.67f}, {47.56f,-52.71f},
};

int pg_arena_geo(int i, float *lat, float *lon) {
    if (i < 0 || i >= PG_ARENA_COUNT) return 0;
    if (lat) *lat = kGeo[i][0];
    if (lon) *lon = kGeo[i][1];
    return 1;
}
