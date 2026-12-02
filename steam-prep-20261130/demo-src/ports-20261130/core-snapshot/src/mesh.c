/* Intégration / cœur : Master-Bait — cube unité pour le rendu. */
#include "pong3d.h"

#include <math.h>

static PgVert mkv(float x, float y, float z, float nx, float ny, float nz) {
    PgVert v;
    v.x = x;
    v.y = y;
    v.z = z;
    v.nx = nx;
    v.ny = ny;
    v.nz = nz;
    return v;
}

static void emit_face(PgVert *o, int *n, int cap,
                      PgVert a, PgVert b, PgVert c, PgVert d) {
    /* Deux triangles CCW : a-b-c et a-c-d. */
    if (o && *n + 6 <= cap) {
        o[(*n)++] = a;
        o[(*n)++] = b;
        o[(*n)++] = c;
        o[(*n)++] = a;
        o[(*n)++] = c;
        o[(*n)++] = d;
    } else if (!o) {
        *n += 6;
    }
}

int pg_mesh_cube(PgVert *out, int cap) {
    int n = 0;
    /* Demi-taille 0.5, faces vers l'extérieur. */
    emit_face(out, &n, cap, /* +Z */
              mkv(-0.5f, -0.5f, 0.5f, 0, 0, 1),
              mkv(0.5f, -0.5f, 0.5f, 0, 0, 1),
              mkv(0.5f, 0.5f, 0.5f, 0, 0, 1),
              mkv(-0.5f, 0.5f, 0.5f, 0, 0, 1));
    emit_face(out, &n, cap, /* -Z */
              mkv(0.5f, -0.5f, -0.5f, 0, 0, -1),
              mkv(-0.5f, -0.5f, -0.5f, 0, 0, -1),
              mkv(-0.5f, 0.5f, -0.5f, 0, 0, -1),
              mkv(0.5f, 0.5f, -0.5f, 0, 0, -1));
    emit_face(out, &n, cap, /* +X */
              mkv(0.5f, -0.5f, 0.5f, 1, 0, 0),
              mkv(0.5f, -0.5f, -0.5f, 1, 0, 0),
              mkv(0.5f, 0.5f, -0.5f, 1, 0, 0),
              mkv(0.5f, 0.5f, 0.5f, 1, 0, 0));
    emit_face(out, &n, cap, /* -X */
              mkv(-0.5f, -0.5f, -0.5f, -1, 0, 0),
              mkv(-0.5f, -0.5f, 0.5f, -1, 0, 0),
              mkv(-0.5f, 0.5f, 0.5f, -1, 0, 0),
              mkv(-0.5f, 0.5f, -0.5f, -1, 0, 0));
    emit_face(out, &n, cap, /* +Y */
              mkv(-0.5f, 0.5f, 0.5f, 0, 1, 0),
              mkv(0.5f, 0.5f, 0.5f, 0, 1, 0),
              mkv(0.5f, 0.5f, -0.5f, 0, 1, 0),
              mkv(-0.5f, 0.5f, -0.5f, 0, 1, 0));
    emit_face(out, &n, cap, /* -Y */
              mkv(-0.5f, -0.5f, -0.5f, 0, -1, 0),
              mkv(0.5f, -0.5f, -0.5f, 0, -1, 0),
              mkv(0.5f, -0.5f, 0.5f, 0, -1, 0),
              mkv(-0.5f, -0.5f, 0.5f, 0, -1, 0));
    if (out && n > cap) return cap;
    return n;
}

/* Sphère UV de rayon 0.5 (v2) : stacks x slices quadrilatères, 6 sommets chacun. */
int pg_mesh_sphere(PgVert *out, int cap, int stacks, int slices) {
    int n = 0, i, j;
    const float PI = 3.14159265358979f;
    if (stacks < 2 || slices < 3) return 0;
    if (!out) return stacks * slices * 6;
    for (i = 0; i < stacks; i++) {
        float t0 = PI * (float)i / (float)stacks, t1 = PI * (float)(i + 1) / (float)stacks;
        for (j = 0; j < slices; j++) {
            float p0 = 2.0f * PI * (float)j / (float)slices, p1 = 2.0f * PI * (float)(j + 1) / (float)slices;
            float ax = sinf(t0) * cosf(p0), ay = cosf(t0), az = sinf(t0) * sinf(p0);
            float bx = sinf(t1) * cosf(p0), by = cosf(t1), bz = sinf(t1) * sinf(p0);
            float cx = sinf(t1) * cosf(p1), cy = cosf(t1), cz = sinf(t1) * sinf(p1);
            float dx = sinf(t0) * cosf(p1), dy = cosf(t0), dz = sinf(t0) * sinf(p1);
            /* Ordre a-d-c / a-c-b : faces vers l'extérieur (CCW vu de dehors). */
            emit_face(out, &n, cap,
                      mkv(ax * 0.5f, ay * 0.5f, az * 0.5f, ax, ay, az),
                      mkv(dx * 0.5f, dy * 0.5f, dz * 0.5f, dx, dy, dz),
                      mkv(cx * 0.5f, cy * 0.5f, cz * 0.5f, cx, cy, cz),
                      mkv(bx * 0.5f, by * 0.5f, bz * 0.5f, bx, by, bz));
        }
    }
    return n;
}
