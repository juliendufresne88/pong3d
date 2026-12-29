/* Client Linux Nibbles 3D — binaire autonome, SDL2 + OpenGL, Krackhead Productions. */
#define _POSIX_C_SOURCE 200809L
#include "keys.h"
#include "pg_nibbles.h"
#include "pg_nibbles_guides.h"
#include "pong3d.h"
#include "pg_clip.h"
#include "pg_sfx.h"
#include "pg_limiter.h"

#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAXV 120000

typedef struct { float x, y, z, nx, ny, nz; } Vtx;

static PFNGLCREATESHADERPROC pCreateShader;
static PFNGLSHADERSOURCEPROC pShaderSource;
static PFNGLCOMPILESHADERPROC pCompileShader;
static PFNGLGETSHADERIVPROC pGetShaderiv;
static PFNGLGETSHADERINFOLOGPROC pGetShaderInfoLog;
static PFNGLCREATEPROGRAMPROC pCreateProgram;
static PFNGLATTACHSHADERPROC pAttachShader;
static PFNGLLINKPROGRAMPROC pLinkProgram;
static PFNGLGETPROGRAMIVPROC pGetProgramiv;
static PFNGLUSEPROGRAMPROC pUseProgram;
static PFNGLGENVERTEXARRAYSPROC pGenVertexArrays;
static PFNGLBINDVERTEXARRAYPROC pBindVertexArray;
static PFNGLGENBUFFERSPROC pGenBuffers;
static PFNGLBINDBUFFERPROC pBindBuffer;
static PFNGLBUFFERDATAPROC pBufferData;
static PFNGLENABLEVERTEXATTRIBARRAYPROC pEnableVertexAttribArray;
static PFNGLVERTEXATTRIBPOINTERPROC pVertexAttribPointer;
static PFNGLGETUNIFORMLOCATIONPROC pGetUniformLocation;
static PFNGLUNIFORMMATRIX4FVPROC pUniformMatrix4fv;
static PFNGLUNIFORM4FPROC pUniform4f;
static PFNGLUNIFORM3FPROC pUniform3f;
static PFNGLUNIFORM1FPROC pUniform1f;
static PFNGLUNIFORM2FPROC pUniform2f;
static GLuint g_hud_prog, g_hud_vao, g_hud_vbo;

static GLuint g_prog, g_vao, g_vbo;
static Vtx g_verts[MAXV];
static int g_nv;
static PgVert g_cube[36];
static int g_cube_n;
static float g_vp[16];
static char g_record_path[512];
static int g_record;

static void *glp(const char *n) { return SDL_GL_GetProcAddress(n); }

static int load_gl(void) {
    pCreateShader = (PFNGLCREATESHADERPROC)glp("glCreateShader");
    pShaderSource = (PFNGLSHADERSOURCEPROC)glp("glShaderSource");
    pCompileShader = (PFNGLCOMPILESHADERPROC)glp("glCompileShader");
    pGetShaderiv = (PFNGLGETSHADERIVPROC)glp("glGetShaderiv");
    pGetShaderInfoLog = (PFNGLGETSHADERINFOLOGPROC)glp("glGetShaderInfoLog");
    pCreateProgram = (PFNGLCREATEPROGRAMPROC)glp("glCreateProgram");
    pAttachShader = (PFNGLATTACHSHADERPROC)glp("glAttachShader");
    pLinkProgram = (PFNGLLINKPROGRAMPROC)glp("glLinkProgram");
    pGetProgramiv = (PFNGLGETPROGRAMIVPROC)glp("glGetProgramiv");
    pUseProgram = (PFNGLUSEPROGRAMPROC)glp("glUseProgram");
    pGenVertexArrays = (PFNGLGENVERTEXARRAYSPROC)glp("glGenVertexArrays");
    pBindVertexArray = (PFNGLBINDVERTEXARRAYPROC)glp("glBindVertexArray");
    pGenBuffers = (PFNGLGENBUFFERSPROC)glp("glGenBuffers");
    pBindBuffer = (PFNGLBINDBUFFERPROC)glp("glBindBuffer");
    pBufferData = (PFNGLBUFFERDATAPROC)glp("glBufferData");
    pEnableVertexAttribArray = (PFNGLENABLEVERTEXATTRIBARRAYPROC)glp("glEnableVertexAttribArray");
    pVertexAttribPointer = (PFNGLVERTEXATTRIBPOINTERPROC)glp("glVertexAttribPointer");
    pGetUniformLocation = (PFNGLGETUNIFORMLOCATIONPROC)glp("glGetUniformLocation");
    pUniformMatrix4fv = (PFNGLUNIFORMMATRIX4FVPROC)glp("glUniformMatrix4fv");
    pUniform4f = (PFNGLUNIFORM4FPROC)glp("glUniform4f");
    pUniform3f = (PFNGLUNIFORM3FPROC)glp("glUniform3f");
    pUniform1f = (PFNGLUNIFORM1FPROC)glp("glUniform1f");
    pUniform2f = (PFNGLUNIFORM2FPROC)glp("glUniform2f");
    return pCreateShader && pUseProgram && pGenVertexArrays && pUniformMatrix4fv && pUniform2f;
}

static GLuint compile(GLenum type, const char *src) {
    GLuint s = pCreateShader(type);
    GLint ok = 0;
    pShaderSource(s, 1, &src, NULL);
    pCompileShader(s);
    pGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    return ok ? s : 0;
}

static int init_gl(void) {
    const char *vs =
        "#version 330 core\nlayout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm;\n"
        "uniform mat4 uMVP; out vec3 vN; void main(){ vN=aNrm; gl_Position=uMVP*vec4(aPos,1.0);} \n";
    const char *fs =
        "#version 330 core\nin vec3 vN; uniform vec4 uColor; uniform vec3 uLight; uniform float uGlow;\n"
        "out vec4 Frag; void main(){ float d=max(dot(normalize(vN), normalize(uLight)),0.0);\n"
        "vec3 c=uColor.rgb*(0.22+0.78*d)+uColor.rgb*uGlow; Frag=vec4(c,uColor.a);} \n";
    GLuint v, f;
    GLint ok = 0;
    if (!load_gl()) return 0;
    v = compile(GL_VERTEX_SHADER, vs);
    f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    g_prog = pCreateProgram();
    pAttachShader(g_prog, v);
    pAttachShader(g_prog, f);
    pLinkProgram(g_prog);
    pGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) return 0;
    pGenVertexArrays(1, &g_vao);
    pBindVertexArray(g_vao);
    pGenBuffers(1, &g_vbo);
    pBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    pEnableVertexAttribArray(0);
    pVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)0);
    pEnableVertexAttribArray(1);
    pVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void *)(3 * sizeof(float)));
    g_cube_n = pg_mesh_cube(g_cube, 36);
    {
        const char *hvs =
            "#version 330 core\nlayout(location=0) in vec2 aPos; uniform vec2 uView;\n"
            "void main(){ vec2 p=vec2(aPos.x/uView.x*2.0-1.0, 1.0-aPos.y/uView.y*2.0); gl_Position=vec4(p,0,1);} \n";
        const char *hfs = "#version 330 core\nuniform vec4 uColor; out vec4 Frag; void main(){ Frag=uColor; }\n";
        GLuint hv = compile(GL_VERTEX_SHADER, hvs);
        GLuint hf = compile(GL_FRAGMENT_SHADER, hfs);
        if (hv && hf) {
            g_hud_prog = pCreateProgram();
            pAttachShader(g_hud_prog, hv);
            pAttachShader(g_hud_prog, hf);
            pLinkProgram(g_hud_prog);
            pGenVertexArrays(1, &g_hud_vao);
            pBindVertexArray(g_hud_vao);
            pGenBuffers(1, &g_hud_vbo);
            pBindBuffer(GL_ARRAY_BUFFER, g_hud_vbo);
            pEnableVertexAttribArray(0);
            pVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
        }
    }
    glEnable(GL_DEPTH_TEST);
    return 1;
}

static void hud_rect(float x, float y, float w, float h, float r, float g, float b, float a, int vw, int vh) {
    float q[12] = {x, y, x + w, y, x + w, y + h, x, y, x + w, y + h, x, y + h};
    if (!g_hud_prog) return;
    pUseProgram(g_hud_prog);
    pUniform2f(pGetUniformLocation(g_hud_prog, "uView"), (float)vw, (float)vh);
    pUniform4f(pGetUniformLocation(g_hud_prog, "uColor"), r, g, b, a);
    pBindVertexArray(g_hud_vao);
    pBindBuffer(GL_ARRAY_BUFFER, g_hud_vbo);
    pBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STREAM_DRAW);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

static void hud_text(float x, float y, float px, const char *s, float r, float g, float b, int vw, int vh) {
    const char *p = s ? s : "";
    float cx = x;
    while (*p) {
        uint32_t cp = pg_utf8_next(&p);
        uint8_t rows[8];
        int row, col;
        if (!cp) break;
        if (cp == ' ') {
            cx += px * 6;
            continue;
        }
        pg_glyph_rows(cp, rows);
        for (row = 0; row < 7; row++)
            for (col = 0; col < 5; col++)
                if (rows[row] & (1u << col)) hud_rect(cx + col * px, y + row * px, px, px, r, g, b, 1, vw, vh);
        cx += px * 6;
    }
}

static void persp(float m[16], float fov, float aspect, float zn, float zf) {
    float f = 1.0f / tanf(fov * 0.01745329251f * 0.5f);
    memset(m, 0, 16 * sizeof(float));
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1;
    m[14] = (2 * zf * zn) / (zn - zf);
}

static void draw_box(float x, float y, float z, float sx, float sy, float sz, const float rgba[4], float glow) {
    float model[16], mvp[16];
    int i;
    pg_mat4_trs(model, x, y, z, 0, 0, 0, sx, sy, sz);
    pg_mat4_mul(mvp, g_vp, model);
    pUseProgram(g_prog);
    pUniformMatrix4fv(pGetUniformLocation(g_prog, "uMVP"), 1, GL_FALSE, mvp);
    pUniform4f(pGetUniformLocation(g_prog, "uColor"), rgba[0], rgba[1], rgba[2], rgba[3]);
    pUniform3f(pGetUniformLocation(g_prog, "uLight"), 0.35f, 0.85f, 0.40f);
    pUniform1f(pGetUniformLocation(g_prog, "uGlow"), glow);
    g_nv = 0;
    for (i = 0; i < g_cube_n; i++) {
        Vtx v;
        v.x = g_cube[i].x;
        v.y = g_cube[i].y;
        v.z = g_cube[i].z;
        v.nx = g_cube[i].nx;
        v.ny = g_cube[i].ny;
        v.nz = g_cube[i].nz;
        if (g_nv < MAXV) g_verts[g_nv++] = v;
    }
    pBindVertexArray(g_vao);
    pBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    pBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(g_nv * sizeof(Vtx)), g_verts, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, g_nv);
}

static void cell_pos(int gx, int gy, float yoff, float *x, float *y, float *z) {
    float cw = PG_COURT_WID, cl = PG_COURT_LEN;
    float cellW = cw / (float)PG_NIBBLES_W;
    float cellL = cl / (float)PG_NIBBLES_H;
    *x = ((float)gx + 0.5f - (float)PG_NIBBLES_W * 0.5f) * cellW;
    *z = ((float)gy + 0.5f - (float)PG_NIBBLES_H * 0.5f) * cellL;
    *y = PG_COURT_HT + 0.08f + yoff;
}

static void draw_hud_text_fallback(int w, int h, const PgNibbles *n, int paused) {
    char line[128];
    float px = fmaxf(2.0f, h / 260.0f);
    hud_text(22, 16, px * 1.15f, "NIBBLES 3D", 0.35f, 0.95f, 0.45f, w, h);
    snprintf(line, sizeof(line), "NIVEAU %d   COL %d   RANG %d   VIES %d   SCORE %d   RECORD %d",
             n->level, (int)n->sx[0] + 1, (int)n->sy[0] + 1, n->lives, n->score, g_record);
    hud_text(22, 16 + px * 12.0f, px, line, 0.92f, 0.94f, 0.96f, w, h);
    if (n->phase == PG_NIB_INTRO)
        hud_text(22, 16 + px * 24.0f, px, "OZZY PREND LE SERPENT - ENTREE", 0.95f, 0.82f, 0.28f, w, h);
    else if (paused)
        hud_text(22, h - 36, px, "PAUSE  P POUR REPRENDRE  ECHAP POUR QUITTER", 1, 0.9f, 0.4f, w, h);
    else if (n->phase == PG_NIB_GAME_OVER)
        hud_text(22, h - 36, px, "PARTIE TERMINEE  ENTREE REJOUER  ECHAP QUITTER", 1, 0.7f, 0.4f, w, h);
    else
        hud_text(22, h - 36, px, "FLECHES OU WASD  P PAUSE  F11 PLEIN ECRAN", 0.70f, 0.78f, 0.82f, w, h);
}

static void render_nibbles(const PgNibbles *n, int w, int h) {
    float view[16], proj[16], eye[3], tgt[3], up[3] = {0, 1, 0};
    float topY = PG_COURT_HT;
    float board[4] = {0.05f, 0.09f, 0.08f, 1};
    float grid[4] = {0.08f, 0.13f, 0.11f, 1};
    float wall[4] = {0.28f, 0.62f, 0.88f, 1};
    float wall_hi[4] = {0.42f, 0.78f, 0.98f, 1};
    float body[4] = {0.06f, 0.32f, 0.14f, 1};
    float head[4] = {0.22f, 0.95f, 0.40f, 1};
    float bat[4] = {0.42f, 0.16f, 0.62f, 1};
    float wing[4] = {0.62f, 0.22f, 0.82f, 1};
    float x, y, z;
    int gx, gy, i;
    float cellW = PG_COURT_WID / (float)PG_NIBBLES_W;
    float cellL = PG_COURT_LEN / (float)PG_NIBBLES_H;
    float cellS = fminf(cellW, cellL);
    float cube = cellS * 0.92f;

    if (n->phase == PG_NIB_INTRO) {
        eye[0] = 0.2f;
        eye[1] = topY + 4.4f;
        eye[2] = 7.2f;
        tgt[0] = 0;
        tgt[1] = topY + 0.4f;
        tgt[2] = 1.2f;
    } else {
        eye[0] = 0.0f;
        eye[1] = topY + 20.5f;
        eye[2] = 7.6f;
        tgt[0] = 0;
        tgt[1] = topY + 0.10f;
        tgt[2] = -0.4f;
    }
    pg_mat4_look_at(view, eye, tgt, up);
    persp(proj, 38.0f, (float)w / (float)h, 0.20f, 120.0f);
    pg_mat4_mul(g_vp, proj, view);

    glViewport(0, 0, w, h);
    glClearColor(0.02f, 0.03f, 0.04f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);

    /* Un seul plateau sombre, sans dalles coplanaires (évite rayures / z-fight). */
    draw_box(0, topY - 0.18f, 0, PG_COURT_WID + 1.1f, 0.28f, PG_COURT_LEN + 1.1f, board, 0.02f);
    if (n->phase != PG_NIB_INTRO) {
        PgNibGuideBox guides[PG_NIB_GUIDE_MAX];
        int ng = pg_nibbles_guides(n, PG_COURT_WID, PG_COURT_LEN, PG_COURT_HT, guides, PG_NIB_GUIDE_MAX);
        int gi;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (gi = 0; gi < ng; gi++) {
            float rgba[4] = {guides[gi].rgba[0], guides[gi].rgba[1], guides[gi].rgba[2], guides[gi].rgba[3]};
            draw_box(guides[gi].pos[0], guides[gi].pos[1], guides[gi].pos[2],
                     guides[gi].size[0], guides[gi].size[1], guides[gi].size[2], rgba, guides[gi].glow);
        }
        glDisable(GL_BLEND);
    }
    (void)grid;

    if (n->phase == PG_NIB_INTRO) {
        float u = n->intro_u;
        float oz[4] = {0.08f, 0.08f, 0.10f, 1};
        float skin[4] = {0.86f, 0.70f, 0.58f, 1};
        float bone[4] = {0.92f, 0.88f, 0.78f, 1};
        draw_box(0, topY + 0.45f, 1.6f, 0.55f, 0.70f, 0.34f, oz, 0.1f);
        draw_box(0, topY + 1.05f + sinf(u * 3.14f) * 1.4f, 1.6f - u * 1.4f, 0.36f, 0.32f, 0.40f,
                 u < 0.45f ? skin : head, 0.25f);
        for (i = 1; i <= 7; i++) {
            float frac = (float)i / 7.0f;
            draw_box(sinf(n->time_sec * 8 + frac) * 0.1f, topY + 0.85f + (1.0f - frac) * u, 1.6f - frac * 0.7f,
                     0.18f, 0.18f, 0.18f, u > 0.6f ? body : bone, 0.12f);
        }
        return;
    }

    for (gy = 0; gy < PG_NIBBLES_H; gy++) {
        for (gx = 0; gx < PG_NIBBLES_W; gx++) {
            int border = (gx == 0 || gy == 0 || gx == PG_NIBBLES_W - 1 || gy == PG_NIBBLES_H - 1);
            if (pg_nibbles_wall_at(n->level, gx, gy)) {
                cell_pos(gx, gy, cube * 0.50f, &x, &y, &z);
                draw_box(x, y, z, cube, cube, cube, border ? wall_hi : wall, border ? 0.22f : 0.12f);
            }
        }
    }
    for (i = n->len - 1; i >= 0; i--) {
        cell_pos(n->sx[i], n->sy[i], cube * 0.58f, &x, &y, &z);
        if (i == 0) {
            float eye_c[4] = {0.95f, 0.95f, 0.20f, 1};
            draw_box(x, y, z, cube * 1.22f, cube * 1.05f, cube * 1.22f, head, 0.70f);
            {
                float ring[4] = {0.95f, 1.0f, 0.55f, 0.85f};
                draw_box(x, y + cube * 0.55f, z, cube * 1.35f, cube * 0.10f, cube * 1.35f, ring, 0.85f);
            }
            draw_box(x - cube * 0.22f, y + cube * 0.28f, z + cube * 0.28f, cube * 0.18f, cube * 0.16f, cube * 0.18f,
                     eye_c, 0.8f);
            draw_box(x + cube * 0.22f, y + cube * 0.28f, z + cube * 0.28f, cube * 0.18f, cube * 0.16f, cube * 0.18f,
                     eye_c, 0.8f);
        } else {
            float t = (float)i / (float)(n->len > 1 ? n->len : 1);
            float sc = fmaxf(0.72f, 1.0f - t * 0.22f);
            draw_box(x, y, z, cube * sc, cube * 0.82f * sc, cube * sc, body, 0.28f);
        }
    }
    cell_pos(n->bat_x, n->bat_y, cube * 0.95f, &x, &y, &z);
    {
        float flap = sinf(n->bat_wing_phase) * cube * 0.35f;
        draw_box(x, y, z, cube * 0.55f, cube * 0.42f, cube * 0.70f, bat, 0.18f);
        draw_box(x - cube * 0.70f, y + flap, z, cube * 1.05f, cube * 0.10f, cube * 0.55f, wing, 0.22f);
        draw_box(x + cube * 0.70f, y - flap, z, cube * 1.05f, cube * 0.10f, cube * 0.55f, wing, 0.22f);
    }
    if (n->phase == PG_NIB_DEAD) {
        float flash[4] = {0.55f, 0.08f, 0.08f, 1};
        draw_box(0, topY + 0.04f, 0, PG_COURT_WID, 0.03f, PG_COURT_LEN, flash, 0.35f);
    }
}

static void mkdir_p(const char *path) {
    char tmp[512];
    size_t i, n;
    snprintf(tmp, sizeof(tmp), "%s", path);
    n = strlen(tmp);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            mkdir(tmp, 0755);
            tmp[i] = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void record_load(void) {
    FILE *f = fopen(g_record_path, "r");
    g_record = 0;
    if (!f) return;
    if (fscanf(f, "%d", &g_record) != 1) g_record = 0;
    fclose(f);
}

static void record_save(int score) {
    FILE *f;
    if (score <= g_record) return;
    g_record = score;
    f = fopen(g_record_path, "w");
    if (!f) return;
    fprintf(f, "%d\n", g_record);
    fclose(f);
}

static void audio_cb(void *userdata, Uint8 *stream, int len) {
    PgGame *g = (PgGame *)userdata;
    int frames = len / (int)(2 * sizeof(float));
    if (!g || pg_audio_read(g, (float *)stream, frames) < frames) memset(stream, 0, (size_t)len);
    else {
        pg_clip_mix((float *)stream, frames, 48000, g);
        pg_sfx_mix((float *)stream, frames, 48000, g);
        pg_limiter_mix((float *)stream, frames);
    }
}

int main(int argc, char **argv) {
    SDL_Window *win;
    SDL_GLContext ctx;
    SDL_AudioSpec want;
    PgNibbles nib;
    PgGame *audio_game;
    int running = 1, w = 1280, h = 720, frames = 0, max_frames = 0, paused = 0, audio_ok = 0;
    int noaudio = 0, skip_intro = 0, i;
    const char *shot = NULL;
    Uint32 tprev;
    char dir[512], title[160];
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) max_frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--noaudio")) noaudio = 1;
        else if (!strcmp(argv[i], "--play")) skip_intro = 1;
        else if (!strcmp(argv[i], "--help")) {
            printf("Nibbles 3D Linux — Krackhead Productions\n  --frames N --screenshot f.bmp --noaudio\n");
            return 0;
        }
    }

    if (xdg && xdg[0]) snprintf(dir, sizeof(dir), "%s/krackhead/nibbles3d", xdg);
    else if (home && home[0]) snprintf(dir, sizeof(dir), "%s/.config/krackhead/nibbles3d", home);
    else snprintf(dir, sizeof(dir), "/tmp/krackhead-nibbles3d");
    mkdir_p(dir);
    snprintf(g_record_path, sizeof(g_record_path), "%s/record.txt", dir);
    record_load();

    SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland,x11");
    SDL_SetHint(SDL_HINT_APP_NAME, "Nibbles 3D");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init : %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    win = SDL_CreateWindow("Nibbles 3D — Krackhead Productions", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                           SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) {
        fprintf(stderr, "fenêtre : %s\n", SDL_GetError());
        return 1;
    }
    ctx = SDL_GL_CreateContext(win);
    if (!ctx || !init_gl()) {
        fprintf(stderr, "OpenGL 3.3 indisponible\n");
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(win, &w, &h);

    audio_game = pg_game_create(0x4E494232u);
    /* SDL est déjà initialisé plus haut. Charger les clips avant d'ouvrir
     * le périphérique, pour que le callback ne mixe pas à vide. */
    pg_clip_boot();
    pg_sfx_attach(audio_game);
    pg_sfx_boot();
    if (!noaudio) {
        SDL_zero(want);
        want.freq = 48000;
        want.format = AUDIO_F32SYS;
        want.channels = 2;
        want.samples = 1024;
        want.callback = audio_cb;
        want.userdata = audio_game;
        if (SDL_OpenAudio(&want, NULL) == 0) {
            SDL_PauseAudio(0);
            audio_ok = 1;
        }
    }
    pg_nibbles_init(&nib, 0x02271948u);
    pg_nibbles_start(&nib, (uint32_t)SDL_GetTicks() ^ 0x02270227u);
    if (audio_ok) pg_audio_nibbles(audio_game, PG_AUD_NIB_INTRO);
    if (skip_intro) {
        nib.phase = PG_NIB_PLAY;
        nib.intro_u = 1.0f;
        nib.possessed = 1.0f;
        nib.phase_sec = 0.0f;
    }
    tprev = SDL_GetTicks();

    while (running) {
        SDL_Event e;
        Uint32 now = SDL_GetTicks();
        float dt = (now - tprev) / 1000.0f;
        int prev_phase = nib.phase;
        int prev_score = nib.score;
        int prev_paused = paused;
        int prev_record = g_record;
        int prev_hx = nib.sx[0], prev_hy = nib.sy[0];
        if (dt > 0.05f) dt = 0.05f;
        tprev = now;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
                SDL_GL_GetDrawableSize(win, &w, &h);
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Scancode sc = e.key.keysym.scancode;
                if (sc == SDL_SCANCODE_ESCAPE) {
                    if (nib.phase == PG_NIB_GAME_OVER) running = 0;
                    else paused = !paused;
                } else if (sc == SDL_SCANCODE_P) paused = !paused;
                else if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) pg_nibbles_set_dir(&nib, PG_NIB_DIR_UP);
                else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) pg_nibbles_set_dir(&nib, PG_NIB_DIR_DOWN);
                else if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_A) pg_nibbles_set_dir(&nib, PG_NIB_DIR_LEFT);
                else if (sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_D) pg_nibbles_set_dir(&nib, PG_NIB_DIR_RIGHT);
                else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE) {
                    if (nib.phase == PG_NIB_GAME_OVER) pg_nibbles_start(&nib, (uint32_t)now ^ 0x51u);
                    else pg_nibbles_action(&nib);
                    paused = 0;
                } else if (sc == SDL_SCANCODE_F11) {
                    Uint32 flags = SDL_GetWindowFlags(win);
                    SDL_SetWindowFullscreen(win, (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
            }
        }
        if (!paused) pg_nibbles_tick(&nib, dt);
        if (!paused && nib.phase == PG_NIB_PLAY && (nib.sx[0] != prev_hx || nib.sy[0] != prev_hy))
            pg_sfx_snake_step();
        if (nib.score > prev_score) pg_audio_nibbles(audio_game, PG_AUD_NIB_EAT);
        if (nib.phase == PG_NIB_LEVEL_CLEAR && prev_phase != PG_NIB_LEVEL_CLEAR)
            pg_audio_nibbles(audio_game, PG_AUD_NIB_LEVEL);
        if ((nib.phase == PG_NIB_DEAD || nib.phase == PG_NIB_GAME_OVER) &&
            prev_phase != PG_NIB_DEAD && prev_phase != PG_NIB_GAME_OVER)
            pg_audio_nibbles(audio_game, PG_AUD_NIB_DIE);
        if (!prev_paused && paused) pg_sfx_pause();
        if (nib.phase == PG_NIB_GAME_OVER) {
            record_save(nib.score);
            if (g_record > prev_record) pg_sfx_record();
            if (prev_phase != PG_NIB_GAME_OVER) pg_sfx_play("commun/game_over", 0.85f);
        }
        if (audio_ok && pg_audio_queued(audio_game) < 6000) pg_audio_render(audio_game, 48000, 2400);

        render_nibbles(&nib, w, h);
        draw_hud_text_fallback(w, h, &nib, paused);
        snprintf(title, sizeof(title),
                 "Nibbles 3D  score %d  vies %d  niveau %d  record %d%s%s  |  Krackhead Productions", nib.score,
                 nib.lives, nib.level, g_record, paused ? "  PAUSE" : "",
                 nib.phase == PG_NIB_INTRO ? "  INTRO" : (nib.phase == PG_NIB_GAME_OVER ? "  FIN" : ""));
        SDL_SetWindowTitle(win, title);
        if (shot && max_frames > 0 && frames + 1 >= max_frames) {
            /* capture BMP simple */
            unsigned char *pix = (unsigned char *)malloc((size_t)w * (size_t)h * 3);
            FILE *f;
            int x, y, stride = (w * 3 + 3) & ~3;
            unsigned char hdr[54];
            if (pix) {
                glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pix);
                f = fopen(shot, "wb");
                if (f) {
                    int size = 54 + stride * h;
                    memset(hdr, 0, 54);
                    hdr[0] = 'B';
                    hdr[1] = 'M';
                    hdr[2] = (unsigned char)size;
                    hdr[3] = (unsigned char)(size >> 8);
                    hdr[4] = (unsigned char)(size >> 16);
                    hdr[5] = (unsigned char)(size >> 24);
                    hdr[10] = 54;
                    hdr[14] = 40;
                    hdr[18] = (unsigned char)w;
                    hdr[19] = (unsigned char)(w >> 8);
                    hdr[22] = (unsigned char)h;
                    hdr[23] = (unsigned char)(h >> 8);
                    hdr[26] = 1;
                    hdr[28] = 24;
                    fwrite(hdr, 1, 54, f);
                    for (y = 0; y < h; y++) {
                        unsigned char row[4096 * 3 + 4];
                        memset(row, 0, (size_t)stride);
                        for (x = 0; x < w; x++) {
                            row[x * 3 + 0] = pix[(y * w + x) * 3 + 2];
                            row[x * 3 + 1] = pix[(y * w + x) * 3 + 1];
                            row[x * 3 + 2] = pix[(y * w + x) * 3 + 0];
                        }
                        fwrite(row, 1, (size_t)stride, f);
                    }
                    fclose(f);
                }
                free(pix);
            }
        }
        SDL_GL_SwapWindow(win);
        frames++;
        if (max_frames > 0 && frames >= max_frames) running = 0;
    }

    if (audio_ok) SDL_CloseAudio();
    pg_sfx_shutdown();
    pg_clip_shutdown();
    pg_game_destroy(audio_game);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
