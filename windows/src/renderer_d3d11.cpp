/* Client Windows — rendu D3D11 du cœur C.
 * Terrain, raquettes, balle et interface viennent de pong3d.h.
 * Pas de CUDA : nuanceurs simples, niveau de fonctionnalité 10.0.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wincodec.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "platform.h"
#include "pong3d.h"
#include "pg_commentateur.h"
#include "pg_joual.h"
#include "pg_nibbles.h"
#include "pg_succes.h"
#include "version.gen.h"
#include "win_render_internal.h"
#include "win_parity.h"
#include "../../core/src/pg_visual_parity.h"
#include "win_tour.h"

namespace {

constexpr int kUiMax = 65536;
constexpr int kHitMax = 96;
constexpr int kAtlasW = 1024;
constexpr int kAtlasH = 512;
constexpr int kAtlasCols = 16;
constexpr int kAtlasCell = 64;
/* ASCII 32..126 puis les accents français (minuscules puis capitales, ü/Ü inclus)
 * et les ligatures œ/Œ. */
constexpr uint32_t kFrAtlas[] = {
    0x00E9, 0x00E8, 0x00EA, 0x00E0, 0x00E2, 0x00E7, 0x00F4, 0x00FB,
    0x00EE, 0x00EF, 0x00EB, 0x00F9, 0x00FC, 0x00C9, 0x00C8, 0x00CA,
    0x00C0, 0x00C2, 0x00C7, 0x00D4, 0x00DB, 0x00CE, 0x00CF, 0x00CB,
    0x00D9, 0x00DC, 0x0153, 0x0152,
};
constexpr int kFrAtlasN = (int)(sizeof(kFrAtlas) / sizeof(kFrAtlas[0]));

int atlas_index(uint32_t cp) {
    if (cp >= 32 && cp <= 126) return (int)cp - 32;
    for (int i = 0; i < kFrAtlasN; i++)
        if (kFrAtlas[i] == cp) return 95 + i;
    return -1;
}

struct UiVert {
    float x, y, u, v, r, g, b, a;
};

struct MeshCB {
    float viewProj[16];
    float world[16];
    float color[4];
    float lightDir[4];
    float lightColor[4];
    float fog[4];
    float camera[4];
    float extra[4];
};

struct UiCB {
    float screen[4];
    float pad[12];
};

struct Rgba {
    float r, g, b, a;
};

struct Hit {
    int kind;
    int id;
    float x, y, w, h;
};

struct Part {
    float x, y, z, vx, vy, vz, life, maxl, r, g, b, s;
};

const char *kMeshHlsl =
    "cbuffer C : register(b0) {\n"
    "  float4x4 viewProj;\n"
    "  float4x4 world;\n"
    "  float4 color;\n"
    "  float4 lightDir;\n"
    "  float4 lightColor;\n"
    "  float4 fog;\n"
    "  float4 camera;\n"
    "  float4 extra;\n"
    "};\n"
    "Texture2D tex0 : register(t0);\n"
    "Texture2D texN : register(t1);\n"
    "Texture2D texR : register(t2);\n"
    "Texture2D texA : register(t3);\n"
    "Texture2D texM : register(t4);\n"
    "Texture2D texSky : register(t5);\n"
    "SamplerState smp0 : register(s0);\n"
    "struct Vin { float3 pos : POSITION; float3 nrm : NORMAL; };\n"
    "struct Vout { float4 pos : SV_Position; float3 nrm : TEXCOORD0; float3 wp : TEXCOORD1; float2 uv : TEXCOORD2; };\n"
    "float2 sky_uv(float3 d) {\n"
    "  return float2(atan2(d.z, d.x) * (0.5 / 3.14159265) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / 3.14159265);\n"
    "}\n"
    "Vout vs_main(Vin i) {\n"
    "  Vout o;\n"
    "  float4 wp = mul(world, float4(i.pos, 1));\n"
    "  o.pos = mul(viewProj, wp);\n"
    "  float3 sx = float3(length(world[0].xyz), length(world[1].xyz), length(world[2].xyz));\n"
    "  o.nrm = i.nrm / max(sx, float3(1e-4, 1e-4, 1e-4));\n"
    "  o.wp = wp.xyz;\n"
    "  float3 an = abs(i.nrm);\n"
    "  float2 boxUv = (an.y > 0.6) ? (i.pos.xz * sx.xz * 0.25) : ((an.x > 0.6) ? (i.pos.zy * sx.zy * 0.30) : (i.pos.xy * sx.xy * 0.30));\n"
    "  o.uv = boxUv + 0.5;\n"
    "  if (extra.x > 4.5) {\n"
    "    float3 lp = i.pos;\n"
    "    float llen = length(lp);\n"
    "    if (llen > 1e-4) lp /= llen;\n"
    "    o.uv = sky_uv(lp);\n"
    "  }\n"
    "  return o;\n"
    "}\n"
    "float4 ps_main(Vout i) : SV_Target {\n"
    "  if (extra.x > 4.5) {\n"
    "    float3 n = normalize(i.nrm);\n"
    "    float3 v = normalize(camera.xyz - i.wp);\n"
    "    float3 l = normalize(lightDir.xyz);\n"
    "    float ndl = saturate(dot(n, l));\n"
    "    float3 day = color.rgb;\n"
    "    float3 night = color.rgb * 0.18;\n"
    "    if (extra.y > 0.5) day = tex0.Sample(smp0, i.uv).rgb;\n"
    "    if (extra.z > 0.5) night = texN.Sample(smp0, i.uv).rgb;\n"
    "    float lit = smoothstep(-0.08, 0.28, ndl);\n"
    "    float3 col = lerp(night * 0.95, day, lit);\n"
    "    float fres = pow(1.0 - saturate(dot(n, v)), 2.4);\n"
    "    col += float3(0.28, 0.52, 0.95) * fres * 0.72;\n"
    "    return float4(saturate(col), color.a);\n"
    "  }\n"
    "  if (extra.x > 3.5) {\n"
    "    float3 d = normalize(i.wp - camera.xyz);\n"
    "    float3 sky = tex0.SampleLevel(smp0, sky_uv(d), 0).rgb;\n"
    "    return float4(saturate(sky * color.rgb), 1.0);\n"
    "  }\n"
    "  float nlen = length(i.nrm);\n"
    "  float3 n = (nlen > 1e-4) ? (i.nrm / nlen) : float3(0.0, 1.0, 0.0);\n"
    "  float3 v = normalize(camera.xyz - i.wp);\n"
    "  float3 l = normalize(lightDir.xyz);\n"
    "  float3 base = color.rgb;\n"
    "  float rough = 0.52;\n"
    "  float ao = 1.0;\n"
    "  float metal = 0.0;\n"
    "  float2 dx = ddx(i.uv);\n"
    "  float2 dy = ddy(i.uv);\n"
    "  if (extra.x > 0.5) {\n"
    "    if (extra.y > 0.5) {\n"
    "      float3 tc = tex0.SampleGrad(smp0, i.uv, dx, dy).rgb;\n"
    "      base = (extra.x < 1.5) ? lerp(tc, tc * base * 1.15, 0.22) : (base * tc * 1.2);\n"
    "    }\n"
    "    if (extra.z > 0.5) {\n"
    "      float3 tn = texN.SampleGrad(smp0, i.uv, dx, dy).xyz * 2.0 - 1.0;\n"
    "      n = normalize(n + tn * 0.32);\n"
    "    }\n"
    "    if (extra.w > 0.5) rough = clamp(texR.SampleGrad(smp0, i.uv, dx, dy).r, 0.08, 0.96);\n"
    "    if (extra.x > 1.5) metal = texM.SampleGrad(smp0, i.uv, dx, dy).r;\n"
    "    else ao = lerp(0.55, 1.0, texA.SampleGrad(smp0, i.uv, dx, dy).r);\n"
    "  }\n"
    "  float ndl = saturate(dot(n, l));\n"
    "  float3 h = normalize(l + v);\n"
    "  float shin = lerp(140.0, 10.0, rough);\n"
    "  float spec = pow(saturate(dot(n, h)), shin) * lerp(0.28, 0.85, metal + (1.0 - rough) * 0.5);\n"
    "  float fres = pow(1.0 - saturate(dot(n, v)), 3.0) * (0.14 + 0.50 * metal);\n"
    "  float3 ibl = texSky.SampleLevel(smp0, sky_uv(reflect(-v, n)), 0).rgb * (fres + 0.10 * (1.0 - rough));\n"
    "  float3 lit = base * lightColor.rgb * (lightDir.w * ao + ndl) + lightColor.rgb * spec + ibl;\n"
    "  lit += base * lightColor.w;\n"
    "  float dist = length(i.wp - camera.xyz);\n"
    "  float fk = saturate(1.0 - exp(-dist * fog.w));\n"
    "  lit = lerp(lit, fog.rgb, fk);\n"
    "  return float4(saturate(lit), color.a);\n"
    "}\n";

const char *kUiHlsl =
    "cbuffer U : register(b0) { float4 screen; float4 pad0; float4 pad1; float4 pad2; };\n"
    "Texture2D font : register(t0);\n"
    "SamplerState smp : register(s0);\n"
    "struct Vin { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR; };\n"
    "struct Vout { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR; };\n"
    "Vout ui_vs(Vin i) {\n"
    "  Vout o;\n"
    "  float x = i.pos.x / max(screen.x, 1.0) * 2.0 - 1.0;\n"
    "  float y = 1.0 - i.pos.y / max(screen.y, 1.0) * 2.0;\n"
    "  o.pos = float4(x, y, 0.0, 1.0);\n"
    "  o.uv = i.uv;\n"
    "  o.col = i.col;\n"
    "  return o;\n"
    "}\n"
    "float4 ui_ps(Vout i) : SV_Target {\n"
    "  float a = font.Sample(smp, i.uv).r;\n"
    "  return float4(i.col.rgb, i.col.a * a);\n"
    "}\n";

const char *kFlagHlsl =
    "cbuffer C : register(b0) {\n"
    "  float4x4 viewProj;\n"
    "  float4 camera;\n"
    "  float4 fog;\n"
    "};\n"
    "Texture2D atlas : register(t0);\n"
    "SamplerState smp : register(s0);\n"
    "struct Vin {\n"
    "  float3 pos : POSITION;\n"
    "  float2 uv : TEXCOORD0;\n"
    "  float4 m0 : TEXCOORD1;\n"
    "  float4 m1 : TEXCOORD2;\n"
    "  float4 m2 : TEXCOORD3;\n"
    "  float4 m3 : TEXCOORD4;\n"
    "  float4 uvRect : TEXCOORD5;\n"
    "};\n"
    "struct Vout { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 wp : TEXCOORD1; };\n"
    "Vout flag_vs(Vin i) {\n"
    "  Vout o;\n"
    "  float4x4 world = transpose(float4x4(i.m0, i.m1, i.m2, i.m3));\n"
    "  float4 wp = mul(world, float4(i.pos, 1));\n"
    "  o.pos = mul(viewProj, wp);\n"
    "  o.wp = wp.xyz;\n"
    "  o.uv = float2(lerp(i.uvRect.x, i.uvRect.z, i.uv.x), lerp(i.uvRect.w, i.uvRect.y, i.uv.y));\n"
    "  return o;\n"
    "}\n"
    "float4 flag_ps(Vout i) : SV_Target {\n"
    "  float4 t = atlas.Sample(smp, i.uv);\n"
    "  if (t.a < 0.02) discard;\n"
    "  float dist = length(i.wp - camera.xyz);\n"
    "  float fk = saturate(1.0 - exp(-fog.w * max(dist - 6.0, 0.0)));\n"
    "  float3 col = lerp(t.rgb, fog.rgb, fk);\n"
    "  return float4(col, t.a);\n"
    "}\n";

const char *key_name(int code) {
    switch (code) {
    case 0: return "A"; case 1: return "S"; case 2: return "D"; case 3: return "F";
    case 4: return "H"; case 5: return "G"; case 6: return "Z"; case 7: return "X";
    case 8: return "C"; case 9: return "V"; case 11: return "B"; case 12: return "Q";
    case 13: return "W"; case 14: return "E"; case 15: return "R"; case 16: return "Y";
    case 17: return "T"; case 18: return "1"; case 19: return "2"; case 20: return "3";
    case 21: return "4"; case 22: return "6"; case 23: return "5"; case 24: return "=";
    case 25: return "9"; case 26: return "7"; case 27: return "-"; case 28: return "8";
    case 29: return "0"; case 30: return "]"; case 31: return "O"; case 32: return "U";
    case 33: return "["; case 34: return "I"; case 35: return "P"; case 37: return "L";
    case 38: return "J"; case 39: return "'"; case 40: return "K"; case 41: return ";";
    case 42: return "\\"; case 43: return ","; case 44: return "/"; case 45: return "N";
    case 46: return "M"; case 47: return "."; case 50: return "`";
    case 36: return "Entree"; case 48: return "Tab"; case 49: return "Espace";
    case 51: return "Effacer"; case 53: return "Echap"; case 76: return "Entree pave";
    case 123: return "Fleche gauche"; case 124: return "Fleche droite";
    case 125: return "Fleche bas"; case 126: return "Fleche haut";
    case 115: return "Debut"; case 119: return "Fin";
    case 116: return "Page haut"; case 121: return "Page bas"; case 117: return "Suppr";
    case 122: return "F1"; case 120: return "F2"; case 99: return "F3"; case 118: return "F4";
    case 96: return "F5"; case 97: return "F6"; case 98: return "F7"; case 100: return "F8";
    case 101: return "F9"; case 109: return "F10"; case 103: return "F11"; case 111: return "F12";
    default: break;
    }
    return "Touche";
}

void store_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
void store_u16(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

int invert4(const float m[16], float out[16]) {
    float a[4][8];
    int r, c, k;
    for (c = 0; c < 4; c++) {
        for (r = 0; r < 4; r++) {
            a[r][c] = m[c * 4 + r];
            a[r][c + 4] = (r == c) ? 1.f : 0.f;
        }
    }
    for (c = 0; c < 4; c++) {
        int piv = c;
        float best = fabsf(a[c][c]);
        for (r = c + 1; r < 4; r++) {
            float v = fabsf(a[r][c]);
            if (v > best) { best = v; piv = r; }
        }
        if (best < 1e-8f) return 0;
        if (piv != c) {
            for (k = 0; k < 8; k++) {
                float t = a[c][k];
                a[c][k] = a[piv][k];
                a[piv][k] = t;
            }
        }
        float d = a[c][c];
        for (k = 0; k < 8; k++) a[c][k] /= d;
        for (r = 0; r < 4; r++) if (r != c) {
            float f = a[r][c];
            for (k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
        }
    }
    for (c = 0; c < 4; c++)
        for (r = 0; r < 4; r++)
            out[c * 4 + r] = a[r][c + 4];
    return 1;
}

void xform4(const float m[16], float x, float y, float z, float w, float o[4]) {
    for (int r = 0; r < 4; r++)
        o[r] = m[0 * 4 + r] * x + m[1 * 4 + r] * y + m[2 * 4 + r] * z + m[3 * 4 + r] * w;
}

Rgba rgb3(const float c[3], float a) { return Rgba{c[0], c[1], c[2], a}; }

float clampf(float v, float a, float b) {
    if (v < a) return a;
    if (v > b) return b;
    return v;
}

} /* namespace */

struct PgWinRenderer {
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    IDXGISwapChain *swap = nullptr;
    ID3D11RenderTargetView *rtv = nullptr;
    ID3D11Texture2D *depth = nullptr;
    ID3D11DepthStencilView *dsv = nullptr;
    ID3D11VertexShader *vsMesh = nullptr;
    ID3D11PixelShader *psMesh = nullptr;
    ID3D11VertexShader *vsUi = nullptr;
    ID3D11PixelShader *psUi = nullptr;
    ID3D11VertexShader *vsFlag = nullptr;
    ID3D11PixelShader *psFlag = nullptr;
    ID3D11InputLayout *ilMesh = nullptr;
    ID3D11InputLayout *ilUi = nullptr;
    ID3D11InputLayout *ilFlag = nullptr;
    ID3D11Buffer *flagVB = nullptr;
    ID3D11Buffer *flagIB = nullptr;
    ID3D11Buffer *flagCB = nullptr;
    ID3D11Texture2D *flagTex = nullptr;
    ID3D11ShaderResourceView *flagSRV = nullptr;
    int flagReady = 0;
    int flagCap = 0;
    std::vector<float> flagInst;
    float flagFog[4] = {0.04f, 0.05f, 0.10f, 0.031f};
    ID3D11Buffer *cube = nullptr;
    ID3D11Buffer *sphere = nullptr;
    ID3D11Buffer *cyl = nullptr;
    ID3D11Buffer *cone = nullptr;
    ID3D11Buffer *disc = nullptr;
    ID3D11Buffer *meshCB = nullptr;
    ID3D11Buffer *uiCB = nullptr;
    ID3D11Buffer *uiVB = nullptr;
    ID3D11BlendState *bsOpaque = nullptr;
    ID3D11BlendState *bsAlpha = nullptr;
    ID3D11DepthStencilState *dsWrite = nullptr;
    ID3D11DepthStencilState *dsRead = nullptr;
    ID3D11DepthStencilState *dsOff = nullptr;
    ID3D11RasterizerState *rsCull = nullptr;
    ID3D11RasterizerState *rsNone = nullptr;
    ID3D11Texture2D *font = nullptr;
    ID3D11ShaderResourceView *fontSRV = nullptr;
    ID3D11SamplerState *samp = nullptr;
    ID3D11Texture2D *staging = nullptr;
    int cubeN = 0;
    int sphereN = 0;
    int cylN = 0;
    int coneN = 0;
    int discN = 0;
    int curSkyIdx = 0;
    int vw = 0, vh = 0;
    int vsync = 1;
    int bgra = 0;
    int skip = 0;
    int quitOpen = 0, quitSel = 1, tourOpen = 0;
    float viewProj[16] = {};
    float ballFlash = 0;
    char note[160] = {};
    char lbStatus[160] = {};
    char version[80] = {};
    int gfxLevel = 2;
    wchar_t adapter[128] = {};
    std::vector<UiVert> ui;
    std::vector<Hit> hits;
    Part parts[96] = {};
    int partN = 0;
    uint32_t rng = 0x51A3C9u;
    float trail[28][3] = {};
    int trailN = 0;
    float ballRotX = 0, ballRotY = 0, ballRotZ = 0;
    int ballStripeIndex = 1; /* Rouge très pétant par défaut */
    ID3D11ShaderResourceView *courtSRV = nullptr;
    ID3D11ShaderResourceView *courtNrm = nullptr;
    ID3D11ShaderResourceView *courtRgh = nullptr;
    ID3D11ShaderResourceView *courtAo  = nullptr;
    ID3D11ShaderResourceView *metalSRV = nullptr;
    ID3D11ShaderResourceView *metalNrm = nullptr;
    ID3D11ShaderResourceView *metalRgh = nullptr;
    ID3D11ShaderResourceView *metalMet = nullptr;
    ID3D11ShaderResourceView *glassSRV = nullptr;
    ID3D11ShaderResourceView *glassNrm = nullptr;
    ID3D11ShaderResourceView *glassRgh = nullptr;
    ID3D11ShaderResourceView *glassMet = nullptr;
    ID3D11ShaderResourceView *skyCache[4] = {};
    ID3D11ShaderResourceView *planetSRV = nullptr;
    ID3D11ShaderResourceView *planetNight = nullptr;
    float liveFps = 0.f;
    ID3D11SamplerState *wrapSamp = nullptr;
    int courtKitLoaded = -1;
    int glassWorldLoaded = -1;
    int planetTried = 0;
    const void *curLights = nullptr;
    /* 0 : scène HDR, 1 à 5 : descente, 6 à 9 : remontée. */
    int bloomTW[10] = {}, bloomTH[10] = {};
    ID3D11Texture2D *bloomTex[10] = {};
    ID3D11RenderTargetView *bloomRTV[10] = {};
    ID3D11ShaderResourceView *bloomSRV[10] = {};
    ID3D11VertexShader *bloomVS = nullptr;
    ID3D11PixelShader *bloomPS = nullptr;
    ID3D11Buffer *bloomCB = nullptr;
    ID3D11SamplerState *bloomSamp = nullptr;
    int bloomW = 0, bloomH = 0;
    bool bloomFailed = false;
};

static const Rgba kBallStripeColors[7] = {
    {0.15f, 1.00f, 0.25f, 1.f}, /* Vert fluorescent */
    {1.00f, 0.08f, 0.08f, 1.f}, /* Rouge très pétant */
    {1.00f, 0.42f, 0.02f, 1.f}, /* Orange très pétant */
    {0.82f, 0.68f, 0.52f, 1.f}, /* Brun très très clair */
    {0.85f, 0.87f, 0.90f, 1.f}, /* Gris très très clair */
    {0.08f, 0.55f, 1.00f, 1.f}, /* Bleu très pétant */
    {1.00f, 0.92f, 0.06f, 1.f}, /* Jaune très pétant */
};

static char g_render_err[480];

static void set_render_err(const char *s) {
    std::snprintf(g_render_err, sizeof(g_render_err), "%s", s ? s : "");
    std::fprintf(stderr, "%s\n", g_render_err);
}

namespace {

template <class T>
void rel(T *&p) {
    if (p) { p->Release(); p = nullptr; }
}

int compile_shader(const char *src, const char *entry, const char *profile, ID3DBlob **blob) {
    ID3DBlob *err = nullptr;
    HRESULT hr = D3DCompile(src, strlen(src), entry, nullptr, nullptr, entry, profile,
                            0, 0, blob, &err);
    if (FAILED(hr)) {
        if (err) {
            std::fwrite(err->GetBufferPointer(), 1, err->GetBufferSize(), stderr);
            std::fputc('\n', stderr);
            err->Release();
        }
        char line[160];
        std::snprintf(line, sizeof(line), "D3DCompile %s %s a echoue (0x%08lx)", entry, profile, (unsigned long)hr);
        set_render_err(line);
        return 0;
    }
    if (err) err->Release();
    return 1;
}

int make_targets(PgWinRenderer *r, int w, int h) {
    ID3D11Texture2D *back = nullptr;
    HRESULT hr = r->swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&back);
    if (FAILED(hr) || !back) return 0;
    hr = r->dev->CreateRenderTargetView(back, nullptr, &r->rtv);
    back->Release();
    if (FAILED(hr)) return 0;

    D3D11_TEXTURE2D_DESC dd = {};
    dd.Width = (UINT)w;
    dd.Height = (UINT)h;
    dd.MipLevels = 1;
    dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = 1;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = r->dev->CreateTexture2D(&dd, nullptr, &r->depth);
    if (FAILED(hr)) return 0;
    D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
    dv.Format = dd.Format;
    dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    hr = r->dev->CreateDepthStencilView(r->depth, &dv, &r->dsv);
    if (FAILED(hr)) return 0;

    D3D11_VIEWPORT vp = {};
    vp.Width = (float)w;
    vp.Height = (float)h;
    vp.MaxDepth = 1.f;
    r->ctx->RSSetViewports(1, &vp);
    r->vw = w;
    r->vh = h;
    r->skip = 0;
    return 1;
}

void push_vert(PgWinRenderer *r, float x, float y, float u, float v, Rgba c) {
    if ((int)r->ui.size() >= kUiMax) return;
    r->ui.push_back(UiVert{x, y, u, v, c.r, c.g, c.b, c.a});
}

void quad(PgWinRenderer *r, float x, float y, float w, float h,
          float u0, float v0, float u1, float v1, Rgba c) {
    push_vert(r, x, y, u0, v0, c);
    push_vert(r, x + w, y, u1, v0, c);
    push_vert(r, x + w, y + h, u1, v1, c);
    push_vert(r, x, y, u0, v0, c);
    push_vert(r, x + w, y + h, u1, v1, c);
    push_vert(r, x, y + h, u0, v1, c);
}

void solid(PgWinRenderer *r, float x, float y, float w, float h, Rgba c) {
    float u = ((float)kAtlasW - 0.5f) / (float)kAtlasW;
    float v = ((float)kAtlasH - 0.5f) / (float)kAtlasH;
    quad(r, x, y, w, h, u, v, u, v, c);
}

void frame_box(PgWinRenderer *r, float x, float y, float w, float h, Rgba fill, Rgba border, float t) {
    solid(r, x, y, w, h, fill);
    solid(r, x, y, w, t, border);
    solid(r, x, y + h - t, w, t, border);
    solid(r, x, y, t, h, border);
    solid(r, x + w - t, y, t, h, border);
}

void add_hit(PgWinRenderer *r, int kind, int id, float x, float y, float w, float h) {
    if ((int)r->hits.size() >= kHitMax) return;
    r->hits.push_back(Hit{kind, id, x, y, w, h});
}

float measure(const char *s, float size) {
    float w = 0, line = 0;
    const char *p = s ? s : "";
    uint32_t cp;
    while ((cp = pg_utf8_next(&p)) != 0) {
        if (cp == '\n') {
            if (line > w) w = line;
            line = 0;
            continue;
        }
        line += size * 0.75f;
    }
    return line > w ? line : w;
}

void text_at(PgWinRenderer *r, float x, float y, float size, const char *s, Rgba c) {
    if (!s) return;
    float x0 = x;
    const char *p = s;
    uint32_t cp;
    while ((cp = pg_utf8_next(&p)) != 0) {
        if (cp == '\n') { y += size * 1.15f; x = x0; continue; }
        uint32_t draw = cp;
        /* ASCII, y compris a..z, et accents français : cellule d'atlas dédiée.
         * Pas de repli de casse : DrawTextW a déjà rasterisé les minuscules.
         * pg_glyph_fold conserve les accents dessinés ; le dernier recours
         * est la lettre de base, jamais un octet UTF-8 ni une case vide. */
        int idx = atlas_index(cp);
        if (idx < 0) {
            draw = pg_glyph_fold(cp);
            idx = atlas_index(draw);
            if (idx < 0) {
                draw = '?';
                idx = (int)draw - 32;
            }
        }
        if (draw != ' ') {
            int col = idx % kAtlasCols;
            int row = idx / kAtlasCols;
            float u0 = (col * kAtlasCell + 6) / (float)kAtlasW;
            float v0 = (row * kAtlasCell + 4) / (float)kAtlasH;
            float u1 = (col * kAtlasCell + 54) / (float)kAtlasW;
            float v1 = (row * kAtlasCell + 60) / (float)kAtlasH;
            quad(r, x, y, size * 0.78f, size * 1.02f, u0, v0, u1, v1, c);
        }
        x += size * 0.75f;
    }
}

void text_c(PgWinRenderer *r, float cx, float y, float size, const char *s, Rgba c) {
    float w = measure(s, size);
    text_at(r, cx - w * 0.5f, y, size, s, c);
}

void text_r(PgWinRenderer *r, float rx, float y, float size, const char *s, Rgba c) {
    float w = measure(s, size);
    text_at(r, rx - w, y, size, s, c);
}

void draw_block(PgWinRenderer *r, float x, float y, float size, const char *s, Rgba col, int cols, int maxLines) {
    char line[192];
    int n = 0, lines = 0;
    const char *p = s ? s : "";
    if (cols > 180) cols = 180;
    if (cols < 8) cols = 8;
    while (*p && lines < maxLines) {
        unsigned char ch = (unsigned char)*p;
        int brk = (ch == '\n') || (n >= cols);
        if (!brk) { line[n++] = (char)ch; p++; continue; }
        int cut = n;
        if (ch != '\n') {
            int sp = n;
            while (sp > 8 && line[sp - 1] != ' ') sp--;
            if (sp > 8 && line[sp - 1] == ' ') {
                cut = sp - 1;
                p -= (n - sp);
            } else {
                while (cut > 0 && ((unsigned char)line[cut - 1] & 0xC0) == 0x80) cut--;
                if (cut < n) p -= (n - cut);
            }
        }
        line[cut] = 0;
        text_at(r, x, y + lines * size * 1.2f, size, line, col);
        lines++;
        n = 0;
        if (ch == '\n') p++;
    }
    if (n && lines < maxLines) {
        line[n] = 0;
        text_at(r, x, y + lines * size * 1.2f, size, line, col);
    }
}

void format_bind(PgGame *g, int action, char *out, int cap) {
    int n = 0, s;
    if (cap < 2) return;
    out[0] = 0;
    for (s = 0; s < PG_BIND_SLOTS; s++) {
        int k = pg_bind_get(g, action, s);
        const char *nm;
        int L;
        if (k == (int)PG_KEYCODE_NONE || k < 0) continue;
        nm = key_name(k);
        L = (int)std::strlen(nm);
        if (n && n + 3 < cap) {
            std::memcpy(out + n, " / ", 3);
            n += 3;
        }
        if (n + L >= cap) break;
        std::memcpy(out + n, nm, (size_t)L);
        n += L;
        out[n] = 0;
    }
    if (!out[0]) std::snprintf(out, (size_t)cap, "-");
}

struct LightPack {
    float lightDir[4];
    float lightColor[4];
    float fog[4];
    float camera[4];
};

void draw_lit(PgWinRenderer *r, const LightPack *L, ID3D11Buffer *vb, int count,
              const float world[16], Rgba c, float glow, int alpha, int matKind = WIN_MAT_FLAT) {
    MeshCB cb;
    UINT stride = (UINT)sizeof(PgVert), offset = 0;
    std::memset(&cb, 0, sizeof(cb));
    std::memcpy(cb.viewProj, r->viewProj, sizeof(cb.viewProj));
    std::memcpy(cb.world, world, sizeof(cb.world));
    cb.color[0] = c.r; cb.color[1] = c.g; cb.color[2] = c.b; cb.color[3] = c.a;
    std::memcpy(cb.lightDir, L->lightDir, sizeof(cb.lightDir));
    std::memcpy(cb.lightColor, L->lightColor, sizeof(cb.lightColor));
    cb.lightColor[3] = glow;
    std::memcpy(cb.fog, L->fog, sizeof(cb.fog));
    std::memcpy(cb.camera, L->camera, sizeof(cb.camera));
    ID3D11ShaderResourceView *srvs[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, r->skyCache[r->curSkyIdx]};
    if (matKind == WIN_MAT_COURT && r->courtSRV) {
        srvs[0] = r->courtSRV; srvs[1] = r->courtNrm; srvs[2] = r->courtRgh; srvs[3] = r->courtAo;
        cb.extra[0] = 1.f;
    } else if (matKind == WIN_MAT_METAL && r->metalSRV) {
        srvs[0] = r->metalSRV; srvs[1] = r->metalNrm; srvs[2] = r->metalRgh; srvs[4] = r->metalMet;
        cb.extra[0] = 2.f;
    } else if (matKind == WIN_MAT_GLASS && r->glassSRV) {
        srvs[0] = r->glassSRV; srvs[1] = r->glassNrm; srvs[2] = r->glassRgh; srvs[4] = r->glassMet;
        cb.extra[0] = 3.f;
    } else if (matKind == WIN_MAT_PLANET) {
        srvs[0] = r->planetSRV;
        srvs[1] = r->planetNight;
        cb.extra[0] = 5.f;
    } else if (matKind == WIN_MAT_SKY && r->skyCache[0]) {
        /* bound directly in frame */
    }
    cb.extra[1] = srvs[0] ? 1.f : 0.f;
    cb.extra[2] = srvs[1] ? 1.f : 0.f;
    cb.extra[3] = srvs[2] ? 1.f : 0.f;
    r->ctx->UpdateSubresource(r->meshCB, 0, nullptr, &cb, 0, 0);
    if (r->wrapSamp) {
        r->ctx->PSSetShaderResources(0, 6, srvs);
        r->ctx->PSSetSamplers(0, 1, &r->wrapSamp);
    }
    r->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (matKind == WIN_MAT_SKY) {
        r->ctx->RSSetState(r->rsNone);
        r->ctx->OMSetBlendState(r->bsOpaque, nullptr, 0xFFFFFFFFu);
        r->ctx->OMSetDepthStencilState(r->dsOff, 0);
    } else {
        r->ctx->RSSetState(r->rsCull);
        r->ctx->OMSetBlendState(alpha ? r->bsAlpha : r->bsOpaque, nullptr, 0xFFFFFFFFu);
        r->ctx->OMSetDepthStencilState(alpha ? r->dsRead : r->dsWrite, 0);
    }
    r->ctx->Draw((UINT)count, 0);
    if (matKind == WIN_MAT_SKY) r->ctx->RSSetState(r->rsCull);
}

static const wchar_t *court_kit_name(int kit) {
    switch (kit) {
    case 0: case 10: case 11: case 17: case 21: case 24: return L"asphalte-piste";
    case 2: case 4: case 13: case 16: case 20: return L"piste-bleue";
    case 1: case 8: case 9: case 12: return L"caoutchouc-gym";
    default: return L"parquet-gymnase";
    }
}

static const wchar_t *metal_kit_name(int kit) {
    switch (kit) {
    case 2: case 4: case 8: case 14: case 15: return L"alu-brosse";
    case 0: case 10: case 11: case 13: case 17: return L"acier-brosse";
    default: return L"acier-brosse-argent";
    }
}

static const wchar_t *glass_kit_name(int world, int kit) {
    if (world == 4 || kit == 4 || kit == 16) return L"onyx";
    if (world == 0 || world == 1 || kit == 0 || kit == 10 || kit == 13) return L"verre-nuit";
    return L"facade-verre";
}

static int arena_hdri_idx(int kit) {
    switch (kit) {
    case 0: case 2: case 7: case 19: case 21: return 2;
    case 3: case 4: case 9: case 12: case 16: return 3;
    case 1: case 10: case 11: case 13: case 17: return 0;
    default: return 1;
    }
}

static int intro_hdri_idx(int shot) {
    switch (shot) {
    case 0: case 18: case 19: case 8: return 0;
    case 1: case 4: case 12: return 1;
    case 3: case 5: case 11: return 2;
    case 6: case 14: case 17: return 3;
    default: return (shot % 2 == 0) ? 3 : 1;
    }
}

static const wchar_t *kHdriNames[4] = {
    L"hdri-lutte", L"hdri-stade", L"hdri-orlando", L"hdri-cirque"
};

static int asset_file_exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static int resolve_asset_path(const wchar_t *relPath, wchar_t *out, int cap) {
    wchar_t exe[MAX_PATH], cand[MAX_PATH], cwd[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t *sl = wcsrchr(exe, L'\\');
    if (sl) *sl = 0;
    _snwprintf(cand, MAX_PATH, L"%ls\\%ls", exe, relPath);
    cand[MAX_PATH - 1] = 0;
    if (asset_file_exists(cand)) {
        wcsncpy(out, cand, (size_t)cap);
        out[cap - 1] = 0;
        return 1;
    }
    if (GetCurrentDirectoryW(MAX_PATH, cwd) && cwd[0]) {
        _snwprintf(cand, MAX_PATH, L"%ls\\%ls", cwd, relPath);
        cand[MAX_PATH - 1] = 0;
        if (asset_file_exists(cand)) {
            wcsncpy(out, cand, (size_t)cap);
            out[cap - 1] = 0;
            return 1;
        }
    }
    /* windows/build/bin → remonter jusqu'à la racine du dépôt. */
    wchar_t walk[MAX_PATH];
    wcsncpy(walk, exe, MAX_PATH);
    walk[MAX_PATH - 1] = 0;
    for (int up = 0; up < 6; up++) {
        wchar_t *cut = wcsrchr(walk, L'\\');
        if (!cut) break;
        *cut = 0;
        _snwprintf(cand, MAX_PATH, L"%ls\\%ls", walk, relPath);
        cand[MAX_PATH - 1] = 0;
        if (asset_file_exists(cand)) {
            wcsncpy(out, cand, (size_t)cap);
            out[cap - 1] = 0;
            return 1;
        }
    }
    wcsncpy(out, relPath, (size_t)cap);
    out[cap - 1] = 0;
    return 0;
}

static ID3D11ShaderResourceView *load_wic_srv(ID3D11Device *dev, ID3D11DeviceContext *ctx, const wchar_t *relPath) {
    wchar_t path[MAX_PATH];
    resolve_asset_path(relPath, path, MAX_PATH);
    IWICImagingFactory *fac = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IWICImagingFactory), (void **)&fac)) || !fac) return nullptr;
    IWICBitmapDecoder *dec = nullptr;
    IWICBitmapFrameDecode *frm = nullptr;
    IWICFormatConverter *conv = nullptr;
    ID3D11Texture2D *tex = nullptr;
    ID3D11ShaderResourceView *srv = nullptr;
    if (SUCCEEDED(fac->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frm)) &&
        SUCCEEDED(fac->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(frm, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        if (w > 0 && h > 0 && w <= 4096 && h <= 4096) {
            std::vector<uint8_t> px((size_t)w * (size_t)h * 4);
            if (SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data()))) {
                D3D11_TEXTURE2D_DESC td = {};
                td.Width = w; td.Height = h; td.MipLevels = 0; td.ArraySize = 1;
                td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                td.SampleDesc.Count = 1;
                td.Usage = D3D11_USAGE_DEFAULT;
                td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                if (SUCCEEDED(dev->CreateTexture2D(&td, nullptr, &tex)) && tex) {
                    ctx->UpdateSubresource(tex, 0, nullptr, px.data(), w * 4, 0);
                    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
                    srvd.Format = td.Format;
                    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
                    srvd.Texture2D.MostDetailedMip = 0;
                    srvd.Texture2D.MipLevels = (UINT)-1;
                    if (SUCCEEDED(dev->CreateShaderResourceView(tex, &srvd, &srv)) && srv)
                        ctx->GenerateMips(srv);
                }
            }
        }
    }
    rel(tex); rel(conv); rel(frm); rel(dec); rel(fac);
    return srv;
}

static ID3D11ShaderResourceView *load_cc0_part(ID3D11Device *dev, ID3D11DeviceContext *ctx, const wchar_t *pack, const wchar_t *file) {
    wchar_t relp[180];
    _snwprintf(relp, 180, L"assets\\textures-cc0\\%ls\\%ls.jpg", pack, file);
    relp[179] = 0;
    return load_wic_srv(dev, ctx, relp);
}

static void push_tri(std::vector<PgVert> &v,
                     float x0, float y0, float z0, float nx0, float ny0, float nz0,
                     float x1, float y1, float z1, float nx1, float ny1, float nz1,
                     float x2, float y2, float z2, float nx2, float ny2, float nz2) {
    PgVert a = {x0, y0, z0, nx0, ny0, nz0};
    PgVert b = {x1, y1, z1, nx1, ny1, nz1};
    PgVert c = {x2, y2, z2, nx2, ny2, nz2};
    v.push_back(a); v.push_back(b); v.push_back(c);
}

static ID3D11Buffer *make_vb(ID3D11Device *dev, const std::vector<PgVert> &v, int *outN) {
    D3D11_BUFFER_DESC bd = {};
    D3D11_SUBRESOURCE_DATA init = {};
    ID3D11Buffer *buf = nullptr;
    bd.ByteWidth = (UINT)(v.size() * sizeof(PgVert));
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    init.pSysMem = v.data();
    if (SUCCEEDED(dev->CreateBuffer(&bd, &init, &buf))) *outN = (int)v.size();
    return buf;
}

static void build_cyl_mesh(std::vector<PgVert> &v, int segs, int isCone) {
    const float twoPi = 6.2831853f;
    for (int i = 0; i < segs; i++) {
        float a0 = twoPi * (float)i / (float)segs;
        float a1 = twoPi * (float)(i + 1) / (float)segs;
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        float r0 = 0.5f;
        if (isCone) {
            float am = 0.5f * (a0 + a1);
            push_tri(v, c1 * r0, -0.5f, s1 * r0, c1, 0.45f, s1,
                        c0 * r0, -0.5f, s0 * r0, c0, 0.45f, s0,
                        0.f,      0.5f, 0.f,     cosf(am), 0.45f, sinf(am));
        } else {
            push_tri(v, c1 * r0, -0.5f, s1 * r0, c1, 0.f, s1,
                        c0 * r0, -0.5f, s0 * r0, c0, 0.f, s0,
                        c0 * r0,  0.5f, s0 * r0, c0, 0.f, s0);
            push_tri(v, c1 * r0, -0.5f, s1 * r0, c1, 0.f, s1,
                        c0 * r0,  0.5f, s0 * r0, c0, 0.f, s0,
                        c1 * r0,  0.5f, s1 * r0, c1, 0.f, s1);
            push_tri(v, 0.f, 0.5f, 0.f, 0.f, 1.f, 0.f,
                        c1 * r0, 0.5f, s1 * r0, 0.f, 1.f, 0.f,
                        c0 * r0, 0.5f, s0 * r0, 0.f, 1.f, 0.f);
        }
        push_tri(v, 0.f, -0.5f, 0.f, 0.f, -1.f, 0.f,
                    c0 * r0, -0.5f, s0 * r0, 0.f, -1.f, 0.f,
                    c1 * r0, -0.5f, s1 * r0, 0.f, -1.f, 0.f);
    }
}

static void cb_cyl_trs(void *vr, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       float cr, float cg, float cb, float ca,
                       float glow, int alpha, int matKind) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_lit(r, (const LightPack *)r->curLights, r->cyl, r->cylN, m, Rgba{cr, cg, cb, ca}, glow, alpha, matKind);
}

static void cb_cone_trs(void *vr, float x, float y, float z,
                        float rx, float ry, float rz,
                        float sx, float sy, float sz,
                        float cr, float cg, float cb, float ca,
                        float glow, int alpha, int matKind) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_lit(r, (const LightPack *)r->curLights, r->cone, r->coneN, m, Rgba{cr, cg, cb, ca}, glow, alpha, matKind);
}

static void cb_disc_trs(void *vr, float x, float y, float z,
                        float rx, float ry, float rz,
                        float sx, float sy, float sz,
                        float cr, float cg, float cb, float ca,
                        float glow, int alpha, int matKind) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_lit(r, (const LightPack *)r->curLights, r->disc, r->discN, m, Rgba{cr, cg, cb, ca}, glow, alpha, matKind);
}

static void cb_box_trs(void *vr, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       float cr, float cg, float cb, float ca,
                       float glow, int alpha, int matKind) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_lit(r, (const LightPack *)r->curLights, r->cube, r->cubeN, m, Rgba{cr, cg, cb, ca}, glow, alpha, matKind);
}

struct FlagCB {
    float viewProj[16];
    float camera[4];
    float fog[4];
};

struct FlagVert {
    float x, y, z, u, v;
};

struct FlagInst {
    float world[16];
    float uv[4];
};

static int ensure_flag_atlas(PgWinRenderer *r) {
    if (r->flagReady > 0) return 1;
    if (r->flagReady < 0) return 0;
    int aw = 0, ah = 0;
    const unsigned char *rgba = nullptr;
    if (!pg_flag_atlas(&aw, &ah, &rgba) || !rgba || aw < 1 || ah < 1) {
        pg_flag_copy_free(rgba);
        r->flagReady = -1;
        return 0;
    }
    D3D11_TEXTURE2D_DESC td = {};
    D3D11_SUBRESOURCE_DATA init = {};
    td.Width = (UINT)aw;
    td.Height = (UINT)ah;
    td.MipLevels = 0;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if (FAILED(r->dev->CreateTexture2D(&td, nullptr, &r->flagTex)) || !r->flagTex) {
        pg_flag_copy_free(rgba);
        r->flagReady = -1;
        return 0;
    }
    r->ctx->UpdateSubresource(r->flagTex, 0, nullptr, rgba, (UINT)aw * 4u, 0);
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
        srvd.Format = td.Format;
        srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvd.Texture2D.MostDetailedMip = 0;
        srvd.Texture2D.MipLevels = (UINT)-1;
        if (FAILED(r->dev->CreateShaderResourceView(r->flagTex, &srvd, &r->flagSRV)) || !r->flagSRV) {
            pg_flag_copy_free(rgba);
            r->flagReady = -1;
            return 0;
        }
        r->ctx->GenerateMips(r->flagSRV);
    }
    (void)init;
    pg_flag_copy_free(rgba);
    pg_flag_atlas_release();
    r->flagReady = 1;
    return 1;
}

static void enqueue_flag_quad(PgWinRenderer *r, float x, float y, float z,
                              float sx, float sy, float sz, float yaw, int noc) {
    FlagInst inst;
    if (!r || !ensure_flag_atlas(r)) return;
    if (!pg_flag_uv(noc, inst.uv)) return;
    pg_mat4_trs(inst.world, x, y, z, 0.f, yaw, 0.f, sx, sy, sz);
    r->flagInst.insert(r->flagInst.end(), inst.world, inst.world + 16);
    r->flagInst.insert(r->flagInst.end(), inst.uv, inst.uv + 4);
}

static int ensure_flag_instances(PgWinRenderer *r, int n) {
    if (n <= r->flagCap && r->flagIB) return 1;
    int cap = r->flagCap > 0 ? r->flagCap : 64;
    while (cap < n) cap *= 2;
    rel(r->flagIB);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = (UINT)(sizeof(FlagInst) * (size_t)cap);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(r->dev->CreateBuffer(&bd, nullptr, &r->flagIB)) || !r->flagIB) {
        r->flagCap = 0;
        return 0;
    }
    r->flagCap = cap;
    return 1;
}

static void flush_flags(PgWinRenderer *r) {
    int n;
    if (!r) return;
    n = (int)(r->flagInst.size() / 20u);
    if (n <= 0 || !r->vsFlag || !r->psFlag || !r->ilFlag || !r->flagVB || !r->flagCB) {
        r->flagInst.clear();
        return;
    }
    if (!ensure_flag_atlas(r) || !ensure_flag_instances(r, n)) {
        r->flagInst.clear();
        return;
    }
    D3D11_MAPPED_SUBRESOURCE map = {};
    if (FAILED(r->ctx->Map(r->flagIB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map)) || !map.pData) {
        r->flagInst.clear();
        return;
    }
    std::memcpy(map.pData, r->flagInst.data(), sizeof(float) * (size_t)n * 20u);
    r->ctx->Unmap(r->flagIB, 0);

    FlagCB cb;
    const LightPack *L = (const LightPack *)r->curLights;
    std::memset(&cb, 0, sizeof(cb));
    std::memcpy(cb.viewProj, r->viewProj, sizeof(cb.viewProj));
    if (L) {
        std::memcpy(cb.camera, L->camera, sizeof(cb.camera));
        std::memcpy(cb.fog, r->flagFog, sizeof(cb.fog));
    }
    r->ctx->UpdateSubresource(r->flagCB, 0, nullptr, &cb, 0, 0);

    UINT strides[2] = {(UINT)sizeof(FlagVert), (UINT)sizeof(FlagInst)};
    UINT offsets[2] = {0, 0};
    ID3D11Buffer *vbs[2] = {r->flagVB, r->flagIB};
    r->ctx->IASetInputLayout(r->ilFlag);
    r->ctx->IASetVertexBuffers(0, 2, vbs, strides, offsets);
    r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r->ctx->VSSetShader(r->vsFlag, nullptr, 0);
    r->ctx->PSSetShader(r->psFlag, nullptr, 0);
    r->ctx->VSSetConstantBuffers(0, 1, &r->flagCB);
    r->ctx->PSSetConstantBuffers(0, 1, &r->flagCB);
    r->ctx->PSSetShaderResources(0, 1, &r->flagSRV);
    r->ctx->PSSetSamplers(0, 1, &r->samp);
    r->ctx->RSSetState(r->rsNone);
    r->ctx->OMSetBlendState(r->bsAlpha, nullptr, 0xFFFFFFFFu);
    r->ctx->OMSetDepthStencilState(r->dsWrite, 0);
    r->ctx->DrawInstanced(6, (UINT)n, 0, 0);
    r->ctx->IASetInputLayout(r->ilMesh);
    r->ctx->VSSetShader(r->vsMesh, nullptr, 0);
    r->ctx->PSSetShader(r->psMesh, nullptr, 0);
    r->ctx->VSSetConstantBuffers(0, 1, &r->meshCB);
    r->ctx->PSSetConstantBuffers(0, 1, &r->meshCB);
    r->ctx->RSSetState(r->rsCull);
    r->ctx->OMSetBlendState(r->bsOpaque, nullptr, 0xFFFFFFFFu);
    r->ctx->OMSetDepthStencilState(r->dsWrite, 0);
    r->flagInst.clear();
}

static int cb_flag_quad_draw(void *vr, float x, float y, float z,
                             float sx, float sy, float sz, float yaw, int noc) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    if (!r || !ensure_flag_atlas(r)) return 0;
    enqueue_flag_quad(r, x, y, z, sx, sy, sz, yaw, noc);
    return r->flagReady == 1;
}

static void cb_sphere_trs(void *vr, float x, float y, float z,
                          float rx, float ry, float rz,
                          float sx, float sy, float sz,
                          float cr, float cg, float cb, float ca,
                          float glow, int alpha, int matKind) {
    PgWinRenderer *r = (PgWinRenderer *)vr;
    float m[16];
    pg_mat4_trs(m, x, y, z, rx, ry, rz, sx, sy, sz);
    draw_lit(r, (const LightPack *)r->curLights, r->sphere, r->sphereN, m, Rgba{cr, cg, cb, ca}, glow, alpha, matKind);
}

void box_at(PgWinRenderer *r, const LightPack *L, float x, float y, float z,
            float sx, float sy, float sz, Rgba c, float glow, int alpha) {
    float m[16];
    pg_mat4_trs(m, x, y, z, 0, 0, 0, sx, sy, sz);
    draw_lit(r, L, r->cube, r->cubeN, m, c, glow, alpha);
}

void sphere_at(PgWinRenderer *r, const LightPack *L, float x, float y, float z, float rad, Rgba c, float glow, int alpha) {
    float m[16];
    float d = rad * 2.f;
    pg_mat4_trs(m, x, y, z, 0, 0, 0, d, d, d);
    draw_lit(r, L, r->sphere, r->sphereN, m, c, glow, alpha);
}

void step_parts(PgWinRenderer *r, float dt) {
    int i, w = 0;
    if (dt < 0) dt = 0;
    if (dt > 0.05f) dt = 0.05f;
    for (i = 0; i < r->partN; i++) {
        Part p = r->parts[i];
        p.life -= dt;
        if (p.life <= 0) continue;
        p.vy -= 4.5f * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.z += p.vz * dt;
        if (p.y < 0.05f) { p.y = 0.05f; p.vy = fabsf(p.vy) * 0.35f; }
        r->parts[w++] = p;
    }
    r->partN = w;
    if (r->ballFlash > 0) {
        r->ballFlash -= dt * 3.5f;
        if (r->ballFlash < 0) r->ballFlash = 0;
    }
}

float rnd(PgWinRenderer *r) {
    r->rng = r->rng * 1664525u + 1013904223u;
    return (r->rng >> 8) * (1.f / 16777216.f);
}

void draw_menu(PgWinRenderer *r, PgGame *g, const PgView *v, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba accent2 = rgb3(pal->accent2, 1);
    Rgba soft = {0.90f, 0.92f, 0.96f, 1};
    Rgba dim = {0.70f, 0.74f, 0.82f, 1};
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.90f};
    float beat = pg_audio_beat(g);
    int page = pg_menu_page(g);
    int n = pg_menu_count(g);
    int cur = pg_menu_cursor(g);
    float rowH, top, avail, pw, px, ph, py, fs;
    int vis, first, shown, k;
    (void)v;
    if (n < 0) n = 0;
    if (cur < 0) cur = 0;
    if (n > 0 && cur >= n) cur = n - 1;

    text_c(r, W * 0.5f, 28.f * u, 56.f * u * (1.f + 0.04f * beat), pg_ui(PG_UI_TITLE), accent);
    text_c(r, W * 0.5f, 96.f * u, 20.f * u, pg_ui(PG_UI_COMPANY), accent2);

    rowH = (n > 10 ? 32.f : 40.f) * u;
    top = 140.f * u;
    avail = H - top - 70.f * u;
    vis = (int)(avail / rowH);
    if (vis < 1) vis = 1;
    first = 0;
    if (n > vis) {
        first = cur - vis / 2;
        if (first < 0) first = 0;
        if (first > n - vis) first = n - vis;
    }
    shown = n - first;
    if (shown > vis) shown = vis;
    pw = 880.f * u;
    if (pw > W - 32.f) pw = W - 32.f;
    px = (W - pw) * 0.5f;
    ph = 58.f * u + (shown > 0 ? shown : 1) * rowH + 14.f * u;
    py = top;
    frame_box(r, px, py, pw, ph, panel, accent, 2.f * u);
    text_at(r, px + 22.f * u, py + 14.f * u, 24.f * u,
            page == PG_PAGE_MAIN ? "Menu" : pg_menu_page_title(page), accent);
    if (page != PG_PAGE_MAIN) {
        float bw = 150.f * u, bh = 30.f * u;
        float bx = px + pw - bw - 14.f * u, by = py + 12.f * u;
        frame_box(r, bx, by, bw, bh, panel, accent2, 1.5f * u);
        text_c(r, bx + bw * 0.5f, by + 6.f * u, 16.f * u, "< Retour", soft);
        add_hit(r, 4, 1003, bx, by, bw, bh);
    }
    fs = (n > 10 ? 16.f : 20.f) * u;
    for (k = 0; k < shown; k++) {
        int i = first + k;
        float y = py + 52.f * u + k * rowH;
        int sel = (i == cur);
        int kind = pg_menu_kind(g, i);
        Rgba lc = sel ? Rgba{1, 1, 1, 1} : soft;
        char value[160];
        const char *label;
        value[0] = 0;
        if (sel) {
            frame_box(r, px + 12.f * u, y - 2.f * u, pw - 24.f * u, rowH - 6.f * u,
                      Rgba{accent.r, accent.g, accent.b, 0.28f}, accent2, 1.5f * u);
        }
        add_hit(r, 1, i, px + 12.f * u, y - 2.f * u, pw - 24.f * u, rowH - 6.f * u);
        label = pg_menu_label(g, i);
        float labelFs = fs;
        if (kind == PG_ITEM_INFO && label) {
            const char *infoValue = pg_menu_value(g, i);
            float available = pw - 56.f * u;
            float width = measure(label, fs);
            if ((!infoValue || !infoValue[0]) && available > 0.f && width > available)
                labelFs = fs * available / width;
        }
        text_at(r, px + 28.f * u, y + (fs - labelFs) * 0.5f, labelFs, label ? label : "", lc);
        if (kind == PG_ITEM_BIND) {
            int arg = pg_menu_arg(g, i);
            if (pg_bind_capturing(g) == arg) std::snprintf(value, sizeof(value), "...");
            else format_bind(g, arg, value, (int)sizeof(value));
        } else {
            const char *mv = pg_menu_value(g, i);
            if (mv) std::snprintf(value, sizeof(value), "%s", mv);
        }
        if (kind == PG_ITEM_PAGE && std::strlen(value) + 4 < sizeof(value)) std::strcat(value, "  >");
        if (sel && (kind == PG_ITEM_OPTION || kind == PG_ITEM_PLAY) && value[0]) {
            char tmp[160];
            std::snprintf(tmp, sizeof(tmp), "<  %s  >", value);
            std::snprintf(value, sizeof(value), "%s", tmp);
        }
        if (value[0]) text_r(r, px + pw - 28.f * u, y, fs, value, sel ? accent2 : dim);
    }
    if (pg_bind_capturing(g) >= 0) {
        text_r(r, W - 20.f * u, H - 32.f * u, 15.f * u, pg_ui(PG_UI_CAPTURE), dim);
    } else if (page == PG_PAGE_MAIN) {
        text_r(r, W - 20.f * u, H - 32.f * u, 15.f * u, "^v Choisir   Entree OK   Echap Quitter", dim);
    } else {
        text_r(r, W - 20.f * u, H - 32.f * u, 15.f * u, pg_ui(PG_UI_MENU_HINT), dim);
    }
    if (page == PG_PAGE_MAIN) {
        float bw = 280.f * u, bh = 40.f * u;
        float bx = W - bw - 28.f * u, by = H - 92.f * u;
        int hot = win_nibbles_menu_hot();
        char rec[64];
        frame_box(r, bx, by, bw, bh,
                  hot ? Rgba{0.12f, 0.42f, 0.22f, 0.92f} : Rgba{0.05f, 0.16f, 0.10f, 0.88f},
                  Rgba{0.35f, 0.95f, 0.45f, 1}, 2.f * u);
        text_c(r, bx + bw * 0.5f, by + 8.f * u, 18.f * u, "NIBBLES 3D", Rgba{0.85f, 1.f, 0.88f, 1});
        add_hit(r, 5, 50, bx, by, bw, bh);
        std::snprintf(rec, sizeof(rec), "N ou Y : lancer    Record %d", win_nibbles_record());
        text_c(r, bx + bw * 0.5f, by + bh + 6.f * u, 13.f * u, rec, Rgba{0.70f, 0.86f, 0.74f, 1});
        {
            float ow = 280.f * u, oh = 32.f * u;
            float ox = bx, oy = by - oh - 8.f * u;
            frame_box(r, ox, oy, ow, oh, Rgba{0.05f, 0.10f, 0.08f, 0.88f},
                      Rgba{0.35f, 0.95f, 0.45f, 0.85f}, 1.5f * u);
            text_c(r, ox + ow * 0.5f, oy + 6.f * u, 15.f * u, "Options Nibbles  (O)",
                   Rgba{0.82f, 0.96f, 0.86f, 1});
            add_hit(r, 5, 51, ox, oy, ow, oh);
        }
    }
    if (page == PG_PAGE_NET && r->note[0])
        text_at(r, px, py + ph + 10.f * u, 15.f * u, r->note, accent2);
    if (page == PG_PAGE_BOARD && r->lbStatus[0])
        text_at(r, px, py + ph + 10.f * u, 15.f * u, r->lbStatus, accent2);
    if (page == PG_PAGE_RANKING) {
        int pos, row = 0;
        float ry = py + ph + 16.f * u;
        for (pos = 0; pos < 24 && row < 12; pos++) {
            int is_player = 0, idx = 0, elo = 0, pts = 0;
            char line[96];
            const char *nm;
            if (!pg_rank_view_entry(g, pos, &is_player, &idx, &elo, &pts)) break;
            nm = is_player ? "Vous" : pg_char_name(idx);
            std::snprintf(line, sizeof(line), "%2d  %s   %d", pos + 1, nm ? nm : "?", elo);
            text_at(r, px + 8.f * u, ry + row * 18.f * u, 15.f * u, line, is_player ? accent2 : dim);
            row++;
        }
    }
    if (pg_bind_capturing(g) >= 0) {
        float cw = 680.f * u, ch = 150.f * u;
        solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.55f});
        frame_box(r, (W - cw) * 0.5f, (H - ch) * 0.5f, cw, ch, panel, accent2, 2.f * u);
        text_c(r, W * 0.5f, (H - ch) * 0.5f + 28.f * u, 22.f * u, pg_action_name(pg_bind_capturing(g)), accent);
        text_c(r, W * 0.5f, (H - ch) * 0.5f + 78.f * u, 16.f * u, pg_ui(PG_UI_CAPTURE), soft);
    }
}

void draw_select(PgWinRenderer *r, PgGame *g, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba accent2 = rgb3(pal->accent2, 1);
    Rgba soft = {0.92f, 0.93f, 0.96f, 1};
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.88f};
    int cur = pg_char_cursor(g);
    int picking = pg_char_picking(g);
    int cols = 6;
    int i;
    float cellW = 190.f * u, cellH = 36.f * u;
    float gw = cols * cellW;
    float gx = (W - gw) * 0.5f;
    float gy = 150.f * u;
    const char *who = (picking == 0) ? "Joueur 1" : "Joueur 2";
    text_c(r, W * 0.5f, 28.f * u, 36.f * u, "Choisir un personnage", accent);
    text_c(r, W * 0.5f, 78.f * u, 18.f * u, who, accent2);
    for (i = 0; i <= PG_CHAR_RANDOM; i++) {
        int cx = i % cols;
        int cy = i / cols;
        float x = gx + cx * cellW;
        float y = gy + cy * cellH;
        int sel = (i == cur);
        const PgCharInfo *info = (i < PG_CHAR_COUNT) ? pg_char_get(i) : nullptr;
        float rgb[3] = {1, 1, 1};
        const char *nm = "Aleatoire";
        if (info) {
            pg_char_rgb(info->neon, rgb);
            if (info->name) nm = info->name;
        }
        frame_box(r, x + 3.f * u, y + 2.f * u, cellW - 6.f * u, cellH - 4.f * u,
                  sel ? Rgba{accent.r, accent.g, accent.b, 0.35f} : panel,
                  sel ? accent2 : Rgba{accent.r, accent.g, accent.b, 0.45f}, 1.2f * u);
        solid(r, x + 8.f * u, y + 8.f * u, 14.f * u, 16.f * u, Rgba{rgb[0], rgb[1], rgb[2], 1});
        text_at(r, x + 28.f * u, y + 8.f * u, 14.f * u, nm, sel ? soft : Rgba{0.75f, 0.78f, 0.84f, 1});
    }
    if (cur >= 0 && cur < PG_CHAR_COUNT) {
        const PgCharInfo *info = pg_char_get(cur);
        char line[160];
        if (info) {
            std::snprintf(line, sizeof(line), "%s  %s  %s",
                          info->name ? info->name : "",
                          info->origin ? info->origin : "",
                          info->country ? info->country : "");
            text_c(r, W * 0.5f, H - 78.f * u, 18.f * u, line, soft);
        }
    } else if (cur == PG_CHAR_RANDOM) {
        text_c(r, W * 0.5f, H - 78.f * u, 18.f * u, "Aleatoire", soft);
    }
    text_c(r, W * 0.5f, H - 40.f * u, 15.f * u, "Fleches : choisir   Entree : valider   Echap : retour", Rgba{0.7f, 0.74f, 0.82f, 1});
}

void draw_arena_phase(PgWinRenderer *r, PgGame *g, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba soft = {0.92f, 0.94f, 0.97f, 1};
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.9f};
    int c = pg_arena_cursor(g);
    float pw = 920.f * u, ph = 420.f * u;
    float px = (W - pw) * 0.5f, py = 80.f * u;
    if (pw > W - 24.f) { pw = W - 24.f; px = 12.f; }
    frame_box(r, px, py, pw, ph, panel, accent, 2.f * u);
    text_c(r, W * 0.5f, py + 18.f * u, 28.f * u, "Choisir la salle", accent);
    if (c <= 0) {
        text_c(r, W * 0.5f, py + 80.f * u, 24.f * u, "Automatique (region de l'adversaire)", soft);
    } else {
        int i = c - 1;
        char line[192];
        std::snprintf(line, sizeof(line), "%s", pg_arena_name(i));
        text_c(r, W * 0.5f, py + 78.f * u, 26.f * u, line, soft);
        std::snprintf(line, sizeof(line), "%s  %s  %s", pg_arena_region(i), pg_arena_country(i), pg_arena_flag(i));
        text_c(r, W * 0.5f, py + 120.f * u, 16.f * u, line, rgb3(pal->accent2, 1));
        std::snprintf(line, sizeof(line), "%s  /  %s", pg_arena_style(i), pg_arena_condition(i));
        text_c(r, W * 0.5f, py + 150.f * u, 16.f * u, line, soft);
        draw_block(r, px + 28.f * u, py + 190.f * u, 15.f * u, pg_arena_lore(i), soft, 78, 8);
    }
    text_c(r, W * 0.5f, py + ph - 36.f * u, 15.f * u, "Gauche / droite : salle    Entree : continuer    Echap : retour", Rgba{0.7f, 0.74f, 0.82f, 1});
}

void draw_brief(PgWinRenderer *r, PgGame *g, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba soft = {0.92f, 0.94f, 0.97f, 1};
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.9f};
    int page = pg_briefing_page_index(g);
    int pages = pg_briefing_pages();
    const char *body = (page >= 4) ? pg_briefing_match_text(g) : pg_briefing_page(page);
    char foot[64];
    float pw = 960.f * u, ph = H - 80.f * u;
    float px = (W - pw) * 0.5f, py = 28.f * u;
    if (pw > W - 20.f) { pw = W - 20.f; px = 10.f; }
    if (ph < 200.f) ph = 200.f;
    frame_box(r, px, py, pw, ph, panel, accent, 2.f * u);
    text_c(r, W * 0.5f, py + 16.f * u, 26.f * u, pg_briefing_title(page), accent);
    draw_block(r, px + 24.f * u, py + 64.f * u, 16.f * u, body, soft, 86, 16);
    std::snprintf(foot, sizeof(foot), "Page %d / %d    Entree : suite    Echap : retour", page + 1, pages > 0 ? pages : 1);
    text_c(r, W * 0.5f, py + ph - 32.f * u, 15.f * u, foot, rgb3(pal->accent2, 1));
}

void draw_transit(PgWinRenderer *r, PgGame *g, float W, float H, float u, const PgPalette *pal) {
    int left = PG_TRANSIT_DURATION_MS - pg_transit_ms(g);
    int arena = pg_arena_current(g);
    char line[128], geo[128];
    float la = 0.f, lo = 0.f;
    if (left < 0) left = 0;
    std::snprintf(line, sizeof(line), "En route  %d", (left + 999) / 1000);
    pg_arena_geo(arena, &la, &lo);
    std::snprintf(geo, sizeof(geo), "%s  ·  %.2f %s  %.2f %s",
                  pg_arena_country(arena) ? pg_arena_country(arena) : "",
                  fabsf(la), la >= 0.f ? "N" : "S",
                  fabsf(lo), lo >= 0.f ? "E" : "O");
    text_c(r, W * 0.5f, H * 0.5f - 40.f * u, 36.f * u, line, rgb3(pal->accent, 1));
    text_c(r, W * 0.5f, H * 0.5f + 10.f * u, 18.f * u, pg_arena_name(arena), rgb3(pal->accent2, 1));
    text_c(r, W * 0.5f, H * 0.5f + 36.f * u, 15.f * u, geo, Rgba{0.82f, 0.86f, 0.92f, 1});
    text_c(r, W * 0.5f, H * 0.5f + 62.f * u, 15.f * u, "Une touche pour entrer tout de suite", Rgba{0.8f, 0.84f, 0.9f, 1});
}

void draw_pause(PgWinRenderer *r, PgGame *g, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba accent2 = rgb3(pal->accent2, 1);
    Rgba soft = {0.92f, 0.94f, 0.97f, 1};
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.92f};
    int n = PG_PAUSE_COUNT;
    int cur = pg_pause_cursor(g);
    float pw = 520.f * u, rowH = 52.f * u;
    float ph = 90.f * u + n * rowH;
    float px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
    int i;
    solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.45f});
    frame_box(r, px, py, pw, ph, panel, accent, 2.f * u);
    text_c(r, W * 0.5f, py + 16.f * u, 28.f * u, pg_ui(PG_UI_PAUSE), accent);
    for (i = 0; i < n; i++) {
        float y = py + 70.f * u + i * rowH;
        float bx = px + 28.f * u, bw = pw - 56.f * u, bh = rowH - 10.f * u;
        int sel = (i == cur);
        frame_box(r, bx, y, bw, bh,
                  sel ? Rgba{accent.r, accent.g, accent.b, 0.30f} : Rgba{0, 0, 0, 0.25f},
                  sel ? accent2 : Rgba{accent.r, accent.g, accent.b, 0.4f}, 1.5f * u);
        text_c(r, W * 0.5f, y + 8.f * u, 20.f * u, pg_pause_label(i), sel ? soft : Rgba{0.75f, 0.78f, 0.84f, 1});
        add_hit(r, 2, i, bx, y, bw, bh);
    }
}

void draw_over(PgWinRenderer *r, const PgView *v, float W, float H, float u, const PgPalette *pal) {
    Rgba panel = {0.04f, 0.03f, 0.08f, 0.88f};
    float pw = 760.f * u, ph = 220.f * u;
    const char *hint = (v->series > 1 && !v->series_over) ? pg_ui(PG_UI_NEXT_GAME) : pg_ui(PG_UI_BACK_MENU);
    solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.35f});
    frame_box(r, (W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph, panel, rgb3(pal->accent, 1), 2.f * u);
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 24.f * u, 22.f * u, pg_ui(PG_UI_OVER), rgb3(pal->accent2, 1));
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 70.f * u, 28.f * u, v->result_text ? v->result_text : "", Rgba{1, 1, 1, 1});
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 130.f * u, 16.f * u, hint, Rgba{0.8f, 0.84f, 0.9f, 1});
}

void draw_hud(PgWinRenderer *r, PgGame *g, const PgView *v, float W, float H, float u, const PgPalette *pal) {
    char buf[64];
    Rgba soft = {0.95f, 0.96f, 0.98f, 1};
    Rgba dim = {0.75f, 0.78f, 0.86f, 1};
    std::snprintf(buf, sizeof(buf), "%d", v->score_l);
    text_c(r, W * 0.28f, 18.f * u, 54.f * u, buf, rgb3(pal->paddle_l, 1));
    std::snprintf(buf, sizeof(buf), "%d", v->score_r);
    text_c(r, W * 0.72f, 18.f * u, 54.f * u, buf, rgb3(pal->paddle_r, 1));
    text_c(r, W * 0.5f, 28.f * u, 22.f * u, pg_world_name(v->world), rgb3(pal->accent, 1));
    text_c(r, W * 0.28f, 78.f * u, 16.f * u, v->name_l ? v->name_l : "", dim);
    text_c(r, W * 0.72f, 78.f * u, 16.f * u, v->name_r ? v->name_r : "", dim);
    if (v->series > 1) {
        std::snprintf(buf, sizeof(buf), "%s %d - %d", pg_ui(PG_UI_SERIES), v->games_l, v->games_r);
        text_c(r, W * 0.5f, 78.f * u, 16.f * u, buf, soft);
    }
    if (v->rally > 1) {
        std::snprintf(buf, sizeof(buf), "%s %d", pg_ui(PG_UI_RALLY), v->rally);
        text_at(r, 18.f * u, H - 36.f * u, 16.f * u, buf, dim);
    }
    if (v->phase == PG_PHASE_PLAY) {
        const char *tension = pg_tension_text(pg_tension_flags(g));
        const char *culture = pg_culture_name(pg_arena_culture(pg_arena_current(g)));
        /* Pas de bandeau replay en bas sous Windows : le HUD reste en haut à gauche, hors du centre. */
        float ty = pg_replay_active(g) ? 100.f * u : H - 56.f * u;
        float cy = pg_replay_active(g) ? 118.f * u : H - 74.f * u;
        if (tension && tension[0])
            text_at(r, 18.f * u, ty, 16.f * u, tension, Rgba{1.f, 0.82f, 0.35f, 1});
        if (culture && culture[0])
            text_at(r, 18.f * u, cy, 14.f * u, culture, dim);
    }
    text_r(r, W - 18.f * u, H - 36.f * u, 15.f * u, pg_ui(PG_UI_PLAY_HINT), dim);
    if (v->serve_ms > 0) {
        int n = (v->serve_ms + 666) / 667;
        if (n < 1) n = 1;
        if (n > 3) n = 3;
        std::snprintf(buf, sizeof(buf), "%d", n);
        text_c(r, W * 0.5f, H * 0.38f, 90.f * u, buf, rgb3(pal->accent2, 1));
        text_c(r, W * 0.5f, H * 0.38f + 96.f * u, 18.f * u, pg_ui(PG_UI_SERVE), soft);
    }
    if (r->version[0])
        text_at(r, 12.f * u, H - 22.f * u, 12.f * u, r->version, Rgba{0.55f, 0.58f, 0.66f, 1});
}

void draw_quit(PgWinRenderer *r, float W, float H, float u, const PgPalette *pal) {
    Rgba accent = rgb3(pal->accent, 1);
    Rgba panel = {0.05f, 0.04f, 0.09f, 0.94f};
    float pw = 560.f * u, ph = 180.f * u;
    float px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
    float bw = 160.f * u, bh = 40.f * u;
    int i;
    const char *labs[2] = {"Oui", "Non"};
    solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.55f});
    frame_box(r, px, py, pw, ph, panel, accent, 2.f * u);
    text_c(r, W * 0.5f, py + 22.f * u, 24.f * u, "Quitter Pong 3D ?", Rgba{1, 1, 1, 1});
    for (i = 0; i < 2; i++) {
        float bx = px + 70.f * u + i * (bw + 40.f * u);
        float by = py + 100.f * u;
        int sel = (r->quitSel == i);
        frame_box(r, bx, by, bw, bh,
                  sel ? Rgba{accent.r, accent.g, accent.b, 0.40f} : panel,
                  sel ? rgb3(pal->accent2, 1) : accent, 1.5f * u);
        text_c(r, bx + bw * 0.5f, by + 8.f * u, 18.f * u, labs[i], Rgba{1, 1, 1, 1});
        add_hit(r, 3, i, bx, by, bw, bh);
    }
}

static void tour_ui_solid(void *rp, float x, float y, float w, float h,
                          float cr, float cg, float cb, float ca) {
    solid((PgWinRenderer *)rp, x, y, w, h, Rgba{cr, cg, cb, ca});
}
static void tour_ui_frame(void *rp, float x, float y, float w, float h,
                          float fr, float fg, float fb, float fa,
                          float br, float bg, float bb, float ba, float t) {
    frame_box((PgWinRenderer *)rp, x, y, w, h, Rgba{fr, fg, fb, fa}, Rgba{br, bg, bb, ba}, t);
}
static void tour_ui_text_c(void *rp, float cx, float y, float size, const char *s,
                           float cr, float cg, float cb, float ca) {
    text_c((PgWinRenderer *)rp, cx, y, size, s, Rgba{cr, cg, cb, ca});
}
static void tour_ui_text_at(void *rp, float x, float y, float size, const char *s,
                            float cr, float cg, float cb, float ca) {
    text_at((PgWinRenderer *)rp, x, y, size, s, Rgba{cr, cg, cb, ca});
}
static void tour_ui_text_r(void *rp, float rx, float y, float size, const char *s,
                           float cr, float cg, float cb, float ca) {
    text_r((PgWinRenderer *)rp, rx, y, size, s, Rgba{cr, cg, cb, ca});
}
static void tour_ui_hit(void *rp, int kind, int id, float x, float y, float w, float h) {
    add_hit((PgWinRenderer *)rp, kind, id, x, y, w, h);
}

void draw_tour(PgWinRenderer *r, float W, float H, float u, const PgPalette *pal) {
    WinTourUi api;
    std::memset(&api, 0, sizeof(api));
    api.r = r;
    api.solid = tour_ui_solid;
    api.frame = tour_ui_frame;
    api.text_c = tour_ui_text_c;
    api.text_at = tour_ui_text_at;
    api.text_r = tour_ui_text_r;
    api.hit = tour_ui_hit;
    win_tour_draw(&api, W, H, u, pal->accent[0], pal->accent[1], pal->accent[2],
                  pal->accent2[0], pal->accent2[1], pal->accent2[2]);
}

void bind_mesh(PgWinRenderer *r) {
    r->ctx->VSSetShader(r->vsMesh, nullptr, 0);
    r->ctx->PSSetShader(r->psMesh, nullptr, 0);
    r->ctx->IASetInputLayout(r->ilMesh);
    r->ctx->VSSetConstantBuffers(0, 1, &r->meshCB);
    r->ctx->PSSetConstantBuffers(0, 1, &r->meshCB);
    r->ctx->RSSetState(r->rsCull);
}

void bind_ui(PgWinRenderer *r) {
    UiCB ucb;
    std::memset(&ucb, 0, sizeof(ucb));
    ucb.screen[0] = (float)r->vw;
    ucb.screen[1] = (float)r->vh;
    r->ctx->UpdateSubresource(r->uiCB, 0, nullptr, &ucb, 0, 0);
    r->ctx->VSSetShader(r->vsUi, nullptr, 0);
    r->ctx->PSSetShader(r->psUi, nullptr, 0);
    r->ctx->IASetInputLayout(r->ilUi);
    r->ctx->VSSetConstantBuffers(0, 1, &r->uiCB);
    r->ctx->PSSetConstantBuffers(0, 1, &r->uiCB);
    r->ctx->PSSetShaderResources(0, 1, &r->fontSRV);
    r->ctx->PSSetSamplers(0, 1, &r->samp);
    r->ctx->RSSetState(r->rsNone);
    r->ctx->OMSetBlendState(r->bsAlpha, nullptr, 0xFFFFFFFFu);
    r->ctx->OMSetDepthStencilState(r->dsOff, 0);
}

int save_bmp(PgWinRenderer *r, const wchar_t *path, int *bright) {
    D3D11_TEXTURE2D_DESC td;
    D3D11_MAPPED_SUBRESOURCE map;
    ID3D11Texture2D *back = nullptr;
    HANDLE file;
    uint8_t hdr[54];
    uint32_t row, img, y;
    int bcount = 0;
    HRESULT hr;
    std::memset(&td, 0, sizeof(td));
    hr = r->swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&back);
    if (FAILED(hr) || !back) return 0;
    back->GetDesc(&td);
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    td.MiscFlags = 0;
    td.SampleDesc.Count = 1;
    td.SampleDesc.Quality = 0;
    rel(r->staging);
    hr = r->dev->CreateTexture2D(&td, nullptr, &r->staging);
    if (FAILED(hr)) { back->Release(); return 0; }
    r->ctx->CopyResource(r->staging, back);
    back->Release();
    std::memset(&map, 0, sizeof(map));
    hr = r->ctx->Map(r->staging, 0, D3D11_MAP_READ, 0, &map);
    if (FAILED(hr)) return 0;
    row = ((UINT)td.Width * 3u + 3u) & ~3u;
    img = row * td.Height;
    std::memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    store_u32(hdr + 2, 54u + img);
    store_u32(hdr + 10, 54u);
    store_u32(hdr + 14, 40u);
    store_u32(hdr + 18, td.Width);
    store_u32(hdr + 22, td.Height);
    store_u16(hdr + 26, 1);
    store_u16(hdr + 28, 24);
    store_u32(hdr + 34, img);
    file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        r->ctx->Unmap(r->staging, 0);
        return 0;
    }
    DWORD wrote = 0;
    WriteFile(file, hdr, 54, &wrote, nullptr);
    std::vector<uint8_t> scan(row, 0);
    for (y = 0; y < td.Height; y++) {
        UINT srcY = td.Height - 1 - y;
        const uint8_t *src = (const uint8_t *)map.pData + srcY * map.RowPitch;
        UINT x;
        for (x = 0; x < td.Width; x++) {
            uint8_t c0 = src[x * 4 + 0];
            uint8_t c2 = src[x * 4 + 2];
            uint8_t R = r->bgra ? c2 : c0;
            uint8_t G = src[x * 4 + 1];
            uint8_t B = r->bgra ? c0 : c2;
            scan[x * 3 + 0] = B;
            scan[x * 3 + 1] = G;
            scan[x * 3 + 2] = R;
            if (R > 40 || G > 40 || B > 40) bcount++;
        }
        WriteFile(file, scan.data(), row, &wrote, nullptr);
    }
    CloseHandle(file);
    r->ctx->Unmap(r->staging, 0);
    if (bright) *bright = bcount;
    return 1;
}

} /* namespace */

extern "C" const char *pg_win_renderer_last_error(void) {
    return g_render_err;
}

extern "C" PgWinRenderer *pg_win_renderer_create(void *hwnd, int vsync) {
    PgWinRenderer *r;
    DXGI_SWAP_CHAIN_DESC sd;
    D3D_FEATURE_LEVEL levels[3] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;
    HRESULT hr;
    RECT rc;
    int w = 1280, h = 720;
    ID3DBlob *blob = nullptr;
    PgVert *cube = nullptr;
    PgVert *sphere = nullptr;
    uint8_t *atlas = nullptr;
    if (!hwnd) return nullptr;
    r = new PgWinRenderer();
    r->vsync = vsync ? 1 : 0;
    std::snprintf(r->version, sizeof(r->version), "%s", PG_WIN_VERSION_FULL);
    wcscpy(r->adapter, L"D3D11");
    GetClientRect((HWND)hwnd, &rc);
    if (rc.right - rc.left >= 16) w = rc.right - rc.left;
    if (rc.bottom - rc.top >= 16) h = rc.bottom - rc.top;

    std::memset(&sd, 0, sizeof(sd));
    sd.BufferCount = 1;
    sd.BufferDesc.Width = (UINT)w;
    sd.BufferDesc.Height = (UINT)h;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = (HWND)hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    {
        DXGI_FORMAT formats[2] = {DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM};
        D3D_DRIVER_TYPE drivers[2] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
        int fi, di;
        hr = E_FAIL;
        for (fi = 0; fi < 2 && FAILED(hr); fi++) {
            for (di = 0; di < 2 && FAILED(hr); di++) {
                sd.BufferDesc.Format = formats[fi];
                hr = D3D11CreateDeviceAndSwapChain(
                    nullptr, drivers[di], nullptr, 0,
                    levels, 3, D3D11_SDK_VERSION, &sd, &r->swap, &r->dev, &got, &r->ctx);
                if (SUCCEEDED(hr) && r->dev && r->swap && r->ctx) {
                    r->bgra = (formats[fi] == DXGI_FORMAT_B8G8R8A8_UNORM);
                } else {
                    hr = E_FAIL;
                    rel(r->ctx);
                    rel(r->dev);
                    rel(r->swap);
                }
            }
        }
    }
    if (FAILED(hr) || !r->dev || !r->swap || !r->ctx) {
        char line[160];
        std::snprintf(line, sizeof(line), "D3D11CreateDeviceAndSwapChain a echoue (0x%08lx)", (unsigned long)hr);
        set_render_err(line);
        pg_win_renderer_destroy(r);
        return nullptr;
    }
    {
        IDXGIDevice *dd = nullptr;
        if (SUCCEEDED(r->dev->QueryInterface(__uuidof(IDXGIDevice), (void **)&dd)) && dd) {
            IDXGIAdapter *ad = nullptr;
            if (SUCCEEDED(dd->GetAdapter(&ad)) && ad) {
                DXGI_ADAPTER_DESC desc;
                if (SUCCEEDED(ad->GetDesc(&desc))) {
                    wcsncpy(r->adapter, desc.Description, 127);
                    r->adapter[127] = 0;
                }
                ad->Release();
            }
            dd->Release();
        }
    }
    if (!make_targets(r, w, h)) {
        pg_win_renderer_destroy(r);
        return nullptr;
    }

    if (!compile_shader(kMeshHlsl, "vs_main", "vs_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->vsMesh);
    if (SUCCEEDED(hr)) {
        D3D11_INPUT_ELEMENT_DESC il[2] = {};
        il[0].SemanticName = "POSITION"; il[0].Format = DXGI_FORMAT_R32G32B32_FLOAT; il[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        il[1].SemanticName = "NORMAL"; il[1].Format = DXGI_FORMAT_R32G32B32_FLOAT; il[1].AlignedByteOffset = 12; il[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        hr = r->dev->CreateInputLayout(il, 2, blob->GetBufferPointer(), blob->GetBufferSize(), &r->ilMesh);
    }
    blob->Release(); blob = nullptr;
    if (FAILED(hr) || !r->vsMesh || !r->ilMesh) { pg_win_renderer_destroy(r); return nullptr; }
    if (!compile_shader(kMeshHlsl, "ps_main", "ps_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->psMesh);
    blob->Release(); blob = nullptr;
    if (FAILED(hr)) { pg_win_renderer_destroy(r); return nullptr; }

    if (!compile_shader(kUiHlsl, "ui_vs", "vs_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->vsUi);
    if (SUCCEEDED(hr)) {
        D3D11_INPUT_ELEMENT_DESC il[3] = {};
        il[0].SemanticName = "POSITION"; il[0].Format = DXGI_FORMAT_R32G32_FLOAT; il[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        il[1].SemanticName = "TEXCOORD"; il[1].Format = DXGI_FORMAT_R32G32_FLOAT; il[1].AlignedByteOffset = 8; il[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        il[2].SemanticName = "COLOR"; il[2].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[2].AlignedByteOffset = 16; il[2].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        hr = r->dev->CreateInputLayout(il, 3, blob->GetBufferPointer(), blob->GetBufferSize(), &r->ilUi);
    }
    blob->Release(); blob = nullptr;
    if (FAILED(hr) || !r->vsUi || !r->ilUi) { pg_win_renderer_destroy(r); return nullptr; }
    if (!compile_shader(kUiHlsl, "ui_ps", "ps_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->psUi);
    blob->Release(); blob = nullptr;
    if (FAILED(hr)) { pg_win_renderer_destroy(r); return nullptr; }

    if (!compile_shader(kFlagHlsl, "flag_vs", "vs_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->vsFlag);
    if (SUCCEEDED(hr)) {
        D3D11_INPUT_ELEMENT_DESC il[7] = {};
        il[0].SemanticName = "POSITION"; il[0].Format = DXGI_FORMAT_R32G32B32_FLOAT; il[0].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        il[1].SemanticName = "TEXCOORD"; il[1].Format = DXGI_FORMAT_R32G32_FLOAT; il[1].AlignedByteOffset = 12; il[1].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
        il[2].SemanticName = "TEXCOORD"; il[2].SemanticIndex = 1; il[2].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[2].InputSlot = 1; il[2].AlignedByteOffset = 0; il[2].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA; il[2].InstanceDataStepRate = 1;
        il[3].SemanticName = "TEXCOORD"; il[3].SemanticIndex = 2; il[3].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[3].InputSlot = 1; il[3].AlignedByteOffset = 16; il[3].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA; il[3].InstanceDataStepRate = 1;
        il[4].SemanticName = "TEXCOORD"; il[4].SemanticIndex = 3; il[4].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[4].InputSlot = 1; il[4].AlignedByteOffset = 32; il[4].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA; il[4].InstanceDataStepRate = 1;
        il[5].SemanticName = "TEXCOORD"; il[5].SemanticIndex = 4; il[5].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[5].InputSlot = 1; il[5].AlignedByteOffset = 48; il[5].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA; il[5].InstanceDataStepRate = 1;
        il[6].SemanticName = "TEXCOORD"; il[6].SemanticIndex = 5; il[6].Format = DXGI_FORMAT_R32G32B32A32_FLOAT; il[6].InputSlot = 1; il[6].AlignedByteOffset = 64; il[6].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA; il[6].InstanceDataStepRate = 1;
        hr = r->dev->CreateInputLayout(il, 7, blob->GetBufferPointer(), blob->GetBufferSize(), &r->ilFlag);
    }
    blob->Release(); blob = nullptr;
    if (FAILED(hr) || !r->vsFlag || !r->ilFlag) { pg_win_renderer_destroy(r); return nullptr; }
    if (!compile_shader(kFlagHlsl, "flag_ps", "ps_4_0", &blob)) { pg_win_renderer_destroy(r); return nullptr; }
    hr = r->dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->psFlag);
    blob->Release(); blob = nullptr;
    if (FAILED(hr) || !r->psFlag) { pg_win_renderer_destroy(r); return nullptr; }
    {
        FlagVert quad[6] = {
            {-0.5f, -0.5f, 0.f, 1.f, 0.f}, {0.5f, -0.5f, 0.f, 0.f, 0.f}, {0.5f, 0.5f, 0.f, 0.f, 1.f},
            {-0.5f, -0.5f, 0.f, 1.f, 0.f}, {0.5f, 0.5f, 0.f, 0.f, 1.f}, {-0.5f, 0.5f, 0.f, 1.f, 1.f},
        };
        D3D11_BUFFER_DESC bd = {};
        D3D11_SUBRESOURCE_DATA init = {};
        bd.ByteWidth = sizeof(quad);
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        init.pSysMem = quad;
        hr = r->dev->CreateBuffer(&bd, &init, &r->flagVB);
        bd.ByteWidth = sizeof(FlagCB);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = 0;
        if (SUCCEEDED(hr)) hr = r->dev->CreateBuffer(&bd, nullptr, &r->flagCB);
        if (FAILED(hr) || !r->flagVB || !r->flagCB) { pg_win_renderer_destroy(r); return nullptr; }
    }

    r->cubeN = pg_mesh_cube(nullptr, 0);
    cube = new PgVert[(size_t)r->cubeN];
    pg_mesh_cube(cube, r->cubeN);
    r->sphereN = pg_mesh_sphere(nullptr, 0, 16, 24);
    sphere = new PgVert[(size_t)r->sphereN];
    pg_mesh_sphere(sphere, r->sphereN, 16, 24);
    {
        std::vector<PgVert> vc, vn, vd;
        build_cyl_mesh(vc, 28, 0);
        build_cyl_mesh(vn, 28, 1);
        build_cyl_mesh(vd, 32, 0);
        r->cyl = make_vb(r->dev, vc, &r->cylN);
        r->cone = make_vb(r->dev, vn, &r->coneN);
        r->disc = make_vb(r->dev, vd, &r->discN);
    }
    {
        D3D11_BUFFER_DESC bd = {};
        D3D11_SUBRESOURCE_DATA init = {};
        bd.Usage = D3D11_USAGE_IMMUTABLE;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.ByteWidth = (UINT)(sizeof(PgVert) * (size_t)r->cubeN);
        init.pSysMem = cube;
        hr = r->dev->CreateBuffer(&bd, &init, &r->cube);
        bd.ByteWidth = (UINT)(sizeof(PgVert) * (size_t)r->sphereN);
        init.pSysMem = sphere;
        if (SUCCEEDED(hr)) hr = r->dev->CreateBuffer(&bd, &init, &r->sphere);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.ByteWidth = sizeof(MeshCB);
        init.pSysMem = nullptr;
        if (SUCCEEDED(hr)) hr = r->dev->CreateBuffer(&bd, nullptr, &r->meshCB);
        bd.ByteWidth = sizeof(UiCB);
        if (SUCCEEDED(hr)) hr = r->dev->CreateBuffer(&bd, nullptr, &r->uiCB);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        bd.ByteWidth = (UINT)(sizeof(UiVert) * (size_t)kUiMax);
        if (SUCCEEDED(hr)) hr = r->dev->CreateBuffer(&bd, nullptr, &r->uiVB);
    }
    delete[] cube;
    delete[] sphere;
    if (FAILED(hr) || !r->cube || !r->sphere || !r->meshCB || !r->uiVB) {
        pg_win_renderer_destroy(r);
        return nullptr;
    }

    atlas = new uint8_t[kAtlasW * kAtlasH];
    std::memset(atlas, 0, kAtlasW * kAtlasH);
    {
        HDC hdc = CreateCompatibleDC(nullptr);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = kAtlasW;
        bmi.bmiHeader.biHeight = -kAtlasH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        uint32_t *bits = nullptr;
        HBITMAP dib = hdc ? CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void **)&bits, nullptr, 0) : nullptr;
        HFONT fnt = CreateFontW(50, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Arial");
        if (hdc && dib && bits && fnt) {
            HGDIOBJ oldB = SelectObject(hdc, dib);
            HGDIOBJ oldF = SelectObject(hdc, fnt);
            std::memset(bits, 0, kAtlasW * kAtlasH * 4);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(255, 255, 255));
            auto paint = [&](int idx, wchar_t ch) {
                int col = idx % kAtlasCols;
                int row = idx / kAtlasCols;
                wchar_t buf[2] = {ch, 0};
                RECT rcCell = {col * kAtlasCell + 2, row * kAtlasCell + 2,
                               col * kAtlasCell + 62, row * kAtlasCell + 62};
                DrawTextW(hdc, buf, 1, &rcCell, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            };
            /* 32..126 inclut a..z ; kFrAtlas commence par les minuscules accentuées. */
            for (int cp = 32; cp <= 126; cp++) paint(cp - 32, (wchar_t)cp);
            for (int i = 0; i < kFrAtlasN; i++) paint(95 + i, (wchar_t)kFrAtlas[i]);
            for (int p = 0; p < kAtlasW * kAtlasH; p++) {
                uint32_t px = bits[p];
                uint8_t v = (uint8_t)(px & 0xFFu);
                atlas[p] = v;
            }
            SelectObject(hdc, oldF);
            SelectObject(hdc, oldB);
        }
        if (fnt) DeleteObject(fnt);
        if (dib) DeleteObject(dib);
        if (hdc) DeleteDC(hdc);
    }
    atlas[(kAtlasH - 1) * kAtlasW + (kAtlasW - 1)] = 255;
    {
        D3D11_TEXTURE2D_DESC td = {};
        D3D11_SUBRESOURCE_DATA init = {};
        td.Width = kAtlasW; td.Height = kAtlasH; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        init.pSysMem = atlas;
        init.SysMemPitch = kAtlasW;
        hr = r->dev->CreateTexture2D(&td, &init, &r->font);
        if (SUCCEEDED(hr)) hr = r->dev->CreateShaderResourceView(r->font, nullptr, &r->fontSRV);
    }
    delete[] atlas;
    if (FAILED(hr) || !r->fontSRV) { pg_win_renderer_destroy(r); return nullptr; }

    {
        D3D11_SAMPLER_DESC s = {};
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        s.MaxLOD = D3D11_FLOAT32_MAX;
        hr = r->dev->CreateSamplerState(&s, &r->samp);
    }
    {
        D3D11_BLEND_DESC b = {};
        b.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        hr = r->dev->CreateBlendState(&b, &r->bsOpaque);
        b.RenderTarget[0].BlendEnable = TRUE;
        b.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        b.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        if (SUCCEEDED(hr)) hr = r->dev->CreateBlendState(&b, &r->bsAlpha);
    }
    {
        D3D11_DEPTH_STENCIL_DESC d = {};
        d.DepthEnable = TRUE;
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        d.DepthFunc = D3D11_COMPARISON_LESS;
        hr = r->dev->CreateDepthStencilState(&d, &r->dsWrite);
        d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        if (SUCCEEDED(hr)) hr = r->dev->CreateDepthStencilState(&d, &r->dsRead);
        d.DepthEnable = FALSE;
        if (SUCCEEDED(hr)) hr = r->dev->CreateDepthStencilState(&d, &r->dsOff);
    }
    {
        D3D11_RASTERIZER_DESC rs = {};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_BACK;
        rs.FrontCounterClockwise = TRUE;
        rs.DepthClipEnable = TRUE;
        hr = r->dev->CreateRasterizerState(&rs, &r->rsCull);
        rs.CullMode = D3D11_CULL_NONE;
        if (SUCCEEDED(hr)) hr = r->dev->CreateRasterizerState(&rs, &r->rsNone);
    }
    {
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_ANISOTROPIC;
        sd.MaxAnisotropy = 8;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        r->dev->CreateSamplerState(&sd, &r->wrapSamp);
    }
    if (FAILED(hr) || !r->samp || !r->bsOpaque || !r->bsAlpha || !r->dsWrite || !r->rsCull || !r->rsNone) {
        pg_win_renderer_destroy(r);
        return nullptr;
    }
    {
        char narrow[256];
        narrow[0] = 0;
        WideCharToMultiByte(CP_UTF8, 0, r->adapter, -1, narrow, (int)sizeof(narrow), nullptr, nullptr);
        std::fprintf(stderr, "D3D11 niveau 0x%x  %s\n", (unsigned)got, narrow);
    }
    return r;
}

namespace {

const char *kBloomHlsl = R"(
cbuffer Bloom : register(b0) {
    float4 params; /* x, y : pas ; z : mode ; w : intensité */
};
Texture2D sceneTex : register(t0);
Texture2D glowTex : register(t1);
SamplerState linearClamp : register(s0);
struct BV {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};
BV bloom_vs(uint id : SV_VertexID) {
    BV o;
    float2 p = float2(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0);
    o.pos = float4(p, 0.0, 1.0);
    o.uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
    return o;
}
float4 bloom_ps(BV i) : SV_Target {
    float2 stepUV = params.xy;
    if (params.z < 0.5) {
        float3 c = sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, 0)).rgb * 0.125;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, 0)).rgb * 0.10;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, 0)).rgb * 0.10;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, 1)).rgb * 0.10;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, -1)).rgb * 0.10;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, 1)).rgb * 0.07;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, 1)).rgb * 0.07;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, -1)).rgb * 0.07;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, -1)).rgb * 0.07;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(2, 0)).rgb * 0.04875;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-2, 0)).rgb * 0.04875;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, 2)).rgb * 0.04875;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, -2)).rgb * 0.04875;
        float br = max(c.r, max(c.g, c.b));
        float th = 1.45;
        float knee = 0.35;
        float soft = clamp(br - th + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee);
        return float4(c * (max(br - th, soft) / max(br, 1e-4)), 1.0);
    }
    if (params.z < 1.5) {
        float3 c = sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, 0)).rgb * 4.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, -1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, -1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, 1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, 1)).rgb * 1.0;
        c *= 0.125;
        return float4(c, 1.0);
    }
    if (params.z > 2.5) {
        float3 c = sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, -1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, -1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-1, 1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(1, 1)).rgb * 1.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(-2, 0)).rgb * 2.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(2, 0)).rgb * 2.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, -2)).rgb * 2.0;
        c += sceneTex.Sample(linearClamp, i.uv + stepUV * float2(0, 2)).rgb * 2.0;
        c *= 1.0 / 12.0;
        return float4(c * 0.5 + glowTex.Sample(linearClamp, i.uv).rgb, 1.0);
    }
    float3 x = sceneTex.Sample(linearClamp, i.uv).rgb * 0.72;
    if (params.w > 0.0) x += glowTex.Sample(linearClamp, i.uv).rgb * params.w;
    x = max((x - 0.18) * 1.02 + 0.18, 0.0);
    float y = max(dot(x, float3(0.2126, 0.7152, 0.0722)), 1e-5);
    float sat = length(x - y);
    float vib = 1.0 + 0.28 * (1.0 - saturate(sat * 1.6));
    x = y + (x - y) * vib;
    y = max(dot(x, float3(0.2126, 0.7152, 0.0722)), 1e-5);
    float m = (y * (2.80 * y + 0.15)) / (y * (0.875 * y + 1.825) + 0.25);
    return float4(max((x / y) * m, 0.0), 1.0);
}
)";

void bloom_free_targets(PgWinRenderer *r) {
    for (int i = 0; i < 10; i++) {
        rel(r->bloomSRV[i]);
        rel(r->bloomRTV[i]);
        rel(r->bloomTex[i]);
    }
    r->bloomW = r->bloomH = 0;
}

bool bloom_begin(PgWinRenderer *r, const PgGame *g) {
    /* Comme sur Mac : bloom et ACES uniquement au palier Hard as Fuck. */
    if (pg_opt_get(g, PG_OPT_GFX) != PG_GFX_HARD || r->bloomFailed || !r->rtv) return false;
    if (!(r->bloomRTV[0] && r->bloomW == r->vw && r->bloomH == r->vh)) {
        bool ok = true;
        if (!r->bloomVS || !r->bloomPS) {
            ID3DBlob *blob = nullptr;
            if (!r->bloomVS) {
                ok = compile_shader(kBloomHlsl, "bloom_vs", "vs_4_0", &blob) != 0;
                if (ok) ok = SUCCEEDED(r->dev->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->bloomVS));
                rel(blob);
            }
            if (ok && !r->bloomPS) {
                ok = compile_shader(kBloomHlsl, "bloom_ps", "ps_4_0", &blob) != 0;
                if (ok) ok = SUCCEEDED(r->dev->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &r->bloomPS));
                rel(blob);
            }
        }
        if (ok && !r->bloomCB) {
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = 16;
            bd.Usage = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            ok = SUCCEEDED(r->dev->CreateBuffer(&bd, nullptr, &r->bloomCB));
        }
        if (ok && !r->bloomSamp) {
            D3D11_SAMPLER_DESC sd = {};
            sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
            sd.MaxLOD = D3D11_FLOAT32_MAX;
            ok = SUCCEEDED(r->dev->CreateSamplerState(&sd, &r->bloomSamp));
        }
        r->ctx->OMSetRenderTargets(1, &r->rtv, r->dsv);
        bloom_free_targets(r);
        for (int i = 0; ok && i < 10; i++) {
            int w = r->vw, h = r->vh;
            if (i >= 1 && i <= 5) {
                int div = ((long long)r->vw * (long long)r->vh > 3456LL * 2234LL) ? 4 : 2;
                if (i == 1) { w /= div; h /= div; }
                else { w = r->bloomTW[i - 1] / 2; h = r->bloomTH[i - 1] / 2; }
                if (w < 1) w = 1;
                if (h < 1) h = 1;
            } else if (i >= 6) {
                w = r->bloomTW[i - 5];
                h = r->bloomTH[i - 5];
            }
            r->bloomTW[i] = w;
            r->bloomTH[i] = h;
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = (UINT)w;
            td.Height = (UINT)h;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            ok = SUCCEEDED(r->dev->CreateTexture2D(&td, nullptr, &r->bloomTex[i]))
              && SUCCEEDED(r->dev->CreateRenderTargetView(r->bloomTex[i], nullptr, &r->bloomRTV[i]))
              && SUCCEEDED(r->dev->CreateShaderResourceView(r->bloomTex[i], nullptr, &r->bloomSRV[i]));
        }
        if (!ok) {
            bloom_free_targets(r);
            r->bloomFailed = true;
            std::fprintf(stderr, "Pong 3D : bloom HDR indisponible, rendu direct.\n");
            return false;
        }
        r->bloomW = r->vw;
        r->bloomH = r->vh;
    }
    r->ctx->OMSetRenderTargets(1, &r->bloomRTV[0], r->dsv);
    return true;
}

void bloom_pass(PgWinRenderer *r, int target, int source, int detail, int mode, float intensity) {
    ID3D11ShaderResourceView *none[2] = {nullptr, nullptr};
    r->ctx->PSSetShaderResources(0, 2, none);
    ID3D11RenderTargetView *rt = target < 0 ? r->rtv : r->bloomRTV[target];
    r->ctx->OMSetRenderTargets(1, &rt, nullptr);
    D3D11_VIEWPORT vp = {};
    vp.Width = (float)(target < 0 ? r->vw : r->bloomTW[target]);
    vp.Height = (float)(target < 0 ? r->vh : r->bloomTH[target]);
    vp.MaxDepth = 1.f;
    r->ctx->RSSetViewports(1, &vp);
    float params[4] = {1.0f / (float)r->bloomTW[source], 1.0f / (float)r->bloomTH[source], (float)mode, intensity};
    r->ctx->UpdateSubresource(r->bloomCB, 0, nullptr, params, 0, 0);
    ID3D11ShaderResourceView *srv[2] = {r->bloomSRV[source], detail >= 0 ? r->bloomSRV[detail] : nullptr};
    r->ctx->PSSetShaderResources(0, 2, srv);
    r->ctx->Draw(3, 0);
    r->ctx->PSSetShaderResources(0, 2, none);
}

void bloom_end(PgWinRenderer *r, const PgGame *g) {
    int opt = pg_opt_get(g, PG_OPT_BLOOM);
    float intensity = 0.28f;
    if (opt == PG_BLOOM_OFF) intensity = 0.0f;
    else if (opt == PG_BLOOM_SOFT) intensity *= 0.65f;
    else if (opt == PG_BLOOM_SPECTACLE) intensity *= 1.55f;
    r->ctx->IASetInputLayout(nullptr);
    r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r->ctx->VSSetShader(r->bloomVS, nullptr, 0);
    r->ctx->PSSetShader(r->bloomPS, nullptr, 0);
    r->ctx->PSSetConstantBuffers(0, 1, &r->bloomCB);
    r->ctx->PSSetSamplers(0, 1, &r->bloomSamp);
    r->ctx->RSSetState(r->rsNone);
    r->ctx->OMSetBlendState(r->bsOpaque, nullptr, 0xFFFFFFFFu);
    r->ctx->OMSetDepthStencilState(r->dsOff, 0);
    if (opt != PG_BLOOM_OFF) {
        bloom_pass(r, 1, 0, -1, 0, 0);
        for (int i = 1; i < 5; i++)
            bloom_pass(r, 1 + i, i, -1, 1, 0);
        for (int i = 3; i >= 0; i--)
            bloom_pass(r, 6 + i, i == 3 ? 5 : 7 + i, 1 + i, 3, 0);
    }
    bloom_pass(r, -1, 0, 6, 2, intensity);
    r->ctx->OMSetRenderTargets(1, &r->rtv, r->dsv);
}

} /* namespace */

extern "C" void pg_win_renderer_destroy(PgWinRenderer *r) {
    if (!r) return;
    if (r->ctx) r->ctx->ClearState();
    bloom_free_targets(r);
    rel(r->bloomVS); rel(r->bloomPS); rel(r->bloomCB); rel(r->bloomSamp);
    rel(r->rsNone); rel(r->rsCull);
    rel(r->dsOff); rel(r->dsRead); rel(r->dsWrite);
    rel(r->bsAlpha); rel(r->bsOpaque);
    for (int hi = 0; hi < 4; hi++) rel(r->skyCache[hi]);
    rel(r->glassMet); rel(r->glassRgh); rel(r->glassNrm); rel(r->glassSRV);
    rel(r->metalMet); rel(r->metalRgh); rel(r->metalNrm); rel(r->metalSRV);
    rel(r->courtAo);  rel(r->courtRgh); rel(r->courtNrm); rel(r->courtSRV);
    rel(r->planetNight); rel(r->planetSRV);
    rel(r->wrapSamp);
    rel(r->samp); rel(r->fontSRV); rel(r->font);
    rel(r->uiVB); rel(r->uiCB); rel(r->meshCB);
    rel(r->disc); rel(r->cone); rel(r->cyl);
    rel(r->sphere); rel(r->cube);
    rel(r->flagSRV); rel(r->flagTex); rel(r->flagCB); rel(r->flagIB); rel(r->flagVB);
    rel(r->ilFlag); rel(r->ilUi); rel(r->ilMesh);
    rel(r->psFlag); rel(r->vsFlag); rel(r->psUi); rel(r->vsUi); rel(r->psMesh); rel(r->vsMesh);
    rel(r->staging); rel(r->dsv); rel(r->depth); rel(r->rtv);
    rel(r->swap); rel(r->ctx); rel(r->dev);
    delete r;
}

extern "C" void pg_win_renderer_resize(PgWinRenderer *r, int w, int h) {
    if (!r || !r->swap) return;
    if (w < 1 || h < 1) { r->skip = 1; return; }
    if (w == r->vw && h == r->vh && r->rtv) return;
    rel(r->rtv); rel(r->dsv); rel(r->depth); rel(r->staging);
    r->ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (FAILED(r->swap->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0))) {
        r->skip = 1;
        return;
    }
    if (!make_targets(r, w, h)) r->skip = 1;
}

extern "C" void pg_win_renderer_set_vsync(PgWinRenderer *r, int vsync) {
    if (r) r->vsync = vsync ? 1 : 0;
}
extern "C" void pg_win_renderer_set_fps(PgWinRenderer *r, float fps) {
    if (r) r->liveFps = fps;
}

extern "C" void pg_win_renderer_set_note(PgWinRenderer *r, const char *note) {
    if (!r) return;
    if (!note) r->note[0] = 0;
    else std::snprintf(r->note, sizeof(r->note), "%s", note);
}
extern "C" void pg_win_renderer_set_quit(PgWinRenderer *r, int open, int sel) {
    if (!r) return;
    r->quitOpen = open ? 1 : 0;
    r->quitSel = sel ? 1 : 0;
}
extern "C" void pg_win_renderer_set_tour(PgWinRenderer *r, int open) {
    if (r) r->tourOpen = open ? 1 : 0;
}
extern "C" void pg_win_renderer_set_version(PgWinRenderer *r, const char *version) {
    if (!r) return;
    if (!version) r->version[0] = 0;
    else std::snprintf(r->version, sizeof(r->version), "%s", version);
}

extern "C" void pg_win_renderer_burst(PgWinRenderer *r, float x, float y, float z,
                                     float cr, float cg, float cb, float power) {
    int n, i;
    if (!r) return;
    r->ballFlash = 1.f;
    n = (int)(8 + power * 6);
    if (r->gfxLevel >= PG_GFX_HARD) n = (int)(18 + power * 14);
    else if (r->gfxLevel <= PG_GFX_LIGHT) n = (int)(4 + power * 3);
    if (n > 16 && r->gfxLevel < PG_GFX_HARD) n = 16;
    if (n > 36) n = 36;
    for (i = 0; i < n && r->partN < 96; i++) {
        Part *p = &r->parts[r->partN++];
        float ang = rnd(r) * 6.2831853f;
        float sp = (0.8f + rnd(r) * 2.2f) * (0.6f + power);
        std::memset(p, 0, sizeof(*p));
        p->x = x; p->y = y; p->z = z;
        p->vx = cosf(ang) * sp;
        p->vy = 0.6f + rnd(r) * 2.4f * power;
        p->vz = sinf(ang) * sp;
        p->maxl = p->life = 0.35f + rnd(r) * 0.35f;
        p->r = cr; p->g = cg; p->b = cb;
        p->s = 0.08f + 0.08f * power;
    }
}

extern "C" int pg_win_renderer_hit(const PgWinRenderer *r, int x, int y, int *kind, int *id) {
    int i;
    if (!r) return 0;
    for (i = (int)r->hits.size() - 1; i >= 0; i--) {
        const Hit *h = &r->hits[(size_t)i];
        if ((float)x >= h->x && (float)x <= h->x + h->w && (float)y >= h->y && (float)y <= h->y + h->h) {
            if (kind) *kind = h->kind;
            if (id) *id = h->id;
            return 1;
        }
    }
    return 0;
}

extern "C" int pg_win_renderer_pointer(const PgWinRenderer *r, PgGame *game, int x, int y,
                                      float *out_x, float *out_y) {
    float inv[16], a[4], b[4], na[3], nb[3];
    float t, dz, hx, hy;
    float pos[3], size[3];
    int side;
    if (!r || !game || r->vw < 2 || r->vh < 2) return 0;
    if (!invert4(r->viewProj, inv)) return 0;
    float nx = ((float)x / (float)r->vw) * 2.f - 1.f;
    float ny = 1.f - ((float)y / (float)r->vh) * 2.f;
    xform4(inv, nx, ny, 0.f, 1.f, a);
    xform4(inv, nx, ny, 1.f, 1.f, b);
    if (fabsf(a[3]) < 1e-6f || fabsf(b[3]) < 1e-6f) return 0;
    na[0] = a[0] / a[3]; na[1] = a[1] / a[3]; na[2] = a[2] / a[3];
    nb[0] = b[0] / b[3]; nb[1] = b[1] / b[3]; nb[2] = b[2] / b[3];
    side = pg_human_side(game);
    pg_paddle_get(game, side, pos, size);
    dz = nb[2] - na[2];
    if (fabsf(dz) < 1e-5f) return 0;
    t = (pos[2] - na[2]) / dz;
    if (t < 0.f || t > 1.2f) return 0;
    hx = na[0] + (nb[0] - na[0]) * t;
    hy = na[1] + (nb[1] - na[1]) * t;
    if (out_x) *out_x = hx;
    if (out_y) *out_y = hy;
    return 1;
}

extern "C" const wchar_t *pg_win_renderer_adapter(const PgWinRenderer *r) {
    return r ? r->adapter : L"";
}

extern "C" void pg_win_renderer_cycle_ball_stripe(PgWinRenderer *r) {
    if (r) r->ballStripeIndex = (r->ballStripeIndex + 1) % 7;
}

extern "C" void pg_win_renderer_viewproj(const PgWinRenderer *r, float out[16]) {
    if (!out) return;
    if (!r) {
        std::memset(out, 0, sizeof(float) * 16);
        return;
    }
    std::memcpy(out, r->viewProj, sizeof(float) * 16);
}

extern "C" void pg_win_renderer_view_size(const PgWinRenderer *r, int *w, int *h) {
    if (w) *w = r ? r->vw : 0;
    if (h) *h = r ? r->vh : 0;
}

extern "C" void pg_win_renderer_set_lb_status(PgWinRenderer *r, const char *status) {
    if (!r) return;
    if (!status) r->lbStatus[0] = 0;
    else std::snprintf(r->lbStatus, sizeof(r->lbStatus), "%s", status);
}

extern "C" int pg_win_renderer_frame(PgWinRenderer *r, PgGame *game, float dt_sec,
                                    const wchar_t *shot, int *bright) {
    PgView view;
    PgPalette pal;
    LightPack L;
    float eye[3], tgt[3], up[3], fov = 50.f;
    float ldir[3], lcol[3], amb = 0.2f;
    float proj[16], look[16];
    float aspect, u, W, H;
    float bgT[3], bgB[3];
    int i, nBoxes, alphaPass;
    PgSceneBox boxes[32];
    if (!r || !game || !r->ctx || r->skip || r->vw < 2 || r->vh < 2) return 0;

    step_parts(r, dt_sec);
    pg_view(game, &view);
    pg_world_palette(view.world, &pal);
    for (i = 0; i < 3; i++) {
        bgT[i] = clampf(pal.bg_top[i] * 1.55f + 0.03f, 0.f, 1.f);
        bgB[i] = clampf(pal.bg_bottom[i] * 1.55f + 0.02f, 0.f, 1.f);
    }
    eye[0] = eye[1] = eye[2] = 0;
    tgt[0] = tgt[1] = tgt[2] = 0;
    up[0] = 0; up[1] = 1; up[2] = 0;
    win_nibbles_begin_frame();
    pg_scene_camera(game, eye, tgt, up, &fov);
    if (win_nibbles_active())
        win_nibbles_camera(view.court_wid, view.court_len, view.court_ht, eye, tgt, &fov);
    else if (view.phase == PG_PHASE_TRANSIT) {
        /* Voyage : la caméra monte au-dessus de la salle, le globe tient le milieu, puis plonge. */
        float uTransit = clampf((float)pg_transit_ms(game) / (float)PG_TRANSIT_DURATION_MS, 0.f, 1.f);
        float rise = (uTransit < 0.42f) ? (uTransit / 0.42f) : (1.f - (uTransit - 0.42f) / 0.58f);
        if (rise < 0.f) rise = 0.f;
        eye[1] += 26.f * rise;
        eye[2] += 9.f * rise;
        tgt[1] += 7.5f * rise;
        fov += 7.f * rise;
    }
    pg_scene_light(game, ldir, lcol, &amb);
    r->gfxLevel = pg_opt_get(game, PG_OPT_GFX);
    if (r->gfxLevel >= PG_GFX_HARD) {
        lcol[0] = clampf(lcol[0] * 1.28f + 0.06f, 0.f, 1.4f);
        lcol[1] = clampf(lcol[1] * 1.22f + 0.04f, 0.f, 1.4f);
        lcol[2] = clampf(lcol[2] * 1.18f + 0.05f, 0.f, 1.4f);
        amb = clampf(amb * 0.72f, 0.04f, 0.55f);
        pal.fog[0] *= 0.55f; pal.fog[1] *= 0.50f; pal.fog[2] *= 0.62f;
    } else if (r->gfxLevel <= PG_GFX_LIGHT) {
        lcol[0] *= 0.88f; lcol[1] *= 0.88f; lcol[2] *= 0.88f;
        amb = clampf(amb * 1.12f, 0.08f, 0.80f);
    }
    W = (float)r->vw;
    H = (float)r->vh;
    aspect = W / H;
    u = W / 1280.f;
    if (H / 720.f < u) u = H / 720.f;
    if (u < 0.55f) u = 0.55f;
    pg_mat4_perspective(proj, fov, aspect, 0.08f, 250.f);
    pg_mat4_look_at(look, eye, tgt, up);
    pg_mat4_mul(r->viewProj, proj, look);

    std::memset(&L, 0, sizeof(L));
    L.lightDir[0] = ldir[0]; L.lightDir[1] = ldir[1]; L.lightDir[2] = ldir[2]; L.lightDir[3] = amb;
    L.lightColor[0] = lcol[0]; L.lightColor[1] = lcol[1]; L.lightColor[2] = lcol[2]; L.lightColor[3] = 0;
    L.fog[0] = pal.fog[0]; L.fog[1] = pal.fog[1]; L.fog[2] = pal.fog[2];
    L.fog[3] = (r->gfxLevel >= PG_GFX_HARD) ? 0.042f : ((r->gfxLevel <= PG_GFX_LIGHT) ? 0.018f : 0.028f);
    /* Drapeaux : densité Mac 0,031, ou gFogD pendant l'intro. Le décor garde L.fog. */
    r->flagFog[0] = pal.fog[0];
    r->flagFog[1] = pal.fog[1];
    r->flagFog[2] = pal.fog[2];
    r->flagFog[3] = 0.031f;
    if (view.phase == PG_PHASE_INTRO && pg_intro_grade_on(view.intro_line)) {
        float top[3], bot[3], acc[3], acc2[3], fogc[3], lit[3], dens = 0.031f, ambG = 0.f;
        pg_intro_grade_colors(view.intro_line, top, bot, acc, acc2, fogc, lit, &dens, &ambG);
        r->flagFog[0] = fogc[0];
        r->flagFog[1] = fogc[1];
        r->flagFog[2] = fogc[2];
        r->flagFog[3] = dens;
    }
    L.camera[0] = eye[0]; L.camera[1] = eye[1]; L.camera[2] = eye[2];

    if (view.phase == PG_PHASE_PLAY && pg_opt_get(game, PG_OPT_TRAIL)) {
        float bx = view.ball[0], by = view.ball[1], bz = view.ball[2];
        int push = (r->trailN == 0);
        if (!push) {
            float dx = bx - r->trail[0][0], dy = by - r->trail[0][1], dz = bz - r->trail[0][2];
            if (dx * dx + dy * dy + dz * dz > 0.04f) push = 1;
        }
        if (push) {
            int n = r->trailN;
            if (n > 26) n = 26;
            for (i = n; i > 0; i--) {
                r->trail[i][0] = r->trail[i - 1][0];
                r->trail[i][1] = r->trail[i - 1][1];
                r->trail[i][2] = r->trail[i - 1][2];
            }
            r->trail[0][0] = bx; r->trail[0][1] = by; r->trail[0][2] = bz;
            if (r->trailN < 27) r->trailN++;
        }
    } else if (view.phase != PG_PHASE_PAUSE) {
        r->trailN = 0;
    }

    r->ui.clear();
    r->hits.clear();
    solid(r, 0, 0, W, H * 0.55f, Rgba{bgT[0], bgT[1], bgT[2], 1});
    solid(r, 0, H * 0.45f, W, H * 0.55f, Rgba{bgB[0], bgB[1], bgB[2], 1});

    float clearc[4] = {bgB[0], bgB[1], bgB[2], 1};
    bool bloomActive = bloom_begin(r, game);
    if (!bloomActive) r->ctx->OMSetRenderTargets(1, &r->rtv, r->dsv);
    r->ctx->ClearRenderTargetView(bloomActive ? r->bloomRTV[0] : r->rtv, clearc);
    r->ctx->ClearDepthStencilView(r->dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);

    bind_ui(r);
    if (!r->ui.empty()) {
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(r->ctx->Map(r->uiVB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            std::memcpy(map.pData, r->ui.data(), r->ui.size() * sizeof(UiVert));
            r->ctx->Unmap(r->uiVB, 0);
            UINT stride = sizeof(UiVert), offset = 0;
            r->ctx->IASetVertexBuffers(0, 1, &r->uiVB, &stride, &offset);
            r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            r->ctx->Draw((UINT)r->ui.size(), 0);
        }
    }
    r->ui.clear();

    bind_mesh(r);
    r->curLights = &L;
    r->flagInst.clear();
    {
        int kit = pg_arena_current(game);
        if (kit != r->courtKitLoaded || view.world != r->glassWorldLoaded) {
            rel(r->courtAo);  rel(r->courtRgh); rel(r->courtNrm); rel(r->courtSRV);
            rel(r->metalMet); rel(r->metalRgh); rel(r->metalNrm); rel(r->metalSRV);
            rel(r->glassMet); rel(r->glassRgh); rel(r->glassNrm); rel(r->glassSRV);
            r->courtKitLoaded = kit;
            r->glassWorldLoaded = view.world;
            const wchar_t *ck = court_kit_name(kit);
            r->courtSRV = load_cc0_part(r->dev, r->ctx, ck, L"albedo");
            r->courtNrm = load_cc0_part(r->dev, r->ctx, ck, L"normal");
            r->courtRgh = load_cc0_part(r->dev, r->ctx, ck, L"rough");
            r->courtAo  = load_cc0_part(r->dev, r->ctx, ck, L"ao");
            const wchar_t *mk = metal_kit_name(kit);
            r->metalSRV = load_cc0_part(r->dev, r->ctx, mk, L"albedo");
            r->metalNrm = load_cc0_part(r->dev, r->ctx, mk, L"normal");
            r->metalRgh = load_cc0_part(r->dev, r->ctx, mk, L"rough");
            r->metalMet = load_cc0_part(r->dev, r->ctx, mk, L"metal");
            const wchar_t *gk = glass_kit_name(view.world, kit);
            r->glassSRV = load_cc0_part(r->dev, r->ctx, gk, L"albedo");
            r->glassNrm = load_cc0_part(r->dev, r->ctx, gk, L"normal");
            r->glassRgh = load_cc0_part(r->dev, r->ctx, gk, L"rough");
            r->glassMet = load_cc0_part(r->dev, r->ctx, gk, L"metal");
        }
        if (!r->planetTried) {
            r->planetTried = 1;
            r->planetSRV = load_wic_srv(r->dev, r->ctx, L"assets\\planete\\terre-2048.jpg");
            r->planetNight = load_wic_srv(r->dev, r->ctx, L"assets\\planete\\lumieres-nuit-2048.jpg");
        }
        int hIdx = (view.phase == PG_PHASE_INTRO) ? intro_hdri_idx(view.intro_line) : arena_hdri_idx(kit);
        r->curSkyIdx = hIdx;
        if (!r->skyCache[hIdx]) {
            wchar_t hrel[180];
            _snwprintf(hrel, 180, L"assets\\hdri-cc0\\%ls\\latlong.jpg", kHdriNames[hIdx]);
            hrel[179] = 0;
            r->skyCache[hIdx] = load_wic_srv(r->dev, r->ctx, hrel);
        }
        if (r->skyCache[hIdx]) {
            float mSky[16];
            pg_mat4_trs(mSky, L.camera[0], L.camera[1], L.camera[2], 0, 0, 0, 140.f, 140.f, 140.f);
            MeshCB cb;
            UINT stride = (UINT)sizeof(PgVert), offset = 0;
            std::memset(&cb, 0, sizeof(cb));
            std::memcpy(cb.viewProj, r->viewProj, sizeof(cb.viewProj));
            std::memcpy(cb.world, mSky, sizeof(cb.world));
            cb.color[0] = 1.f; cb.color[1] = 1.f; cb.color[2] = 1.f; cb.color[3] = 1.f;
            std::memcpy(cb.camera, L.camera, sizeof(cb.camera));
            cb.extra[0] = 4.f;
            r->ctx->UpdateSubresource(r->meshCB, 0, nullptr, &cb, 0, 0);
            if (r->wrapSamp) {
                r->ctx->PSSetShaderResources(0, 1, &r->skyCache[hIdx]);
                r->ctx->PSSetSamplers(0, 1, &r->wrapSamp);
            }
            r->ctx->IASetVertexBuffers(0, 1, &r->sphere, &stride, &offset);
            r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            r->ctx->RSSetState(r->rsNone);
            r->ctx->OMSetBlendState(r->bsOpaque, nullptr, 0xFFFFFFFFu);
            r->ctx->OMSetDepthStencilState(r->dsOff, 0);
            r->ctx->Draw((UINT)r->sphereN, 0);
            r->ctx->RSSetState(r->rsCull);
        }
    }
    nBoxes = pg_scene_boxes(game, boxes, 32);
    for (alphaPass = 0; alphaPass < 2; alphaPass++) {
        for (i = 0; i < nBoxes; i++) {
            int translucent = boxes[i].rgba[3] < 0.99f;
            if (translucent != alphaPass) continue;
            int matKind = WIN_MAT_FLAT;
            if (!translucent && boxes[i].pos[1] <= 0.1f && boxes[i].size[0] > 4.f && r->courtSRV) matKind = WIN_MAT_COURT;
            else if (translucent && r->glassSRV) matKind = WIN_MAT_GLASS;
            else if (!translucent && boxes[i].size[1] > 0.25f && boxes[i].size[0] < 0.4f && r->metalSRV) matKind = WIN_MAT_METAL;
            float mBox[16];
            pg_mat4_trs(mBox, boxes[i].pos[0], boxes[i].pos[1], boxes[i].pos[2], 0, 0, 0,
                        boxes[i].size[0], boxes[i].size[1], boxes[i].size[2]);
            draw_lit(r, &L, r->cube, r->cubeN, mBox,
                     Rgba{boxes[i].rgba[0], boxes[i].rgba[1], boxes[i].rgba[2], boxes[i].rgba[3]},
                     boxes[i].glow, translucent, matKind);
        }
    }
    {
        WinSceneApi sapi = {r, cb_box_trs, cb_sphere_trs, cb_cyl_trs, cb_cone_trs, cb_disc_trs, cb_flag_quad_draw};
        win_draw_arenas(&sapi, game, &view, &pal);
        win_draw_chars_and_crowd(&sapi, game, &view, &pal);
        flush_flags(r);
        win_draw_fx_and_cinema(&sapi, game, &view, &pal);
        win_draw_plexiglas(&sapi, game, &view, win_nibbles_active());
        win_draw_nibbles(&sapi, &view);
        win_draw_rackets(&sapi, game, &view, &pal);
    }
    if (!win_nibbles_active()) {
        {
            float rad = view.ball_radius * (1.f + 0.28f * r->ballFlash);
            if (rad < 0.05f) rad = PG_BALL_RADIUS;
            float invR = 1.f / rad;
            r->ballRotX += (view.ball_spin[1] * 2.8f + view.ball_vel[2] * invR * 0.55f) * dt_sec;
            r->ballRotY += (view.ball_spin[0] * 3.0f + view.ball_vel[0] * invR * 0.45f) * dt_sec;
            r->ballRotZ += (-view.ball_vel[0] * invR * 0.45f + view.ball_spin[0] * 1.1f) * dt_sec;
            float tint[3];
            int arena = pg_arena_current(game);
            int bcol = pg_opt_get(game, PG_OPT_BALL_COLOR);
            Rgba ball, stripe;
            if (bcol != PG_BALLCOL_AUTO) {
                pg_ball_color_rgb(game, tint);
                ball = Rgba{tint[0], tint[1], tint[2], 1.f};
                stripe = Rgba{tint[0] * 0.75f + 0.25f, tint[1] * 0.75f + 0.25f, tint[2] * 0.75f + 0.25f, 1.f};
            } else {
                pg_ball_country_tint(arena, tint);
                ball = Rgba{0.96f * 0.42f + tint[0] * 0.58f, 0.96f * 0.42f + tint[1] * 0.58f,
                            0.96f * 0.42f + tint[2] * 0.58f, 1.f};
                Rgba stripe0 = kBallStripeColors[r->ballStripeIndex % 7];
                stripe = Rgba{stripe0.r * 0.22f + tint[0] * 0.78f, stripe0.g * 0.22f + tint[1] * 0.78f,
                              stripe0.b * 0.22f + tint[2] * 0.78f, 1.f};
            }
            /* Balle blanche non lumineuse (glow = 0) avec rotation 3D réelle, bandes et 6 repères colorés (touche B). */
            float mBall[16];
            float bx = view.ball[0], by = view.ball[1], bz = view.ball[2];
            {
                PgOzzy ozst;
                if (pg_ozzy_state(game, &ozst) && ozst.tossing) {
                    bx = ozst.toss[0]; by = ozst.toss[1]; bz = ozst.toss[2];
                }
            }
            pg_mat4_trs(mBall, bx, by, bz,
                        r->ballRotX, r->ballRotY, r->ballRotZ, rad * 2.f, rad * 2.f, rad * 2.f);
            draw_lit(r, &L, r->sphere, r->sphereN, mBall, ball, 0.f, 0);
            float mBand1[16], mBand2[16];
            pg_mat4_trs(mBand1, bx, by, bz,
                        r->ballRotX, r->ballRotY, r->ballRotZ, rad * 0.22f, rad * 2.10f, rad * 2.10f);
            draw_lit(r, &L, r->sphere, r->sphereN, mBand1, stripe, 0.f, 0);
            pg_mat4_trs(mBand2, bx, by, bz,
                        r->ballRotX, r->ballRotY, r->ballRotZ, rad * 2.10f, rad * 0.18f, rad * 2.10f);
            draw_lit(r, &L, r->sphere, r->sphereN, mBand2, stripe, 0.f, 0);
            static const float kAxes[6][3] = {
                {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
            };
            float cx = cosf(r->ballRotX), sx = sinf(r->ballRotX);
            float cy = cosf(r->ballRotY), sy = sinf(r->ballRotY);
            float cz = cosf(r->ballRotZ), sz = sinf(r->ballRotZ);
            for (int k = 0; k < 6; k++) {
                float ax = kAxes[k][0], ay = kAxes[k][1], az = kAxes[k][2];
                float x1 = ax * cz - ay * sz, y1 = ax * sz + ay * cz, z1 = az;
                float y2 = y1 * cx - z1 * sx, z2 = y1 * sx + z1 * cx, x2 = x1;
                float x3 = x2 * cy + z2 * sy, z3 = -x2 * sy + z2 * cy, y3 = y2;
                float ms = rad * ((k % 2 == 0) ? 0.36f : 0.28f);
                sphere_at(r, &L, bx + x3 * rad * 0.94f,
                          by + y3 * rad * 0.94f,
                          bz + z3 * rad * 0.94f, ms * 0.5f, stripe, 0.f, 0);
            }
            /* Traînée lumineuse de la grandeur de celle sur Mac derrière la balle. */
            float spd = sqrtf(view.ball_vel[0]*view.ball_vel[0] + view.ball_vel[1]*view.ball_vel[1] + view.ball_vel[2]*view.ball_vel[2]);
            if (spd > 0.5f) {
                float dx = view.ball_vel[0] / spd, dy = view.ball_vel[1] / spd, dz = view.ball_vel[2] / spd;
                float speedK = (spd / 24.f < 1.f) ? (spd / 24.f) : 1.f;
                int trailN = (r->gfxLevel >= PG_GFX_HARD) ? 10 : ((r->gfxLevel <= PG_GFX_LIGHT) ? 3 : 5);
                float glowT = (r->gfxLevel >= PG_GFX_HARD) ? 1.15f : 0.7f;
                for (int ti = 1; ti <= trailN; ti++) {
                    float f = (float)ti;
                    float dist = rad * (1.4f + f * 1.35f * (0.6f + 0.8f * speedK));
                    float ts = rad * ((1.45f - f * 0.12f > 0.28f) ? (1.45f - f * 0.12f) : 0.28f);
                    float ta = (0.36f - f * 0.028f) * (0.5f + 0.5f * speedK);
                    float tc[3];
                    pg_vis_trail_rgb(arena, ti, tc);
                    sphere_at(r, &L, view.ball[0] - dx * dist, view.ball[1] - dy * dist, view.ball[2] - dz * dist,
                              ts * 0.5f, Rgba{tc[0], tc[1], tc[2], (ta > 0.04f ? ta : 0.04f)}, glowT, 1);
                }
            }
            float spinMag = sqrtf(view.ball_spin[0] * view.ball_spin[0] + view.ball_spin[1] * view.ball_spin[1]);
            if (spinMag > 0.30f) {
                float spinK = (spinMag / 6.f < 1.f) ? (spinMag / 6.f) : 1.f;
                Rgba swirl = (view.ball_spin[1] > 0.2f) ? Rgba{1.f, 0.45f, 0.15f, 0.45f * spinK}
                           : Rgba{0.20f, 0.85f, 1.f, 0.45f * spinK};
                for (int si = 0; si < 4; si++) {
                    float a = r->ballRotY * 1.6f + r->ballRotX * 1.4f + (float)si * 1.570796f;
                    sphere_at(r, &L, view.ball[0] + cosf(a) * rad * 1.55f,
                              view.ball[1] + sinf(a) * rad * 1.15f,
                              view.ball[2] + sinf(a + r->ballRotZ) * rad * 0.85f,
                              rad * (0.14f + 0.08f * spinK), swirl, 0.6f, 1);
                }
            }
            sphere_at(r, &L, bx, 0.05f, bz, rad * 1.15f,
                      Rgba{0, 0, 0, 0.35f}, 0, 1);
        }
        /* Raquettes redessinées après le fil de fer pour rester lisibles à 100 %. */
        {
            WinSceneApi sapi = {r, cb_box_trs, cb_sphere_trs, cb_cyl_trs, cb_cone_trs, cb_disc_trs, cb_flag_quad_draw};
            win_draw_rackets(&sapi, game, &view, &pal);
        }
        if ((view.phase == PG_PHASE_PLAY || view.phase == PG_PHASE_PAUSE) && !pg_replay_active(game)) {
            for (int side = 0; side < 2; side++) {
                if (pg_smash_armed(game, side)) {
                    float pp[3], ps[3], m[16];
                    pg_paddle_get(game, side, pp, ps);
                    pg_mat4_trs(m, pp[0], pp[1], pp[2], 0, 0, 0, ps[0] * 1.85f, ps[1] * 2.05f, 1.35f);
                    draw_lit(r, &L, r->sphere, r->sphereN, m, Rgba{1.f, 0.82f, 0.18f, 0.42f}, 1.2f, 1);
                }
            }
            float smash = pg_smash_fx(game);
            if (smash > 0.f) {
                float br = view.ball_radius;
                float d1 = br * (2.6f + 2.4f * (1.f - smash));
                float d2 = br * (4.0f + 4.0f * (1.f - smash));
                sphere_at(r, &L, view.ball[0], view.ball[1], view.ball[2], d1 * 0.5f,
                          Rgba{1.f, 0.90f, 0.40f, 0.65f * smash}, 1.5f, 1);
                sphere_at(r, &L, view.ball[0], view.ball[1], view.ball[2], d2 * 0.5f,
                          Rgba{1.f, 0.62f, 0.12f, 0.30f * smash}, 1.2f, 1);
            }
        }
    }
    if (view.phase == PG_PHASE_PLAY && !win_nibbles_active()) {
        float pts[PG_AIM_MAX][3];
        int na = pg_aim_path(game, pts, PG_AIM_MAX);
        for (i = 0; i < na; i += 2) {
            box_at(r, &L, pts[i][0], pts[i][1], pts[i][2], 0.12f, 0.12f, 0.12f,
                   rgb3(pal.accent, 0.9f), 0.8f, 1);
        }
    }
    for (i = 1; i < r->trailN; i++) {
        float f = 1.f - (float)i / (float)r->trailN;
        float tc[3];
        pg_vis_trail_rgb(pg_arena_current(game), i, tc);
        box_at(r, &L, r->trail[i][0], r->trail[i][1], r->trail[i][2],
               0.12f * f + 0.04f, 0.12f * f + 0.04f, 0.12f * f + 0.04f,
               Rgba{tc[0], tc[1], tc[2], 0.35f * f}, 0.4f, 1);
    }
    if (pg_opt_get(game, PG_OPT_PARTICLES)) {
        for (i = 0; i < r->partN; i++) {
            Part *p = &r->parts[i];
            float a = p->life / (p->maxl > 0.01f ? p->maxl : 0.01f);
            box_at(r, &L, p->x, p->y, p->z, p->s, p->s, p->s,
                   Rgba{p->r, p->g, p->b, 0.85f * a}, 0.6f, 1);
        }
    }

    if (win_nibbles_active()) {
        const PgNibbles *nb = win_nibbles_state();
        char line[128];
        float flash = win_nibbles_flash();
        int fk = win_nibbles_flash_kind();
        float banA = win_nibbles_banner_a();
        int bats = 0, lives = 0, level = 1, dir = 0, nextDir = 0;
        pg_nibbles_hud_rafraichir(nb);
        if (flash > 0.f) {
            float a = flash * (fk == 2 ? 0.38f : 0.18f);
            Rgba fc = (fk == 2) ? Rgba{0.85f, 0.08f, 0.10f, a}
                    : (fk == 1) ? Rgba{0.95f, 0.85f, 0.20f, a}
                                : Rgba{0.25f, 0.90f, 0.55f, a};
            solid(r, 0, 0, W, H, fc);
        }
        solid(r, 0, 0, W, 92.f * u, Rgba{0.02f, 0.03f, 0.06f, 0.78f});
        solid(r, 0, H - 44.f * u, W, 44.f * u, Rgba{0.02f, 0.03f, 0.06f, 0.62f});
        text_at(r, 22.f * u, 12.f * u, 15.f * u, "NIBBLES 3D", Rgba{0.35f, 0.95f, 0.45f, 1});
        if (nb) {
            int i;
            const char *arrow = ">";
            bats = nb->bats_eaten;
            lives = nb->lives;
            level = nb->level;
            dir = nb->dir;
            nextDir = nb->next_dir;
            if (nb->phase == PG_NIB_LEVEL_CLEAR) {
                bats = PG_NIBBLES_BATS_PER_LEVEL;
                if (level > 1) level -= 1;
            }
            std::snprintf(line, sizeof(line), "%d", nb->score);
            text_at(r, 22.f * u, 36.f * u, 32.f * u, line, Rgba{1.f, 0.96f, 0.72f, 1});
            std::snprintf(line, sizeof(line), "Score    Record %d", win_nibbles_record());
            text_at(r, 22.f * u, 70.f * u, 13.f * u, line, Rgba{0.78f, 0.82f, 0.90f, 1});
            std::snprintf(line, sizeof(line), "Niveau %d   Col %d   Rang %d",
                          level, (int)nb->sx[0] + 1, (int)nb->sy[0] + 1);
            text_c(r, W * 0.5f, 18.f * u, 22.f * u, line, Rgba{0.90f, 0.94f, 1.f, 1});
            if (dir == PG_NIB_DIR_UP) arrow = "^";
            else if (dir == PG_NIB_DIR_DOWN) arrow = "v";
            else if (dir == PG_NIB_DIR_LEFT) arrow = "<";
            std::snprintf(line, sizeof(line), "Cap %s", arrow);
            if (nextDir != dir) {
                const char *na = ">";
                if (nextDir == PG_NIB_DIR_UP) na = "^";
                else if (nextDir == PG_NIB_DIR_DOWN) na = "v";
                else if (nextDir == PG_NIB_DIR_LEFT) na = "<";
                std::snprintf(line, sizeof(line), "Cap %s  >  %s", arrow, na);
            }
            text_c(r, W * 0.5f, 50.f * u, 14.f * u, line, Rgba{0.70f, 0.88f, 0.78f, 1});
            text_r(r, W - 22.f * u, 14.f * u, 14.f * u, "Vies", Rgba{0.78f, 0.82f, 0.90f, 1});
            for (i = 0; i < 3; i++) {
                float px = W - 118.f * u + i * 30.f * u;
                int on = i < lives;
                solid(r, px, 36.f * u, 22.f * u, 18.f * u,
                      on ? Rgba{0.95f, 0.28f, 0.32f, 1} : Rgba{0.22f, 0.18f, 0.22f, 0.9f});
            }
            std::snprintf(line, sizeof(line), "Chauves-souris  %d/9", bats);
            text_r(r, W - 22.f * u, 62.f * u, 14.f * u, line, Rgba{0.90f, 0.86f, 0.98f, 1});
            for (i = 0; i < PG_NIBBLES_BATS_PER_LEVEL; i++) {
                float px = W - 22.f * u - (PG_NIBBLES_BATS_PER_LEVEL - i) * 14.f * u;
                solid(r, px, 80.f * u, 10.f * u, 8.f * u,
                      i < bats ? Rgba{0.95f, 0.55f, 0.95f, 1} : Rgba{0.22f, 0.18f, 0.26f, 0.9f});
            }
            if (banA > 0.02f && win_nibbles_banner()[0]) {
                text_c(r, W * 0.5f, H * 0.18f, 28.f * u, win_nibbles_banner(),
                       Rgba{0.95f, 0.98f, 0.90f, banA});
            } else if (nb->phase == PG_NIB_PLAY && nb->phase_sec < 1.6f) {
                text_c(r, W * 0.5f, H * 0.18f, 20.f * u, pg_nibbles_replique(nb),
                       Rgba{0.95f, 0.98f, 0.90f, 1});
            }
            if (nb->phase == PG_NIB_INTRO) {
                float pw = 640.f * u, ph = 120.f * u;
                frame_box(r, (W - pw) * 0.5f, H * 0.72f, pw, ph,
                          Rgba{0.04f, 0.03f, 0.08f, 0.88f}, Rgba{0.35f, 0.95f, 0.45f, 1}, 2.f * u);
                text_c(r, W * 0.5f, H * 0.72f + 22.f * u, 22.f * u, pg_nibbles_replique(nb),
                       Rgba{0.90f, 0.98f, 0.88f, 1});
                text_c(r, W * 0.5f, H * 0.72f + 64.f * u, 16.f * u,
                       "Entrée / A pour passer l'intro", Rgba{1, 1, 1, 1});
            } else if (nb->phase == PG_NIB_GAME_OVER) {
                float pw = 720.f * u, ph = 230.f * u;
                frame_box(r, (W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph,
                          Rgba{0.05f, 0.04f, 0.08f, 0.92f}, Rgba{1.f, 0.82f, 0.30f, 1}, 2.f * u);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 22.f * u, 28.f * u, "Partie terminée",
                       Rgba{1.f, 0.85f, 0.35f, 1});
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 68.f * u, 16.f * u, pg_nibbles_replique(nb),
                       Rgba{1.f, 0.72f, 0.72f, 1});
                std::snprintf(line, sizeof(line), "Score %d     Record %d", nb->score, win_nibbles_record());
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 108.f * u, 20.f * u, line, Rgba{1, 1, 1, 1});
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 160.f * u, 16.f * u,
                       "Entrée / A : rejouer     Échap / B : Pong 3D", Rgba{0.82f, 0.86f, 0.92f, 1});
            } else if (nb->phase == PG_NIB_DEAD) {
                float pw = 640.f * u, ph = 170.f * u;
                frame_box(r, (W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph,
                          Rgba{0.08f, 0.03f, 0.04f, 0.90f}, Rgba{1.f, 0.35f, 0.35f, 1}, 2.f * u);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 24.f * u, 22.f * u, pg_nibbles_replique(nb),
                       Rgba{1.f, 0.40f, 0.40f, 1});
                std::snprintf(line, sizeof(line), "Vies restantes : %d", nb->lives);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 78.f * u, 18.f * u, line, Rgba{1.f, 0.82f, 0.82f, 1});
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 118.f * u, 14.f * u, "Reprise automatique",
                       Rgba{0.86f, 0.80f, 0.80f, 1});
            } else if (nb->phase == PG_NIB_LEVEL_CLEAR) {
                float pw = 680.f * u, ph = 190.f * u;
                int done = nb->level > 1 ? nb->level - 1 : 1;
                frame_box(r, (W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph,
                          Rgba{0.04f, 0.06f, 0.08f, 0.92f}, Rgba{0.45f, 0.95f, 1.f, 1}, 2.f * u);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 22.f * u, 28.f * u, pg_nibbles_replique(nb),
                       Rgba{0.55f, 0.98f, 1.f, 1});
                std::snprintf(line, sizeof(line), "Niveau %d terminé    Score %d", done, nb->score);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 74.f * u, 18.f * u, line, Rgba{0.86f, 0.96f, 1.f, 1});
                std::snprintf(line, sizeof(line), "Prochain : niveau %d", nb->level);
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 112.f * u, 16.f * u, line, Rgba{0.95f, 0.90f, 0.55f, 1});
                text_c(r, W * 0.5f, (H - ph) * 0.5f + 148.f * u, 14.f * u, "Préparez-vous",
                       Rgba{0.78f, 0.84f, 0.90f, 1});
            }
        }
        if (win_nibbles_paused()) {
            float pw = 520.f * u, rowH = 48.f * u;
            float ph = 86.f * u + 3.f * rowH;
            float px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
            const char *labs[3] = {"Reprendre", "Recommencer", "Retour à Pong 3D"};
            int i, sel = win_nibbles_pause_sel();
            solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.50f});
            frame_box(r, px, py, pw, ph, Rgba{0.04f, 0.03f, 0.08f, 0.94f}, Rgba{0.35f, 0.95f, 0.45f, 1}, 2.f * u);
            text_c(r, W * 0.5f, py + 16.f * u, 26.f * u, "Pause", Rgba{0.35f, 0.95f, 0.45f, 1});
            for (i = 0; i < 3; i++) {
                float y = py + 64.f * u + i * rowH;
                float bx = px + 28.f * u, bw = pw - 56.f * u, bh = rowH - 8.f * u;
                int on = (i == sel);
                frame_box(r, bx, y, bw, bh,
                          on ? Rgba{0.12f, 0.42f, 0.22f, 0.55f} : Rgba{0, 0, 0, 0.25f},
                          on ? Rgba{0.55f, 1.f, 0.65f, 1} : Rgba{0.35f, 0.95f, 0.45f, 0.45f}, 1.5f * u);
                text_c(r, W * 0.5f, y + 8.f * u, 18.f * u, labs[i], on ? Rgba{1, 1, 1, 1} : Rgba{0.78f, 0.82f, 0.88f, 1});
                add_hit(r, 6, i, bx, y, bw, bh);
            }
        }
        text_c(r, W * 0.5f, H - 30.f * u, 15.f * u,
               "Flèches / WASD / stick    P / Start : pause    Échap : pause ou quitter",
               Rgba{0.82f, 0.86f, 0.92f, 1});
    } else switch (view.phase) {
    case PG_PHASE_INTRO:
        solid(r, 0, 0, W, 64.f * u, Rgba{0, 0, 0, 0.55f});
        solid(r, 0, H - 64.f * u, W, 64.f * u, Rgba{0, 0, 0, 0.55f});
        text_c(r, W * 0.5f, H * 0.28f, 28.f * u, "Krackhead Productions", Rgba{0.96f, 0.90f, 0.72f, 1});
        text_c(r, W * 0.5f, H * 0.40f, 48.f * u, view.intro_text ? view.intro_text : "", Rgba{1, 1, 1, 1});
        text_c(r, W * 0.5f, H - 48.f * u, 16.f * u, pg_ui(PG_UI_SKIP_HINT), Rgba{0.85f, 0.88f, 0.94f, 1});
        break;
    case PG_PHASE_TITLE:
        draw_menu(r, game, &view, W, H, u, &pal);
        break;
    case PG_PHASE_SELECT:
        draw_select(r, game, W, H, u, &pal);
        break;
    case PG_PHASE_ARENA:
        draw_arena_phase(r, game, W, H, u, &pal);
        break;
    case PG_PHASE_BRIEFING:
        draw_brief(r, game, W, H, u, &pal);
        break;
    case PG_PHASE_TRANSIT:
        draw_transit(r, game, W, H, u, &pal);
        break;
    case PG_PHASE_PLAY:
    case PG_PHASE_PAUSE:
        draw_hud(r, game, &view, W, H, u, &pal);
        if (view.phase == PG_PHASE_PAUSE) draw_pause(r, game, W, H, u, &pal);
        break;
    case PG_PHASE_OVER:
        draw_hud(r, game, &view, W, H, u, &pal);
        draw_over(r, &view, W, H, u, &pal);
        break;
    default:
        break;
    }
    {
        const char *bandeau = pg_commentateur_bandeau();
        const char *toast = pg_succes_toast();
        const char *joual = pg_joual_bandeau();
        if (!win_nibbles_active() && bandeau && bandeau[0] &&
            (view.phase == PG_PHASE_PLAY || view.phase == PG_PHASE_PAUSE || view.phase == PG_PHASE_OVER)) {
            solid(r, W * 0.12f, H - 92.f * u, W * 0.76f, 36.f * u, Rgba{0.04f, 0.03f, 0.08f, 0.78f});
            text_c(r, W * 0.5f, H - 84.f * u, 16.f * u, bandeau, rgb3(pal.accent2, 1));
        }
        if (joual && joual[0])
            text_c(r, W * 0.5f, 6.f * u, 13.f * u, joual, Rgba{1.f, 0.72f, 0.28f, 1});
        if (toast && toast[0]) {
            solid(r, W * 0.22f, 26.f * u, W * 0.56f, 32.f * u, Rgba{0.10f, 0.08f, 0.02f, 0.86f});
            text_c(r, W * 0.5f, 32.f * u, 16.f * u, toast, Rgba{1.f, 0.90f, 0.45f, 1});
        }
    }
    if (r->tourOpen) draw_tour(r, W, H, u, &pal);
    if (r->quitOpen) draw_quit(r, W, H, u, &pal);
    if (win_nibbles_options_open()) {
        float pw = 760.f * u, rowH = 46.f * u;
        float ph = 168.f * u + 4.f * rowH;
        float px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
        int i, sel = win_nibbles_options_sel();
        const char *speed = "Normale";
        char line[96];
        if (win_nibbles_opt_speed() <= 0) speed = "Lente";
        else if (win_nibbles_opt_speed() >= 2) speed = "Rapide";
        solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.55f});
        frame_box(r, px, py, pw, ph, Rgba{0.04f, 0.03f, 0.08f, 0.95f}, Rgba{0.35f, 0.95f, 0.45f, 1}, 2.f * u);
        text_c(r, W * 0.5f, py + 16.f * u, 26.f * u, "Options Nibbles 3D", Rgba{0.35f, 0.95f, 0.45f, 1});
        text_c(r, W * 0.5f, py + 50.f * u, 14.f * u,
               "Gauche / droite : changer    Entrée : valider    Échap : fermer",
               Rgba{0.78f, 0.84f, 0.90f, 1});
        for (i = 0; i < 4; i++) {
            float y = py + 82.f * u + i * rowH;
            float bx = px + 28.f * u, bw = pw - 56.f * u, bh = rowH - 8.f * u;
            int on = (i == sel);
            const char *lab = "Retour";
            line[0] = 0;
            if (i == 0) {
                lab = "Vitesse de départ";
                std::snprintf(line, sizeof(line), "%s", speed);
            } else if (i == 1) {
                lab = "Volume musique";
                std::snprintf(line, sizeof(line), "%d / 10", win_nibbles_opt_music());
            } else if (i == 2) {
                lab = "Volume effets";
                std::snprintf(line, sizeof(line), "%d / 10", win_nibbles_opt_sfx());
            }
            frame_box(r, bx, y, bw, bh,
                      on ? Rgba{0.12f, 0.42f, 0.22f, 0.55f} : Rgba{0, 0, 0, 0.25f},
                      on ? Rgba{0.55f, 1.f, 0.65f, 1} : Rgba{0.35f, 0.95f, 0.45f, 0.45f}, 1.5f * u);
            text_at(r, bx + 16.f * u, y + 8.f * u, 17.f * u, lab, on ? Rgba{1, 1, 1, 1} : Rgba{0.80f, 0.84f, 0.90f, 1});
            if (line[0]) text_r(r, bx + bw - 16.f * u, y + 8.f * u, 17.f * u, line, Rgba{0.95f, 0.90f, 0.55f, 1});
            add_hit(r, 7, i, bx, y, bw, bh);
        }
        text_c(r, W * 0.5f, py + ph - 78.f * u, 14.f * u,
               "Clavier : flèches / WASD    Entrée / Espace    P pause    Échap",
               Rgba{0.86f, 0.90f, 0.94f, 1});
        text_c(r, W * 0.5f, py + ph - 52.f * u, 14.f * u,
               "Manette : stick / croix    A action    Start ou B pause    Y au menu",
               Rgba{0.86f, 0.90f, 0.94f, 1});
        text_c(r, W * 0.5f, py + ph - 26.f * u, 13.f * u,
               "Sauvegarde : %APPDATA%\\Pong3D\\nibbles-options.txt",
               Rgba{0.68f, 0.74f, 0.80f, 1});
    }
    if (!r->version[0]) { /* déjà posé dans le HUD de jeu */ }
    else if (view.phase != PG_PHASE_PLAY && view.phase != PG_PHASE_PAUSE && view.phase != PG_PHASE_OVER)
        text_at(r, 12.f * u, H - 20.f * u, 12.f * u, r->version, Rgba{0.62f, 0.66f, 0.74f, 1});

    if (pg_opt_get(game, PG_OPT_SHOW_FPS)) {
        char fbuf[64];
        int fpsI = r->liveFps > 0 ? (int)floorf(r->liveFps + 0.5f) : 0;
        int ping = pg_net_ping_ms(game);
        float fu = H / 900.f;
        float sz = 15.f * fu, padX = 10.f * fu, padY = 5.f * fu;
        if (ping > 0) std::snprintf(fbuf, sizeof(fbuf), "%d FPS  ·  %d ms", fpsI, ping);
        else std::snprintf(fbuf, sizeof(fbuf), "%d FPS", fpsI);
        float bw = measure(fbuf, sz) + padX * 2.f;
        float bx = W - 16.f * fu - bw, by = 14.f * fu;
        solid(r, bx, by, bw, sz + padY * 2.f, Rgba{0.04f, 0.06f, 0.12f, 0.72f});
        text_at(r, bx + padX, by + padY, sz, fbuf, Rgba{0.78f, 0.96f, 1.f, 0.95f});
    }
    if (bloomActive) bloom_end(r, game);
    bind_ui(r);
    if (!r->ui.empty()) {
        D3D11_MAPPED_SUBRESOURCE map;
        UINT n = (UINT)r->ui.size();
        if (n > (UINT)kUiMax) n = (UINT)kUiMax;
        if (SUCCEEDED(r->ctx->Map(r->uiVB, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            std::memcpy(map.pData, r->ui.data(), n * sizeof(UiVert));
            r->ctx->Unmap(r->uiVB, 0);
            UINT stride = sizeof(UiVert), offset = 0;
            r->ctx->IASetVertexBuffers(0, 1, &r->uiVB, &stride, &offset);
            r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            r->ctx->Draw(n, 0);
        }
    }

    if (shot) {
        int b = 0;
        if (!save_bmp(r, shot, &b))
            std::fprintf(stderr, "Echec de l'ecriture de la capture\n");
        if (bright) *bright = b;
    }
    {
        HRESULT phr = r->swap->Present(r->vsync ? 1 : 0, 0);
        if (phr == DXGI_ERROR_DEVICE_REMOVED || phr == DXGI_ERROR_DEVICE_RESET) return 0;
    }
    return 1;
}
