/*
 * Pong 3D — port portable (Windows / Linux / macOS) : SDL2 + OpenGL 3.3.
 * Même cœur C que la version Mac (core-snapshot/). Ce client remplace
 * Swift + Metal + AppKit + AudioQueue par SDL2 (fenêtre, clavier, manette,
 * son) et OpenGL 3.3 core (image).
 *
 * Préréglages : Basse / Moyenne / Haute (F2 en jeu, ou --quality).
 * Mesure : --bench low,medium,high --bench-secs 20 [--no-vsync]
 */
#include "glload.h"
#include "pong3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define X(t, n) t p_##n;
PG_GL_FUNCS
#undef X
#define Y(r, n, args) PGPFN_##n p_##n;
PG_GL11_FUNCS
#undef Y
int pg_gl_load(void) {
    int ok = 1;
#define X(t, n) p_##n = (t)SDL_GL_GetProcAddress(#n); if (!p_##n) { fprintf(stderr, "GL manquant : %s\n", #n); ok = 0; }
    PG_GL_FUNCS
#undef X
#define Y(r, n, args) p_##n = (PGPFN_##n)SDL_GL_GetProcAddress(#n); if (!p_##n) { fprintf(stderr, "GL manquant : %s\n", #n); ok = 0; }
    PG_GL11_FUNCS
#undef Y
    return ok;
}

/* Qualité */
enum { Q_LOW = 0, Q_MED, Q_HIGH, Q_COUNT };
typedef struct {
    const char *name, *id;
    float scale;      /* échelle de rendu 3D */
    int msaa;         /* 0, 2, 4 */
    int crowd;        /* spectateurs max */
    int towers;       /* tours de la ville */
    int stars;
    int particles;    /* particules max */
    int trail;        /* traînée de balle */
    int spec;         /* reflets spéculaires */
    int sph_st, sph_sl;
} Quality;
static const Quality kQ[Q_COUNT] = {
    {"Basse",   "low",    0.75f, 0,   0,   0,   0,   0, 0, 0, 10, 14},
    {"Moyenne", "medium", 1.00f, 2, 320,  48, 150, 250, 1, 1, 16, 24},
    {"Haute",   "high",   1.00f, 4, 1400, 180, 600, 700, 1, 1, 24, 36},
};

/* Drapeaux des arènes (fond, rail haut, rail bas) : repris de SectionTables.swift */
#define FW 0xF4F4F4u
static const unsigned kFlag[PG_ARENA_COUNT][3] = {
    {FW, 0x003884, 0xFF6319}, {0xFED700, 0xBF0A30, 0x002868}, {FW, 0xB22234, 0x6B3E1E},
    {FW, 0x002868, 0xBF0A30}, {FW, 0xC8102E, 0x1E5AA8}, {FW, 0x41B6E6, 0xE4002B},
    {FW, 0x14316B, 0xF2C230}, {FW, 0x002868, 0xBF0A30}, {FW, 0x2E8B57, 0xC1272D},
    {0xE8B10D, 0x1F3A93, 0xE8B10D}, {FW, 0x006847, 0xCE1126}, {FW, 0x006847, 0xCE1126},
    {FW, 0x006847, 0xCE1126}, {FW, 0x0039A6, 0xD52B1E}, {0x9B1B1E, 0xE8C46A, 0x2F6EBA},
    {0xD52B1E, 0xE8C33A, FW}, {FW, 0x00A651, 0xE31E24}, {FW, 0x0E5FA6, 0x2E8B3E},
    {0x003DA5, FW, 0x003DA5}, {FW, 0x1B4D8C, 0xF2B33D}, {0xC8102E, 0x012169, 0xF2C230},
    {0x1F3C88, 0xF2C230, FW}, {0xC8102E, 0x012169, 0x2F7D4E}, {FW, 0x005EB8, 0xF2C230},
    {0xF2C230, 0xEF3340, 0x003DA5}, {0xFFC72C, 0x006A4E, 0xFFC72C}, {FW, 0x1B4F9C, 0xC8102E},
};
static void hex3(unsigned h, float o[3]) { o[0] = ((h >> 16) & 255) / 255.f; o[1] = ((h >> 8) & 255) / 255.f; o[2] = (h & 255) / 255.f; }

/* Instances 3D */
typedef struct { float pos[3], size[3], rgba[4], glow, rot, anim; } Inst; /* 13 flottants */
#define MAX_INST 8192
static Inst g_opaque[MAX_INST], g_trans[MAX_INST], g_static[MAX_INST];
static int n_opaque, n_trans, n_static;
static Inst g_sph[1024], g_spht[1024];
static int n_sph, n_sph_t;

static void push(Inst *arr, int *n, float x, float y, float z, float sx, float sy, float sz,
                 const float c[3], float a, float glow, float rot, float anim) {
    Inst *I;
    if (*n >= MAX_INST) return;
    I = &arr[(*n)++];
    I->pos[0] = x; I->pos[1] = y; I->pos[2] = z;
    I->size[0] = sx; I->size[1] = sy; I->size[2] = sz;
    I->rgba[0] = c[0]; I->rgba[1] = c[1]; I->rgba[2] = c[2]; I->rgba[3] = a;
    I->glow = glow; I->rot = rot; I->anim = anim;
}
static void box(float x, float y, float z, float sx, float sy, float sz, const float c[3], float a, float glow) {
    if (a < 0.99f) push(g_trans, &n_trans, x, y, z, sx, sy, sz, c, a, glow, 0, 0);
    else push(g_opaque, &n_opaque, x, y, z, sx, sy, sz, c, a, glow, 0, 0);
}

/* Shaders GLSL 330 core */
static const char *VS3 =
"#version 330 core\n"
"layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm;\n"
"layout(location=2) in vec3 iPos; layout(location=3) in vec3 iSize; layout(location=4) in vec4 iCol;\n"
"layout(location=5) in vec3 iGra;\n"
"uniform mat4 uVP; uniform float uTime; uniform float uJump;\n"
"out vec3 vN; out vec3 vW; out vec4 vC; out float vGlow;\n"
"void main(){ float c=cos(iGra.y), s=sin(iGra.y);\n"
" vec3 p=aPos*iSize; p=vec3(c*p.x+s*p.z, p.y, -s*p.x+c*p.z);\n"
" vec3 n=aNrm/iSize; n=normalize(vec3(c*n.x+s*n.z, n.y, -s*n.x+c*n.z));\n"
" vec3 w=p+iPos; if(iGra.z>0.0) w.y += max(0.0, sin(uTime*7.0+iGra.z*37.0))*0.22*uJump;\n"
" vN=n; vW=w; vC=iCol; vGlow=iGra.x; gl_Position=uVP*vec4(w,1.0); }\n";
static const char *FS3 =
"#version 330 core\n"
"in vec3 vN; in vec3 vW; in vec4 vC; in float vGlow; out vec4 o;\n"
"uniform vec3 uL; uniform vec3 uLC; uniform float uAmb; uniform vec3 uFog; uniform vec2 uFogR; uniform vec3 uEye; uniform int uSpec;\n"
"void main(){ vec3 N=normalize(vN); float d=max(dot(N,uL),0.0);\n"
" vec3 col=vC.rgb*(uAmb+d*uLC) + vC.rgb*vGlow;\n"
" if(uSpec!=0){ vec3 V=normalize(uEye-vW); vec3 H=normalize(uL+V); col+=uLC*pow(max(dot(N,H),0.0),32.0)*0.35; }\n"
" float f=clamp((length(uEye-vW)-uFogR.x)/(uFogR.y-uFogR.x),0.0,1.0)*(1.0-0.7*clamp(vGlow,0.0,1.0));\n"
" o=vec4(mix(col,uFog,f), vC.a); }\n";
static const char *VSBG =
"#version 330 core\n out vec2 vUV; void main(){ vec2 p=vec2((gl_VertexID<<1)&2, gl_VertexID&2); vUV=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0);} \n";
static const char *FSBG =
"#version 330 core\n in vec2 vUV; out vec4 o; uniform vec3 uTop; uniform vec3 uBot; void main(){ o=vec4(mix(uBot,uTop,clamp(vUV.y,0.0,1.0)),1.0);} \n";
static const char *VS2 =
"#version 330 core\n layout(location=0) in vec2 aP; layout(location=1) in vec2 aT; layout(location=2) in vec4 aC;\n"
"uniform vec2 uScr; out vec2 vT; out vec4 vC; void main(){ vT=aT; vC=aC; gl_Position=vec4(aP.x/uScr.x*2.0-1.0, 1.0-aP.y/uScr.y*2.0, 0.0, 1.0);} \n";
static const char *FS2 =
"#version 330 core\n in vec2 vT; in vec4 vC; out vec4 o; uniform sampler2D uF; void main(){ float a = vT.x < 0.0 ? 1.0 : texture(uF, vT).r; o=vec4(vC.rgb, vC.a*a);} \n";

static GLuint compile(GLenum t, const char *src) {
    GLuint s = p_glCreateShader(t);
    GLint ok = 0;
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; p_glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "shader : %s\n", log); }
    return s;
}
static GLuint program(const char *vs, const char *fs) {
    GLuint p = p_glCreateProgram();
    GLint ok = 0;
    p_glAttachShader(p, compile(GL_VERTEX_SHADER, vs));
    p_glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs));
    p_glLinkProgram(p);
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; p_glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "programme : %s\n", log); }
    return p;
}

/* État global */
static SDL_Window *win;
static PgGame *game;
static int quality = Q_MED;
static GLuint prog3, progBG, prog2;
static GLuint vaoStatic, vboInstStatic;
static int staticDirty = 1;
static GLuint vaoCube, vaoSph, vboCube, vboSph, vboInstCube, vboInstSph, vaoBG, vao2, vbo2, texFont;
static int nCubeV, nSphV, sphSt = -1, sphSl = -1;
static GLuint fbo, rbC, rbD, fboR, rbR;
static int fbW, fbH, fbSamples = -1;
static int winW = 1280, winH = 720, drwW, drwH;
static SDL_AudioDeviceID audioDev;
static int audioRate = 48000;
static int showFps = 0;
static float fpsShown = 0;
static char prefsPath[1024], qualPath[1024];

/* Maillages */
static void setup_inst_attribs(void) {
    int st = sizeof(Inst);
    p_glEnableVertexAttribArray(2); p_glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (void *)0);
    p_glEnableVertexAttribArray(3); p_glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, st, (void *)(3 * sizeof(float)));
    p_glEnableVertexAttribArray(4); p_glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, st, (void *)(6 * sizeof(float)));
    p_glEnableVertexAttribArray(5); p_glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, st, (void *)(10 * sizeof(float)));
    p_glVertexAttribDivisor(2, 1); p_glVertexAttribDivisor(3, 1); p_glVertexAttribDivisor(4, 1); p_glVertexAttribDivisor(5, 1);
}
static void mesh_vao(GLuint vao, GLuint vbo, GLuint inst, PgVert *v, int n) {
    p_glBindVertexArray(vao);
    p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(PgVert)), v, GL_STATIC_DRAW);
    p_glEnableVertexAttribArray(0); p_glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PgVert), (void *)0);
    p_glEnableVertexAttribArray(1); p_glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(PgVert), (void *)(3 * sizeof(float)));
    p_glBindBuffer(GL_ARRAY_BUFFER, inst);
    setup_inst_attribs();
    p_glBindVertexArray(0);
}
static void build_sphere(void) {
    const Quality *q = &kQ[quality];
    PgVert *v;
    if (sphSt == q->sph_st && sphSl == q->sph_sl) return;
    sphSt = q->sph_st; sphSl = q->sph_sl;
    nSphV = pg_mesh_sphere(NULL, 0, sphSt, sphSl);
    v = (PgVert *)malloc(sizeof(PgVert) * (size_t)nSphV);
    nSphV = pg_mesh_sphere(v, nSphV, sphSt, sphSl);
    mesh_vao(vaoSph, vboSph, vboInstSph, v, nSphV);
    free(v);
}

/* Police 5x7 du cœur -> atlas 16x16 cases de 8x8 */
static uint32_t atlasCp[256];
static int atlasN;
static int glyph_slot(uint32_t cp) {
    int i;
    uint8_t rows[8];
    unsigned char px[64];
    for (i = 0; i < atlasN; i++) if (atlasCp[i] == cp) return i;
    if (atlasN >= 256) return 0;
    memset(rows, 0, 8);
    if (!pg_glyph_rows(cp, rows)) { memset(rows, 0, 8); pg_glyph_rows(pg_glyph_fold(cp), rows); }
    for (i = 0; i < 64; i++) px[i] = (rows[i / 8] >> (i % 8)) & 1 ? 255 : 0;
    i = atlasN++;
    atlasCp[i] = cp;
    p_glBindTexture(GL_TEXTURE_2D, texFont);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, (i % 16) * 8, (i / 16) * 8, 8, 8, GL_RED, GL_UNSIGNED_BYTE, px);
    return i;
}

/* Interface 2D */
typedef struct { float x, y, u, v, r, g, b, a; } V2;
#define MAX_V2 120000
static V2 ui[MAX_V2];
static int nui;
static void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, const float c[4]) {
    V2 q[6];
    int i;
    if (nui + 6 > MAX_V2) return;
    q[0] = (V2){x, y, u0, v0, c[0], c[1], c[2], c[3]};
    q[1] = (V2){x + w, y, u1, v0, c[0], c[1], c[2], c[3]};
    q[2] = (V2){x + w, y + h, u1, v1, c[0], c[1], c[2], c[3]};
    q[3] = q[0]; q[4] = q[2];
    q[5] = (V2){x, y + h, u0, v1, c[0], c[1], c[2], c[3]};
    for (i = 0; i < 6; i++) ui[nui++] = q[i];
}
static void panel(float x, float y, float w, float h, const float c[4]) { quad(x, y, w, h, -1, 0, -1, 0, c); }
static int utf8_len(const char *s) { int n = 0; while (s && *s) { pg_utf8_next(&s); n++; } return n; }
static float text_w(const char *s, float size) { return utf8_len(s) * size * 0.75f; }
static void text(float x, float y, float size, const char *s, const float c[4]) {
    float px = size / 8.f;
    while (s && *s) {
        uint32_t cp = pg_utf8_next(&s);
        if (cp != ' ') {
            int sl = glyph_slot(cp);
            float u0 = (sl % 16) * 8 / 128.f, v0 = (sl / 16) * 8 / 128.f;
            quad(x, y, 8 * px, 8 * px, u0, v0, u0 + 8 / 128.f, v0 + 8 / 128.f, c);
        }
        x += 6 * px;
    }
}
static void textC(float cx, float y, float size, const char *s, const float c[4]) { text(cx - text_w(s, size) * 0.5f, y, size, s, c); }
static void textR(float rx, float y, float size, const char *s, const float c[4]) { text(rx - text_w(s, size), y, size, s, c); }
static void emit_line(float cx, float y, float size, const char *line, const float c[4], int center) {
    if (center) textC(cx, y, size, line, c); else text(cx, y, size, line, c);
}
/* Texte coupé à maxc caractères par ligne ; renvoie la hauteur. */
static float text_wrap(float cx, float y, float size, const char *s, int maxc, const float c[4], int center) {
    char line[1024];
    int ll = 0, lc = 0;
    float y0 = y;
    const char *p = s;
    while (p && *p) {
        int wl = 0, wc = 0;
        if (*p == '\n') { line[ll] = 0; emit_line(cx, y, size, line, c, center); y += size * 1.35f; ll = lc = 0; p++; continue; }
        while (p[wl] && p[wl] != ' ' && p[wl] != '\n') { if ((p[wl] & 0xC0) != 0x80) wc++; wl++; }
        if (lc + wc + 1 > maxc && lc > 0) { line[ll] = 0; emit_line(cx, y, size, line, c, center); y += size * 1.35f; ll = lc = 0; }
        if (ll + wl + 2 < (int)sizeof line) {
            if (lc > 0) { line[ll++] = ' '; lc++; }
            memcpy(line + ll, p, (size_t)wl); ll += wl; lc += wc;
        }
        p += wl;
        while (*p == ' ') p++;
    }
    if (ll) { line[ll] = 0; emit_line(cx, y, size, line, c, center); y += size * 1.35f; }
    return y - y0;
}

/* Particules et traînée */
typedef struct { float p[3], v[3], c[3], life; } Part;
static Part parts[1024];
static int nparts;
static float trail[24][3];
static int ntrail;
static unsigned rng = 12345u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (rng >> 8) / 16777216.f; }
static void burst(const float at[3], const float c[3], int count, float speed) {
    int i, cap = kQ[quality].particles;
    for (i = 0; i < count && nparts < cap && nparts < 1024; i++) {
        Part *P = &parts[nparts++];
        float th = frand() * 6.2832f, ph = frand() * 3.1416f;
        float sp = speed * (0.4f + frand() * 0.6f);
        P->p[0] = at[0]; P->p[1] = at[1]; P->p[2] = at[2];
        P->v[0] = sinf(ph) * cosf(th) * sp; P->v[1] = fabsf(cosf(ph)) * sp; P->v[2] = sinf(ph) * sinf(th) * sp;
        memcpy(P->c, c, sizeof(float) * 3);
        P->life = 0.6f + frand() * 0.6f;
    }
}
static void tick_parts(float dt) {
    int i, j = 0;
    for (i = 0; i < nparts; i++) {
        Part *P = &parts[i];
        P->life -= dt;
        if (P->life <= 0) continue;
        P->v[1] -= 9.8f * dt;
        P->p[0] += P->v[0] * dt; P->p[1] += P->v[1] * dt; P->p[2] += P->v[2] * dt;
        if (P->p[1] < 0.05f) { P->p[1] = 0.05f; P->v[1] *= -0.4f; }
        parts[j++] = *P;
    }
    nparts = j;
}

/* Décor statique de l'arène (refait si arène / monde / qualité change).
 * Version simplifiée des sections Mac (arènes, foule, ville, ciel). */
static int decorKey = -1;
static void build_decor(int arena, const PgPalette *pal) {
    const Quality *q = &kQ[quality];
    float fb[3], ft[3], fl[3], dark[3] = {0.043f, 0.059f, 0.094f}, lit[3] = {0.063f, 0.078f, 0.11f};
    float skin[3] = {0.85f, 0.7f, 0.58f}, white[3] = {1, 1, 1};
    float cl, cw, ch, stand[3], ground[3];
    int i, side, r, k, nc = 0;
    n_static = 0;
    if (arena < 0 || arena >= PG_ARENA_COUNT) arena = 0;
    hex3(kFlag[arena][0], fb); hex3(kFlag[arena][1], ft); hex3(kFlag[arena][2], fl);
    pg_scene_court(game, &cl, &cw, &ch);
    for (i = 0; i < 3; i++) { ground[i] = pal->floor[i] * 0.55f + fb[i] * 0.06f; stand[i] = pal->wall[i] * 0.35f + 0.05f; }
    push(g_static, &n_static, 0, -0.35f, 0, 140, 0.3f, 140, ground, 1, 0, 0, 0);            /* sol de la salle */
    push(g_static, &n_static, 0, -0.22f, 0, cw + 2.2f, 0.12f, cl + 2.2f, ft, 1, 0.05f, 0, 0); /* tablier drapeau */
    push(g_static, &n_static, 0, -0.20f, 0, cw + 1.2f, 0.12f, cl + 1.2f, fl, 1, 0.05f, 0, 0);
    for (side = -1; side <= 1; side += 2) {
        for (r = 0; r < 5; r++) {   /* gradins côtés (x) et bouts (z) */
            float x = side * (cw * 0.5f + 3.0f + r * 1.4f), y = 0.35f + r * 0.7f;
            float z = side * (cl * 0.5f + 3.5f + r * 1.4f);
            push(g_static, &n_static, x, y * 0.5f, 0, 1.4f, y, cl + 6 + r * 2.0f, stand, 1, 0, 0, 0);
            push(g_static, &n_static, 0, y * 0.5f, z, cw + 6 + r * 2.0f, y, 1.4f, stand, 1, 0, 0, 0);
        }
        {   /* bannières du drapeau */
            float x = side * (cw * 0.5f + 10.5f), z = side * (cl * 0.5f + 11.0f);
            push(g_static, &n_static, x, 5.2f, 0, 0.3f, 0.9f, cl + 10, ft, 1, 0.35f, 0, 0);
            push(g_static, &n_static, x, 6.1f, 0, 0.3f, 0.9f, cl + 10, fb, 1, 0.25f, 0, 0);
            push(g_static, &n_static, x, 7.0f, 0, 0.3f, 0.9f, cl + 10, fl, 1, 0.35f, 0, 0);
            for (k = 0; k < 3; k++) {
                const float *c = k == 0 ? ft : (k == 1 ? fb : fl);
                push(g_static, &n_static, (k - 1) * 4.0f, 6.0f, z, 4.0f, 4.0f, 0.3f, c, 1, 0.3f, 0, 0);
            }
        }
        for (k = -2; k <= 2; k++) { /* piliers lumineux */
            float x = side * (cw * 0.5f + 11.5f);
            push(g_static, &n_static, x, 4.0f, k * 7.0f, 0.5f, 8.0f, 0.5f, pal->accent, 1, 0.6f, 0, 0);
        }
    }
    for (k = -1; k <= 1; k++) push(g_static, &n_static, 0, 12.0f, k * 8.0f, cw + 8, 0.25f, 0.6f, pal->light, 1, 1.2f, 0, 0);
    if (q->crowd > 0) {  /* foule (Moyenne / Haute) */
        int per = q->crowd / 4;
        for (side = 0; side < 4 && nc < q->crowd; side++) {
            for (i = 0; i < per && nc < q->crowd; i++) {
                int row = i % 5, pick;
                float t = (float)(i / 5) / (float)(per / 5 + 1) - 0.5f;
                float x, z, y = 0.7f + row * 0.7f + 0.35f, col[3], ph;
                const float *c;
                unsigned h = (unsigned)i * 2654435761u + (unsigned)side * 97u;
                pick = (int)((h >> 7) % 5);
                c = pick == 0 ? ft : pick == 1 ? fl : pick == 2 ? fb : pick == 3 ? pal->accent : pal->accent2;
                for (k = 0; k < 3; k++) col[k] = c[k] * (0.7f + ((h >> (k * 4)) & 15) / 50.f);
                if (side < 2) { x = (side ? 1 : -1) * (cw * 0.5f + 3.0f + row * 1.4f); z = t * (cl + 4 + row * 2.0f); }
                else { z = (side == 3 ? 1 : -1) * (cl * 0.5f + 3.5f + row * 1.4f); x = t * (cw + 4 + row * 2.0f); }
                ph = 1.0f + (h % 1000) / 100.f;
                push(g_static, &n_static, x, y + 0.35f, z, 0.45f, 0.75f, 0.35f, col, 1, 0.05f, 0, ph);
                push(g_static, &n_static, x, y + 0.95f, z, 0.32f, 0.32f, 0.32f, skin, 1, 0, 0, ph);
                nc++;
            }
        }
    }
    for (i = 0; i < q->towers; i++) {  /* ville au loin (Moyenne / Haute) */
        unsigned h = (unsigned)i * 2246822519u + 7u;
        float a = (float)i / q->towers * 6.2832f + ((h >> 3) % 100) / 400.f;
        float rad = 70.f + (float)(h % 40), hgt = 8.f + (float)((h >> 9) % 40), w = 4.f + (float)((h >> 5) % 5);
        float x = cosf(a) * rad, z = sinf(a) * rad;
        push(g_static, &n_static, x, hgt * 0.5f, z, w, hgt, w, (i & 1) ? dark : lit, 1, 0, a, 0);
        if (quality == Q_HIGH)
            for (k = 1; k < 6; k++) push(g_static, &n_static, x, hgt * k / 6.f, z, w * 1.02f, 0.25f, w * 1.02f, pal->accent2, 1, 0.9f, a, 0);
        push(g_static, &n_static, x, hgt + 1.0f, z, 0.15f, 2.0f, 0.15f, pal->accent, 1, 1.0f, 0, 0);
    }
    for (i = 0; i < q->stars; i++) {  /* étoiles */
        float th = frand() * 6.2832f, el = 0.15f + frand() * 1.2f, R = 170.f;
        push(g_static, &n_static, cosf(th) * cosf(el) * R, sinf(el) * R, sinf(th) * cosf(el) * R, 0.5f, 0.5f, 0.5f, white, 1, 2.0f, 0, 0);
    }
}

/* Tampon hors écran (échelle de rendu + MSAA) */
static void ensure_fbo(int w, int h, int samples) {
    if (w == fbW && h == fbH && samples == fbSamples) return;
    if (fbo) { p_glDeleteFramebuffers(1, &fbo); p_glDeleteRenderbuffers(1, &rbC); p_glDeleteRenderbuffers(1, &rbD); fbo = 0; }
    if (fboR) { p_glDeleteFramebuffers(1, &fboR); p_glDeleteRenderbuffers(1, &rbR); fboR = 0; }
    p_glGenFramebuffers(1, &fbo); p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    p_glGenRenderbuffers(1, &rbC); p_glBindRenderbuffer(GL_RENDERBUFFER, rbC);
    p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbC);
    p_glGenRenderbuffers(1, &rbD); p_glBindRenderbuffer(GL_RENDERBUFFER, rbD);
    p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rbD);
    if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE && samples > 0) {
        fprintf(stderr, "MSAA %d refusé, repli sans MSAA\n", samples);
        fbW = -1; ensure_fbo(w, h, 0); fbSamples = samples; return;
    }
    if (samples > 0) {
        p_glGenFramebuffers(1, &fboR); p_glBindFramebuffer(GL_FRAMEBUFFER, fboR);
        p_glGenRenderbuffers(1, &rbR); p_glBindRenderbuffer(GL_RENDERBUFFER, rbR);
        p_glRenderbufferStorageMultisample(GL_RENDERBUFFER, 0, GL_RGBA8, w, h);
        p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rbR);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    fbW = w; fbH = h; fbSamples = samples;
}

/* Tournoi des nations (même logique que Tournament.swift) */
enum { TS_CLOSED = 0, TS_SETUP, TS_BRACKET };
static const int kTeams16[16] = {18, 20, 3, 0, 14, 10, 2, 15, 19, 21, 4, 5, 9, 13, 16, 23};
static struct {
    int screen, started, size, wins, pick, pend_r, pend_k, last_phase;
    PgTour t;
    char msg[256];
    double msg_at;
} T;
static double now_s(void) { return SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
static void tsay(const char *s) { snprintf(T.msg, sizeof T.msg, "%s", s); T.msg_at = now_s(); }
static const char *round_name(int r) {
    int left = T.t.rounds - r;
    return left == 1 ? "Finale" : left == 2 ? "Demi-finales" : left == 3 ? "Quarts de finale" : "Huitièmes de finale";
}
static void tour_begin(void) {
    char b[256];
    pg_tour_init(&T.t, T.size, T.wins, kTeams16, T.pick, (unsigned)SDL_GetTicks() | 1u);
    T.started = 1; T.screen = TS_BRACKET;
    snprintf(b, sizeof b, "Tournoi lancé : %s est tête de série n° %d", pg_arena_name(kTeams16[T.pick]), T.pick + 1);
    tsay(b);
}
static int tour_play_next(void) {
    int k = pg_tour_player_series(&T.t), r, host, opp, ci = -1, i, human, ai;
    PgTourSeries *s;
    char b[256];
    if (!T.started || k < 0) return 0;
    r = T.t.round; s = &T.t.s[r][k];
    host = pg_tour_next_host(&T.t, r, k);
    opp = s->hi == T.t.player ? s->lo : s->hi;
    pg_opt_set(game, PG_OPT_PLAYERS, 1);
    pg_opt_set(game, PG_OPT_SERIES, 1);
    pg_arena_set_choice(game, T.t.team[host]);
    for (i = 0; i < pg_char_count(); i++) if (pg_arena_for_char(i) == T.t.team[opp]) { ci = i; break; }
    human = pg_human_side(game);
    ai = human == PG_SIDE_LEFT ? PG_SIDE_RIGHT : PG_SIDE_LEFT;
    if (ci >= 0) pg_char_set(game, ai, ci);
    T.pend_r = r; T.pend_k = k;
    T.screen = TS_CLOSED;
    pg_match_start(game, 1);
    snprintf(b, sizeof b, "%s - match %d à %s", round_name(r), s->w_hi + s->w_lo + 1, pg_arena_name(T.t.team[host]));
    tsay(b);
    return 1;
}
static void tour_record(int human_won) {
    int r = T.pend_r, k = T.pend_k, hi, ended, j, won;
    char b[256];
    if (r < 0 || !T.started) return;
    T.pend_r = T.pend_k = -1;
    hi = T.t.s[r][k].hi == T.t.player;
    ended = pg_tour_record(&T.t, r, k, hi == human_won) != 0;
    for (j = 0; j < pg_tour_series_count(&T.t, r); j++)
        if (j != k && !T.t.s[r][j].done) pg_tour_record(&T.t, r, j, pg_tour_sim_game(&T.t, r, j));
    if (!ended) { tsay(human_won ? "Match gagné !" : "Match perdu."); return; }
    pg_tour_sim_round(&T.t);
    won = T.t.s[r][k].winner == T.t.player;
    pg_tour_advance(&T.t);
    if (T.t.champion == T.t.player) { tsay("LA COUPE EST À VOUS !"); return; }
    if (won) { snprintf(b, sizeof b, "Série gagnée ! Prochaine ronde : %s", round_name(T.t.round)); tsay(b); return; }
    tsay("Éliminé. Entrée : simuler la suite du tableau.");
}
static void tour_sim_rest(void) {
    int g = 0;
    char b[256];
    while (T.t.champion < 0 && g < 8) { pg_tour_sim_round(&T.t); pg_tour_advance(&T.t); g++; }
    if (T.t.champion >= 0) { snprintf(b, sizeof b, "Champion : %s", pg_arena_name(T.t.team[T.t.champion])); tsay(b); }
}
static int tour_key(SDL_Scancode sc) {  /* 1 si l'écran du tournoi a pris la touche */
    int ok = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE || sc == SDL_SCANCODE_KP_ENTER;
    if (T.screen == TS_CLOSED) return 0;
    if (T.screen == TS_SETUP) {
        if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_A) T.pick = (T.pick + T.size - 1) % T.size;
        else if (sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_D) T.pick = (T.pick + 1) % T.size;
        else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) T.wins = T.wins < 4 ? T.wins + 1 : 4;
        else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) T.wins = T.wins > 1 ? T.wins - 1 : 1;
        else if (sc == SDL_SCANCODE_TAB) { T.size = T.size == 8 ? 16 : 8; if (T.pick >= T.size) T.pick = 0; }
        else if (ok) tour_begin();
        else if (sc == SDL_SCANCODE_ESCAPE) T.screen = TS_CLOSED;
        return 1;
    }
    if (ok) {
        if (T.t.champion >= 0) { T.started = 0; T.screen = TS_CLOSED; }
        else if (!tour_play_next()) tour_sim_rest();
    } else if (sc == SDL_SCANCODE_ESCAPE) T.screen = TS_CLOSED;
    return 1;
}

/* Clavier : scancode SDL -> code clavier macOS (liaisons du cœur) */
static int mac_key(SDL_Scancode s) {
    static const int letters[26] = {0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6};
    static const int digits[10] = {18, 19, 20, 21, 23, 22, 26, 28, 25, 29}; /* 1..9, 0 */
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return letters[s - SDL_SCANCODE_A];
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) return digits[s - SDL_SCANCODE_1];
    switch (s) {
    case SDL_SCANCODE_RETURN: return 36; case SDL_SCANCODE_SPACE: return 49; case SDL_SCANCODE_KP_ENTER: return 76;
    case SDL_SCANCODE_ESCAPE: return 53; case SDL_SCANCODE_TAB: return 48; case SDL_SCANCODE_BACKSPACE: return 51;
    case SDL_SCANCODE_LEFT: return 123; case SDL_SCANCODE_RIGHT: return 124; case SDL_SCANCODE_DOWN: return 125; case SDL_SCANCODE_UP: return 126;
    case SDL_SCANCODE_PAGEUP: return 116; case SDL_SCANCODE_PAGEDOWN: return 121; case SDL_SCANCODE_HOME: return 115; case SDL_SCANCODE_END: return 119;
    case SDL_SCANCODE_MINUS: return 27; case SDL_SCANCODE_EQUALS: return 24; case SDL_SCANCODE_LEFTBRACKET: return 33; case SDL_SCANCODE_RIGHTBRACKET: return 30;
    case SDL_SCANCODE_SEMICOLON: return 41; case SDL_SCANCODE_APOSTROPHE: return 39; case SDL_SCANCODE_COMMA: return 43; case SDL_SCANCODE_PERIOD: return 47;
    case SDL_SCANCODE_SLASH: return 44; case SDL_SCANCODE_BACKSLASH: return 42; case SDL_SCANCODE_GRAVE: return 50;
    case SDL_SCANCODE_LSHIFT: return 56; case SDL_SCANCODE_RSHIFT: return 60; case SDL_SCANCODE_LCTRL: return 59; case SDL_SCANCODE_RCTRL: return 62;
    case SDL_SCANCODE_LALT: return 58; case SDL_SCANCODE_RALT: return 61;
    case SDL_SCANCODE_KP_0: return 82; case SDL_SCANCODE_KP_1: return 83; case SDL_SCANCODE_KP_2: return 84; case SDL_SCANCODE_KP_3: return 85;
    case SDL_SCANCODE_KP_4: return 86; case SDL_SCANCODE_KP_5: return 87; case SDL_SCANCODE_KP_6: return 88; case SDL_SCANCODE_KP_8: return 91;
    default: return -1;
    }
}
static uint16_t held[64];
static int nheld;
static void held_add(int k) { int i; if (k < 0) return; for (i = 0; i < nheld; i++) if (held[i] == k) return; if (nheld < 64) held[nheld++] = (uint16_t)k; }
static void held_del(int k) { int i; for (i = 0; i < nheld; i++) if (held[i] == k) { held[i] = held[--nheld]; return; } }

/* Audio : le cœur synthétise ; SDL lit depuis son fil (pg_audio_read) */
static void SDLCALL audio_cb(void *ud, Uint8 *stream, int len) {
    int frames = len / (int)(2 * sizeof(float));
    int got = pg_audio_read((PgGame *)ud, (float *)stream, frames);
    if (got < 0) got = 0;
    if (got < frames) memset((float *)stream + got * 2, 0, (size_t)(frames - got) * 2 * sizeof(float));
}
static void audio_pump(void) {
    int target = audioRate / 6, have;
    if (!audioDev) return;
    SDL_LockAudioDevice(audioDev);
    have = pg_audio_queued(game);
    if (have < target) pg_audio_render(game, audioRate, target - have);
    SDL_UnlockAudioDevice(audioDev);
}

/* Préférences */
static void prefs_load(void) {
    static char buf[16384];
    FILE *f = fopen(prefsPath, "rb");
    if (f) {
        size_t n = fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        fclose(f);
        pg_prefs_load(game, buf);
        pg_prefs_clear_dirty(game);
    }
}
static void prefs_save(void) {
    static char buf[16384];
    int n;
    FILE *f;
    if (!prefsPath[0] || !pg_prefs_dirty(game)) return;
    n = pg_prefs_save(game, buf, sizeof buf);
    if (n <= 0) return;
    f = fopen(prefsPath, "wb");
    if (f) { fwrite(buf, 1, (size_t)n, f); fclose(f); pg_prefs_clear_dirty(game); }
}
static void quality_save(void) { FILE *f; if (!qualPath[0]) return; f = fopen(qualPath, "wb"); if (f) { fprintf(f, "%s\n", kQ[quality].id); fclose(f); } }
static int quality_parse(const char *s) {
    int i;
    for (i = 0; i < Q_COUNT; i++) if (!SDL_strncasecmp(s, kQ[i].id, strlen(kQ[i].id))) return i;
    if (!SDL_strncasecmp(s, "basse", 5)) return Q_LOW;
    if (!SDL_strncasecmp(s, "moy", 3)) return Q_MED;
    if (!SDL_strncasecmp(s, "haute", 5)) return Q_HIGH;
    return -1;
}

/* Caméra */
static float VP[16], eyeP[3];
static void camera(float aspect) {
    float eye[3], tg[3], up[3], fov, P[16], V[16];
    int c;
    pg_scene_camera(game, eye, tg, up, &fov);
    pg_mat4_perspective(P, fov, aspect, 0.1f, 400.f);
    for (c = 0; c < 4; c++) P[c * 4 + 2] = 2.f * P[c * 4 + 2] - P[c * 4 + 3]; /* NDC z [0,1] -> [-1,1] (OpenGL) */
    pg_mat4_look_at(V, eye, tg, up);
    pg_mat4_mul(VP, P, V);
    memcpy(eyeP, eye, sizeof eyeP);
}
/* Souris -> cible de raquette sur le plan z de la raquette humaine. */
static int mouse_target(float mx, float my, float out[2]) {
    float eye[3], tg[3], up[3], fov, f[3], r[3], u[3], len, t, dir[3], zp, th, ndx, ndy;
    PgView v;
    int i;
    pg_view(game, &v);
    pg_scene_camera(game, eye, tg, up, &fov);
    for (i = 0; i < 3; i++) f[i] = tg[i] - eye[i];
    len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); for (i = 0; i < 3; i++) f[i] /= len;
    r[0] = f[1] * up[2] - f[2] * up[1]; r[1] = f[2] * up[0] - f[0] * up[2]; r[2] = f[0] * up[1] - f[1] * up[0];
    len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (len < 1e-6f) return 0; for (i = 0; i < 3; i++) r[i] /= len;
    u[0] = r[1] * f[2] - r[2] * f[1]; u[1] = r[2] * f[0] - r[0] * f[2]; u[2] = r[0] * f[1] - r[1] * f[0];
    th = tanf(fov * 0.5f * 3.14159265f / 180.f);
    ndx = (mx / winW * 2 - 1) * th * ((float)winW / winH);
    ndy = (1 - my / winH * 2) * th;
    for (i = 0; i < 3; i++) dir[i] = f[i] + r[i] * ndx + u[i] * ndy;
    zp = pg_human_side(game) == PG_SIDE_LEFT ? v.paddle_l[2] : v.paddle_r[2];
    if (fabsf(dir[2]) < 1e-4f) return 0;
    t = (zp - eye[2]) / dir[2];
    if (t <= 0) return 0;
    out[0] = eye[0] + dir[0] * t; out[1] = eye[1] + dir[1] * t;
    return 1;
}

/* Image 3D */
static float beatv;
static void draw_inst(GLuint vao, GLuint vbo, int nverts, const Inst *a, int n) {
    if (n <= 0) return;
    p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * sizeof(Inst)), NULL, GL_STREAM_DRAW);
    p_glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(n * sizeof(Inst)), a);
    p_glBindVertexArray(vao);
    p_glDrawArraysInstanced(GL_TRIANGLES, 0, nverts, n);
}
static GLint U(GLuint p, const char *n) { return p_glGetUniformLocation(p, n); }
static void render3d(const PgView *v, const PgPalette *pal, float t) {
    const Quality *q = &kQ[quality];
    PgSceneBox sb[64];
    int i, ns, arena = pg_arena_current(game), key;
    float L[3], LC[3], amb, len, sh[3] = {0, 0, 0};
    build_sphere();
    key = arena * 100 + v->world * 10 + quality;
    if (key != decorKey) { build_decor(arena, pal); decorKey = key; staticDirty = 1; }
    if (staticDirty) {  /* décor : téléversé une seule fois (pas à chaque image) */
        p_glBindBuffer(GL_ARRAY_BUFFER, vboInstStatic);
        p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((n_static > 0 ? n_static : 1) * sizeof(Inst)), g_static, GL_STATIC_DRAW);
        staticDirty = 0;
    }
    n_trans = n_sph = n_sph_t = 0;
    n_opaque = 0;
    ns = pg_scene_boxes(game, sb, 64);
    for (i = 0; i < ns; i++) box(sb[i].pos[0], sb[i].pos[1], sb[i].pos[2], sb[i].size[0], sb[i].size[1], sb[i].size[2], sb[i].rgba, sb[i].rgba[3], sb[i].glow);
    box(v->paddle_l[0], v->paddle_l[1], v->paddle_l[2], v->paddle_size[0], v->paddle_size[1], v->paddle_size[2], pal->paddle_l, 1, 0.35f + 0.6f * pg_char_hit(game, 0));
    box(v->paddle_r[0], v->paddle_r[1], v->paddle_r[2], v->paddle_size[0], v->paddle_size[1], v->paddle_size[2], pal->paddle_r, 1, 0.35f + 0.6f * pg_char_hit(game, 1));
    box(v->ball[0], 0.01f, v->ball[2], v->ball_radius * 1.8f, 0.01f, v->ball_radius * 1.8f, sh, 0.45f, 0); /* ombre */
    push(g_sph, &n_sph, v->ball[0], v->ball[1], v->ball[2], v->ball_radius * 2, v->ball_radius * 2, v->ball_radius * 2, pal->ball, 1, 0.5f, 0, 0);
    if (q->trail && pg_opt_get(game, PG_OPT_TRAIL) && v->phase == PG_PHASE_PLAY) {
        for (i = 0; i < ntrail; i++) {
            float k = 1.f - (float)i / ntrail, s = v->ball_radius * 2 * (0.3f + 0.6f * k);
            push(g_spht, &n_sph_t, trail[i][0], trail[i][1], trail[i][2], s, s, s, pal->ball, 0.35f * k, 0.8f, 0, 0);
        }
    }
    for (i = 0; i < nparts; i++) {
        float s = 0.09f + 0.08f * parts[i].life;
        push(g_opaque, &n_opaque, parts[i].p[0], parts[i].p[1], parts[i].p[2], s, s, s, parts[i].c, 1, 1.2f, parts[i].life * 4, 0);
    }
    if (v->phase == PG_PHASE_PLAY) {
        float pts[PG_AIM_MAX][3];
        int na = pg_aim_path(game, pts, PG_AIM_MAX);
        for (i = 0; i < na; i += 2) box(pts[i][0], pts[i][1], pts[i][2], 0.1f, 0.1f, 0.1f, pal->accent2, 0.6f, 0.8f);
    }
    pg_scene_light(game, L, LC, &amb);
    len = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]); if (len > 0) for (i = 0; i < 3; i++) L[i] /= len;

    p_glDisable(GL_DEPTH_TEST);  /* fond dégradé */
    p_glUseProgram(progBG);
    p_glUniform3fv(U(progBG, "uTop"), 1, pal->bg_top);
    p_glUniform3fv(U(progBG, "uBot"), 1, pal->bg_bottom);
    p_glBindVertexArray(vaoBG);
    p_glDrawArrays(GL_TRIANGLES, 0, 3);

    p_glEnable(GL_DEPTH_TEST);
    p_glDepthMask(GL_TRUE);
    p_glEnable(GL_CULL_FACE);
    p_glCullFace(GL_BACK);
    p_glFrontFace(GL_CCW);
    p_glUseProgram(prog3);
    p_glUniformMatrix4fv(U(prog3, "uVP"), 1, GL_FALSE, VP);
    p_glUniform1f(U(prog3, "uTime"), t);
    p_glUniform1f(U(prog3, "uJump"), 0.4f + 0.6f * beatv);
    p_glUniform3fv(U(prog3, "uL"), 1, L);
    p_glUniform3fv(U(prog3, "uLC"), 1, LC);
    p_glUniform1f(U(prog3, "uAmb"), amb);
    p_glUniform3fv(U(prog3, "uFog"), 1, pal->fog);
    p_glUniform2f(U(prog3, "uFogR"), 35.f, 190.f);
    p_glUniform3fv(U(prog3, "uEye"), 1, eyeP);
    p_glUniform1i(U(prog3, "uSpec"), q->spec);
    if (n_static > 0) { p_glBindVertexArray(vaoStatic); p_glDrawArraysInstanced(GL_TRIANGLES, 0, nCubeV, n_static); }
    draw_inst(vaoCube, vboInstCube, nCubeV, g_opaque, n_opaque);
    draw_inst(vaoSph, vboInstSph, nSphV, g_sph, n_sph);
    p_glEnable(GL_BLEND);
    p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    p_glDepthMask(GL_FALSE);
    p_glDisable(GL_CULL_FACE);
    draw_inst(vaoCube, vboInstCube, nCubeV, g_trans, n_trans);
    draw_inst(vaoSph, vboInstSph, nSphV, g_spht, n_sph_t);
    p_glDepthMask(GL_TRUE);
    p_glDisable(GL_BLEND);
}

/* Interface */
static const float WHITE[4] = {1, 1, 1, 1}, DIM[4] = {0.62f, 0.66f, 0.76f, 1}, SOFT[4] = {0.88f, 0.9f, 0.96f, 1};
static void c4(float o[4], const float c[3], float a) { o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = a; }
static void frame_box(float x, float y, float w, float h, const float fill[4], const float edge[4], float t) {
    panel(x, y, w, h, fill);
    panel(x, y, w, t, edge); panel(x, y + h - t, w, t, edge); panel(x, y, t, h, edge); panel(x + w - t, y, t, h, edge);
}
static void flag_chip(float x, float y, int a, float h) {
    float w = h * 1.5f, c[3], col[4], blk[4] = {0, 0, 0, 0.7f};
    int i;
    if (a < 0 || a >= PG_ARENA_COUNT) return;
    panel(x - 2, y - 2, w + 4, h + 4, blk);
    for (i = 0; i < 3; i++) { hex3(kFlag[a][i == 0 ? 1 : i == 1 ? 0 : 2], c); c4(col, c, 1); panel(x + w / 3 * i, y, w / 3, h, col); }
}
static void draw_menu(float W, float H, float u, const float A[4], const float B[4], const float fill[4]) {
    int page = pg_menu_page(game), n = pg_menu_count(game), cur = pg_menu_cursor(game), i, first = 0, rows;
    float y, pw = 900 * u, px = (W - pw) * 0.5f, lh = 34 * u;
    char b[512];
    textC(W * 0.5f, 40 * u, 96 * u, "PONG 3D", A);
    textC(W * 0.5f, 150 * u, 24 * u, pg_ui(PG_UI_COMPANY), B);
    rows = (int)((H - 330 * u) / lh);
    if (rows < 4) rows = 4;
    if (cur >= rows) first = cur - rows + 1;
    frame_box(px, 200 * u, pw, (float)(rows < n ? rows : n) * lh + 70 * u, fill, A, 3 * u);
    textC(W * 0.5f, 214 * u, 28 * u, page == PG_PAGE_MAIN ? "Menu" : pg_menu_page_title(page), SOFT);
    y = 258 * u;
    for (i = first; i < n && i < first + rows; i++) {
        const char *label = pg_menu_label(game, i), *val;
        int kind = pg_menu_kind(game, i);
        val = (kind == PG_ITEM_PLAY || kind == PG_ITEM_PAGE || kind == PG_ITEM_BACK || kind == PG_ITEM_RESET_BINDS || kind == PG_ITEM_RESET_STATS) ? "" : pg_menu_value(game, i);
        if (i == cur) { float hl[4] = {A[0], A[1], A[2], 0.25f}; panel(px + 10 * u, y - 4 * u, pw - 20 * u, lh, hl); }
        text(px + 30 * u, y, 22 * u, label, i == cur ? WHITE : SOFT);
        if (val && *val) textR(px + pw - 30 * u, y, 22 * u, val, i == cur ? B : DIM);
        y += lh;
    }
    textC(W * 0.5f, H - 70 * u, 18 * u, pg_ui(PG_UI_MENU_HINT), DIM);
    snprintf(b, sizeof b, "T : Tournoi des nations   -   F2 : qualité %s   -   F3 : FPS   -   F11 : plein écran", kQ[quality].name);
    textC(W * 0.5f, H - 40 * u, 16 * u, b, DIM);
    if (pg_bind_capturing(game) >= 0) {
        float bk[4] = {0, 0, 0, 0.85f};
        panel(W * 0.25f, H * 0.4f, W * 0.5f, 120 * u, bk);
        textC(W * 0.5f, H * 0.4f + 44 * u, 24 * u, pg_ui(PG_UI_CAPTURE), WHITE);
    }
}
static void draw_select(float W, float H, float u, const float A[4], const float B[4], const float fill[4]) {
    int i, cur = pg_char_cursor(game), cols = 6;
    float cw = 200 * u, chh = 48 * u, gx = (W - cw * cols) * 0.5f, gy = 150 * u;
    char b[512];
    textC(W * 0.5f, 40 * u, 48 * u, "Choisissez votre pongiste", A);
    for (i = 0; i <= PG_CHAR_RANDOM; i++) {
        float x = gx + (i % cols) * cw, y = gy + (i / cols) * chh;
        const char *nm = i == PG_CHAR_RANDOM ? "Au hasard" : pg_char_name(i);
        float col[4] = {0.5f, 0.5f, 0.6f, 1};
        if (i < PG_CHAR_RANDOM) { float c[3]; pg_char_rgb(pg_char_get(i)->neon, c); c4(col, c, 1); }
        frame_box(x + 4 * u, y + 4 * u, cw - 8 * u, chh - 8 * u, fill, i == cur ? WHITE : col, (i == cur ? 3.f : 1.f) * u);
        textC(x + cw * 0.5f, y + 18 * u, (utf8_len(nm) > 16 ? 11.f : 13.f) * u, nm, i == cur ? WHITE : SOFT);
    }
    if (cur >= 0 && cur < PG_CHAR_RANDOM) {
        const PgCharInfo *c = pg_char_get(cur);
        float y = gy + 6 * chh + 20 * u;
        snprintf(b, sizeof b, "%s  -  %s  -  %s", c->name ? c->name : "", c->origin ? c->origin : "", c->country ? c->country : "");
        textC(W * 0.5f, y, 24 * u, b, B);
        snprintf(b, sizeof b, "%s  -  %s", c->move ? c->move : "", c->outfit ? c->outfit : "");
        text_wrap(W * 0.5f, y + 40 * u, 18 * u, b, (int)(W / (18 * u * 0.75f)) - 8, SOFT, 1);
    }
    textC(W * 0.5f, H - 50 * u, 18 * u, "Flèches : choisir   -   Entrée : confirmer   -   Échap : retour", DIM);
    (void)A;
}
static void draw_arena(float W, float H, float u, const float A[4], const float B[4], const float fill[4]) {
    int cur = pg_arena_cursor(game), a = cur > 0 ? cur - 1 : pg_arena_current(game);
    char b[512];
    float pw = 1000 * u, px = (W - pw) * 0.5f;
    textC(W * 0.5f, 40 * u, 48 * u, "Choisir l'arène", A);
    frame_box(px, 120 * u, pw, 480 * u, fill, A, 3 * u);
    snprintf(b, sizeof b, "<  %s  >", cur == 0 ? "Automatique (région de l'adversaire)" : pg_arena_name(a));
    textC(W * 0.5f, 150 * u, 34 * u, b, WHITE);
    flag_chip(W * 0.5f - 90 * u, 210 * u, a, 120 * u);
    snprintf(b, sizeof b, "%s  -  %s  -  %d / %d", pg_arena_region(a), pg_arena_country(a), cur, PG_ARENA_COUNT);
    textC(W * 0.5f, 350 * u, 22 * u, b, B);
    text_wrap(W * 0.5f, 390 * u, 18 * u, pg_arena_style(a), 70, SOFT, 1);
    text_wrap(W * 0.5f, 440 * u, 17 * u, pg_arena_lore(a), 80, DIM, 1);
    textC(W * 0.5f, H - 50 * u, 18 * u, "Gauche / Droite : arène   -   Entrée : confirmer   -   Échap : retour", DIM);
}
static void draw_briefing(float W, float H, float u, const float A[4], const float B[4], const float fill[4]) {
    int p = pg_briefing_page_index(game), np = pg_briefing_pages();
    char b[128];
    float pw = 1100 * u, px = (W - pw) * 0.5f;
    int maxc = (int)(pw / (20 * u * 0.75f)) - 6;
    frame_box(px, 80 * u, pw, H - 180 * u, fill, A, 3 * u);
    textC(W * 0.5f, 100 * u, 34 * u, pg_briefing_title(p), A);
    text_wrap(W * 0.5f, 160 * u, 20 * u, p == 0 ? pg_briefing_match_text(game) : pg_briefing_page(p), maxc, SOFT, 1);
    snprintf(b, sizeof b, "Page %d / %d   -   Entrée : suite   -   Échap : retour", p + 1, np);
    textC(W * 0.5f, H - 70 * u, 18 * u, b, B);
}
static void draw_transit(float W, float H, float u, const float A[4]) {
    int a = pg_arena_current(game);
    float k = (float)pg_transit_ms(game) / PG_TRANSIT_DURATION_MS, bk[4] = {0, 0, 0, 0.6f};
    if (k > 1) k = 1;
    textC(W * 0.5f, 40 * u, 30 * u, pg_arena_name(a), A);
    text_wrap(W * 0.5f, 84 * u, 17 * u, pg_arena_lore(a), 90, SOFT, 1);
    panel(W * 0.2f, H - 90 * u, W * 0.6f, 10 * u, bk);
    panel(W * 0.2f, H - 90 * u, W * 0.6f * k, 10 * u, A);
    textC(W * 0.5f, H - 60 * u, 15 * u, "Vers la table  -  Entrée pour sauter", DIM);
}
static void draw_tour(float W, float H, float u, const float A[4], const float B[4]) {
    double now = now_s();
    float bk[4] = {0.01f, 0.02f, 0.05f, 0.88f}, fill[4] = {0.06f, 0.07f, 0.13f, 0.92f};
    char b[256];
    int r, k;
    if (T.screen == TS_CLOSED) {
        if (T.msg[0] && now - T.msg_at < 4) {
            float c[4] = {1, 0.95f, 0.7f, (float)SDL_min(1.0, (4 - (now - T.msg_at)) / 0.6)};
            textC(W * 0.5f, H * 0.2f, 28 * u, T.msg, c);
        }
        return;
    }
    panel(0, 0, W, H, bk);
    textC(W * 0.5f, 26 * u, 56 * u, "TOURNOI DES NATIONS", A);
    if (T.screen == TS_SETUP) {
        float pw = 1000 * u, py = 150 * u, px = (W - pw) * 0.5f;
        int a = kTeams16[T.pick];
        frame_box(px, py, pw, 560 * u, fill, A, 3 * u);
        textC(W * 0.5f, py + 30 * u, 32 * u, "Choisissez votre pays", SOFT);
        flag_chip(W * 0.5f - 90 * u, py + 100 * u, a, 120 * u);
        snprintf(b, sizeof b, "<  %s  >", pg_arena_name(a)); textC(W * 0.5f, py + 240 * u, 40 * u, b, WHITE);
        snprintf(b, sizeof b, "Tête de série n° %d sur %d  -  %s", T.pick + 1, T.size, pg_arena_country(a)); textC(W * 0.5f, py + 300 * u, 22 * u, b, DIM);
        snprintf(b, sizeof b, "Séries : premier à %d victoire%s (meilleur de %d)   -   Haut / Bas", T.wins, T.wins > 1 ? "s" : "", T.wins * 2 - 1); textC(W * 0.5f, py + 360 * u, 24 * u, b, SOFT);
        snprintf(b, sizeof b, "Tableau : %d pays   -   Tab", T.size); textC(W * 0.5f, py + 405 * u, 24 * u, b, SOFT);
        textC(W * 0.5f, py + 470 * u, 20 * u, "Gauche / Droite : pays   -   Entrée : lancer   -   Échap : retour", DIM);
        return;
    }
    {
        int rounds = T.t.rounds > 0 ? T.t.rounds : 1;
        float colW = (W - 160 * u) / rounds, top = 130 * u, bottom = H - 120 * u;
        for (r = 0; r < rounds; r++) {
            int n = T.t.size >> (r + 1);
            float x = 80 * u + colW * r + 10 * u, slotH = (bottom - top) / (n > 0 ? n : 1);
            int isCur = r == T.t.round && T.t.champion < 0;
            textC(x + (colW - 40 * u) * 0.5f, top - 44 * u, 22 * u, round_name(r), isCur ? A : DIM);
            for (k = 0; k < n; k++) {
                PgTourSeries *s = &T.t.s[r][k];
                float y = top + slotH * k + slotH * 0.5f - 34 * u, bw = colW - 40 * u, bh = 68 * u;
                int mine = s->hi == T.t.player || s->lo == T.t.player;
                if (r > T.t.round) { frame_box(x, y, bw, bh, fill, DIM, 1); continue; }
                frame_box(x, y, bw, bh, fill, mine ? A : DIM, (mine ? 3.f : 1.f) * u);
                snprintf(b, sizeof b, "%s  %d", pg_arena_name(T.t.team[s->hi]), s->w_hi);
                text(x + 10 * u, y + 10 * u, 16 * u, b, s->winner == s->hi ? B : SOFT);
                snprintf(b, sizeof b, "%s  %d", pg_arena_name(T.t.team[s->lo]), s->w_lo);
                text(x + 10 * u, y + 38 * u, 16 * u, b, s->winner == s->lo ? B : SOFT);
            }
        }
        if (T.t.champion >= 0) snprintf(b, sizeof b, "Champion : %s   -   Entrée : fermer", pg_arena_name(T.t.team[T.t.champion]));
        else if (pg_tour_player_series(&T.t) >= 0) snprintf(b, sizeof b, "Entrée : jouer le prochain match   -   Échap : fermer");
        else snprintf(b, sizeof b, "Éliminé   -   Entrée : simuler la suite   -   Échap : fermer");
        textC(W * 0.5f, H - 70 * u, 20 * u, b, WHITE);
        if (T.msg[0] && now - T.msg_at < 4) textC(W * 0.5f, H - 100 * u, 20 * u, T.msg, B);
    }
}
static int quitAsk;
static int fpsCap = 0;          /* 0 = vsync seule ; > 0 = limiteur logiciel */
static int autoPace = 1;        /* repli auto si la vsync divise la cadence par 2 */
static const char *shotPath;
static double shotAt = -1;
static int shotPhase = -1;
static void draw_hud(const PgView *v, const PgPalette *pal, float W, float H, float u, const float A[4], const float B[4], const float fill[4]) {
    float bw = 720 * u, bh = 128 * u, bx = (W - bw) * 0.5f, by = 18 * u, cl[4], cr[4];
    char nl[160], nr[160], b[256];
    c4(cl, pal->paddle_l, 1); c4(cr, pal->paddle_r, 1);
    frame_box(bx, by, bw, bh, fill, A, 3 * u);
    snprintf(nl, sizeof nl, "%s", v->name_l ? v->name_l : ""); snprintf(nr, sizeof nr, "%s", v->name_r ? v->name_r : "");
    if (v->players == 1) {
        const char *lvl = pg_opt_text(PG_OPT_AI, v->ai_level);
        if (v->ai_side == PG_SIDE_LEFT) snprintf(nl, sizeof nl, "%s (%s)", v->name_l, lvl); else snprintf(nr, sizeof nr, "%s (%s)", v->name_r, lvl);
    }
    text(bx + 24 * u, by + 14 * u, 20 * u, nl, cl);
    textR(bx + bw - 24 * u, by + 14 * u, 20 * u, nr, cr);
    snprintf(b, sizeof b, "%d", v->score_l); textR(W * 0.5f - 34 * u, by + 34 * u, 64 * u, b, WHITE);
    textC(W * 0.5f, by + 34 * u, 64 * u, "-", B);
    snprintf(b, sizeof b, "%d", v->score_r); text(W * 0.5f + 34 * u, by + 34 * u, 64 * u, b, WHITE);
    snprintf(b, sizeof b, "%s %d%s%s", pg_ui(PG_UI_TARGET), v->target, v->win_by_2 ? ", " : "", v->win_by_2 ? pg_ui(PG_UI_WINBY2) : "");
    text(bx + 24 * u, by + bh - 30 * u, 16 * u, b, DIM);
    if (v->series > 1) { snprintf(b, sizeof b, "%s %d - %d  (sur %d)", pg_ui(PG_UI_SERIES), v->games_l, v->games_r, v->series); textR(bx + bw - 24 * u, by + bh - 30 * u, 16 * u, b, DIM); }
    text(24 * u, H - 40 * u, 15 * u, pg_arena_name(pg_arena_current(game)), DIM);
    if (v->rally >= 2) { snprintf(b, sizeof b, "%s %d", pg_ui(PG_UI_RALLY), v->rally); text(30 * u, H - 90 * u, 30 * u * (1 + 0.08f * beatv), b, B); }
    if (v->phase == PG_PHASE_PLAY && v->serve_ms > 0) { snprintf(b, sizeof b, "%s  %d", pg_ui(PG_UI_SERVE), (v->serve_ms + 299) / 300); textC(W * 0.5f, H * 0.46f, 64 * u, b, WHITE); }
    if (v->phase == PG_PHASE_PAUSE) {
        float pw = 640 * u, ph = 230 * u, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
        frame_box(px, py, pw, ph, fill, A, 3 * u);
        textC(W * 0.5f, py + 24 * u, 64 * u, pg_ui(PG_UI_PAUSE), A);
        textC(W * 0.5f, py + 120 * u, 20 * u, pg_ui(PG_UI_RESUME), SOFT);
        textC(W * 0.5f, py + 160 * u, 20 * u, pg_ui(PG_UI_QUITMENU), SOFT);
    } else if (v->phase == PG_PHASE_OVER) {
        float pw = 820 * u, ph = 300 * u, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
        frame_box(px, py, pw, ph, fill, A, 3 * u);
        textC(W * 0.5f, py + 40 * u, 40 * u, v->result_text, WHITE);
        snprintf(b, sizeof b, "%d - %d", v->score_l, v->score_r); textC(W * 0.5f, py + 110 * u, 40 * u, b, B);
        if (v->series > 1) { snprintf(b, sizeof b, "%s %d - %d", pg_ui(PG_UI_SERIES), v->games_l, v->games_r); textC(W * 0.5f, py + 180 * u, 20 * u, b, SOFT); }
        textC(W * 0.5f, py + 240 * u, 20 * u, pg_ui(v->series_over || v->series <= 1 ? PG_UI_BACK_MENU : PG_UI_NEXT_GAME), B);
    }
}
static void draw_ui(const PgView *v, const PgPalette *pal, float W, float H, float flash, const float flashc[3]) {
    float u = H / 900.f, A[4], B[4], fill[4];
    char b[256];
    c4(A, pal->accent, 1); c4(B, pal->accent2, 1);
    fill[0] = pal->bg_bottom[0] * 0.6f; fill[1] = pal->bg_bottom[1] * 0.6f; fill[2] = pal->bg_bottom[2] * 0.6f; fill[3] = 0.82f;
    nui = 0;
    if (flash > 0.01f) { float fc[4]; c4(fc, flashc, SDL_min(flash, 1.f) * 0.28f); panel(0, 0, W, H, fc); }
    if (v->phase == PG_PHASE_INTRO) {
        float c[4] = {1, 0.95f, 0.75f, 1};
        textC(W * 0.5f, H * 0.40f, 48 * u, v->intro_text, c);
        textC(W * 0.5f, H - 70 * u, 20 * u, pg_ui(PG_UI_SKIP_HINT), DIM);
    } else if (v->phase == PG_PHASE_TITLE) draw_menu(W, H, u, A, B, fill);
    else if (v->phase == PG_PHASE_SELECT) draw_select(W, H, u, A, B, fill);
    else if (v->phase == PG_PHASE_ARENA) draw_arena(W, H, u, A, B, fill);
    else if (v->phase == PG_PHASE_BRIEFING) draw_briefing(W, H, u, A, B, fill);
    else if (v->phase == PG_PHASE_TRANSIT) draw_transit(W, H, u, A);
    else draw_hud(v, pal, W, H, u, A, B, fill);
    draw_tour(W, H, u, A, B);
    if (quitAsk) {
        float bk[4] = {0, 0, 0, 0.88f};
        panel(W * 0.25f, H * 0.38f, W * 0.5f, 150 * u, bk);
        textC(W * 0.5f, H * 0.38f + 34 * u, 32 * u, "Quitter Pong 3D ?", WHITE);
        textC(W * 0.5f, H * 0.38f + 90 * u, 20 * u, "Entrée : oui   -   Échap : non", SOFT);
    }
    if (showFps) {
        float bk[4] = {0, 0, 0, 0.6f}, g[4] = {0.5f, 1, 0.5f, 1};
        snprintf(b, sizeof b, "%.0f FPS  -  %s  -  %dx%d", fpsShown, kQ[quality].name, fbW, fbH);
        panel(W - text_w(b, 16 * u) - 30 * u, 6 * u, text_w(b, 16 * u) + 24 * u, 28 * u, bk);
        textR(W - 18 * u, 12 * u, 16 * u, b, g);
    }
}
static void flush_ui(float W, float H) {
    if (!nui) return;
    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_CULL_FACE);
    p_glEnable(GL_BLEND);
    p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    p_glUseProgram(prog2);
    p_glUniform2f(U(prog2, "uScr"), W, H);
    p_glUniform1i(U(prog2, "uF"), 0);
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, texFont);
    p_glBindVertexArray(vao2);
    p_glBindBuffer(GL_ARRAY_BUFFER, vbo2);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(nui * sizeof(V2)), NULL, GL_STREAM_DRAW);
    p_glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(nui * sizeof(V2)), ui);
    p_glDrawArrays(GL_TRIANGLES, 0, nui);
    p_glDisable(GL_BLEND);
}

/* Mesure (--bench) */
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static struct { int levels[3], nlev, cur, active, nft, capft; double secs, t0, warm; float *ft; } BN;
static void bench_report(void) {
    double sum = 0;
    int i;
    float p99, p50, mx;
    if (BN.nft <= 0) return;
    for (i = 0; i < BN.nft; i++) sum += BN.ft[i];
    qsort(BN.ft, (size_t)BN.nft, sizeof(float), cmpf);
    p50 = BN.ft[BN.nft / 2]; p99 = BN.ft[(int)(BN.nft * 0.99)]; mx = BN.ft[BN.nft - 1];
    printf("BENCH qualite=%s duree_s=%.0f images=%d fps_moy=%.1f fps_median=%.1f fps_1pct_bas=%.1f image_max_ms=%.1f rendu3d=%dx%d fenetre=%dx%d msaa=%d instances=%d\n",
           kQ[quality].id, sum, BN.nft, BN.nft / sum, 1.0 / p50, 1.0 / p99, mx * 1000.0, fbW, fbH, drwW, drwH, kQ[quality].msaa, n_static + n_opaque + n_trans);
    fflush(stdout);
}

static void handle_key(SDL_KeyboardEvent *k, int *running) {
    SDL_Scancode sc = k->keysym.scancode;
    int mk = mac_key(sc);
    PgView cv;
    pg_view(game, &cv);
    if (quitAsk) {
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) *running = 0;
        else if (sc == SDL_SCANCODE_ESCAPE) quitAsk = 0;
        return;
    }
    if (sc == SDL_SCANCODE_F2 && !k->repeat) { quality = (quality + 1) % Q_COUNT; quality_save(); return; }
    if (sc == SDL_SCANCODE_F3 && !k->repeat) { showFps = !showFps; return; }
    if (sc == SDL_SCANCODE_F11 && !k->repeat) {
        int fs = (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
        SDL_SetWindowFullscreen(win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        return;
    }
    if (pg_bind_capturing(game) >= 0) {
        if (sc == SDL_SCANCODE_ESCAPE) pg_bind_capture_cancel(game);
        else if (mk >= 0) pg_bind_capture_key(game, mk);
        return;
    }
    if (k->repeat) return;
    if (tour_key(sc)) return;
    if (sc == SDL_SCANCODE_T && cv.phase == PG_PHASE_TITLE) { T.screen = T.started ? TS_BRACKET : TS_SETUP; return; }
    if (sc == SDL_SCANCODE_ESCAPE && cv.phase == PG_PHASE_TITLE && pg_menu_page(game) == PG_PAGE_MAIN) { quitAsk = 1; return; }
    held_add(mk);
}

int main(int argc, char **argv) {
    int i, vsync = 1, fullscreen = 0, running = 1, forced_q = -1, fpsFrames = 0;
    double last, fpsT0, lastSave = 0, mouseAt = -10;
    float flash = 0, flashc[3] = {1, 1, 1}, mtarget[2] = {0, 0};
    SDL_GameController *pad = NULL;
    uint32_t prevPadKeys = 0;
    char *pp;
    PgVert *cv;
    T.size = 8; T.wins = 3; T.pend_r = T.pend_k = T.last_phase = -1;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--quality") && i + 1 < argc) forced_q = quality_parse(argv[++i]);
        else if (!strcmp(argv[i], "--no-vsync")) { vsync = 0; autoPace = 0; }
        else if (!strcmp(argv[i], "--fullscreen")) fullscreen = 1;
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &winW, &winH);
        else if (!strcmp(argv[i], "--fps")) showFps = 1;
        else if (!strcmp(argv[i], "--fps-cap") && i + 1 < argc) { fpsCap = atoi(argv[++i]); vsync = 0; autoPace = 0; }
        else if (!strcmp(argv[i], "--no-autopace")) autoPace = 0;
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc) { shotPath = argv[++i]; shotAt = atof(argv[++i]); }
        else if (!strcmp(argv[i], "--shot-phase") && i + 1 < argc) shotPhase = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--bench") && i + 1 < argc) {
            char tmp[128], *tok;
            snprintf(tmp, sizeof tmp, "%s", argv[++i]);
            for (tok = strtok(tmp, ","); tok && BN.nlev < 3; tok = strtok(NULL, ",")) { int q = quality_parse(tok); if (q >= 0) BN.levels[BN.nlev++] = q; }
            BN.active = BN.nlev > 0; if (BN.secs <= 0) BN.secs = 20;
        } else if (!strcmp(argv[i], "--bench-secs") && i + 1 < argc) BN.secs = atof(argv[++i]);
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("Pong 3D (port SDL2 / OpenGL 3.3)\n  --quality low|medium|high\n  --size 1280x720  --fullscreen  --no-vsync  --fps\n  --bench low,medium,high --bench-secs 20\n");
            return 0;
        }
    }
    if (BN.secs <= 0) BN.secs = 20;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) { fprintf(stderr, "SDL : %s\n", SDL_GetError()); return 1; }
    }
    pp = BN.active ? NULL : SDL_GetPrefPath("CrackheadProductions", "Pong3D"); /* mesure : rien n'est écrit sur la machine */
    if (pp) { snprintf(prefsPath, sizeof prefsPath, "%sprefs.txt", pp); snprintf(qualPath, sizeof qualPath, "%squalite.txt", pp); SDL_free(pp); }
    if (forced_q >= 0) quality = forced_q;
    else if (qualPath[0]) { FILE *f = fopen(qualPath, "rb"); char b[32] = {0}; if (f) { if (fgets(b, sizeof b, f)) { int q = quality_parse(b); if (q >= 0) quality = q; } fclose(f); } }
    if (BN.active) quality = BN.levels[0];

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    win = SDL_CreateWindow("Pong 3D", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH,
                           SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!win || !SDL_GL_CreateContext(win)) {
        const char *msg = "Pong 3D demande OpenGL 3.3. Mettez à jour le pilote graphique.";
        fprintf(stderr, "%s (%s)\n", msg, SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pong 3D", msg, NULL);
        return 1;
    }
    if (!pg_gl_load()) { SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pong 3D", "Pilote OpenGL 3.3 incomplet.", NULL); return 1; }
    SDL_GL_SetSwapInterval(vsync ? 1 : 0);
    printf("GL_VENDOR=%s\nGL_RENDERER=%s\nGL_VERSION=%s\nSDL=%d.%d.%d plateforme=%s vsync=%d\n", (const char *)p_glGetString(GL_VENDOR),
           (const char *)p_glGetString(GL_RENDERER), (const char *)p_glGetString(GL_VERSION), SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL,
           SDL_GetPlatform(), SDL_GL_GetSwapInterval());
    fflush(stdout);

    prog3 = program(VS3, FS3); progBG = program(VSBG, FSBG); prog2 = program(VS2, FS2);
    p_glGenVertexArrays(1, &vaoCube); p_glGenVertexArrays(1, &vaoSph); p_glGenVertexArrays(1, &vaoBG); p_glGenVertexArrays(1, &vao2);
    p_glGenBuffers(1, &vboCube); p_glGenBuffers(1, &vboSph); p_glGenBuffers(1, &vboInstCube); p_glGenBuffers(1, &vboInstSph); p_glGenBuffers(1, &vbo2);
    nCubeV = pg_mesh_cube(NULL, 0);
    cv = (PgVert *)malloc(sizeof(PgVert) * (size_t)nCubeV);
    pg_mesh_cube(cv, nCubeV);
    mesh_vao(vaoCube, vboCube, vboInstCube, cv, nCubeV);
    p_glGenVertexArrays(1, &vaoStatic); p_glGenBuffers(1, &vboInstStatic);
    {   GLuint vb2; p_glGenBuffers(1, &vb2); mesh_vao(vaoStatic, vb2, vboInstStatic, cv, nCubeV); }
    free(cv);
    p_glBindVertexArray(vao2);
    p_glBindBuffer(GL_ARRAY_BUFFER, vbo2);
    p_glEnableVertexAttribArray(0); p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V2), (void *)0);
    p_glEnableVertexAttribArray(1); p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V2), (void *)(2 * sizeof(float)));
    p_glEnableVertexAttribArray(2); p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(V2), (void *)(4 * sizeof(float)));
    p_glBindVertexArray(0);
    p_glGenTextures(1, &texFont);
    p_glBindTexture(GL_TEXTURE_2D, texFont);
    { static unsigned char zero[128 * 128]; p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1); p_glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 128, 128, 0, GL_RED, GL_UNSIGNED_BYTE, zero); }
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glyph_slot('?');

    game = pg_game_create((uint32_t)SDL_GetTicks() ^ 0x5eedu);
    if (BN.active) {
        pg_opt_set(game, PG_OPT_PLAYERS, 1); pg_opt_set(game, PG_OPT_TRAIL, 1); pg_opt_set(game, PG_OPT_PARTICLES, 1);
        pg_arena_set_choice(game, 18); pg_debug_begin_play(game);
    } else prefs_load();
    if (shotPhase >= 0 && !BN.active) { if (shotPhase == PG_PHASE_PLAY) pg_debug_begin_play(game); else pg_debug_set_phase(game, shotPhase); }
    if (SDL_WasInit(SDL_INIT_AUDIO) && !BN.active) { /* mesure : silencieuse */
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq = 48000; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb; want.userdata = game;
        audioDev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audioDev) { audioRate = have.freq; SDL_PauseAudioDevice(audioDev, 0); }
        else fprintf(stderr, "Pas de son : %s\n", SDL_GetError());
    }

    last = fpsT0 = now_s();
    BN.t0 = last; BN.warm = 2.0;
    while (running) {
        SDL_Event e;
        double now = now_s(), frame_dt = now - last;
        float dt = (float)frame_dt;
        PgView v;
        PgPalette pal;
        uint32_t keys, padKeys = 0;
        int rw, rh;
        last = now;
        if (dt < 0) dt = 0;
        if (dt > 0.05f) dt = 0.05f;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_KEYDOWN) handle_key(&e.key, &running);
            else if (e.type == SDL_KEYUP) held_del(mac_key(e.key.keysym.scancode));
            else if (e.type == SDL_MOUSEMOTION) { if (mouse_target((float)e.motion.x, (float)e.motion.y, mtarget)) mouseAt = now; }
            else if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) nheld = 0;
        }
        if (pad) {
            float sx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.f;
            float sy = -SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.f;
            unsigned bt = 0;
            uint32_t ed;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) bt |= PG_PAD_UP;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) bt |= PG_PAD_DOWN;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) bt |= PG_PAD_LEFT;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) bt |= PG_PAD_RIGHT;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) bt |= PG_PAD_A;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B)) bt |= PG_PAD_B;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) bt |= PG_PAD_MENU;
            padKeys = pg_pad_mask(game, sx, sy, bt);
            ed = padKeys & ~prevPadKeys;
            if (T.screen != TS_CLOSED) {
                if (ed & PG_KEY_OK) tour_key(SDL_SCANCODE_RETURN);
                else if (ed & PG_KEY_BACK) tour_key(SDL_SCANCODE_ESCAPE);
                else if (ed & PG_KEY_P1_LEFT) tour_key(SDL_SCANCODE_LEFT);
                else if (ed & PG_KEY_P1_RIGHT) tour_key(SDL_SCANCODE_RIGHT);
            }
            prevPadKeys = padKeys;
        }
        pg_view(game, &v);
        if (v.phase != T.last_phase) {  /* tournoi : fin d'un match */
            if (v.phase == PG_PHASE_OVER && T.pend_r >= 0) tour_record(v.winner == pg_human_side(game));
            if (v.phase == PG_PHASE_TITLE && T.last_phase == PG_PHASE_OVER && T.started) T.screen = TS_BRACKET;
            T.last_phase = v.phase;
        }
        keys = (T.screen != TS_CLOSED || quitAsk) ? 0 : (pg_bind_mask(game, held, nheld) | padKeys);
        if (BN.active) {  /* pilote automatique : la raquette humaine suit la balle */
            keys = 0;
            if (v.phase == PG_PHASE_PLAY) pg_pointer_set(game, 1, v.ball[0], v.ball[1]);
            else if (v.phase == PG_PHASE_OVER || v.phase == PG_PHASE_TITLE) pg_debug_begin_play(game);
            else keys = (SDL_GetTicks() / 100) % 2 ? PG_KEY_OK : 0;
        } else if (v.phase == PG_PHASE_PLAY && now - mouseAt < 3.0) pg_pointer_set(game, 1, mtarget[0], mtarget[1]);
        else pg_pointer_set(game, 0, 0, 0);
        pg_game_tick(game, keys, (int)(dt * 1000));
        pg_view(game, &v);
        pg_world_palette(pg_opt_get(game, PG_OPT_WORLD), &pal);
        while (pg_poll_event(game)) {
            int type = pg_event_type(game), a = pg_event_a(game);
            int fxon = kQ[quality].particles > 0 && pg_opt_get(game, PG_OPT_PARTICLES);
            if (type == PG_EVT_HIT) { if (fxon) burst(v.ball, a == PG_SIDE_LEFT ? pal.paddle_l : a == PG_SIDE_RIGHT ? pal.paddle_r : pal.ball, a <= 1 ? 26 : 8, a <= 1 ? 6.f : 3.f); }
            else if (type == PG_EVT_SCORE) {
                float at[3];
                at[0] = v.ball[0]; at[1] = SDL_max(v.ball[1], 1.f); at[2] = a == PG_SIDE_LEFT ? v.court_len * 0.5f : -v.court_len * 0.5f;
                flash = 1; memcpy(flashc, a == PG_SIDE_LEFT ? pal.paddle_l : pal.paddle_r, sizeof flashc);
                if (fxon) burst(at, flashc, 90, 9);
            } else if (type == PG_EVT_GAMEOVER) {
                int k;
                flash = 1.6f; flashc[0] = 1; flashc[1] = 0.85f; flashc[2] = 0.3f;
                for (k = 0; k < 5 && fxon; k++) { float at[3]; at[0] = (k - 2) * 2.5f; at[1] = 2.5f; at[2] = 0; burst(at, k % 2 ? pal.paddle_r : pal.paddle_l, 50, 10); }
            }
        }
        flash = SDL_max(0.f, flash - dt * 2.2f);
        tick_parts(dt);
        if (v.phase == PG_PHASE_PLAY) { memmove(trail[1], trail[0], sizeof(float) * 3 * 23); memcpy(trail[0], v.ball, sizeof(float) * 3); if (ntrail < 24) ntrail++; }
        else ntrail = 0;
        audio_pump();
        beatv = pg_audio_beat(game);

        SDL_GL_GetDrawableSize(win, &drwW, &drwH);
        SDL_GetWindowSize(win, &winW, &winH);
        if (drwW < 1 || drwH < 1) { SDL_Delay(16); continue; }
        rw = (int)(drwW * kQ[quality].scale); rh = (int)(drwH * kQ[quality].scale);
        if (rw < 64) rw = 64;
        if (rh < 64) rh = 64;
        ensure_fbo(rw, rh, kQ[quality].msaa);
        p_glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        p_glViewport(0, 0, rw, rh);
        p_glClearColor(0, 0, 0, 1);
        p_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        camera((float)rw / rh);
        render3d(&v, &pal, v.time_sec);
        if (fboR) {
            p_glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo); p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboR);
            p_glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            p_glBindFramebuffer(GL_READ_FRAMEBUFFER, fboR);
        } else p_glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        p_glBlitFramebuffer(0, 0, rw, rh, 0, 0, drwW, drwH, GL_COLOR_BUFFER_BIT, rw == drwW ? GL_NEAREST : GL_LINEAR);
        p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        p_glViewport(0, 0, drwW, drwH);
        draw_ui(&v, &pal, (float)drwW, (float)drwH, flash, flashc);
        flush_ui((float)drwW, (float)drwH);
        if (shotPath && shotAt >= 0 && now - BN.t0 >= shotAt && (BN.active || 1)) {  /* capture (tests) */
            SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, drwW, drwH, 32, SDL_PIXELFORMAT_ABGR8888);
            if (s) {
                int y;
                unsigned char *tmp = (unsigned char *)malloc((size_t)drwW * 4);
                p_glReadPixels(0, 0, drwW, drwH, GL_RGBA, GL_UNSIGNED_BYTE, s->pixels);
                for (y = 0; y < drwH / 2; y++) {
                    unsigned char *a = (unsigned char *)s->pixels + (size_t)y * s->pitch, *b = (unsigned char *)s->pixels + (size_t)(drwH - 1 - y) * s->pitch;
                    memcpy(tmp, a, (size_t)drwW * 4); memcpy(a, b, (size_t)drwW * 4); memcpy(b, tmp, (size_t)drwW * 4);
                }
                free(tmp);
                SDL_SaveBMP(s, shotPath);
                SDL_FreeSurface(s);
                printf("capture=%s\n", shotPath); fflush(stdout);
            }
            shotAt = -1;
            if (!BN.active) running = 0;
        }
        {
            double before = now_s();
            static double paceT0 = 0, workSum = 0; static int paceN = 0;
            SDL_GL_SwapWindow(win);
            /* Repli : certains pilotes (Intel sur batterie, compositeur) calent la vsync à 30 Hz
             * alors que l'image ne coûte que quelques ms. On passe alors à un limiteur logiciel. */
            if (autoPace && vsync && !fpsCap) {
                workSum += before - now; paceN++;
                if (paceT0 == 0) paceT0 = now;
                if (now - paceT0 > 1.5 && paceN > 10) {
                    SDL_DisplayMode dm;
                    int hz = (SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate > 0) ? dm.refresh_rate : 60;
                    double fps = paceN / (now_s() - paceT0), work = workSum / paceN;
                    if (fps < hz * 0.75 && work < 0.5 / hz) {
                        fpsCap = hz; SDL_GL_SetSwapInterval(0);
                        printf("cadence: vsync a %.1f FPS pour un ecran a %d Hz (image %.1f ms) -> limiteur logiciel %d FPS\n", fps, hz, work * 1000, hz);
                        fflush(stdout);
                    }
                    autoPace = 0;
                }
            }
            if (fpsCap > 0) {
                static double next = 0;
                double period = 1.0 / fpsCap, t = now_s();
                if (next == 0 || t - next > period) next = t;
                next += period;
                while ((t = now_s()) < next) { if (next - t > 0.002) SDL_Delay(1); }
            }
        }

        fpsFrames++;
        if (now - fpsT0 >= 0.5) { fpsShown = (float)(fpsFrames / (now - fpsT0)); fpsFrames = 0; fpsT0 = now; }
        if (BN.active) {
            double el = now - BN.t0;
            if (el > BN.warm) {
                if (BN.nft >= BN.capft) { BN.capft = BN.capft ? BN.capft * 2 : 8192; BN.ft = (float *)realloc(BN.ft, sizeof(float) * (size_t)BN.capft); }
                BN.ft[BN.nft++] = (float)frame_dt;
            }
            if (el > BN.warm + BN.secs) {
                bench_report();
                BN.nft = 0; BN.cur++;
                if (BN.cur >= BN.nlev) running = 0;
                else { quality = BN.levels[BN.cur]; BN.t0 = now_s(); nparts = 0; }
            }
        } else if (now - lastSave > 1.0) { lastSave = now; prefs_save(); }
    }
    if (!BN.active) prefs_save();
    if (audioDev) SDL_CloseAudioDevice(audioDev);
    pg_game_destroy(game);
    SDL_Quit();
    return 0;
}
