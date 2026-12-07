/* Intégration / cœur : Master-Bait — matrices colonne-majeur. */
#include "pong3d.h"

#include <math.h>
#include <string.h>

static float pg_radians(float deg) { return deg * 0.01745329251f; }

static void pg_zero(float m[16]) { memset(m, 0, 16 * sizeof(float)); }

void pg_mat4_mul(float out[16], const float a[16], const float b[16]) {
    float t[16];
    int c, r, k;
    for (c = 0; c < 4; c++) {
        for (r = 0; r < 4; r++) {
            float s = 0.0f;
            for (k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k];
            t[c * 4 + r] = s;
        }
    }
    memcpy(out, t, sizeof(t));
}

void pg_mat4_perspective(float m[16], float fov_deg, float aspect, float znear, float zfar) {
    float f;
    pg_zero(m);
    if (aspect < 0.01f) aspect = 0.01f;
    f = 1.0f / tanf(pg_radians(fov_deg) * 0.5f);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = zfar / (znear - zfar);
    m[11] = -1.0f;
    m[14] = (zfar * znear) / (znear - zfar);
}

void pg_mat4_look_at(float m[16], const float eye[3], const float target[3], const float up[3]) {
    float zx, zy, zz, xx, xy, xz, yx, yy, yz, len;
    float ux, uy, uz;
    pg_zero(m);
    zx = eye[0] - target[0];
    zy = eye[1] - target[1];
    zz = eye[2] - target[2];
    len = sqrtf(zx * zx + zy * zy + zz * zz);
    if (len < 1e-6f) len = 1.0f;
    zx /= len;
    zy /= len;
    zz /= len;
    ux = up[0];
    uy = up[1];
    uz = up[2];
    xx = uy * zz - uz * zy;
    xy = uz * zx - ux * zz;
    xz = ux * zy - uy * zx;
    len = sqrtf(xx * xx + xy * xy + xz * xz);
    /* up parallèle à la visée : œil pile au-dessus de la cible avec
     * up = (0, 1, 0). Le produit vectoriel est nul et la base de la
     * vue s'effondre (tout l'écran se projette au même point). On
     * choisit alors l'axe monde le moins aligné avec la visée. */
    if (len < 1e-4f) {
        if (fabsf(zy) >= fabsf(zx) && fabsf(zy) >= fabsf(zz)) {
            ux = 0.0f; uy = 0.0f; uz = -1.0f;
        } else if (fabsf(zx) >= fabsf(zz)) {
            ux = 0.0f; uy = 1.0f; uz = 0.0f;
        } else {
            ux = 1.0f; uy = 0.0f; uz = 0.0f;
        }
        xx = uy * zz - uz * zy;
        xy = uz * zx - ux * zz;
        xz = ux * zy - uy * zx;
        len = sqrtf(xx * xx + xy * xy + xz * xz);
    }
    if (len < 1e-6f) len = 1.0f;
    xx /= len;
    xy /= len;
    xz /= len;
    yx = zy * xz - zz * xy;
    yy = zz * xx - zx * xz;
    yz = zx * xy - zy * xx;
    m[0] = xx;
    m[1] = yx;
    m[2] = zx;
    m[4] = xy;
    m[5] = yy;
    m[6] = zy;
    m[8] = xz;
    m[9] = yz;
    m[10] = zz;
    m[12] = -(xx * eye[0] + xy * eye[1] + xz * eye[2]);
    m[13] = -(yx * eye[0] + yy * eye[1] + yz * eye[2]);
    m[14] = -(zx * eye[0] + zy * eye[1] + zz * eye[2]);
    m[15] = 1.0f;
}

static void rot_x(float m[16], float a) {
    float c = cosf(a), s = sinf(a);
    pg_zero(m);
    m[0] = 1;
    m[5] = c;
    m[6] = s;
    m[9] = -s;
    m[10] = c;
    m[15] = 1;
}

static void rot_y(float m[16], float a) {
    float c = cosf(a), s = sinf(a);
    pg_zero(m);
    m[0] = c;
    m[2] = -s;
    m[5] = 1;
    m[8] = s;
    m[10] = c;
    m[15] = 1;
}

static void rot_z(float m[16], float a) {
    float c = cosf(a), s = sinf(a);
    pg_zero(m);
    m[0] = c;
    m[1] = s;
    m[4] = -s;
    m[5] = c;
    m[10] = 1;
    m[15] = 1;
}

void pg_mat4_trs(float m[16], float tx, float ty, float tz,
                 float rx, float ry, float rz,
                 float sx, float sy, float sz) {
    float s[16], rzm[16], rym[16], rxm[16], t[16];
    float a[16], b[16];
    pg_zero(s);
    s[0] = sx;
    s[5] = sy;
    s[10] = sz;
    s[15] = 1;
    rot_z(rzm, rz);
    rot_x(rxm, rx);
    rot_y(rym, ry);
    pg_zero(t);
    t[0] = t[5] = t[10] = t[15] = 1;
    t[12] = tx;
    t[13] = ty;
    t[14] = tz;
    /* T * Ry * Rx * Rz * S */
    pg_mat4_mul(a, rzm, s);
    pg_mat4_mul(b, rxm, a);
    pg_mat4_mul(a, rym, b);
    pg_mat4_mul(m, t, a);
}
