/* Joueur Pong 3D articulé : IK deux os, couleurs et matières propres au personnage. */
#include "pg_player_rig.h"

#include <math.h>
#include <string.h>

static const float kSkin[][3] = {
    {0.98f, 0.84f, 0.72f}, {0.93f, 0.76f, 0.60f}, {0.85f, 0.66f, 0.48f}, {0.74f, 0.54f, 0.38f},
    {0.62f, 0.43f, 0.30f}, {0.50f, 0.34f, 0.24f}, {0.38f, 0.25f, 0.18f}, {0.88f, 0.70f, 0.55f}
};
static const float kHair[][3] = {
    {0.08f, 0.06f, 0.05f}, {0.28f, 0.17f, 0.09f}, {0.45f, 0.30f, 0.16f},
    {0.12f, 0.09f, 0.08f}, {0.62f, 0.48f, 0.30f}, {0.05f, 0.05f, 0.06f}
};

static float clampf(float v, float a, float b) {
    return v < a ? a : (v > b ? b : v);
}

static float len3(float x, float y, float z) {
    return sqrtf(x * x + y * y + z * z);
}

static void norm3(float *x, float *y, float *z) {
    float l = len3(*x, *y, *z);
    if (l < 1e-5f) {
        *x = 0.f; *y = 1.f; *z = 0.f;
        return;
    }
    *x /= l; *y /= l; *z /= l;
}

static int str_has(const char *s, const char *needle) {
    return s && needle && strstr(s, needle) != NULL;
}

void pg_player_rig_palette(int char_id, float cloth[3], float skin[3], float hair[3], float accent[3]) {
    const PgCharInfo *ch = pg_char_get(char_id);
    int id = char_id;
    float neon[3], acc[3];
    if (id < 0) id = 0;
    if (id >= PG_CHAR_COUNT) id = PG_CHAR_COUNT - 1;
    pg_char_rgb(ch ? ch->neon : 0x00F0FFu, neon);
    pg_char_rgb(ch ? ch->accent : 0xFF2BD6u, acc);
    if (skin) {
        int si = (id * 3 + id / 8) % 8;
        skin[0] = kSkin[si][0]; skin[1] = kSkin[si][1]; skin[2] = kSkin[si][2];
    }
    if (hair) {
        int hi = id % 6;
        hair[0] = kHair[hi][0]; hair[1] = kHair[hi][1]; hair[2] = kHair[hi][2];
        if (ch && str_has(ch->hair, "bald")) {
            hair[0] = skin ? skin[0] * 0.55f : 0.2f;
            hair[1] = skin ? skin[1] * 0.55f : 0.15f;
            hair[2] = skin ? skin[2] * 0.55f : 0.12f;
        }
    }
    if (accent) {
        accent[0] = acc[0]; accent[1] = acc[1]; accent[2] = acc[2];
    }
    if (cloth) {
        const char *o = ch ? ch->outfit : "";
        cloth[0] = neon[0]; cloth[1] = neon[1]; cloth[2] = neon[2];
        if (str_has(o, "tuxedo") || str_has(o, "suit")) {
            cloth[0] = 0.10f + neon[0] * 0.18f;
            cloth[1] = 0.11f + neon[1] * 0.18f;
            cloth[2] = 0.14f + neon[2] * 0.22f;
        } else if (str_has(o, "hoodie")) {
            cloth[0] = 0.16f + neon[0] * 0.45f;
            cloth[1] = 0.17f + neon[1] * 0.45f;
            cloth[2] = 0.22f + neon[2] * 0.45f;
        } else if (str_has(o, "track") || str_has(o, "bomber")) {
            cloth[0] = 0.12f + neon[0] * 0.55f;
            cloth[1] = 0.13f + neon[1] * 0.55f;
            cloth[2] = 0.16f + neon[2] * 0.55f;
        } else if (str_has(o, "cardigan") || str_has(o, "coat")) {
            cloth[0] = 0.22f + acc[0] * 0.35f;
            cloth[1] = 0.16f + acc[1] * 0.35f;
            cloth[2] = 0.20f + acc[2] * 0.35f;
        } else if (str_has(o, "vest")) {
            cloth[0] = 0.28f + acc[0] * 0.30f;
            cloth[1] = 0.18f + acc[1] * 0.30f;
            cloth[2] = 0.14f + acc[2] * 0.30f;
        }
    }
}

static int push_part(PgRigPart *out, int cap, int *n,
                     float x, float y, float z, float rx, float ry, float rz,
                     float sx, float sy, float sz,
                     float r, float g, float b, float a, float glow, int kind,
                     int region, int slice) {
    PgRigPart *p;
    if (!out || *n >= cap) return 0;
    p = &out[*n];
    p->pos[0] = x; p->pos[1] = y; p->pos[2] = z;
    p->rot[0] = rx; p->rot[1] = ry; p->rot[2] = rz;
    p->size[0] = sx; p->size[1] = sy; p->size[2] = sz;
    p->rgba[0] = r; p->rgba[1] = g; p->rgba[2] = b; p->rgba[3] = a;
    p->glow = glow;
    p->kind = kind;
    p->region = region;
    p->slice = slice;
    (*n)++;
    return 1;
}

static void bone_basis(float ax, float ay, float az, float bx, float by, float bz,
                       float *cx, float *cy, float *cz, float *rx, float *ry, float *rz, float *length) {
    float dx = bx - ax, dy = by - ay, dz = bz - az;
    *length = len3(dx, dy, dz);
    *cx = 0.5f * (ax + bx);
    *cy = 0.5f * (ay + by);
    *cz = 0.5f * (az + bz);
    *ry = atan2f(dx, dz);
    *rx = atan2f(-dy, sqrtf(dx * dx + dz * dz));
    *rz = 0.f;
}

static void emit_wire_box(PgRigPart *out, int cap, int *n,
                          float x, float y, float z, float sx, float sy, float sz,
                          float r, float g, float b, float a, float glow,
                          int region, int slice) {
    float t = 0.016f;
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    push_part(out, cap, n, x - hx, y, z - hz, 0, 0, 0, t, sy, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x + hx, y, z - hz, 0, 0, 0, t, sy, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x - hx, y, z + hz, 0, 0, 0, t, sy, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x + hx, y, z + hz, 0, 0, 0, t, sy, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x, y - hy, z - hz, 0, 0, 0, sx, t, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x, y + hy, z - hz, 0, 0, 0, sx, t, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x, y - hy, z + hz, 0, 0, 0, sx, t, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x, y + hy, z + hz, 0, 0, 0, sx, t, t, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x - hx, y - hy, z, 0, 0, 0, t, t, sz, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x + hx, y - hy, z, 0, 0, 0, t, t, sz, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x - hx, y + hy, z, 0, 0, 0, t, t, sz, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
    push_part(out, cap, n, x + hx, y + hy, z, 0, 0, 0, t, t, sz, r, g, b, a, glow, PG_RIG_WIRE, region, slice);
}

static void emit_volume(PgRigPart *out, int cap, int *n,
                        float x, float y, float z, float rx, float ry, float rz,
                        float sx, float sy, float sz,
                        float r, float g, float b, float fill_a, float wire_a, float glow,
                        int region, int slice) {
    push_part(out, cap, n, x, y, z, rx, ry, rz, sx, sy, sz, r, g, b, fill_a, glow * 0.20f, PG_RIG_FILL, region, slice);
    emit_wire_box(out, cap, n, x, y, z, sx, sy, sz, r, g, b, wire_a, glow, region, slice);
}

static void emit_bone(PgRigPart *out, int cap, int *n,
                      float ax, float ay, float az, float bx, float by, float bz,
                      float thick, float r, float g, float b, float fill_a, float wire_a, float glow,
                      int region, int slice) {
    float cx, cy, cz, rx, ry, rz, length;
    bone_basis(ax, ay, az, bx, by, bz, &cx, &cy, &cz, &rx, &ry, &rz, &length);
    if (length < 0.02f) length = 0.02f;
    emit_volume(out, cap, n, cx, cy, cz, rx, ry, rz, thick, length, thick,
                r, g, b, fill_a, wire_a, glow, region, slice);
}

static void emit_joint(PgRigPart *out, int cap, int *n,
                       float x, float y, float z, float s,
                       float r, float g, float b, int slice) {
    push_part(out, cap, n, x, y, z, 0, 0, 0, s, s, s, r, g, b, 0.38f, 0.40f, PG_RIG_JOINT, PG_RIG_REG_SKIN, slice);
}

static void solve_arm(float sh[3], float target[3], float upper, float lower,
                      float pole_x, float pole_z, float elbow[3], float hand[3]) {
    float dx = target[0] - sh[0];
    float dy = target[1] - sh[1];
    float dz = target[2] - sh[2];
    float dist = len3(dx, dy, dz);
    float maxd = upper + lower - 0.02f;
    float mind = fabsf(upper - lower) + 0.02f;
    float nx, ny, nz, px, py, pz, reach, cos_a, sin_a;
    if (dist < 1e-4f) dist = 1e-4f;
    nx = dx / dist; ny = dy / dist; nz = dz / dist;
    reach = clampf(dist, mind, maxd);
    hand[0] = sh[0] + nx * reach;
    hand[1] = sh[1] + ny * reach;
    hand[2] = sh[2] + nz * reach;
    px = pole_x; py = 0.15f; pz = pole_z;
    {
        float dot = px * nx + py * ny + pz * nz;
        px -= nx * dot; py -= ny * dot; pz -= nz * dot;
    }
    norm3(&px, &py, &pz);
    cos_a = (upper * upper + reach * reach - lower * lower) / (2.f * upper * reach);
    cos_a = clampf(cos_a, -1.f, 1.f);
    sin_a = sqrtf(fmaxf(0.f, 1.f - cos_a * cos_a));
    elbow[0] = sh[0] + nx * (cos_a * upper) + px * (sin_a * upper);
    elbow[1] = sh[1] + ny * (cos_a * upper) + py * (sin_a * upper);
    elbow[2] = sh[2] + nz * (cos_a * upper) + pz * (sin_a * upper);
}

int pg_player_rig(const PgGame *g, int side, float time_sec, float hit,
                  PgRigPart *out, int cap) {
    int n = 0;
    float pad[3], psz[3], ball[3], bvel[3], brad = 0.f;
    const PgCharInfo *ch;
    float cloth[3], skin[3], hair[3], acc[3];
    float height, bulk, h, face, stand_z, px, pz;
    float fill_a = 0.24f, wire_a = 0.72f;
    float smash, crouch, hip_y, torso_y, head_y, shoulder_y;
    float shL[3], shR[3], elL[3], elR[3], hdL[3], hdR[3];
    float tgtR[3], tgtL[3];
    float hipL[3], hipR[3], kneeL[3], kneeR[3], footL[3], footR[3];
    float sway, stride;
    int lefty, cid, k;
    float racket_hand;

    if (!g || !out || cap <= 0) return 0;
    if (side != PG_SIDE_LEFT && side != PG_SIDE_RIGHT) return 0;

    pg_paddle_get(g, side, pad, psz);
    pg_ball_get(g, ball, bvel, &brad);
    cid = pg_char_id(g, side);
    ch = pg_char_get(cid);
    pg_player_rig_palette(cid, cloth, skin, hair, acc);
    height = ch ? ch->body.height : 1.f;
    bulk = ch ? ch->body.bulk : 1.f;
    lefty = ch ? ch->left_handed : 0;
    h = height * 2.15f;
    face = (pad[2] >= 0.f) ? -1.f : 1.f;
    /* Derrière la raquette, légèrement décalé sur le côté pour rester visible
     * même quand le mur de fond est opaque (caméra trois-quarts). */
    stand_z = pad[2] - face * 0.92f;
    px = pad[0] + ((side == PG_SIDE_LEFT) ? -0.62f : 0.62f);
    pz = stand_z;
    smash = clampf(hit, 0.f, 1.f);
    crouch = clampf((1.15f - pad[1]) * 0.18f, 0.f, 0.16f);
    sway = sinf(time_sec * 2.2f + (float)side) * 0.03f;
    stride = sinf(time_sec * 7.5f + pad[0] * 0.8f) * 0.10f;

    hip_y = 0.92f * height - crouch;
    torso_y = hip_y + 0.38f * h * 0.45f;
    shoulder_y = hip_y + 0.62f * h * 0.42f + smash * 0.06f;
    head_y = shoulder_y + 0.28f * height;

    /* Torse texturé / coloré, tête peau, hanches vêtement. */
    emit_volume(out, cap, &n, px, torso_y, pz, 0, 0, 0,
                0.42f * bulk, 0.52f * h * 0.42f, 0.24f * bulk,
                cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.28f, PG_RIG_REG_CLOTH, cid);
    emit_volume(out, cap, &n, px, head_y, pz + face * 0.02f, 0, 0, 0,
                0.26f, 0.28f, 0.26f,
                skin[0], skin[1], skin[2], fill_a + 0.04f, wire_a, 0.22f, PG_RIG_REG_FACE, cid);
    emit_volume(out, cap, &n, px, hip_y, pz, 0, 0, 0,
                0.38f * bulk, 0.12f, 0.22f * bulk,
                cloth[0] * 0.85f, cloth[1] * 0.85f, cloth[2] * 0.85f, fill_a, wire_a, 0.20f, PG_RIG_REG_CLOTH, cid);
    emit_joint(out, cap, &n, px - 0.22f * bulk, shoulder_y, pz, 0.08f, cloth[0], cloth[1], cloth[2], cid);
    emit_joint(out, cap, &n, px + 0.22f * bulk, shoulder_y, pz, 0.08f, cloth[0], cloth[1], cloth[2], cid);
    emit_joint(out, cap, &n, px, head_y - 0.16f, pz, 0.07f, skin[0], skin[1], skin[2], cid);

    /* Cheveux / tête selon le style du personnage. */
    if (ch && !str_has(ch->hair, "bald")) {
        emit_volume(out, cap, &n, px, head_y + 0.14f, pz - 0.02f, 0, 0, 0,
                    0.28f, 0.08f, 0.26f, hair[0], hair[1], hair[2], fill_a + 0.06f, wire_a, 0.18f,
                    PG_RIG_REG_HAIR, cid);
        if (str_has(ch->hair, "long") || str_has(ch->hair, "ponytail")) {
            for (k = 0; k < 3; k++) {
                float w = sinf(time_sec * 6.f + (float)k) * 0.03f;
                emit_volume(out, cap, &n, px + w, head_y - 0.02f - (float)k * 0.10f, pz - 0.16f, 0, 0, 0,
                            0.08f, 0.12f, 0.07f, hair[0], hair[1], hair[2], fill_a + 0.04f, wire_a * 0.85f, 0.12f,
                            PG_RIG_REG_HAIR, cid);
            }
        }
    }
    if (ch && ch->hat && strcmp(ch->hat, "none") != 0) {
        emit_volume(out, cap, &n, px, head_y + 0.18f, pz, 0, 0, 0,
                    0.34f, 0.07f, 0.34f, acc[0], acc[1], acc[2], fill_a + 0.05f, wire_a, 0.30f,
                    PG_RIG_REG_CLOTH, cid);
    }
    if (ch && ch->scarf) {
        emit_volume(out, cap, &n, px, torso_y + 0.16f, pz + face * 0.12f, 0, 0, 0,
                    0.22f, 0.08f, 0.08f, acc[0], acc[1], acc[2], fill_a + 0.04f, wire_a, 0.25f,
                    PG_RIG_REG_CLOTH, cid);
    }
    if (ch && ch->glasses && strcmp(ch->glasses, "none") != 0) {
        emit_volume(out, cap, &n, px, head_y + 0.03f, pz + face * 0.13f, 0, 0, 0,
                    0.20f, 0.05f, 0.04f, 0.12f, 0.12f, 0.14f, 0.32f, 0.55f, 0.10f,
                    PG_RIG_REG_FACE, cid);
    }

    hipL[0] = px - 0.12f; hipL[1] = hip_y; hipL[2] = pz;
    hipR[0] = px + 0.12f; hipR[1] = hip_y; hipR[2] = pz;
    kneeL[0] = px - 0.13f; kneeL[1] = hip_y * 0.52f; kneeL[2] = pz + stride + face * 0.04f;
    kneeR[0] = px + 0.13f; kneeR[1] = hip_y * 0.52f; kneeR[2] = pz - stride + face * 0.04f;
    footL[0] = px - 0.13f; footL[1] = 0.05f; footL[2] = pz + stride * 1.3f + face * 0.06f;
    footR[0] = px + 0.13f; footR[1] = 0.05f; footR[2] = pz - stride * 1.3f + face * 0.06f;
    emit_bone(out, cap, &n, hipL[0], hipL[1], hipL[2], kneeL[0], kneeL[1], kneeL[2],
              0.11f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);
    emit_bone(out, cap, &n, kneeL[0], kneeL[1], kneeL[2], footL[0], footL[1], footL[2],
              0.10f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);
    emit_bone(out, cap, &n, hipR[0], hipR[1], hipR[2], kneeR[0], kneeR[1], kneeR[2],
              0.11f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);
    emit_bone(out, cap, &n, kneeR[0], kneeR[1], kneeR[2], footR[0], footR[1], footR[2],
              0.10f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);
    emit_joint(out, cap, &n, hipL[0], hipL[1], hipL[2], 0.08f, acc[0], acc[1], acc[2], cid);
    emit_joint(out, cap, &n, hipR[0], hipR[1], hipR[2], 0.08f, acc[0], acc[1], acc[2], cid);
    emit_joint(out, cap, &n, kneeL[0], kneeL[1], kneeL[2], 0.07f, acc[0], acc[1], acc[2], cid);
    emit_joint(out, cap, &n, kneeR[0], kneeR[1], kneeR[2], 0.07f, acc[0], acc[1], acc[2], cid);
    emit_volume(out, cap, &n, footL[0], 0.04f, footL[2] + face * 0.04f, 0, 0, 0,
                0.12f, 0.06f, 0.20f, acc[0], acc[1], acc[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);
    emit_volume(out, cap, &n, footR[0], 0.04f, footR[2] + face * 0.04f, 0, 0, 0,
                0.12f, 0.06f, 0.20f, acc[0], acc[1], acc[2], fill_a, wire_a, 0.18f, PG_RIG_REG_CLOTH, cid);

    racket_hand = lefty ? -1.f : 1.f;
    shR[0] = px + 0.22f * bulk; shR[1] = shoulder_y; shR[2] = pz;
    shL[0] = px - 0.22f * bulk; shL[1] = shoulder_y; shL[2] = pz;

    tgtR[0] = pad[0] + 0.04f;
    tgtR[1] = pad[1] - psz[1] * 0.42f - smash * 0.04f;
    tgtR[2] = pad[2] - face * 0.02f;
    tgtL[0] = px - 0.28f * bulk;
    tgtL[1] = shoulder_y - 0.38f + sway + smash * 0.08f;
    tgtL[2] = pz + face * 0.18f;

    if (racket_hand < 0.f) {
        tgtL[0] = pad[0] - 0.04f;
        tgtL[1] = pad[1] - psz[1] * 0.42f - smash * 0.04f;
        tgtL[2] = pad[2] - face * 0.02f;
        tgtR[0] = px + 0.28f * bulk;
        tgtR[1] = shoulder_y - 0.38f - sway + smash * 0.08f;
        tgtR[2] = pz + face * 0.18f;
    }

    if (smash > 0.05f) {
        if (racket_hand >= 0.f) tgtR[2] += face * 0.10f * smash;
        else tgtL[2] += face * 0.10f * smash;
    }

    solve_arm(shR, tgtR, 0.32f * height, 0.30f * height, 0.55f, -face * 0.35f, elR, hdR);
    solve_arm(shL, tgtL, 0.32f * height, 0.30f * height, -0.55f, -face * 0.35f, elL, hdL);

    emit_bone(out, cap, &n, shR[0], shR[1], shR[2], elR[0], elR[1], elR[2],
              0.09f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.24f, PG_RIG_REG_CLOTH, cid);
    emit_bone(out, cap, &n, elR[0], elR[1], elR[2], hdR[0], hdR[1], hdR[2],
              0.08f, skin[0], skin[1], skin[2], fill_a, wire_a, 0.20f, PG_RIG_REG_SKIN, cid);
    emit_bone(out, cap, &n, shL[0], shL[1], shL[2], elL[0], elL[1], elL[2],
              0.09f, cloth[0], cloth[1], cloth[2], fill_a, wire_a, 0.24f, PG_RIG_REG_CLOTH, cid);
    emit_bone(out, cap, &n, elL[0], elL[1], elL[2], hdL[0], hdL[1], hdL[2],
              0.08f, skin[0], skin[1], skin[2], fill_a, wire_a, 0.20f, PG_RIG_REG_SKIN, cid);
    emit_joint(out, cap, &n, elR[0], elR[1], elR[2], 0.07f, skin[0], skin[1], skin[2], cid);
    emit_joint(out, cap, &n, elL[0], elL[1], elL[2], 0.07f, skin[0], skin[1], skin[2], cid);
    emit_joint(out, cap, &n, hdR[0], hdR[1], hdR[2], 0.075f, skin[0], skin[1], skin[2], cid);
    emit_joint(out, cap, &n, hdL[0], hdL[1], hdL[2], 0.075f, skin[0], skin[1], skin[2], cid);

    (void)ball;
    return n;
}
