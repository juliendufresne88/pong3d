/* Client Linux OpenGL 3.3 — arène, raquettes, balle, foule, menus, intro. */
#define _POSIX_C_SOURCE 200809L
#include "renderer.h"
#include "../../core/src/pg_visual_parity.h"
#include "font_atlas.h"
#include "table_flags.h"
#include "pg_player_rig.h"

#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GL/gl.h>
#include <GL/glext.h>

#define MAX_VERTS 180000
#define MAX_HUD 24000
#define TRAIL 28
#define SPARKS 192

typedef struct {
    float x, y, z, nx, ny, nz;
} Vtx;

typedef struct {
    float x, y, u, v, r, g, b, a;
} HudV;

struct PgLinuxRenderer {
    int w, h;
    GLuint prog, hud_prog, flag_prog, vao, vbo, hud_vao, hud_vbo, flag_vao, flag_vbo, flag_inst_vbo, glyph_tex, hud_tex, flag_tex;
    GLint f_mvp, f_eye, f_fog, f_atlas;
    float flag_fog[4];
    int flag_ready;
    int flag_n, flag_cap;
    float *flag_inst;
    GLint u_mvp, u_model, u_color, u_light_dir, u_light_col, u_ambient, u_glow, u_eye;
    GLint h_tex, h_use_tex;
    float live_fps;
    GLuint bloom_prog, bloom_vao, bloom_depth;
    GLuint bloom_fbo[10], bloom_tex[10]; /* 0 : scène HDR, 1 à 5 : descente, 6 à 9 : remontée */
    int bloom_tw[10], bloom_th[10];
    int bloom_w, bloom_h, bloom_failed;
    GLint bloom_prev_fbo;
    Vtx verts[MAX_VERTS];
    int nverts;
    HudV hud[MAX_HUD];
    int nhud;
    float view[16], proj[16], vp[16], eye[3];
    float trail[TRAIL][3];
    int trail_n, trail_i;
    struct {
        float x, y, z, vx, vy, vz, life, r, g, b;
    } spark[SPARKS];
    int stripe;
    int quit_open, quit_sel;
    char note[192];
    char err[256];
    int menu_x, menu_y, menu_w, menu_h, menu_row_h, menu_count, menu_first, menu_rows_y;
    float ball_rx, ball_ry, ball_rz;
};

static char g_err[256];

static void *glp(const char *n) {
    void *p = SDL_GL_GetProcAddress(n);
    return p;
}

#define LOAD(name, type)                     \
    do {                                     \
        name = (type)glp(#name);             \
        if (!name) {                         \
            snprintf(g_err, sizeof(g_err), "OpenGL : %s manquant", #name); \
            return 0;                        \
        }                                    \
    } while (0)

static PFNGLCREATESHADERPROC glCreateShader;
static PFNGLSHADERSOURCEPROC glShaderSource;
static PFNGLCOMPILESHADERPROC glCompileShader;
static PFNGLGETSHADERIVPROC glGetShaderiv;
static PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog;
static PFNGLCREATEPROGRAMPROC glCreateProgram;
static PFNGLATTACHSHADERPROC glAttachShader;
static PFNGLLINKPROGRAMPROC glLinkProgram;
static PFNGLGETPROGRAMIVPROC glGetProgramiv;
static PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog;
static PFNGLUSEPROGRAMPROC glUseProgram;
static PFNGLDELETESHADERPROC glDeleteShader;
static PFNGLDELETEPROGRAMPROC glDeleteProgram;
static PFNGLGENVERTEXARRAYSPROC glGenVertexArrays;
static PFNGLBINDVERTEXARRAYPROC glBindVertexArray;
static PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays;
static PFNGLGENBUFFERSPROC glGenBuffers;
static PFNGLBINDBUFFERPROC glBindBuffer;
static PFNGLBUFFERDATAPROC glBufferData;
static PFNGLDELETEBUFFERSPROC glDeleteBuffers;
static PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
static PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer;
static PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation;
static PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv;
static PFNGLUNIFORM4FPROC glUniform4f;
static PFNGLUNIFORM3FPROC glUniform3f;
static PFNGLUNIFORM1FPROC glUniform1f;
static PFNGLUNIFORM1IPROC glUniform1i;
static PFNGLUNIFORM2FPROC glUniform2f;
static PFNGLGENERATEMIPMAPPROC glGenerateMipmap;
static PFNGLDRAWARRAYSINSTANCEDPROC glDrawArraysInstanced;
static PFNGLVERTEXATTRIBDIVISORPROC glVertexAttribDivisor;
static PFNGLGENFRAMEBUFFERSPROC pbGenFramebuffers;
static PFNGLBINDFRAMEBUFFERPROC pbBindFramebuffer;
static PFNGLFRAMEBUFFERTEXTURE2DPROC pbFramebufferTexture2D;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC pbCheckFramebufferStatus;
static PFNGLDELETEFRAMEBUFFERSPROC pbDeleteFramebuffers;
static PFNGLGENRENDERBUFFERSPROC pbGenRenderbuffers;
static PFNGLBINDRENDERBUFFERPROC pbBindRenderbuffer;
static PFNGLRENDERBUFFERSTORAGEPROC pbRenderbufferStorage;
static PFNGLFRAMEBUFFERRENDERBUFFERPROC pbFramebufferRenderbuffer;
static PFNGLDELETERENDERBUFFERSPROC pbDeleteRenderbuffers;

static int load_gl(void) {
    LOAD(glCreateShader, PFNGLCREATESHADERPROC);
    LOAD(glShaderSource, PFNGLSHADERSOURCEPROC);
    LOAD(glCompileShader, PFNGLCOMPILESHADERPROC);
    LOAD(glGetShaderiv, PFNGLGETSHADERIVPROC);
    LOAD(glGetShaderInfoLog, PFNGLGETSHADERINFOLOGPROC);
    LOAD(glCreateProgram, PFNGLCREATEPROGRAMPROC);
    LOAD(glAttachShader, PFNGLATTACHSHADERPROC);
    LOAD(glLinkProgram, PFNGLLINKPROGRAMPROC);
    LOAD(glGetProgramiv, PFNGLGETPROGRAMIVPROC);
    LOAD(glGetProgramInfoLog, PFNGLGETPROGRAMINFOLOGPROC);
    LOAD(glUseProgram, PFNGLUSEPROGRAMPROC);
    LOAD(glDeleteShader, PFNGLDELETESHADERPROC);
    LOAD(glDeleteProgram, PFNGLDELETEPROGRAMPROC);
    LOAD(glGenVertexArrays, PFNGLGENVERTEXARRAYSPROC);
    LOAD(glBindVertexArray, PFNGLBINDVERTEXARRAYPROC);
    LOAD(glDeleteVertexArrays, PFNGLDELETEVERTEXARRAYSPROC);
    LOAD(glGenBuffers, PFNGLGENBUFFERSPROC);
    LOAD(glBindBuffer, PFNGLBINDBUFFERPROC);
    LOAD(glBufferData, PFNGLBUFFERDATAPROC);
    LOAD(glDeleteBuffers, PFNGLDELETEBUFFERSPROC);
    LOAD(glEnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC);
    LOAD(glVertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC);
    LOAD(glGetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC);
    LOAD(glUniformMatrix4fv, PFNGLUNIFORMMATRIX4FVPROC);
    LOAD(glUniform4f, PFNGLUNIFORM4FPROC);
    LOAD(glUniform3f, PFNGLUNIFORM3FPROC);
    LOAD(glUniform1f, PFNGLUNIFORM1FPROC);
    LOAD(glUniform1i, PFNGLUNIFORM1IPROC);
    LOAD(glUniform2f, PFNGLUNIFORM2FPROC);
    LOAD(glGenerateMipmap, PFNGLGENERATEMIPMAPPROC);
    LOAD(glDrawArraysInstanced, PFNGLDRAWARRAYSINSTANCEDPROC);
    LOAD(glVertexAttribDivisor, PFNGLVERTEXATTRIBDIVISORPROC);
    return 1;
}

static const char *VS =
    "#version 330 core\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec3 aNrm;\n"
    "uniform mat4 uMVP;\n"
    "uniform mat4 uModel;\n"
    "out vec3 vN;\n"
    "out vec3 vW;\n"
    "void main(){\n"
    "  vec4 w = uModel * vec4(aPos,1.0);\n"
    "  vW = w.xyz;\n"
    "  vN = mat3(uModel) * aNrm;\n"
    "  gl_Position = uMVP * vec4(aPos,1.0);\n"
    "}\n";

static const char *FS =
    "#version 330 core\n"
    "in vec3 vN; in vec3 vW;\n"
    "uniform vec4 uColor;\n"
    "uniform vec3 uLightDir;\n"
    "uniform vec3 uLightCol;\n"
    "uniform vec3 uEye;\n"
    "uniform float uAmbient;\n"
    "uniform float uGlow;\n"
    "out vec4 Frag;\n"
    "void main(){\n"
    "  vec3 n = normalize(vN);\n"
    "  float ndl = max(dot(n, normalize(uLightDir)), 0.0);\n"
    "  vec3 v = normalize(uEye - vW);\n"
    "  vec3 h = normalize(normalize(uLightDir) + v);\n"
    "  float spec = pow(max(dot(n,h),0.0), 48.0);\n"
    "  vec3 col = uColor.rgb * (uAmbient + (1.0-uAmbient)*ndl) * uLightCol;\n"
    "  col += uLightCol * spec * 0.35;\n"
    "  col += uColor.rgb * uGlow * 0.85;\n"
    "  float fog = clamp((length(uEye-vW)-18.0)/70.0, 0.0, 0.55);\n"
    "  col = mix(col, vec3(0.04,0.05,0.10), fog);\n"
    "  Frag = vec4(col, uColor.a);\n"
    "}\n";

static const char *HVS =
    "#version 330 core\n"
    "layout(location=0) in vec2 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in vec4 aCol;\n"
    "uniform vec2 uView;\n"
    "out vec2 vUV; out vec4 vCol;\n"
    "void main(){\n"
    "  vec2 p = vec2(aPos.x / uView.x * 2.0 - 1.0, 1.0 - aPos.y / uView.y * 2.0);\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "  vUV = aUV; vCol = aCol;\n"
    "}\n";

static const char *HFS =
    "#version 330 core\n"
    "in vec2 vUV; in vec4 vCol;\n"
    "uniform sampler2D uTex;\n"
    "uniform int uUseTex;\n"
    "out vec4 Frag;\n"
    "void main(){\n"
    "  float a = vCol.a;\n"
    "  if (uUseTex != 0) a *= texture(uTex, vUV).r;\n"
    "  if (a < 0.02) discard;\n"
    "  Frag = vec4(vCol.rgb, a);\n"
    "}\n";

static const char *FVS =
    "#version 330 core\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in vec4 aM0;\n"
    "layout(location=3) in vec4 aM1;\n"
    "layout(location=4) in vec4 aM2;\n"
    "layout(location=5) in vec4 aM3;\n"
    "layout(location=6) in vec4 aUVRect;\n"
    "uniform mat4 uMVP;\n"
    "out vec2 vUV;\n"
    "out vec3 vW;\n"
    "void main(){\n"
    "  mat4 model = mat4(aM0, aM1, aM2, aM3);\n"
    "  vec4 w = model * vec4(aPos, 1.0);\n"
    "  vW = w.xyz;\n"
    "  vUV = vec2(mix(aUVRect.x, aUVRect.z, aUV.x), mix(aUVRect.w, aUVRect.y, aUV.y));\n"
    "  gl_Position = uMVP * w;\n"
    "}\n";

static const char *FFS =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "in vec3 vW;\n"
    "uniform sampler2D uAtlas;\n"
    "uniform vec3 uEye;\n"
    "uniform vec4 uFog;\n"
    "out vec4 Frag;\n"
    "void main(){\n"
    "  vec4 t = texture(uAtlas, vUV);\n"
    "  if (t.a < 0.02) discard;\n"
    "  float dist = length(uEye - vW);\n"
    "  float f = clamp(1.0 - exp(-uFog.w * max(dist - 6.0, 0.0)), 0.0, 1.0);\n"
    "  vec3 col = mix(t.rgb, uFog.rgb, f);\n"
    "  Frag = vec4(col, t.a);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glGetShaderInfoLog(s, (GLsizei)sizeof(g_err), NULL, g_err);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link_prog(const char *vs, const char *fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    GLuint p;
    GLint ok = 0;
    if (!v || !f) return 0;
    p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        glGetProgramInfoLog(p, (GLsizei)sizeof(g_err), NULL, g_err);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

static void mat4_perspective_gl(float m[16], float fov_deg, float aspect, float zn, float zf) {
    float f;
    memset(m, 0, 16 * sizeof(float));
    if (aspect < 0.01f) aspect = 0.01f;
    f = 1.0f / tanf(fov_deg * 0.01745329251f * 0.5f);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = (2.0f * zf * zn) / (zn - zf);
}

static void add_tri(PgLinuxRenderer *r, const Vtx *a, const Vtx *b, const Vtx *c) {
    if (r->nverts + 3 > MAX_VERTS) return;
    r->verts[r->nverts++] = *a;
    r->verts[r->nverts++] = *b;
    r->verts[r->nverts++] = *c;
}

static void xform_n(const float m[16], float x, float y, float z, float *ox, float *oy, float *oz) {
    *ox = m[0] * x + m[4] * y + m[8] * z;
    *oy = m[1] * x + m[5] * y + m[9] * z;
    *oz = m[2] * x + m[6] * y + m[10] * z;
}

static void xform_p(const float m[16], float x, float y, float z, float *ox, float *oy, float *oz) {
    *ox = m[0] * x + m[4] * y + m[8] * z + m[12];
    *oy = m[1] * x + m[5] * y + m[9] * z + m[13];
    *oz = m[2] * x + m[6] * y + m[10] * z + m[14];
}

static PgVert g_cube[36];
static int g_cube_n;
static PgVert g_sph[16 * 12 * 6];
static int g_sph_n;

static void ensure_meshes(void) {
    if (g_cube_n == 0) g_cube_n = pg_mesh_cube(g_cube, 36);
    if (g_sph_n == 0) g_sph_n = pg_mesh_sphere(g_sph, (int)(sizeof(g_sph) / sizeof(g_sph[0])), 12, 16);
}

static void draw_mesh(PgLinuxRenderer *r, const PgVert *mesh, int n, const float model[16],
                      const float rgba[4], float glow) {
    float mvp[16];
    int i;
    pg_mat4_mul(mvp, r->vp, model);
    glUseProgram(r->prog);
    glUniformMatrix4fv(r->u_mvp, 1, GL_FALSE, mvp);
    glUniformMatrix4fv(r->u_model, 1, GL_FALSE, model);
    glUniform4f(r->u_color, rgba[0], rgba[1], rgba[2], rgba[3]);
    glUniform1f(r->u_glow, glow);
    r->nverts = 0;
    for (i = 0; i + 2 < n; i += 3) {
        Vtx a, b, c;
        xform_p(model, mesh[i].x, mesh[i].y, mesh[i].z, &a.x, &a.y, &a.z);
        xform_n(model, mesh[i].nx, mesh[i].ny, mesh[i].nz, &a.nx, &a.ny, &a.nz);
        xform_p(model, mesh[i + 1].x, mesh[i + 1].y, mesh[i + 1].z, &b.x, &b.y, &b.z);
        xform_n(model, mesh[i + 1].nx, mesh[i + 1].ny, mesh[i + 1].nz, &b.nx, &b.ny, &b.nz);
        xform_p(model, mesh[i + 2].x, mesh[i + 2].y, mesh[i + 2].z, &c.x, &c.y, &c.z);
        xform_n(model, mesh[i + 2].nx, mesh[i + 2].ny, mesh[i + 2].nz, &c.nx, &c.ny, &c.nz);
        /* sommets déjà en monde : modèle identité au draw final */
        a.x = mesh[i].x; a.y = mesh[i].y; a.z = mesh[i].z;
        a.nx = mesh[i].nx; a.ny = mesh[i].ny; a.nz = mesh[i].nz;
        b.x = mesh[i + 1].x; b.y = mesh[i + 1].y; b.z = mesh[i + 1].z;
        b.nx = mesh[i + 1].nx; b.ny = mesh[i + 1].ny; b.nz = mesh[i + 1].nz;
        c.x = mesh[i + 2].x; c.y = mesh[i + 2].y; c.z = mesh[i + 2].z;
        c.nx = mesh[i + 2].nx; c.ny = mesh[i + 2].ny; c.nz = mesh[i + 2].nz;
        add_tri(r, &a, &b, &c);
    }
    glBindVertexArray(r->vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(r->nverts * sizeof(Vtx)), r->verts, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, r->nverts);
}

static void draw_box(PgLinuxRenderer *r, float x, float y, float z, float sx, float sy, float sz,
                     const float rgba[4], float glow) {
    float m[16];
    pg_mat4_trs(m, x, y, z, 0, 0, 0, sx, sy, sz);
    draw_mesh(r, g_cube, g_cube_n, m, rgba, glow);
}

static void draw_box_yaw(PgLinuxRenderer *r, float x, float y, float z, float sx, float sy, float sz,
                         float yaw, const float rgba[4], float glow) {
    float m[16];
    pg_mat4_trs(m, x, y, z, 0, yaw, 0, sx, sy, sz);
    draw_mesh(r, g_cube, g_cube_n, m, rgba, glow);
}

static int table_arena(PgGame *g, const PgView *v) {
    int live = pg_arena_current(g);
    if (v && v->phase == PG_PHASE_INTRO)
        return pg_intro_arena_at(pg_intro_line(g), pg_intro_shot_unit(g), live);
    if (v && v->phase == PG_PHASE_TITLE && pg_menu_page(g) == PG_PAGE_ARENA) {
        int cur = pg_arena_cursor(g);
        if (cur >= 1 && cur <= PG_ARENA_COUNT) return cur - 1;
    }
    return live;
}

static void draw_sphere(PgLinuxRenderer *r, float x, float y, float z, float rad, const float rgba[4],
                        float glow) {
    float m[16];
    pg_mat4_trs(m, x, y, z, 0, 0, 0, rad * 2.0f, rad * 2.0f, rad * 2.0f);
    draw_mesh(r, g_sph, g_sph_n, m, rgba, glow);
}

static void draw_sphere_rot(PgLinuxRenderer *r, float x, float y, float z, float sx, float sy, float sz,
                            float rx, float ry, float rz, const float rgba[4], float glow) {
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_mesh(r, g_sph, g_sph_n, m, rgba, glow);
}

static void draw_pingpong_ball(PgLinuxRenderer *r, const PgGame *g, float x, float y, float z, float rad, float dt,
                               const float vel[3], const float spin[2], int arena) {
    float tint[3], white[4] = {0.96f, 0.96f, 0.94f, 1};
    float mark[4] = {0.86f, 0.18f, 0.16f, 1};
    int bcol = pg_opt_get(g, PG_OPT_BALL_COLOR);
    if (bcol != PG_BALLCOL_AUTO) {
        pg_ball_color_rgb(g, tint);
        white[0] = tint[0]; white[1] = tint[1]; white[2] = tint[2];
        mark[0] = tint[0] * 0.75f + 0.25f;
        mark[1] = tint[1] * 0.75f + 0.25f;
        mark[2] = tint[2] * 0.75f + 0.25f;
    } else {
        pg_ball_country_tint(arena, tint);
        white[0] = white[0] * 0.42f + tint[0] * 0.58f;
        white[1] = white[1] * 0.42f + tint[1] * 0.58f;
        white[2] = white[2] * 0.42f + tint[2] * 0.58f;
        mark[0] = mark[0] * 0.22f + tint[0] * 0.78f;
        mark[1] = mark[1] * 0.22f + tint[1] * 0.78f;
        mark[2] = mark[2] * 0.22f + tint[2] * 0.78f;
    }
    float inv = 1.0f / fmaxf(rad, 0.05f);
    int k;
    static const float axes[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    r->ball_rx += (spin[1] * 2.8f + vel[2] * inv * 0.55f) * dt;
    r->ball_ry += (spin[0] * 3.0f + vel[0] * inv * 0.45f) * dt;
    r->ball_rz += (-vel[0] * inv * 0.45f + spin[0] * 1.1f) * dt;
    draw_sphere_rot(r, x, y, z, rad * 2, rad * 2, rad * 2, r->ball_rx, r->ball_ry, r->ball_rz, white, 0.0f);
    draw_sphere_rot(r, x, y, z, rad * 0.22f, rad * 2.08f, rad * 2.08f, r->ball_rx, r->ball_ry, r->ball_rz, mark, 0.0f);
    draw_sphere_rot(r, x, y, z, rad * 2.08f, rad * 0.16f, rad * 2.08f, r->ball_rx, r->ball_ry, r->ball_rz, mark, 0.0f);
    for (k = 0; k < 6; k++) {
        float ax = axes[k][0], ay = axes[k][1], az = axes[k][2];
        float cx = cosf(r->ball_rx), sx = sinf(r->ball_rx);
        float cy = cosf(r->ball_ry), sy = sinf(r->ball_ry);
        float cz = cosf(r->ball_rz), sz = sinf(r->ball_rz);
        float x1 = ax * cz - ay * sz, y1 = ax * sz + ay * cz, z1 = az;
        float y2 = y1 * cx - z1 * sx, z2 = y1 * sx + z1 * cx, x2 = x1;
        float x3 = x2 * cy + z2 * sy, z3 = -x2 * sy + z2 * cy, y3 = y2;
        float s = rad * ((k & 1) ? 0.26f : 0.34f);
        draw_sphere(r, x + x3 * rad * 0.94f, y + y3 * rad * 0.94f, z + z3 * rad * 0.94f, s * 0.5f, mark, 0.0f);
    }
    {
        float sm = sqrtf(spin[0] * spin[0] + spin[1] * spin[1]);
        if (sm > 0.30f) {
            float sk = fminf(sm / 6.0f, 1.0f);
            float swirl[4] = {spin[1] > 0.2f ? 1.0f : 0.20f, spin[1] > 0.2f ? 0.45f : 0.85f,
                              spin[1] < -0.2f ? 1.0f : 0.35f, 0.55f * sk};
            int si;
            glEnable(GL_BLEND);
            for (si = 0; si < 4; si++) {
                float a = r->ball_ry * 1.6f + r->ball_rx * 1.4f + (float)si * 1.5708f;
                float orbit = rad * 1.55f;
                draw_sphere(r, x + cosf(a) * orbit, y + sinf(a) * orbit * 0.75f,
                            z + sinf(a + r->ball_rz) * orbit * 0.55f, rad * (0.18f + 0.10f * sk), swirl, 0.4f);
            }
            glDisable(GL_BLEND);
        }
    }
}

static void draw_paddle_model(PgLinuxRenderer *r, float x, float y, float z, const float size[3],
                              const float tint[4], int model, float beat) {
    float face[4], rim[4], grip[4] = {0.20f, 0.13f, 0.08f, 1};
    float glow = 0.18f + 0.08f * beat;
    face[0] = tint[0];
    face[1] = tint[1];
    face[2] = tint[2];
    face[3] = 1;
    rim[0] = 0.85f;
    rim[1] = 0.88f;
    rim[2] = 0.92f;
    rim[3] = 1;
    if (model == 0) { /* stylo : petite tête, caoutchouc rouge, étincelles */
        face[0] = 0.78f; face[1] = 0.12f; face[2] = 0.14f;
        draw_box(r, x, y, z, size[0] * 0.72f, size[1] * 0.78f, size[2], face, glow + 0.25f);
        draw_box(r, x, y - size[1] * 0.55f, z, size[0] * 0.16f, size[1] * 0.42f, size[2] * 0.7f, grip, 0.05f);
    } else if (model == 2) { /* tennis : cadre ovale et cordage */
        face[0] = 0.18f; face[1] = 0.42f; face[2] = 0.22f;
        draw_box(r, x, y, z, size[0] * 1.05f, size[1] * 1.15f, size[2] * 0.45f, face, 0.12f);
        draw_box(r, x, y, z, size[0] * 0.82f, size[1] * 0.90f, size[2] * 0.18f, rim, 0.08f);
        draw_box(r, x, y - size[1] * 0.85f, z, size[0] * 0.14f, size[1] * 0.70f, size[2] * 0.55f, grip, 0.04f);
    } else if (model == 3) { /* padel : face perforée sombre */
        face[0] = 0.12f; face[1] = 0.14f; face[2] = 0.18f;
        draw_box(r, x, y, z, size[0] * 0.95f, size[1] * 1.05f, size[2] * 1.15f, face, 0.10f);
        draw_box(r, x, y, z + size[2] * 0.2f, size[0] * 0.55f, size[1] * 0.55f, size[2] * 0.2f, tint, 0.55f);
        draw_box(r, x, y - size[1] * 0.72f, z, size[0] * 0.18f, size[1] * 0.48f, size[2], grip, 0.04f);
    } else if (model == 4) { /* plage : bois */
        face[0] = 0.72f; face[1] = 0.52f; face[2] = 0.28f;
        rim[0] = 0.45f; rim[1] = 0.30f; rim[2] = 0.14f;
        draw_box(r, x, y, z, size[0] * 1.08f, size[1] * 0.92f, size[2] * 0.85f, face, 0.06f);
        draw_box(r, x, y, z, size[0] * 1.16f, size[1] * 1.00f, size[2] * 0.35f, rim, 0.04f);
        draw_box(r, x, y - size[1] * 0.62f, z, size[0] * 0.20f, size[1] * 0.40f, size[2] * 0.7f, grip, 0.03f);
    } else if (model == 5) { /* badminton : cadre fin et cordage clair */
        face[0] = 0.92f; face[1] = 0.93f; face[2] = 0.88f;
        draw_box(r, x, y, z, size[0] * 0.78f, size[1] * 1.22f, size[2] * 0.28f, tint, 0.35f);
        draw_box(r, x, y, z, size[0] * 0.62f, size[1] * 1.02f, size[2] * 0.12f, face, 0.08f);
        draw_box(r, x, y - size[1] * 0.95f, z, size[0] * 0.10f, size[1] * 0.78f, size[2] * 0.45f, grip, 0.04f);
    } else { /* classique */
        face[0] = 0.72f; face[1] = 0.10f; face[2] = 0.12f;
        draw_box(r, x, y, z, size[0], size[1], size[2], face, glow);
        draw_box(r, x, y, z, size[0] * 1.06f, size[1] * 1.06f, size[2] * 0.55f, rim, 0.15f);
        draw_box(r, x, y - size[1] * 0.62f, z, size[0] * 0.18f, size[1] * 0.46f, size[2] * 0.8f, grip, 0.04f);
    }
}

static void draw_arena_wear(PgLinuxRenderer *r, float cw, float cl, float wear) {
    int i, n = (int)(wear * 14.0f);
    float crack[4] = {0.08f, 0.07f, 0.06f, 0.55f + 0.25f * wear};
    float stain[4] = {0.18f, 0.14f, 0.10f, 0.35f + 0.30f * wear};
    if (wear < 0.20f) n = 2;
    for (i = 0; i < n; i++) {
        float x = ((i * 37) % 100) / 100.0f * cw - cw * 0.5f;
        float z = ((i * 53) % 100) / 100.0f * cl - cl * 0.5f;
        draw_box(r, x, 0.03f, z, 0.35f + wear * 0.8f, 0.012f, 0.04f + wear * 0.05f, crack, 0);
        if ((i & 1) && wear > 0.4f)
            draw_box(r, x * 0.7f, 0.04f, z * 0.6f, 0.55f, 0.01f, 0.40f, stain, 0);
    }
}

static void hud_quad(PgLinuxRenderer *r, float x, float y, float w, float h, float u0, float v0,
                     float u1, float v1, float cr, float cg, float cb, float ca) {
    HudV q[6];
    if (r->nhud + 6 > MAX_HUD) return;
    q[0] = (HudV){x, y, u0, v0, cr, cg, cb, ca};
    q[1] = (HudV){x + w, y, u1, v0, cr, cg, cb, ca};
    q[2] = (HudV){x + w, y + h, u1, v1, cr, cg, cb, ca};
    q[3] = (HudV){x, y, u0, v0, cr, cg, cb, ca};
    q[4] = (HudV){x + w, y + h, u1, v1, cr, cg, cb, ca};
    q[5] = (HudV){x, y + h, u0, v1, cr, cg, cb, ca};
    memcpy(r->hud + r->nhud, q, sizeof(q));
    r->nhud += 6;
}

static void hud_rect(PgLinuxRenderer *r, float x, float y, float w, float h, float cr, float cg,
                     float cb, float ca) {
    hud_quad(r, x, y, w, h, 0, 0, 0, 0, cr, cg, cb, ca);
}

static void hud_flush(PgLinuxRenderer *r, int use_tex) {
    if (r->nhud <= 0) return;
    glUseProgram(r->hud_prog);
    glUniform1i(r->h_use_tex, use_tex);
    glBindVertexArray(r->hud_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->hud_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(r->nhud * sizeof(HudV)), r->hud, GL_STREAM_DRAW);
    if (use_tex) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r->hud_tex ? r->hud_tex : r->glyph_tex);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDrawArrays(GL_TRIANGLES, 0, r->nhud);
    glEnable(GL_DEPTH_TEST);
    r->nhud = 0;
}

static void hud_text(PgLinuxRenderer *r, float x, float y, float px, const char *s, float cr, float cg,
                     float cb, float ca);
static float text_width(const char *s, float px);

static float ttf_width(int kind, float size, const char *s) {
    if (!pg_font_ready()) return text_width(s, size / 8.0f);
    return pg_font_measure(kind, size, s);
}

static void ttf_text(PgLinuxRenderer *r, float x, float y, float size, const char *s, int kind,
                     float cr, float cg, float cb, float ca) {
    const char *p = s ? s : "";
    float k, pen, base;
    if (!pg_font_ready()) {
        hud_text(r, x, y, fmaxf(2.0f, size / 8.0f), s, cr, cg, cb, ca);
        return;
    }
    hud_flush(r, 0);
    r->hud_tex = pg_font_tex(kind);
    k = size / (float)PG_FONT_PX;
    pen = x;
    base = y + pg_font_ascent(kind) * k;
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        PgGlyph g;
        if (cp == 0) break;
        if (!pg_font_glyph(kind, cp, &g)) continue;
        if (g.w > 0.5f) {
            float x0 = pen + g.bx * k;
            float y0 = base - g.top * k;
            hud_quad(r, x0, y0, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, cr, cg, cb, ca);
        }
        pen += g.adv * k;
    }
    hud_flush(r, 1);
    r->hud_tex = 0;
}

static void spectacular_title(PgLinuxRenderer *r, float cx, float y, float size, const char *s,
                              float ar, float ag, float ab, float br, float bg, float bb, float t) {
    float w = ttf_width(PG_FONT_TITLE, size, s);
    float pen = cx - w * 0.5f;
    float k = size / (float)PG_FONT_PX;
    float base, sweep, gx;
    const char *p = s ? s : "";
    int index = 0;
    if (!pg_font_ready()) {
        hud_text(r, pen, y, fmaxf(2.0f, size / 10.0f), s, 1.0f, 0.35f, 0.75f, 1);
        return;
    }
    hud_flush(r, 0);
    r->hud_tex = pg_font_tex(PG_FONT_TITLE);
    base = y + pg_font_ascent(PG_FONT_TITLE) * k;
    glEnable(GL_BLEND);
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        PgGlyph g;
        float h, colr, colg, colb, luma, x0, y0, halo;
        if (cp == 0) break;
        if (!pg_font_glyph(PG_FONT_TITLE, cp, &g) || g.w < 0.5f) {
            pen += g.adv * k;
            index++;
            continue;
        }
        h = t * 0.55f + (float)index * 0.46f;
        colr = 0.55f + 0.45f * sinf(h);
        colg = 0.22f + 0.78f * sinf(h + 2.094f);
        colb = 0.32f + 0.68f * sinf(h + 4.189f);
        colr = colr * 0.40f + ar * 0.32f + br * 0.28f;
        colg = colg * 0.40f + ag * 0.32f + bg * 0.28f;
        colb = colb * 0.40f + ab * 0.32f + bb * 0.28f;
        luma = colr * 0.2126f + colg * 0.7152f + colb * 0.0722f;
        colr = luma + (colr - luma) * 1.65f;
        colg = luma + (colg - luma) * 1.65f;
        colb = luma + (colb - luma) * 1.65f;
        x0 = pen + g.bx * k;
        y0 = base - g.top * k;
        halo = size * 0.072f;
        hud_quad(r, x0 - halo, y0, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, colr, colg, colb, 0.28f);
        hud_quad(r, x0 + halo, y0, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, colr, colg, colb, 0.28f);
        hud_quad(r, x0, y0 - halo, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, colr, colg, colb, 0.28f);
        hud_quad(r, x0, y0 + halo, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, colr, colg, colb, 0.28f);
        hud_quad(r, x0, y0, g.w * k, g.h * k, g.u0, g.v0, g.u1, g.v1, colr, colg, colb, 1.0f);
        hud_quad(r, x0, y0 + g.h * k + size * 0.03f, g.w * k, fminf(g.h * k, size * 0.16f),
                 g.u0, g.v1, g.u1, g.v0, colr, colg, colb, 0.20f);
        pen += g.adv * k;
        index++;
    }
    sweep = t * 0.37f - floorf(t * 0.37f);
    gx = cx - w * 0.5f + sweep * w;
    hud_rect(r, gx, y, fmaxf(2.0f, size * 0.16f), size, 1, 1, 1, 0.35f);
    hud_flush(r, 1);
    r->hud_tex = 0;
}

static void menu_body(PgLinuxRenderer *r, float x, float y, float size, const char *s, float cr, float cg,
                      float cb, float ca) {
    ttf_text(r, x, y, size, s, PG_FONT_BODY, cr, cg, cb, ca);
}

static void menu_fit(char *dst, int cap, const char *src, float size, float max_w) {
    int n = 0;
    dst[0] = 0;
    if (!src) return;
    while (src[n] && n < cap - 1) {
        dst[n] = src[n];
        dst[n + 1] = 0;
        if (ttf_width(PG_FONT_BODY, size, dst) > max_w) {
            dst[n] = 0;
            break;
        }
        n++;
    }
}

static void hud_text(PgLinuxRenderer *r, float x, float y, float px, const char *s, float cr, float cg,
                     float cb, float ca) {
    const char *p = s ? s : "";
    float cx = x;
    hud_flush(r, 0);
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        uint8_t rows[8];
        int row, col;
        if (cp == 0) break;
        if (cp == ' ') {
            cx += px * 6.0f;
            continue;
        }
        pg_glyph_rows(cp, rows);
        for (row = 0; row < 8; row++) {
            for (col = 0; col < 5; col++) {
                if (rows[row] & (1u << col)) {
                    float u = (float)col / 5.0f;
                    float v = (float)row / 8.0f;
                    hud_quad(r, cx + col * px, y + row * px, px, px, u, v, u + 0.19f, v + 0.12f, cr, cg,
                             cb, ca);
                }
            }
        }
        cx += px * 6.0f;
    }
    hud_flush(r, 0);
}

static float text_width(const char *s, float px) {
    int n = 0;
    const char *p = s ? s : "";
    while (*p) {
        if (pg_utf8_next(&p) == 0) break;
        n++;
    }
    return (float)n * px * 6.0f;
}

static void text_fit(char *dst, int cap, const char *src, float px, float max_w) {
    const char *p = src ? src : "";
    int n = 0, maxn;
    if (cap <= 0) return;
    dst[0] = 0;
    if (max_w < px * 6.0f) return;
    maxn = (int)(max_w / (px * 6.0f));
    if (maxn > cap - 1) maxn = cap - 1;
    {
        int used = 0;
        while (*p && n < maxn) {
            const char *before = p;
            uint32_t cp = pg_utf8_next(&p);
            int bytes;
            if (cp == 0) break;
            bytes = (int)(p - before);
            if (used + bytes >= cap) break;
            memcpy(dst + used, before, (size_t)bytes);
            used += bytes;
            dst[used] = 0;
            n++;
        }
    }
}

static void menu_layout(PgLinuxRenderer *r, int nitems, int cursor) {
    float u = (float)r->h / 900.0f;
    float py, row_h, avail;
    int visible, first, title_h;
    if (u < 0.55f) u = 0.55f;
    if (nitems < 1) nitems = 1;
    r->menu_w = (int)(840.0f * u);
    if (r->menu_w > r->w - 40) r->menu_w = r->w - 40;
    if (r->menu_w < 360) r->menu_w = r->w - 24;
    r->menu_x = (r->w - r->menu_w) / 2;
    py = (nitems > 9 ? 232.0f : 250.0f) * u;
    r->menu_y = (int)py;
    title_h = (int)(76.0f * u);
    if (title_h < 36) title_h = 36;
    row_h = (nitems > 9 ? 40.0f : 50.0f) * u;
    avail = (float)r->h - 62.0f * u - py - 96.0f * u;
    if (avail < 80.0f) avail = 80.0f;
    if (row_h * (float)nitems > avail) row_h = avail / (float)nitems;
    if (row_h < 22.0f) row_h = 22.0f;
    visible = nitems;
    if ((int)(visible * row_h) > (int)avail) {
        visible = (int)(avail / row_h);
        if (visible < 1) visible = 1;
    }
    first = 0;
    if (visible < nitems) {
        first = cursor - visible / 2;
        if (first < 0) first = 0;
        if (first + visible > nitems) first = nitems - visible;
        if (first < 0) first = 0;
    }
    r->menu_row_h = (int)row_h;
    r->menu_count = nitems;
    r->menu_first = first;
    r->menu_rows_y = r->menu_y + title_h;
    r->menu_h = title_h + visible * r->menu_row_h + (int)(20.0f * u);
}

static void make_glyph_atlas(PgLinuxRenderer *r) {
    unsigned char pix[8 * 5];
    int i;
    memset(pix, 255, sizeof(pix));
    glGenTextures(1, &r->glyph_tex);
    glBindTexture(GL_TEXTURE_2D, r->glyph_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, 5, 8, 0, GL_RED, GL_UNSIGNED_BYTE, pix);
    (void)i;
}

static int ensure_flag_atlas(PgLinuxRenderer *r) {
    int aw = 0, ah = 0;
    const unsigned char *rgba = NULL;
    if (r->flag_ready > 0) return 1;
    if (r->flag_ready < 0) return 0;
    if (!r->flag_prog) {
        r->flag_ready = -1;
        return 0;
    }
    if (!pg_flag_atlas(&aw, &ah, &rgba) || !rgba || aw < 1 || ah < 1) {
        pg_flag_copy_free(rgba);
        r->flag_ready = -1;
        return 0;
    }
    glGenTextures(1, &r->flag_tex);
    glBindTexture(GL_TEXTURE_2D, r->flag_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aw, ah, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glGenerateMipmap(GL_TEXTURE_2D);
    pg_flag_copy_free(rgba);
    pg_flag_atlas_release();
    r->flag_ready = 1;
    return 1;
}

enum { FLAG_INST_FLOATS = 20 };

static int flag_reserve(PgLinuxRenderer *r, int need) {
    float *nbuf;
    int cap;
    if (need <= r->flag_cap) return 1;
    cap = r->flag_cap > 0 ? r->flag_cap : 64;
    while (cap < need) cap *= 2;
    nbuf = (float *)realloc(r->flag_inst, (size_t)cap * FLAG_INST_FLOATS * sizeof(float));
    if (!nbuf) return 0;
    r->flag_inst = nbuf;
    r->flag_cap = cap;
    return 1;
}

static void enqueue_flag(PgLinuxRenderer *r, float x, float y, float z,
                         float sx, float sy, float sz, float yaw, int noc) {
    float uv[4];
    float *dst;
    if (!ensure_flag_atlas(r) || !pg_flag_uv(noc, uv)) return;
    if (!flag_reserve(r, r->flag_n + 1)) return;
    dst = r->flag_inst + r->flag_n * FLAG_INST_FLOATS;
    pg_mat4_trs(dst, x, y, z, 0.f, yaw, 0.f, sx, sy, sz);
    dst[16] = uv[0];
    dst[17] = uv[1];
    dst[18] = uv[2];
    dst[19] = uv[3];
    r->flag_n++;
}

static void draw_flag_quad(PgLinuxRenderer *r, float x, float y, float z,
                           float sx, float sy, float sz, int noc) {
    float yaw = atan2f(r->eye[0] - x, r->eye[2] - z);
    enqueue_flag(r, x, y, z, sx, sy, sz, yaw, noc);
}

static void flush_flags(PgLinuxRenderer *r) {
    GLboolean cull_was, blend_was;
    GLint blend_src = GL_ONE, blend_dst = GL_ZERO;
    if (!r || r->flag_n <= 0 || !r->flag_prog || !r->flag_inst) {
        if (r) r->flag_n = 0;
        return;
    }
    glUseProgram(r->flag_prog);
    glUniformMatrix4fv(r->f_mvp, 1, GL_FALSE, r->vp);
    glUniform3f(r->f_eye, r->eye[0], r->eye[1], r->eye[2]);
    glUniform4f(r->f_fog, r->flag_fog[0], r->flag_fog[1], r->flag_fog[2], r->flag_fog[3]);
    glUniform1i(r->f_atlas, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->flag_tex);
    cull_was = glIsEnabled(GL_CULL_FACE);
    blend_was = glIsEnabled(GL_BLEND);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend_src);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend_dst);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(r->flag_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->flag_inst_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(r->flag_n * FLAG_INST_FLOATS * (int)sizeof(float)),
                 r->flag_inst, GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, r->flag_n);
    if (cull_was) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    if (blend_was) glEnable(GL_BLEND);
    else glDisable(GL_BLEND);
    glBlendFunc((GLenum)blend_src, (GLenum)blend_dst);
    glUseProgram(r->prog);
    glBindVertexArray(r->vao);
    r->flag_n = 0;
}

/* Même centre qu'une pièce Mac : face côté jeu sur `plane`, poussée de `proud`. */
static float rink_along(float sign, float plane, float thick, float proud) {
    float face = sign * plane - sign * proud;
    return face + sign * thick * 0.5f;
}

static void enqueue_board_flag(PgLinuxRenderer *r, unsigned seed, int *panel,
                               float x, float y, float z, int wide_on_x, float max_w, float max_h) {
    int noc = pg_flag_index_for_slot(seed, *panel);
    float aspect = pg_flag_aspect(noc);
    float fh, fw, yaw;
    (*panel)++;
    if (aspect < 0.05f) aspect = 0.05f;
    fh = max_h;
    fw = fh * aspect;
    if (fw > max_w) {
        fw = max_w;
        fh = fw / aspect;
    }
    if (fw <= 0.05f || fh <= 0.05f) return;
    /* Quad local dans XY, face +Z. Côtés : largeur le long de Z. Fonds : le long de X. */
    if (wide_on_x) {
        yaw = (z >= 0.f) ? 3.14159265f : 0.f;
        enqueue_flag(r, x, y, z, fw, fh, 0.012f, yaw, noc);
    } else {
        yaw = (x >= 0.f) ? -1.57079633f : 1.57079633f;
        enqueue_flag(r, x, y, z, fw, fh, 0.012f, yaw, noc);
    }
}

static void enqueue_board_flags(PgLinuxRenderer *r, const PgGame *g, float cw, float cl) {
    unsigned seed = (unsigned)pg_arena_seed(pg_arena_current(g));
    float half_l = cl * 0.5f, half_w = cw * 0.5f;
    float kick_h = PG_RINK_KICK_H, board_h = PG_RINK_BOARD_H;
    float post_w = PG_RINK_POST_W, gap = PG_RINK_POST_GAP;
    int panel = 0, sign;
    if (!ensure_flag_atlas(r)) return;
    for (sign = -1; sign <= 1; sign += 2) {
        float z0 = -half_l;
        while (z0 < half_l - 0.02f) {
            float z1 = half_l < z0 + gap ? half_l : z0 + gap;
            float face_z0 = z0 + post_w * 0.5f + 0.025f;
            float face_z1 = z1 - post_w * 0.5f - 0.025f;
            if (face_z1 - face_z0 > 0.12f) {
                float zc = (face_z0 + face_z1) * 0.5f;
                float zs = face_z1 - face_z0;
                float face_y0 = kick_h + 0.045f;
                float face_y1 = board_h - 0.035f;
                float yc = (face_y0 + face_y1) * 0.5f;
                /* Bandes Linux centrées à ±half_w. Face intérieure vers le jeu,
                 * comme le Mac et Windows : le drapeau est posé dessus, côté terrain,
                 * sans entrer dans l'aire de jeu. */
                {
                    float inner = half_w - PG_RINK_BOARD_T * 0.5f;
                    enqueue_board_flag(r, seed, &panel, (float)sign * (inner - 0.006f), yc, zc, 0,
                                       zs * 0.90f, (face_y1 - face_y0) * 0.90f);
                }
            }
            z0 = z1;
        }
    }
    for (sign = -1; sign <= 1; sign += 2) {
        float x0 = -half_w;
        float plane = half_l + 0.34f;
        while (x0 < half_w - 0.02f) {
            float x1 = half_w < x0 + gap ? half_w : x0 + gap;
            float a = x0 + post_w * 0.5f + 0.025f;
            float d = x1 - post_w * 0.5f - 0.025f;
            if (d - a > 0.12f) {
                float xc = (a + d) * 0.5f;
                float xs = d - a;
                float y0 = kick_h + 0.045f;
                float y1 = board_h - 0.035f;
                float yc = (y0 + y1) * 0.5f;
                enqueue_board_flag(r, seed, &panel, xc, yc, rink_along((float)sign, plane, 0.012f, 0.016f),
                                   1, xs * 0.90f, (y1 - y0) * 0.90f);
            }
            x0 = x1;
        }
    }
}

static void draw_box_r(PgLinuxRenderer *r, float x, float y, float z, float rx, float ry, float rz,
                       float sx, float sy, float sz, const float rgba[4], float glow) {
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_mesh(r, g_cube, g_cube_n, m, rgba, glow);
}

static void draw_wire_players(PgLinuxRenderer *r, PgGame *g) {
    PgRigPart parts[PG_RIG_MAX];
    int side, i, n;
    float t = 0.f;
    PgView v;
    pg_view(g, &v);
    t = v.time_sec;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (side = 0; side < 2; side++) {
        n = pg_player_rig(g, side, t, pg_char_hit(g, side), parts, PG_RIG_MAX);
        for (i = 0; i < n; i++) {
            float rgba[4] = {parts[i].rgba[0], parts[i].rgba[1], parts[i].rgba[2], parts[i].rgba[3]};
            draw_box_r(r, parts[i].pos[0], parts[i].pos[1], parts[i].pos[2],
                       parts[i].rot[0], parts[i].rot[1], parts[i].rot[2],
                       parts[i].size[0], parts[i].size[1], parts[i].size[2], rgba, parts[i].glow);
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

/* Même échelle que SectionFoule : enfant 0,62, grand 1,12, sinon 1. */
static float crowd_mac_scale(unsigned seed, const PgStandSeat *seat) {
    uint32_t h0, x;
    float u0;
    if (!seat) return 1.f;
    h0 = seed + (uint32_t)(seat->global_row * 4096 + seat->slot * 17 + seat->section * 257) * 0x9E3779B9u;
    x = h0;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    u0 = (float)(x & 0x00FFFFFFu) / (float)0x01000000u;
    if (u0 < 0.10f) return 0.62f;
    if (u0 >= 0.22f && u0 < 0.32f) return 1.12f;
    return 1.f;
}

/* Même u0 que SectionFoule : assis 0,10..0,22, trapu 0,32..0,42. */
static float crowd_mac_u0(unsigned seed, const PgStandSeat *seat) {
    uint32_t h0, x;
    if (!seat) return 1.f;
    h0 = seed + (uint32_t)(seat->global_row * 4096 + seat->slot * 17 + seat->section * 257) * 0x9E3779B9u;
    x = h0;
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (float)(x & 0x00FFFFFFu) / (float)0x01000000u;
}

/* Pose Mac : assis et trapus ont une tête plus basse. */
static float crowd_mac_head_y(float foot_y, float s, float bob, float u0) {
    int sitting = (u0 >= 0.10f && u0 < 0.22f);
    float leg = sitting ? 0.22f * s : 0.32f * s;
    float torso = sitting ? 0.30f * s : ((u0 >= 0.32f && u0 < 0.42f) ? 0.38f * s : 0.36f * s);
    float hip = foot_y + (sitting ? 0.14f * s : leg) + bob;
    return hip + torso + 0.11f * s * 0.95f;
}

static void draw_foule_plain(PgLinuxRenderer *r, float x, float y, float z, float sx, float sy, float sz,
                             float cr, float cg, float cb) {
    float rgba[4] = {cr, cg, cb, 1.f};
    draw_box(r, x, y, z, sx, sy, sz, rgba, 0.f);
}

/* Uruguay, Géorgie, Malte : bandes Mac, absentes de l'atlas. */
static void draw_foule_stylized(PgLinuxRenderer *r, int id, float fx, float fy, float fz, float w, float h) {
    if (id == 1) { /* Uruguay */
        int i;
        for (i = 0; i < 5; i++) {
            float bh = h / 5.f;
            float yy = fy + h * 0.5f - bh * ((float)i + 0.5f);
            if (i % 2 == 0) draw_foule_plain(r, fx, yy, fz, 0.016f, bh * 0.96f, w, 0.95f, 0.95f, 0.93f);
            else draw_foule_plain(r, fx, yy, fz, 0.016f, bh * 0.96f, w, 0.15f, 0.42f, 0.78f);
        }
    } else if (id == 2) { /* Géorgie */
        draw_foule_plain(r, fx, fy, fz, 0.016f, h, w, 0.95f, 0.95f, 0.93f);
        draw_foule_plain(r, fx + 0.01f, fy, fz, 0.012f, h * 0.16f, w, 0.80f, 0.10f, 0.14f);
        draw_foule_plain(r, fx + 0.01f, fy, fz, 0.012f, h, w * 0.14f, 0.80f, 0.10f, 0.14f);
    } else if (id == 5) { /* Malte */
        draw_foule_plain(r, fx, fy, fz + w * 0.25f, 0.016f, h, w * 0.5f, 0.95f, 0.95f, 0.93f);
        draw_foule_plain(r, fx, fy, fz - w * 0.25f, 0.016f, h, w * 0.5f, 0.80f, 0.10f, 0.14f);
    } else {
        draw_foule_plain(r, fx, fy, fz, 0.016f, h, w, 0.95f, 0.95f, 0.93f);
    }
}

static void draw_stands(PgLinuxRenderer *r, const PgGame *g, float beat) {
    int i, nbox, nseat, gfx;
    PgStandBox box;
    PgStandSeat seat;
    float wood[4] = {0.18f, 0.16f, 0.22f, 1.0f};
    float rail[4] = {0.55f, 0.58f, 0.70f, 1.0f};
    gfx = pg_opt_get(g, PG_OPT_GFX);
    nbox = pg_stand_box_count();
    for (i = 0; i < nbox; i++) {
        if (!pg_stand_box(i, &box)) continue;
        if (box.kind == PG_STAND_BOX_RAIL || box.kind == PG_STAND_BOX_LIGHT)
            draw_box(r, box.x, box.y, box.z, box.sx, box.sy, box.sz, rail, 0.35f);
        else
            draw_box(r, box.x, box.y, box.z, box.sx, box.sy, box.sz, wood, 0.0f);
    }
    nseat = pg_stand_seat_count();
    {
        unsigned seed = (unsigned)pg_arena_seed(pg_arena_current(g));
        int arena = pg_arena_current(g);
        PgView crowd_view;
        int intro;
        pg_view(g, &crowd_view);
        intro = crowd_view.phase == PG_PHASE_INTRO;
        int level = gfx;
        if (intro) gfx = PG_GFX_HARD; /* intro : détail Hard, budget du palier courant */
        int full = (gfx >= PG_GFX_HARD);
        int stride;
        int crowd_opt = pg_opt_get(g, PG_OPT_CROWD);
        int crowd_cap = pg_vis_crowd_cap(level, intro, crowd_opt);
        stride = crowd_cap > 0 ? nseat / (crowd_cap / 14) : 1;
        int drawn = 0;
        if (stride < 1) stride = 1;
        for (i = 0; i < nseat && drawn < crowd_cap; i += stride) {
            float rgba[4];
            float bob;
            int noc = -1, foule_id = 0, big = 0, scale_one = 0;
            if (!pg_stand_seat(i, &seat)) continue;
            drawn++;
            bob = 0.04f * sinf(beat * 6.2831853f + (float)i * 0.37f);
            rgba[0] = 0.25f + 0.55f * ((i * 37) % 100) / 100.0f;
            rgba[1] = 0.20f + 0.50f * ((i * 53) % 100) / 100.0f;
            rgba[2] = 0.28f + 0.50f * ((i * 19) % 100) / 100.0f;
            rgba[3] = 1.0f;
            draw_box(r, seat.foot_x, seat.foot_y + 0.55f + bob, seat.foot_z, 0.28f, 0.70f, 0.22f, rgba, 0.0f);
            draw_sphere(r, seat.foot_x, seat.foot_y + 1.05f + bob, seat.foot_z, 0.13f, rgba, 0.0f);
            /* Comme sur Mac : le drapeau n'existe que si le corps de ce siège est dessiné. */
            if (pg_crowd_seat_drawn_flag(seed, arena, seat.index, full, &noc, &foule_id, &big, &scale_one)) {
                float scale = scale_one ? 1.f : crowd_mac_scale(seed, &seat);
                float head = crowd_mac_head_y(seat.foot_y, scale, bob, crowd_mac_u0(seed, &seat));
                float fh = (big ? 0.26f : 0.18f) * fmaxf(scale, 0.7f), fw;
                float anchor = 0.16f * scale;
                float pole[4] = {0.55f, 0.55f, 0.58f, 1.f};
                /* Géorgie, Malte, Uruguay : le Mac dessine 0,36 × 0,26, pas le rapport 1,5. */
                float aspect = (noc >= 0) ? pg_flag_aspect(noc) : (0.36f / 0.26f);
                float fx, fy, fz;
                if (aspect < 0.05f) aspect = 0.36f / 0.26f;
                fw = fh * aspect;
                if (foule_id != 0) {
                    fx = seat.foot_x + anchor;
                    fy = head + 0.04f;
                    fz = seat.foot_z + 0.08f * scale;
                    draw_box(r, fx, fy - fh * 0.15f, fz - fw * 0.55f, 0.018f, fh + 0.22f, 0.018f, pole, 0.f);
                    if (noc >= 0)
                        draw_flag_quad(r, fx + fw * 0.5f, fy, fz, fw, fh, 0.012f, noc);
                    else
                        draw_foule_stylized(r, foule_id, fx, fy, fz, fw, fh);
                } else {
                    float pole_h = 0.42f * scale;
                    fx = seat.foot_x + anchor;
                    fy = head + 0.05f + pole_h * 0.35f;
                    fz = seat.foot_z + 0.10f * scale;
                    draw_box(r, fx, head + 0.05f, fz, 0.025f, pole_h, 0.025f, pole, 0.f);
                    draw_flag_quad(r, fx + fw * 0.5f, fy, fz, fw, fh, 0.012f, noc);
                }
            }
        }
    }
}

static void draw_world(PgLinuxRenderer *r, PgGame *g, float dt) {
    PgView v;
    PgPalette pal;
    PgSceneBox boxes[24];
    int nbox, i, gfx;
    float cl, cw, ch;
    float light_dir[3], light_col[3], ambient;
    float glass[4], roof[4], paddle_l[4], paddle_r[4], ballc[4];
    float pos[3], size[3], bpos[3], bvel[3], brad;
    const PgCharInfo *c0, *c1;
    float beat = pg_audio_beat(g);

    pg_view(g, &v);
    pg_world_palette(v.world, &pal);
    r->flag_fog[0] = pal.fog[0];
    r->flag_fog[1] = pal.fog[1];
    r->flag_fog[2] = pal.fog[2];
    r->flag_fog[3] = 0.031f;
    /* Pendant l'intro, le Mac passe gFog et gFogD aux drapeaux. */
    if (v.phase == PG_PHASE_INTRO && pg_intro_grade_on(pg_intro_line(g))) {
        float top[3], bot[3], acc[3], acc2[3], fogc[3], lit[3], dens = 0.031f, amb_g = 0.f;
        pg_intro_grade_colors(pg_intro_line(g), top, bot, acc, acc2, fogc, lit, &dens, &amb_g);
        r->flag_fog[0] = fogc[0];
        r->flag_fog[1] = fogc[1];
        r->flag_fog[2] = fogc[2];
        r->flag_fog[3] = dens;
    }
    pg_scene_court(g, &cl, &cw, &ch);
    pg_scene_light(g, light_dir, light_col, &ambient);
    nbox = pg_scene_boxes(g, boxes, 24);
    gfx = pg_opt_get(g, PG_OPT_GFX);
    pg_table_recolor(boxes, nbox, table_arena(g, &v));

    glUseProgram(r->prog);
    glUniform3f(r->u_light_dir, light_dir[0], light_dir[1], light_dir[2]);
    glUniform3f(r->u_light_col, light_col[0], light_col[1], light_col[2]);
    glUniform3f(r->u_eye, r->eye[0], r->eye[1], r->eye[2]);
    glUniform1f(r->u_ambient, ambient);

    /* sol de salle */
    {
        float floorc[4] = {pal.bg_bottom[0] * 0.35f, pal.bg_bottom[1] * 0.35f, pal.bg_bottom[2] * 0.40f, 1};
        draw_box(r, 0, -0.22f, 0, 90.0f, 0.12f, 90.0f, floorc, 0);
    }

    for (i = 0; i < nbox; i++) {
        draw_box(r, boxes[i].pos[0], boxes[i].pos[1], boxes[i].pos[2], boxes[i].size[0], boxes[i].size[1],
                 boxes[i].size[2], boxes[i].rgba, boxes[i].glow);
    }
    {
        PgTableFlagBox flags[PG_TABLE_FLAG_MAX];
        int nf = pg_table_flag_boxes(table_arena(g, &v), cw, cl, flags, PG_TABLE_FLAG_MAX);
        for (i = 0; i < nf; i++) {
            draw_box_yaw(r, flags[i].pos[0], flags[i].pos[1], flags[i].pos[2], flags[i].size[0],
                         flags[i].size[1], flags[i].size[2], flags[i].rot_y, flags[i].rgba, 0.04f);
        }
    }

    /* bandes de patinoire + vitre */
    glass[0] = pal.wall[0];
    glass[1] = pal.wall[1];
    glass[2] = pal.wall[2];
    glass[3] = 0.28f;
    draw_box(r, -cw * 0.5f, PG_RINK_BOARD_H * 0.5f, 0, PG_RINK_BOARD_T, PG_RINK_BOARD_H, cl, pal.wall, 0.05f);
    draw_box(r, cw * 0.5f, PG_RINK_BOARD_H * 0.5f, 0, PG_RINK_BOARD_T, PG_RINK_BOARD_H, cl, pal.wall, 0.05f);
    /* Fonds : face intérieure sur le plan des drapeaux de bout, comme le Mac (halfL + 0,34). */
    {
        float end_plane = cl * 0.5f + 0.34f;
        float end_z = end_plane + PG_RINK_BOARD_T * 0.5f;
        draw_box(r, 0, PG_RINK_BOARD_H * 0.5f, -end_z, cw, PG_RINK_BOARD_H, PG_RINK_BOARD_T, pal.wall, 0.05f);
        draw_box(r, 0, PG_RINK_BOARD_H * 0.5f, end_z, cw, PG_RINK_BOARD_H, PG_RINK_BOARD_T, pal.wall, 0.05f);
    }
    enqueue_board_flags(r, g, cw, cl);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    {
        /* Même courbe pg_wall_wear_level sur les trois clients : taches sombres sur les parois. */
        int wall;
        for (wall = 0; wall < PG_WALL_COUNT; wall++) {
            float lv = pg_wall_wear_level(g, wall);
            int marks, m;
            float stain[4];
            if (lv <= 0.02f) continue;
            marks = 1 + (int)(lv * 7.0f);
            stain[0] = 0.12f; stain[1] = 0.09f; stain[2] = 0.07f; stain[3] = 0.25f + 0.55f * lv;
            for (m = 0; m < marks; m++) {
                float z = ((float)((m * 37 + wall * 11) % 100) / 100.0f - 0.5f) * cl * 0.86f;
                float y = 0.18f + (float)((m * 13 + wall) % 5) * 0.16f;
                if (wall == PG_WALL_SIDE_L)
                    draw_box(r, -cw * 0.5f + 0.03f, y, z, 0.04f, 0.10f + lv * 0.18f, 0.22f + lv * 0.3f, stain, 0);
                else if (wall == PG_WALL_SIDE_R)
                    draw_box(r, cw * 0.5f - 0.03f, y, z, 0.04f, 0.10f + lv * 0.18f, 0.22f + lv * 0.3f, stain, 0);
                else if (wall == PG_WALL_FLOOR)
                    draw_box(r, ((float)((m * 29) % 100) / 100.0f - 0.5f) * cw * 0.7f, 0.04f, z,
                             0.28f + lv * 0.4f, 0.02f, 0.08f, stain, 0);
                else
                    draw_box(r, ((float)((m * 29) % 100) / 100.0f - 0.5f) * cw * 0.7f, ch - 0.04f, z,
                             0.28f + lv * 0.4f, 0.02f, 0.08f, stain, 0);
            }
        }
    }
    draw_box(r, -cw * 0.5f, (PG_RINK_CAP_H + ch) * 0.5f, 0, PG_RINK_GLASS_T, ch - PG_RINK_CAP_H, cl, glass,
             0.2f);
    draw_box(r, cw * 0.5f, (PG_RINK_CAP_H + ch) * 0.5f, 0, PG_RINK_GLASS_T, ch - PG_RINK_CAP_H, cl, glass,
             0.2f);
    roof[0] = 0.72f;
    roof[1] = 0.88f;
    roof[2] = 1.00f;
    roof[3] = (v.camera == PG_CAM_DESSUS) ? 0.22f : 0.38f;
    draw_box(r, 0, ch + 0.02f, 0, cw + 0.35f, 0.05f, cl + 0.35f, roof, 0.18f);
    {
        float edge[4] = {0.86f, 0.94f, 1.0f, 0.72f};
        float streak[4] = {0.95f, 0.98f, 1.0f, 0.45f};
        int ui;
        draw_box(r, 0, ch + 0.05f, -cl * 0.5f, cw + 0.4f, 0.04f, 0.06f, edge, 0.35f);
        draw_box(r, 0, ch + 0.05f, cl * 0.5f, cw + 0.4f, 0.04f, 0.06f, edge, 0.35f);
        draw_box(r, -cw * 0.5f, ch + 0.05f, 0, 0.06f, 0.04f, cl + 0.4f, edge, 0.35f);
        draw_box(r, cw * 0.5f, ch + 0.05f, 0, 0.06f, 0.04f, cl + 0.4f, edge, 0.35f);
        for (ui = 0; ui < 5; ui++) {
            float ux = ((float)ui - 2.0f) * (cw * 0.22f);
            float uz = sinf((float)ui * 1.7f) * (cl * 0.28f);
            draw_box_yaw(r, ux, ch + 0.06f, uz, 1.35f, 0.012f, 0.06f, 0.42f, streak, 0.25f);
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    draw_arena_wear(r, cw, cl, pg_arena_wear(table_arena(g, &v)));

    draw_stands(r, g, beat);
    flush_flags(r);

    pg_paddle_get(g, PG_SIDE_LEFT, pos, size);
    c0 = pg_char_get(pg_char_id(g, PG_SIDE_LEFT));
    pg_char_rgb(c0 ? c0->paddle_hex : 0x00F0FFu, paddle_l);
    paddle_l[3] = 1;
    draw_paddle_model(r, pos[0], pos[1], pos[2], size, paddle_l, pg_opt_get(g, PG_OPT_PADDLE_MODEL), beat);

    pg_paddle_get(g, PG_SIDE_RIGHT, pos, size);
    c1 = pg_char_get(pg_char_id(g, PG_SIDE_RIGHT));
    pg_char_rgb(c1 ? c1->paddle_hex : 0xFF2BD6u, paddle_r);
    paddle_r[3] = 1;
    draw_paddle_model(r, pos[0], pos[1], pos[2], size, paddle_r, pg_opt_get(g, PG_OPT_PADDLE_MODEL), beat);

    pg_ball_get(g, bpos, bvel, &brad);
    {
        PgOzzy oz;
        if (pg_ozzy_state(g, &oz)) {
            float body[4] = {0.08f, 0.08f, 0.10f, 1};
            float skin[4] = {0.86f, 0.70f, 0.58f, 1};
            float arm[4] = {0.22f, 0.17f, 0.15f, 1};
            float whistle[4] = {0.85f, 0.85f, 0.90f, 1};
            float yaw = atan2f(oz.face[0], oz.face[1]);
            float hx = oz.pos[0] + oz.face[0] * 0.45f + oz.face[1] * 0.30f;
            float hy = oz.pos[1] + 1.05f + 0.62f * oz.raise;
            float hz = oz.pos[2] + oz.face[1] * 0.45f - oz.face[0] * 0.30f;
            draw_box_yaw(r, oz.pos[0], oz.pos[1] + 0.70f, oz.pos[2], 0.60f, 1.40f, 0.32f, yaw, body, 0.1f);
            draw_sphere(r, oz.pos[0], oz.pos[1] + 1.55f, oz.pos[2], 0.20f, skin, 0);
            draw_box_yaw(r, oz.pos[0] + oz.face[0] * 0.18f, oz.pos[1] + 1.58f, oz.pos[2] + oz.face[1] * 0.18f,
                         0.28f, 0.08f, 0.06f, yaw, body, 0.4f);
            draw_sphere(r, hx, hy, hz, 0.07f, arm, 0);
            /* Compte à rebours : bras levé. Sifflet : même seuil que le cœur. */
            if (pg_ozzy_whistle_on(&oz, v.phase))
                draw_box_yaw(r, oz.pos[0] + oz.face[0] * 0.42f, oz.pos[1] + 1.28f, oz.pos[2] + oz.face[1] * 0.42f,
                             0.10f, 0.04f, 0.04f, yaw, whistle, 0.55f);
            if (oz.tossing) {
                bpos[0] = oz.toss[0];
                bpos[1] = oz.toss[1];
                bpos[2] = oz.toss[2];
            }
        }
    }
    ballc[0] = pal.ball[0];
    ballc[1] = pal.ball[1];
    ballc[2] = pal.ball[2];
    ballc[3] = 1;
    if (v.phase == PG_PHASE_PLAY || v.phase == PG_PHASE_PAUSE || v.phase == PG_PHASE_OVER ||
        pg_replay_active(g)) {
        {
            float spin[2] = {v.ball_spin[0], v.ball_spin[1]};
            draw_pingpong_ball(r, g, bpos[0], bpos[1], bpos[2], brad, dt, bvel, spin, pg_arena_current(g));
        }
        (void)ballc;
        if (pg_opt_get(g, PG_OPT_TRAIL)) {
            int trail_arena = pg_arena_current(g);
            r->trail[r->trail_i][0] = bpos[0];
            r->trail[r->trail_i][1] = bpos[1];
            r->trail[r->trail_i][2] = bpos[2];
            r->trail_i = (r->trail_i + 1) % TRAIL;
            if (r->trail_n < TRAIL) r->trail_n++;
            glEnable(GL_BLEND);
            for (i = 0; i < r->trail_n; i++) {
                int idx = (r->trail_i - 1 - i + TRAIL * 2) % TRAIL;
                float a = 1.0f - (float)i / (float)TRAIL;
                float tc[4];
                pg_vis_trail_rgb(trail_arena, i, tc);
                tc[3] = 0.15f + 0.45f * a;
                draw_sphere(r, r->trail[idx][0], r->trail[idx][1], r->trail[idx][2], brad * (0.35f + 0.5f * a),
                            tc, 0.4f);
            }
            glDisable(GL_BLEND);
        }
    }

    if (v.phase == PG_PHASE_PLAY || v.phase == PG_PHASE_PAUSE || v.phase == PG_PHASE_OVER ||
        pg_replay_active(g)) {
        float pos2[3], size2[3];
        draw_wire_players(r, g);
        /* Raquettes et balle par-dessus le personnage translucide. */
        pg_paddle_get(g, PG_SIDE_LEFT, pos2, size2);
        draw_paddle_model(r, pos2[0], pos2[1], pos2[2], size2, paddle_l, pg_opt_get(g, PG_OPT_PADDLE_MODEL), beat);
        pg_paddle_get(g, PG_SIDE_RIGHT, pos2, size2);
        draw_paddle_model(r, pos2[0], pos2[1], pos2[2], size2, paddle_r, pg_opt_get(g, PG_OPT_PADDLE_MODEL), beat);
        pg_ball_get(g, bpos, bvel, &brad);
        {
            float spin[2] = {v.ball_spin[0], v.ball_spin[1]};
            draw_pingpong_ball(r, g, bpos[0], bpos[1], bpos[2], brad, dt, bvel, spin, pg_arena_current(g));
        }
    }

    if ((v.phase == PG_PHASE_PLAY || v.phase == PG_PHASE_PAUSE) && !pg_replay_active(g)) {
        int side;
        float smash = pg_smash_fx(g);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (side = 0; side < 2; side++) {
            if (pg_smash_armed(g, side)) {
                float pp[3], ps2[3], m[16];
                float gold[4] = {1.0f, 0.82f, 0.18f, 0.42f};
                pg_paddle_get(g, side, pp, ps2);
                pg_mat4_trs(m, pp[0], pp[1], pp[2], 0, 0, 0, ps2[0] * 1.85f, ps2[1] * 2.05f, 1.35f);
                draw_mesh(r, g_sph, g_sph_n, m, gold, 1.2f);
            }
        }
        if (smash > 0.0f) {
            float d1 = brad * (2.6f + 2.4f * (1.0f - smash));
            float d2 = brad * (4.0f + 4.0f * (1.0f - smash));
            float c1[4] = {1.0f, 0.90f, 0.40f, 0.65f * smash};
            float c2[4] = {1.0f, 0.62f, 0.12f, 0.30f * smash};
            draw_sphere(r, bpos[0], bpos[1], bpos[2], d1 * 0.5f, c1, 1.5f);
            draw_sphere(r, bpos[0], bpos[1], bpos[2], d2 * 0.5f, c2, 1.2f);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    if (pg_opt_get(g, PG_OPT_AIM) && v.phase == PG_PHASE_PLAY) {
        float path[PG_AIM_MAX][3];
        int np = pg_aim_path(g, path, PG_AIM_MAX);
        float ac[4] = {pal.accent2[0], pal.accent2[1], pal.accent2[2], 0.7f};
        glEnable(GL_BLEND);
        for (i = 0; i < np; i++) draw_sphere(r, path[i][0], path[i][1], path[i][2], 0.06f, ac, 0.8f);
        glDisable(GL_BLEND);
    }

    if (pg_opt_get(g, PG_OPT_PARTICLES)) {
        int hits = pg_glass_hit_count(g);
        for (i = 0; i < hits; i++) {
            PgGlassHit hit;
            if (pg_glass_hit_at(g, i, &hit))
                pg_linux_renderer_burst(r, hit.x, hit.y, hit.z, pal.accent[0], pal.accent[1], pal.accent[2],
                                        0.6f + hit.speed * 0.02f);
        }
        glEnable(GL_BLEND);
        for (i = 0; i < SPARKS; i++) {
            if (r->spark[i].life <= 0) continue;
            r->spark[i].life -= dt;
            r->spark[i].x += r->spark[i].vx * dt;
            r->spark[i].y += r->spark[i].vy * dt;
            r->spark[i].z += r->spark[i].vz * dt;
            r->spark[i].vy -= 6.0f * dt;
            {
                float sc[4] = {r->spark[i].r, r->spark[i].g, r->spark[i].b, fminf(1.0f, r->spark[i].life * 2)};
                draw_sphere(r, r->spark[i].x, r->spark[i].y, r->spark[i].z, 0.05f, sc, 1.0f);
            }
        }
        glDisable(GL_BLEND);
    }

    /* L'intro n'affiche plus de bloc jaune : le carton est dessiné en Audiowide. */

    (void)gfx;
    (void)bvel;
}

static void draw_hud(PgLinuxRenderer *r, PgGame *g) {
    PgView v;
    char line[192];
    int i, n, page;
    float px = fmaxf(2.0f, r->h / 240.0f);
    pg_view(g, &v);

    if (v.phase == PG_PHASE_INTRO) {
        PgPalette pal;
        float u = (float)r->h / 900.0f;
        float unit = pg_intro_shot_unit(g);
        float fade_in = unit / 0.12f;
        float fade_out = (1.0f - unit) / 0.10f;
        float a, size, y;
        const char *it = pg_intro_text(g);
        const char *sub = pg_intro_subtitle(g);
        int shot = pg_intro_line(g);
        if (fade_in > 1.0f) fade_in = 1.0f;
        if (fade_out > 1.0f) fade_out = 1.0f;
        if (fade_in < 0.0f) fade_in = 0.0f;
        if (fade_out < 0.0f) fade_out = 0.0f;
        a = fade_in * fade_out;
        pg_world_palette(v.world, &pal);
        hud_rect(r, 0, 0, (float)r->w, 64.0f * u, 0, 0, 0, 0.82f);
        hud_rect(r, 0, r->h - 64.0f * u, (float)r->w, 64.0f * u, 0, 0, 0, 0.82f);
        hud_flush(r, 0);
        if (a > 0.02f && it && it[0]) {
            char title[96];
            int ti;
            for (ti = 0; it[ti] && ti < 95; ti++) {
                char c = it[ti];
                title[ti] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
            }
            title[ti] = 0;
            size = (shot == 0 ? 46.0f : (shot >= 18 ? 78.0f : 54.0f)) * u;
            y = r->h * (shot == 0 ? 0.58f : 0.16f);
            if (pg_intro_logo(shot) || strstr(title, "PONG")) {
                spectacular_title(r, r->w * 0.5f, y, size, title, pal.accent[0], pal.accent[1], pal.accent[2],
                                  pal.accent2[0], pal.accent2[1], pal.accent2[2], v.time_sec);
            } else {
                ttf_text(r, (r->w - ttf_width(PG_FONT_TITLE, size, title)) * 0.5f, y, size, title, PG_FONT_TITLE,
                         0.92f, 0.93f, 0.96f, a);
            }
            if (sub && sub[0])
                menu_body(r, (r->w - ttf_width(PG_FONT_BODY, 24.0f * u, sub)) * 0.5f, y + size * 1.15f,
                          24.0f * u, sub, 0.82f, 0.86f, 0.92f, a);
        }
        menu_body(r, (r->w - ttf_width(PG_FONT_BODY, 18.0f * u, pg_ui(PG_UI_SKIP_HINT))) * 0.5f,
                  r->h - 92.0f * u, 18.0f * u, pg_ui(PG_UI_SKIP_HINT), 0.78f, 0.82f, 0.90f, 0.9f);
        (void)px;
        return;
    }

    if (v.phase == PG_PHASE_PLAY || v.phase == PG_PHASE_PAUSE || v.phase == PG_PHASE_OVER ||
        pg_replay_active(g)) {
        snprintf(line, sizeof(line), "%s  %d    %d  %s", v.name_l, v.score_l, v.score_r, v.name_r);
        menu_body(r, (r->w - ttf_width(PG_FONT_BODY, 32.0f, line)) * 0.5f, 14, 32.0f, line, 1, 1, 1, 1);
        snprintf(line, sizeof(line), "Manche %d-%d   Echange %d", v.games_l, v.games_r, v.rally);
        menu_body(r, 20, 50, 20.0f, line, 0.75f, 0.85f, 1, 1);
        if (v.phase == PG_PHASE_PLAY) {
            const char *tension = pg_tension_text(pg_tension_flags(g));
            const char *culture = pg_culture_name(pg_arena_culture(pg_arena_current(g)));
            /* HUD en haut à gauche. Linux n'affiche pas de bandeau replay en bas. */
            if (tension && tension[0])
                menu_body(r, 20, 74, 18.0f, tension, 1.0f, 0.82f, 0.35f, 1);
            if (culture && culture[0])
                menu_body(r, 20, 96, 16.0f, culture, 0.75f, 0.80f, 0.90f, 1);
        }
    }

    if (v.serve_ms > 0 && v.phase == PG_PHASE_PLAY) {
        int sec = (v.serve_ms + 999) / 1000;
        snprintf(line, sizeof(line), "%d", sec > 0 ? sec : 1);
        menu_body(r, (r->w - ttf_width(PG_FONT_BODY, 48.0f, line)) * 0.5f, r->h * 0.42f, 48.0f, line, 1, 0.9f,
                  0.3f, 1);
    }

    if (v.phase == PG_PHASE_PLAY) {
        menu_body(r, 20, r->h - 36, 20.0f, "WASD / fleches  P pause  B trainee  F11 plein ecran", 0.7f, 0.75f,
                  0.8f, 0.9f);
    }

    if (v.phase == PG_PHASE_TITLE || v.phase == PG_PHASE_SELECT || v.phase == PG_PHASE_ARENA ||
        v.phase == PG_PHASE_BRIEFING || v.phase == PG_PHASE_OVER) {
        if (v.phase == PG_PHASE_TITLE) {
            int page = pg_menu_page(g);
            n = pg_menu_count(g);
            if (page == PG_PAGE_ARENA) n = 4;
            PgPalette pal;
            float u = (float)r->h / 900.0f;
            char title[32];
            const char *src = pg_ui(PG_UI_TITLE);
            int ti;
            pg_world_palette(v.world, &pal);
            for (ti = 0; src[ti] && ti < 31; ti++) {
                char c = src[ti];
                title[ti] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
            }
            title[ti] = 0;
            spectacular_title(r, r->w * 0.5f, 46.0f * u, 118.0f * u, title,
                              pal.accent[0], pal.accent[1], pal.accent[2],
                              pal.accent2[0], pal.accent2[1], pal.accent2[2], v.time_sec);
            ttf_text(r, (r->w - ttf_width(PG_FONT_BODY, 26.0f * u, pg_ui(PG_UI_COMPANY))) * 0.5f,
                     186.0f * u, 26.0f * u, pg_ui(PG_UI_COMPANY), PG_FONT_BODY,
                     pal.accent2[0], pal.accent2[1], pal.accent2[2], 1);
            menu_layout(r, n > 0 ? n : 1, page == PG_PAGE_ARENA ? 0 : pg_menu_cursor(g));
            hud_rect(r, (float)r->menu_x, (float)r->menu_y, (float)r->menu_w, (float)r->menu_h,
                     pal.bg_bottom[0] * 0.6f, pal.bg_bottom[1] * 0.6f, pal.bg_bottom[2] * 0.6f, 0.78f);
            hud_flush(r, 0);
            ttf_text(r, r->menu_x + 30.0f * u, r->menu_y + 18.0f * u, 34.0f * u,
                     page == PG_PAGE_MAIN ? "Menu" : pg_menu_page_title(page), PG_FONT_TITLE,
                     pal.accent[0], pal.accent[1], pal.accent[2], 1);
            if (page == PG_PAGE_ARENA) {
                int ac = pg_arena_cursor(g);
                const char *name = (ac <= 0) ? "Automatique (adversaire)" : pg_arena_name(ac - 1);
                menu_body(r, r->menu_x + 28, (float)r->menu_rows_y + 10, 26.0f * u, name, 1, 1, 1, 1);
                if (ac > 0)
                    menu_body(r, r->menu_x + 28, (float)r->menu_rows_y + 10 + 28.0f * u, 20.0f * u,
                              pg_arena_region(ac - 1), 0.75f, 0.85f, 0.95f, 1);
                menu_body(r, r->menu_x + 28, (float)r->menu_rows_y + 10 + 56.0f * u, 18.0f * u,
                          "Gauche / Droite puis Entree    Echap : retour", 0.75f, 0.8f, 0.9f, 1);
                r->menu_count = 0;
            } else {
                int visible = r->menu_row_h > 0 ? (r->menu_h - (r->menu_rows_y - r->menu_y) - 8) / r->menu_row_h : 0;
                if (visible < 1) visible = 1;
                for (i = 0; i < visible; i++) {
                    int idx = r->menu_first + i;
                    char labfit[96], valfit[96];
                    const char *lab, *val;
                    int sel;
                    float y, lab_max, val_w, val_x;
                    if (idx >= n) break;
                    lab = pg_menu_label(g, idx);
                    val = pg_menu_value(g, idx);
                    if (pg_menu_kind(g, idx) == PG_ITEM_INFO) {
                        int arg = pg_menu_arg(g, idx);
                        if (arg == 210 || arg == 211) val = "";
                    }
                    sel = (idx == pg_menu_cursor(g));
                    y = (float)(r->menu_rows_y + i * r->menu_row_h + (r->menu_row_h - (int)(px * 8)) / 2);
                    if (sel) {
                        hud_rect(r, r->menu_x + 12, (float)(r->menu_rows_y + i * r->menu_row_h + 2),
                                 r->menu_w - 24, (float)r->menu_row_h - 4, 0.15f, 0.45f, 0.75f, 0.55f);
                        hud_flush(r, 0);
                    }
                    {
                        float body = 22.0f * u;
                        y = (float)(r->menu_rows_y + i * r->menu_row_h + (r->menu_row_h - (int)body) / 2);
                        val_w = (val && val[0]) ? ttf_width(PG_FONT_BODY, body, val) : 0;
                        lab_max = (float)r->menu_w - 56.0f - (val_w > 0 ? val_w + 16.0f : 0);
                        if (lab_max < 120.0f) lab_max = (float)r->menu_w * 0.48f;
                        menu_fit(labfit, (int)sizeof(labfit), lab, body, lab_max);
                        menu_body(r, r->menu_x + 28, y, body, labfit, sel ? 1 : 0.85f, sel ? 1 : 0.88f, 1, 1);
                        if (val && val[0]) {
                            float remain = (float)(r->menu_x + r->menu_w - 28) -
                                           (r->menu_x + 28 + ttf_width(PG_FONT_BODY, body, labfit) + 16.0f);
                            menu_fit(valfit, (int)sizeof(valfit), val, body, remain);
                            val_x = (float)(r->menu_x + r->menu_w - 28) - ttf_width(PG_FONT_BODY, body, valfit);
                            if (val_x < r->menu_x + 28 + ttf_width(PG_FONT_BODY, body, labfit) + 12.0f)
                                val_x = r->menu_x + 28 + ttf_width(PG_FONT_BODY, body, labfit) + 12.0f;
                            menu_body(r, val_x, y, body, valfit, 0.7f, 0.95f, 0.8f, 1);
                        }
                    }
                }
                if (r->menu_first > 0)
                    hud_text(r, r->menu_x + r->menu_w - 48, r->menu_y + 12, px, "^", 0.8f, 0.85f, 1, 1);
                if (r->menu_first + visible < n)
                    hud_text(r, r->menu_x + r->menu_w - 48, r->menu_y + r->menu_h - px * 12, px, "v", 0.8f, 0.85f,
                             1, 1);
            }
        } else if (v.phase == PG_PHASE_SELECT) {
            n = pg_char_count();
            menu_layout(r, n, pg_char_cursor(g));
            hud_rect(r, (float)r->menu_x, (float)r->menu_y, (float)r->menu_w, (float)r->menu_h, 0.03f, 0.04f,
                     0.10f, 0.82f);
            hud_flush(r, 0);
            hud_text(r, r->menu_x + 24, r->menu_y + 10, px * 1.4f, "Choix du personnage", 1, 0.86f, 0.35f, 1);
            {
                int visible = r->menu_row_h > 0 ? (r->menu_h - (r->menu_rows_y - r->menu_y) - 8) / r->menu_row_h : 0;
                if (visible < 1) visible = 1;
                for (i = 0; i < visible; i++) {
                    int idx = r->menu_first + i;
                    int sel;
                    float y;
                    if (idx >= n) break;
                    sel = (idx == pg_char_cursor(g));
                    y = (float)(r->menu_rows_y + i * r->menu_row_h + (r->menu_row_h - (int)(px * 8)) / 2);
                    hud_text(r, r->menu_x + 28, y, px, pg_char_name(idx), sel ? 1 : 0.8f, sel ? 0.95f : 0.85f, 1,
                             1);
                }
            }
        } else if (v.phase == PG_PHASE_ARENA) {
            menu_layout(r, 3, 0);
            hud_rect(r, (float)r->menu_x, (float)r->menu_y, (float)r->menu_w, (float)r->menu_h, 0.03f, 0.04f,
                     0.10f, 0.82f);
            hud_flush(r, 0);
            hud_text(r, r->menu_x + 24, r->menu_y + 10, px * 1.4f, "Choix de l'arene", 1, 0.86f, 0.35f, 1);
            hud_text(r, r->menu_x + 28, (float)r->menu_rows_y + 8, px,
                     pg_arena_name(pg_arena_cursor(g) > 0 ? pg_arena_cursor(g) - 1 : pg_arena_current(g)), 1, 1, 1,
                     1);
            hud_text(r, r->menu_x + 28, (float)r->menu_rows_y + 8 + px * 14, px, "Gauche / Droite puis Entree",
                     0.75f, 0.8f, 0.9f, 1);
            r->menu_count = 0;
        } else if (v.phase == PG_PHASE_BRIEFING) {
            int pg = pg_briefing_page_index(g);
            menu_layout(r, 4, 0);
            hud_rect(r, (float)r->menu_x, (float)r->menu_y, (float)r->menu_w, (float)r->menu_h, 0.03f, 0.04f,
                     0.10f, 0.82f);
            hud_flush(r, 0);
            hud_text(r, r->menu_x + 24, r->menu_y + 10, px * 1.3f, pg_briefing_title(pg), 1, 0.86f, 0.35f, 1);
            hud_text(r, r->menu_x + 28, (float)r->menu_rows_y + 8, px, pg_briefing_page(pg), 0.9f, 0.92f, 1, 1);
            hud_text(r, r->menu_x + 28, (float)r->menu_rows_y + 8 + px * 16, px, pg_briefing_match_text(g), 0.8f,
                     0.9f, 0.8f, 1);
            r->menu_count = 0;
        } else if (v.phase == PG_PHASE_OVER) {
            menu_layout(r, 3, 0);
            hud_rect(r, (float)r->menu_x, (float)r->menu_y, (float)r->menu_w, (float)r->menu_h, 0.03f, 0.04f,
                     0.10f, 0.82f);
            hud_flush(r, 0);
            hud_text(r, r->menu_x + 24, r->menu_y + 16, px * 1.5f, v.result_text, 1, 0.85f, 0.4f, 1);
            hud_text(r, r->menu_x + 28, (float)r->menu_rows_y + 12, px, "Entree : continuer    Echap : menu", 0.85f,
                     0.9f, 1, 1);
            r->menu_count = 0;
        }
        if (r->note[0])
            hud_text(r, r->menu_x + 24, (float)(r->menu_y + r->menu_h + 8), px, r->note, 0.7f, 0.9f, 0.7f, 1);
        menu_body(r, 24, r->h - 36.0f, 22.0f, "Krackhead Productions", 1, 0.82f, 0.28f, 1);
    }

    if (v.phase == PG_PHASE_PAUSE) {
        hud_rect(r, r->w * 0.28f, r->h * 0.28f, r->w * 0.44f, r->h * 0.40f, 0.02f, 0.03f, 0.08f, 0.82f);
        hud_flush(r, 0);
        hud_text(r, r->w * 0.34f, r->h * 0.32f, px * 1.6f, "Pause", 1, 0.9f, 0.4f, 1);
        for (i = 0; i < PG_PAUSE_COUNT; i++) {
            int sel = (i == pg_pause_cursor(g));
            hud_text(r, r->w * 0.36f, r->h * 0.42f + i * px * 14, px * 1.2f, pg_pause_label(i), sel ? 1 : 0.75f,
                     sel ? 1 : 0.8f, 1, 1);
        }
        r->menu_x = (int)(r->w * 0.28f);
        r->menu_y = (int)(r->h * 0.40f);
        r->menu_w = (int)(r->w * 0.44f);
        r->menu_row_h = (int)(px * 14);
        r->menu_count = PG_PAUSE_COUNT;
    }

    if (r->quit_open) {
        hud_rect(r, r->w * 0.30f, r->h * 0.34f, r->w * 0.40f, r->h * 0.28f, 0.05f, 0.02f, 0.04f, 0.88f);
        hud_flush(r, 0);
        hud_text(r, r->w * 0.34f, r->h * 0.38f, px * 1.3f, "Quitter Pong 3D ?", 1, 0.8f, 0.4f, 1);
        hud_text(r, r->w * 0.36f, r->h * 0.46f, px * 1.2f, "Oui", r->quit_sel == 0 ? 1 : 0.7f, 1, 0.8f, 1);
        hud_text(r, r->w * 0.36f, r->h * 0.52f, px * 1.2f, "Non", r->quit_sel == 1 ? 1 : 0.7f, 1, 0.8f, 1);
    }

    page = pg_menu_page(g);
    (void)page;
}

static int write_bmp(const char *path, int w, int h, int *bright) {
    unsigned char *pix, *row;
    FILE *f;
    int x, y, br = 0;
    int stride = (w * 3 + 3) & ~3;
    unsigned char hdr[54];
    pix = (unsigned char *)malloc((size_t)w * (size_t)h * 3);
    if (!pix) return 0;
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix);
    f = fopen(path, "wb");
    if (!f) {
        free(pix);
        return 0;
    }
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B';
    hdr[1] = 'M';
    {
        int size = 54 + stride * h;
        hdr[2] = (unsigned char)(size);
        hdr[3] = (unsigned char)(size >> 8);
        hdr[4] = (unsigned char)(size >> 16);
        hdr[5] = (unsigned char)(size >> 24);
    }
    hdr[10] = 54;
    hdr[14] = 40;
    hdr[18] = (unsigned char)w;
    hdr[19] = (unsigned char)(w >> 8);
    hdr[22] = (unsigned char)h;
    hdr[23] = (unsigned char)(h >> 8);
    hdr[26] = 1;
    hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    row = (unsigned char *)calloc(1, (size_t)stride);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char *p = pix + ((h - 1 - y) * w + x) * 3;
            /* BMP is BGR, and GL already RGB bottom-up; convert */
            unsigned char R = pix[(y * w + x) * 3 + 0];
            unsigned char G = pix[(y * w + x) * 3 + 1];
            unsigned char B = pix[(y * w + x) * 3 + 2];
            row[x * 3 + 0] = B;
            row[x * 3 + 1] = G;
            row[x * 3 + 2] = R;
            if (R > 40 || G > 40 || B > 40) br++;
            (void)p;
        }
        fwrite(row, 1, (size_t)stride, f);
    }
    fclose(f);
    free(row);
    free(pix);
    if (bright) *bright = br;
    return 1;
}

PgLinuxRenderer *pg_linux_renderer_create(int w, int h) {
    PgLinuxRenderer *r;
    if (!load_gl()) return NULL;
    ensure_meshes();
    r = (PgLinuxRenderer *)calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->w = w > 0 ? w : 1280;
    r->h = h > 0 ? h : 720;
    r->prog = link_prog(VS, FS);
    r->hud_prog = link_prog(HVS, HFS);
    r->flag_prog = link_prog(FVS, FFS);
    if (!r->prog || !r->hud_prog) {
        snprintf(r->err, sizeof(r->err), "%s", g_err);
        pg_linux_renderer_destroy(r);
        return NULL;
    }
    if (!r->flag_prog) {
        fprintf(stderr, "Drapeaux Linux : nuanceur indisponible (%s)\n", g_err[0] ? g_err : "erreur inconnue");
    }
    r->u_mvp = glGetUniformLocation(r->prog, "uMVP");
    r->u_model = glGetUniformLocation(r->prog, "uModel");
    r->u_color = glGetUniformLocation(r->prog, "uColor");
    r->u_light_dir = glGetUniformLocation(r->prog, "uLightDir");
    r->u_light_col = glGetUniformLocation(r->prog, "uLightCol");
    r->u_ambient = glGetUniformLocation(r->prog, "uAmbient");
    r->u_glow = glGetUniformLocation(r->prog, "uGlow");
    r->u_eye = glGetUniformLocation(r->prog, "uEye");
    r->h_tex = glGetUniformLocation(r->hud_prog, "uTex");
    r->h_use_tex = glGetUniformLocation(r->hud_prog, "uUseTex");
    if (r->flag_prog) {
        /* Face +Z du Mac : u croît vers +X. Miroir demandé sur les faces +X et +Z. */
        float q[6 * 5] = {
            -0.5f, -0.5f, 0.f, 1.f, 0.f,
             0.5f, -0.5f, 0.f, 0.f, 0.f,
             0.5f,  0.5f, 0.f, 0.f, 1.f,
            -0.5f, -0.5f, 0.f, 1.f, 0.f,
             0.5f,  0.5f, 0.f, 0.f, 1.f,
            -0.5f,  0.5f, 0.f, 1.f, 1.f,
        };
        int ai;
        r->f_mvp = glGetUniformLocation(r->flag_prog, "uMVP");
        r->f_eye = glGetUniformLocation(r->flag_prog, "uEye");
        r->f_fog = glGetUniformLocation(r->flag_prog, "uFog");
        r->f_atlas = glGetUniformLocation(r->flag_prog, "uAtlas");
        r->flag_fog[0] = 0.04f;
        r->flag_fog[1] = 0.05f;
        r->flag_fog[2] = 0.10f;
        r->flag_fog[3] = 0.031f;
        glGenVertexArrays(1, &r->flag_vao);
        glBindVertexArray(r->flag_vao);
        glGenBuffers(1, &r->flag_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, r->flag_vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(q), q, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)(3 * sizeof(float)));
        glGenBuffers(1, &r->flag_inst_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, r->flag_inst_vbo);
        for (ai = 0; ai < 4; ai++) {
            glEnableVertexAttribArray((GLuint)(2 + ai));
            glVertexAttribPointer((GLuint)(2 + ai), 4, GL_FLOAT, GL_FALSE, 20 * sizeof(float),
                                  (void *)(size_t)(ai * 4 * sizeof(float)));
            glVertexAttribDivisor((GLuint)(2 + ai), 1);
        }
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, 20 * sizeof(float), (void *)(16 * sizeof(float)));
        glVertexAttribDivisor(6, 1);
    }
    glUseProgram(r->hud_prog);
    glUniform1i(r->h_tex, 0);
    glGenVertexArrays(1, &r->vao);
    glBindVertexArray(r->vao);
    glGenBuffers(1, &r->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, r->vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)(3 * sizeof(float)));

    glGenVertexArrays(1, &r->hud_vao);
    glBindVertexArray(r->hud_vao);
    glGenBuffers(1, &r->hud_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, r->hud_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(HudV), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(HudV), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(HudV), (void *)(4 * sizeof(float)));
    make_glyph_atlas(r);
    pg_font_init();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    return r;
}

const char *pg_linux_renderer_last_error(void) { return g_err[0] ? g_err : "erreur rendu Linux"; }

static void bloom_free(PgLinuxRenderer *r);
void pg_linux_renderer_destroy(PgLinuxRenderer *r) {
    if (!r) return;
    bloom_free(r);
    if (r->bloom_prog) glDeleteProgram(r->bloom_prog);
    if (r->bloom_vao) glDeleteVertexArrays(1, &r->bloom_vao);
    if (r->vbo) glDeleteBuffers(1, &r->vbo);
    if (r->hud_vbo) glDeleteBuffers(1, &r->hud_vbo);
    if (r->flag_vbo) glDeleteBuffers(1, &r->flag_vbo);
    if (r->flag_inst_vbo) glDeleteBuffers(1, &r->flag_inst_vbo);
    if (r->vao) glDeleteVertexArrays(1, &r->vao);
    if (r->hud_vao) glDeleteVertexArrays(1, &r->hud_vao);
    if (r->flag_vao) glDeleteVertexArrays(1, &r->flag_vao);
    free(r->flag_inst);
    if (r->prog) glDeleteProgram(r->prog);
    if (r->hud_prog) glDeleteProgram(r->hud_prog);
    if (r->flag_prog) glDeleteProgram(r->flag_prog);
    if (r->glyph_tex) glDeleteTextures(1, &r->glyph_tex);
    if (r->flag_tex) glDeleteTextures(1, &r->flag_tex);
    pg_font_shutdown();
    free(r);
}

void pg_linux_renderer_resize(PgLinuxRenderer *r, int w, int h) {
    if (!r) return;
    r->w = w > 1 ? w : 1;
    r->h = h > 1 ? h : 1;
    glViewport(0, 0, r->w, r->h);
}

void pg_linux_renderer_set_fps(PgLinuxRenderer *r, float fps) {
    if (r) r->live_fps = fps;
}

void pg_linux_renderer_set_note(PgLinuxRenderer *r, const char *note) {
    if (!r) return;
    if (!note) {
        r->note[0] = 0;
        return;
    }
    snprintf(r->note, sizeof(r->note), "%s", note);
}

void pg_linux_renderer_set_quit(PgLinuxRenderer *r, int open, int sel) {
    if (!r) return;
    r->quit_open = open;
    r->quit_sel = sel;
}

void pg_linux_renderer_burst(PgLinuxRenderer *r, float x, float y, float z, float cr, float cg, float cb,
                             float power) {
    int i, n = 0;
    if (!r) return;
    for (i = 0; i < SPARKS && n < 10; i++) {
        if (r->spark[i].life > 0) continue;
        r->spark[i].x = x;
        r->spark[i].y = y;
        r->spark[i].z = z;
        r->spark[i].vx = ((i * 17) % 100 / 50.0f - 1.0f) * power * 4.0f;
        r->spark[i].vy = 1.5f + ((i * 13) % 100) / 40.0f * power;
        r->spark[i].vz = ((i * 29) % 100 / 50.0f - 1.0f) * power * 4.0f;
        r->spark[i].life = 0.35f + 0.25f * power;
        r->spark[i].r = cr;
        r->spark[i].g = cg;
        r->spark[i].b = cb;
        n++;
    }
}

void pg_linux_renderer_cycle_ball_stripe(PgLinuxRenderer *r) {
    if (r) r->stripe = (r->stripe + 1) % 8;
}

/* Bloom plein écran : scène HDR, 13 échantillons, 5 niveaux dual-Kawase, composition ACES. */
static void bloom_free(PgLinuxRenderer *r) {
    int i;
    for (i = 0; i < 10; i++) {
        if (r->bloom_fbo[i] && pbDeleteFramebuffers) pbDeleteFramebuffers(1, &r->bloom_fbo[i]);
        if (r->bloom_tex[i]) glDeleteTextures(1, &r->bloom_tex[i]);
        r->bloom_fbo[i] = r->bloom_tex[i] = 0;
    }
    if (r->bloom_depth && pbDeleteRenderbuffers) pbDeleteRenderbuffers(1, &r->bloom_depth);
    r->bloom_depth = 0;
    r->bloom_w = r->bloom_h = 0;
}

static int bloom_prepare(PgLinuxRenderer *r) {
    static const char *bvs =
        "#version 330 core\n"
        "out vec2 vUV;\n"
        "void main(){ vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);\n"
        " vUV = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }\n";
    static const char *bfs =
        "#version 330 core\n"
        "in vec2 vUV; out vec4 Frag;\n"
        "uniform sampler2D uTex; uniform sampler2D uBloom;\n"
        "uniform int uMode; uniform vec2 uStep; uniform float uIntensity;\n"
        "void main(){\n"
        " if(uMode==0){\n"
        "   vec3 c=texture(uTex,vUV+uStep*vec2(0,0)).rgb*0.125;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,0)).rgb*0.10;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,0)).rgb*0.10;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,1)).rgb*0.10;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,-1)).rgb*0.10;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,1)).rgb*0.07;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,1)).rgb*0.07;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,-1)).rgb*0.07;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,-1)).rgb*0.07;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(2,0)).rgb*0.04875;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-2,0)).rgb*0.04875;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,2)).rgb*0.04875;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,-2)).rgb*0.04875;\n"
        "   float br=max(c.r,max(c.g,c.b)); float th=1.45; float knee=0.35;\n"
        "   float soft=clamp(br-th+knee,0.0,2.0*knee); soft=soft*soft/(4.0*knee);\n"
        "   Frag=vec4(c*(max(br-th,soft)/max(br,1e-4)),1.0);\n"
        "   } else if(uMode==1){\n"
        "   vec3 c=texture(uTex,vUV+uStep*vec2(0,0)).rgb*4.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,-1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,-1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,1)).rgb*1.0;\n"
        "   c*=0.125;\n"
        "   Frag=vec4(c,1.0);\n"
        "   } else if(uMode==3){\n"
        "   vec3 c=texture(uTex,vUV+uStep*vec2(-1,-1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,-1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-1,1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(1,1)).rgb*1.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(-2,0)).rgb*2.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(2,0)).rgb*2.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,-2)).rgb*2.0;\n"
        "   c+=texture(uTex,vUV+uStep*vec2(0,2)).rgb*2.0;\n"
        "   c*=1.0/12.0;\n"
        "   Frag=vec4(c*0.5+texture(uBloom,vUV).rgb,1.0);\n"
        "   } else {\n"
        "   vec3 x=texture(uTex,vUV).rgb*0.72;\n"
        "   if(uIntensity>0.0) x+=texture(uBloom,vUV).rgb*uIntensity;\n"
        "   x=max((x-0.18)*1.02+0.18,vec3(0.0));\n"
        "   float y=max(dot(x,vec3(0.2126,0.7152,0.0722)),1e-5);\n"
        "   float sat=length(x-y);\n"
        "   float vib=1.0+0.28*(1.0-clamp(sat*1.6,0.0,1.0));\n"
        "   x=vec3(y)+(x-vec3(y))*vib;\n"
        "   y=max(dot(x,vec3(0.2126,0.7152,0.0722)),1e-5);\n"
        "   float m=(y*(2.80*y+0.15))/(y*(0.875*y+1.825)+0.25);\n"
        "   Frag=vec4(max((x/y)*m,vec3(0.0)),1.0);\n"
        " }\n"
        "}\n";
    int i, ok = 1;
    if (r->bloom_failed || r->w < 1 || r->h < 1) return 0;
    if (r->bloom_fbo[0] && r->bloom_w == r->w && r->bloom_h == r->h) return 1;
    if (!r->bloom_prog) {
        pbGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)glp("glGenFramebuffers");
        pbBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)glp("glBindFramebuffer");
        pbFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)glp("glFramebufferTexture2D");
        pbCheckFramebufferStatus = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)glp("glCheckFramebufferStatus");
        pbDeleteFramebuffers = (PFNGLDELETEFRAMEBUFFERSPROC)glp("glDeleteFramebuffers");
        pbGenRenderbuffers = (PFNGLGENRENDERBUFFERSPROC)glp("glGenRenderbuffers");
        pbBindRenderbuffer = (PFNGLBINDRENDERBUFFERPROC)glp("glBindRenderbuffer");
        pbRenderbufferStorage = (PFNGLRENDERBUFFERSTORAGEPROC)glp("glRenderbufferStorage");
        pbFramebufferRenderbuffer = (PFNGLFRAMEBUFFERRENDERBUFFERPROC)glp("glFramebufferRenderbuffer");
        pbDeleteRenderbuffers = (PFNGLDELETERENDERBUFFERSPROC)glp("glDeleteRenderbuffers");
        if (!pbGenFramebuffers || !pbBindFramebuffer || !pbFramebufferTexture2D || !pbCheckFramebufferStatus ||
            !pbDeleteFramebuffers || !pbGenRenderbuffers || !pbBindRenderbuffer || !pbRenderbufferStorage ||
            !pbFramebufferRenderbuffer || !pbDeleteRenderbuffers) {
            r->bloom_failed = 1;
            return 0;
        }
        r->bloom_prog = link_prog(bvs, bfs);
        if (!r->bloom_prog) { r->bloom_failed = 1; return 0; }
        glGenVertexArrays(1, &r->bloom_vao);
    }
    bloom_free(r);
    for (i = 0; i < 10; i++) {
        int w = r->w, h = r->h;
        if (i >= 1 && i <= 5) {
            int level;
            int div = ((long long)r->w * (long long)r->h > 3456LL * 2234LL) ? 4 : 2;
            for (level = 0; level < i; level++) {
                w = w / (level == 0 ? div : 2);
                h = h / (level == 0 ? div : 2);
                if (w < 1) w = 1;
                if (h < 1) h = 1;
            }
        } else if (i >= 6) {
            w = r->bloom_tw[i - 5];
            h = r->bloom_th[i - 5];
        }
        r->bloom_tw[i] = w;
        r->bloom_th[i] = h;
        glGenTextures(1, &r->bloom_tex[i]);
        glBindTexture(GL_TEXTURE_2D, r->bloom_tex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        pbGenFramebuffers(1, &r->bloom_fbo[i]);
        pbBindFramebuffer(GL_FRAMEBUFFER, r->bloom_fbo[i]);
        pbFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r->bloom_tex[i], 0);
        if (i == 0) {
            pbGenRenderbuffers(1, &r->bloom_depth);
            pbBindRenderbuffer(GL_RENDERBUFFER, r->bloom_depth);
            pbRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
            pbFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, r->bloom_depth);
        }
        if (pbCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) ok = 0;
    }
    if (!ok) {
        bloom_free(r);
        r->bloom_failed = 1;
        fprintf(stderr, "Pong 3D : bloom HDR indisponible, rendu direct.\n");
        return 0;
    }
    r->bloom_w = r->w;
    r->bloom_h = r->h;
    return 1;
}

static int bloom_begin(PgLinuxRenderer *r, const PgGame *g) {
    /* Comme sur Mac : bloom et ACES uniquement au palier Hard as Fuck. */
    if (pg_opt_get(g, PG_OPT_GFX) != PG_GFX_HARD) return 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &r->bloom_prev_fbo);
    glActiveTexture(GL_TEXTURE0);
    if (!bloom_prepare(r)) {
        if (pbBindFramebuffer) pbBindFramebuffer(GL_FRAMEBUFFER, (GLuint)r->bloom_prev_fbo);
        return 0;
    }
    pbBindFramebuffer(GL_FRAMEBUFFER, r->bloom_fbo[0]);
    return 1;
}

static void bloom_pass(PgLinuxRenderer *r, int target, int source, int detail, int mode, float intensity) {
    int w = target < 0 ? r->w : r->bloom_tw[target];
    int h = target < 0 ? r->h : r->bloom_th[target];
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, detail >= 0 ? r->bloom_tex[detail] : 0);
    pbBindFramebuffer(GL_FRAMEBUFFER, target < 0 ? (GLuint)r->bloom_prev_fbo : r->bloom_fbo[target]);
    glViewport(0, 0, w, h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, r->bloom_tex[source]);
    glUniform1i(glGetUniformLocation(r->bloom_prog, "uMode"), mode);
    glUniform2f(glGetUniformLocation(r->bloom_prog, "uStep"),
                1.0f / (float)r->bloom_tw[source], 1.0f / (float)r->bloom_th[source]);
    glUniform1f(glGetUniformLocation(r->bloom_prog, "uIntensity"), intensity);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void bloom_end(PgLinuxRenderer *r, const PgGame *g) {
    int opt = pg_opt_get(g, PG_OPT_BLOOM);
    int i;
    float intensity = 0.28f; /* Normal ; mêmes rapports et gain que sur Mac */
    if (opt == PG_BLOOM_OFF) intensity = 0.0f;
    else if (opt == PG_BLOOM_SOFT) intensity *= 0.65f;
    else if (opt == PG_BLOOM_SPECTACLE) intensity *= 1.55f;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glUseProgram(r->bloom_prog);
    glBindVertexArray(r->bloom_vao);
    glUniform1i(glGetUniformLocation(r->bloom_prog, "uTex"), 0);
    glUniform1i(glGetUniformLocation(r->bloom_prog, "uBloom"), 1);
    if (opt != PG_BLOOM_OFF) {
        bloom_pass(r, 1, 0, -1, 0, 0);
        for (i = 1; i < 5; i++)
            bloom_pass(r, 1 + i, i, -1, 1, 0);
        for (i = 3; i >= 0; i--)
            bloom_pass(r, 6 + i, i == 3 ? 5 : 7 + i, 1 + i, 3, 0);
    }
    bloom_pass(r, -1, 0, 6, 2, intensity);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glViewport(0, 0, r->w, r->h);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

int pg_linux_renderer_frame(PgLinuxRenderer *r, PgGame *game, float dt_sec, const char *shot, int *bright) {
    PgPalette pal;
    float eye[3], tgt[3], up[3], fov = 50.0f;
    if (!r || !game) return 0;
    pg_world_palette(pg_opt_get(game, PG_OPT_WORLD), &pal);
    pg_scene_camera(game, eye, tgt, up, &fov);
    r->eye[0] = eye[0];
    r->eye[1] = eye[1];
    r->eye[2] = eye[2];
    pg_mat4_look_at(r->view, eye, tgt, up);
    mat4_perspective_gl(r->proj, fov, (float)r->w / (float)r->h, 0.12f, 180.0f);
    pg_mat4_mul(r->vp, r->proj, r->view);

    int bloom = bloom_begin(r, game);
    glViewport(0, 0, r->w, r->h);
    glDepthMask(GL_TRUE);
    glClearColor(pal.bg_top[0], pal.bg_top[1], pal.bg_top[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    r->flag_n = 0;
    draw_world(r, game, dt_sec);
    if (bloom) bloom_end(r, game);
    glUseProgram(r->hud_prog);
    glUniform2f(glGetUniformLocation(r->hud_prog, "uView"), (float)r->w, (float)r->h);
    glUniform1i(r->h_tex, 0);
    draw_hud(r, game);
    if (pg_opt_get(game, PG_OPT_SHOW_FPS)) {
        char ftxt[64];
        int fps_i = r->live_fps > 0 ? (int)floorf(r->live_fps + 0.5f) : 0;
        int ping = pg_net_ping_ms(game);
        float fu = (float)r->h / 900.0f;
        float sz = 15.0f * fu, pad_x = 10.0f * fu, pad_y = 5.0f * fu;
        if (ping > 0) snprintf(ftxt, sizeof(ftxt), "%d FPS  ·  %d ms", fps_i, ping);
        else snprintf(ftxt, sizeof(ftxt), "%d FPS", fps_i);
        float bw = ttf_width(PG_FONT_BODY, sz, ftxt) + pad_x * 2.0f;
        float bx = (float)r->w - 16.0f * fu - bw, by = 14.0f * fu;
        hud_flush(r, 0);
        hud_rect(r, bx, by, bw, sz + pad_y * 2.0f, 0.04f, 0.06f, 0.12f, 0.72f);
        hud_flush(r, 0);
        menu_body(r, bx + pad_x, by + pad_y, sz, ftxt, 0.78f, 0.96f, 1.0f, 0.95f);
    }
    if (shot && shot[0]) write_bmp(shot, r->w, r->h, bright);
    return 1;
}

int pg_linux_renderer_hit(const PgLinuxRenderer *r, int x, int y, int *kind, int *id) {
    int row, idx;
    if (!r || r->menu_count <= 0 || r->menu_row_h <= 0) return 0;
    if (x < r->menu_x || x > r->menu_x + r->menu_w) return 0;
    row = (y - r->menu_rows_y) / r->menu_row_h;
    idx = r->menu_first + row;
    if (row < 0 || idx < 0 || idx >= r->menu_count) return 0;
    if (y < r->menu_rows_y || y > r->menu_y + r->menu_h) return 0;
    if (kind) *kind = 1;
    if (id) *id = idx;
    return 1;
}

int pg_linux_renderer_pointer(const PgLinuxRenderer *r, PgGame *game, int x, int y, float *out_x,
                              float *out_y) {
    float ndc_x, ndc_y, pos[3], size[3];
    int side;
    if (!r || !game) return 0;
    side = pg_human_side(game);
    pg_paddle_get(game, side, pos, size);
    ndc_x = ((float)x / (float)r->w) * 2.0f - 1.0f;
    ndc_y = 1.0f - ((float)y / (float)r->h) * 2.0f;
    if (out_x) *out_x = ndc_x * (PG_COURT_WID * 0.45f);
    if (out_y) *out_y = (ndc_y * 0.5f + 0.5f) * PG_COURT_HT;
    (void)pos;
    return 1;
}

void pg_linux_renderer_viewproj(const PgLinuxRenderer *r, float out[16]) {
    if (r && out) memcpy(out, r->vp, sizeof(r->vp));
}

void pg_linux_renderer_view_size(const PgLinuxRenderer *r, int *w, int *h) {
    if (!r) return;
    if (w) *w = r->w;
    if (h) *h = r->h;
}
