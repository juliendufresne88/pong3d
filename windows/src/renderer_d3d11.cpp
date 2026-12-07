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
#include "version.gen.h"

namespace {

constexpr int kUiMax = 65536;
constexpr int kHitMax = 96;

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
    "SamplerState smp0 : register(s0);\n"
    "struct Vin { float3 pos : POSITION; float3 nrm : NORMAL; };\n"
    "struct Vout { float4 pos : SV_Position; float3 nrm : TEXCOORD0; float3 wp : TEXCOORD1; };\n"
    "Vout vs_main(Vin i) {\n"
    "  Vout o;\n"
    "  float4 wp = mul(world, float4(i.pos, 1));\n"
    "  o.pos = mul(viewProj, wp);\n"
    "  float3 sx = float3(length(world[0].xyz), length(world[1].xyz), length(world[2].xyz));\n"
    "  o.nrm = i.nrm / max(sx, float3(1e-4, 1e-4, 1e-4));\n"
    "  o.wp = wp.xyz;\n"
    "  return o;\n"
    "}\n"
    "float4 ps_main(Vout i) : SV_Target {\n"
    "  float3 n = normalize(i.nrm);\n"
    "  float3 base = color.rgb;\n"
    "  if (extra.x > 0.5) {\n"
    "    float2 uv = i.wp.xz * 0.22;\n"
    "    base *= tex0.Sample(smp0, uv).rgb * 1.25;\n"
    "  }\n"
    "  float ndl = saturate(dot(n, normalize(lightDir.xyz)));\n"
    "  float3 lit = base * lightColor.rgb * (lightDir.w + ndl);\n"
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
    ID3D11InputLayout *ilMesh = nullptr;
    ID3D11InputLayout *ilUi = nullptr;
    ID3D11Buffer *cube = nullptr;
    ID3D11Buffer *sphere = nullptr;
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
    int vw = 0, vh = 0;
    int vsync = 1;
    int bgra = 0;
    int skip = 0;
    int quitOpen = 0, quitSel = 1, tourOpen = 0;
    float viewProj[16] = {};
    float ballFlash = 0;
    char note[160] = {};
    char version[80] = {};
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
    ID3D11SamplerState *wrapSamp = nullptr;
    int courtKitLoaded = -1;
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
    float u = 127.5f / 128.f;
    float v = 63.5f / 64.f;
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
        uint32_t f = pg_glyph_fold(cp);
        if (f < 32 || f > 126) f = '?';
        if (f != ' ') {
            int idx = (int)f - 32;
            int col = idx % 16;
            int row = idx / 16;
            float u0 = (col * 8) / 128.f;
            float v0 = (row * 8) / 64.f;
            float u1 = (col * 8 + 8) / 128.f;
            float v1 = (row * 8 + 8) / 64.f;
            quad(r, x, y, size, size, u0, v0, u1, v1, c);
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
              const float world[16], Rgba c, float glow, int alpha, float useTex = 0.f) {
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
    cb.extra[0] = useTex;
    r->ctx->UpdateSubresource(r->meshCB, 0, nullptr, &cb, 0, 0);
    if (useTex > 0.5f && r->courtSRV && r->wrapSamp) {
        r->ctx->PSSetShaderResources(0, 1, &r->courtSRV);
        r->ctx->PSSetSamplers(0, 1, &r->wrapSamp);
    }
    r->ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    r->ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r->ctx->OMSetBlendState(alpha ? r->bsAlpha : r->bsOpaque, nullptr, 0xFFFFFFFFu);
    r->ctx->OMSetDepthStencilState(alpha ? r->dsRead : r->dsWrite, 0);
    r->ctx->Draw((UINT)count, 0);
}

static const wchar_t *court_kit_name(int kit) {
    switch (kit) {
    case 0: case 10: case 11: case 17: case 21: case 24: return L"asphalte-piste";
    case 2: case 4: case 13: case 16: case 20: return L"piste-bleue";
    case 1: case 8: case 9: case 12: return L"caoutchouc-gym";
    default: return L"parquet-gymnase";
    }
}

static ID3D11ShaderResourceView *load_wic_srv(ID3D11Device *dev, const wchar_t *relPath) {
    wchar_t exe[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t *sl = wcsrchr(exe, L'\\');
    if (sl) *sl = 0;
    _snwprintf(path, MAX_PATH, L"%ls\\%ls", exe, relPath);
    path[MAX_PATH - 1] = 0;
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
                td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
                td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                td.SampleDesc.Count = 1;
                td.Usage = D3D11_USAGE_IMMUTABLE;
                td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA sd = {px.data(), w * 4, 0};
                if (SUCCEEDED(dev->CreateTexture2D(&td, &sd, &tex)) && tex)
                    dev->CreateShaderResourceView(tex, nullptr, &srv);
            }
        }
    }
    rel(tex); rel(conv); rel(frm); rel(dec); rel(fac);
    return srv;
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
        text_at(r, px + 28.f * u, y, fs, label ? label : "", lc);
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
    if (page == PG_PAGE_NET && r->note[0])
        text_at(r, px, py + ph + 10.f * u, 15.f * u, r->note, accent2);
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
    char line[128];
    if (left < 0) left = 0;
    std::snprintf(line, sizeof(line), "En route  %d", (left + 999) / 1000);
    text_c(r, W * 0.5f, H * 0.5f - 40.f * u, 36.f * u, line, rgb3(pal->accent, 1));
    text_c(r, W * 0.5f, H * 0.5f + 10.f * u, 18.f * u, pg_arena_name(pg_arena_current(g)), rgb3(pal->accent2, 1));
    text_c(r, W * 0.5f, H * 0.5f + 48.f * u, 15.f * u, "Une touche pour entrer tout de suite", Rgba{0.8f, 0.84f, 0.9f, 1});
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
    (void)g;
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

void draw_tour(PgWinRenderer *r, float W, float H, float u, const PgPalette *pal) {
    Rgba panel = {0.05f, 0.04f, 0.09f, 0.94f};
    float pw = 720.f * u, ph = 220.f * u;
    solid(r, 0, 0, W, H, Rgba{0, 0, 0, 0.55f});
    frame_box(r, (W - pw) * 0.5f, (H - ph) * 0.5f, pw, ph, panel, rgb3(pal->accent, 1), 2.f * u);
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 24.f * u, 26.f * u, "Tournoi des nations", rgb3(pal->accent, 1));
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 80.f * u, 16.f * u, "Entree : lancer un match", Rgba{0.95f, 0.96f, 0.98f, 1});
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 112.f * u, 16.f * u, "Echap : retour au menu", Rgba{0.75f, 0.78f, 0.84f, 1});
    text_c(r, W * 0.5f, (H - ph) * 0.5f + 150.f * u, 14.f * u,
           "Le tableau complet des series reste celui du client Mac.", Rgba{0.65f, 0.68f, 0.76f, 1});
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

    r->cubeN = pg_mesh_cube(nullptr, 0);
    cube = new PgVert[(size_t)r->cubeN];
    pg_mesh_cube(cube, r->cubeN);
    r->sphereN = pg_mesh_sphere(nullptr, 0, 12, 16);
    sphere = new PgVert[(size_t)r->sphereN];
    pg_mesh_sphere(sphere, r->sphereN, 12, 16);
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

    atlas = new uint8_t[128 * 64];
    std::memset(atlas, 0, 128 * 64);
    for (int cp = 32; cp <= 126; cp++) {
        uint8_t rows[8];
        int idx = cp - 32;
        int col = idx % 16;
        int row = idx / 16;
        int y, x;
        pg_glyph_rows((uint32_t)cp, rows);
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                int on = (rows[y] & (1u << x)) != 0;
                atlas[(row * 8 + y) * 128 + col * 8 + x] = on ? 255 : 0;
            }
        }
    }
    atlas[63 * 128 + 127] = 255;
    {
        D3D11_TEXTURE2D_DESC td = {};
        D3D11_SUBRESOURCE_DATA init = {};
        td.Width = 128; td.Height = 64; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        init.pSysMem = atlas;
        init.SysMemPitch = 128;
        hr = r->dev->CreateTexture2D(&td, &init, &r->font);
        if (SUCCEEDED(hr)) hr = r->dev->CreateShaderResourceView(r->font, nullptr, &r->fontSRV);
    }
    delete[] atlas;
    if (FAILED(hr) || !r->fontSRV) { pg_win_renderer_destroy(r); return nullptr; }

    {
        D3D11_SAMPLER_DESC s = {};
        s.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        s.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        s.MaxLOD = 0;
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
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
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

extern "C" void pg_win_renderer_destroy(PgWinRenderer *r) {
    if (!r) return;
    if (r->ctx) r->ctx->ClearState();
    rel(r->rsNone); rel(r->rsCull);
    rel(r->dsOff); rel(r->dsRead); rel(r->dsWrite);
    rel(r->bsAlpha); rel(r->bsOpaque);
    rel(r->courtSRV); rel(r->wrapSamp);
    rel(r->samp); rel(r->fontSRV); rel(r->font);
    rel(r->uiVB); rel(r->uiCB); rel(r->meshCB);
    rel(r->sphere); rel(r->cube);
    rel(r->ilUi); rel(r->ilMesh);
    rel(r->psUi); rel(r->vsUi); rel(r->psMesh); rel(r->vsMesh);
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
    if (n > 16) n = 16;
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
    pg_scene_camera(game, eye, tgt, up, &fov);
    pg_scene_light(game, ldir, lcol, &amb);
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
    L.fog[0] = pal.fog[0]; L.fog[1] = pal.fog[1]; L.fog[2] = pal.fog[2]; L.fog[3] = 0.028f;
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
    r->ctx->OMSetRenderTargets(1, &r->rtv, r->dsv);
    r->ctx->ClearRenderTargetView(r->rtv, clearc);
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
    {
        int kit = pg_arena_current(game);
        if (kit != r->courtKitLoaded) {
            rel(r->courtSRV);
            r->courtKitLoaded = kit;
            wchar_t relp[160];
            _snwprintf(relp, 160, L"assets\\textures-cc0\\%ls\\albedo.jpg", court_kit_name(kit));
            relp[159] = 0;
            r->courtSRV = load_wic_srv(r->dev, relp);
        }
    }
    nBoxes = pg_scene_boxes(game, boxes, 32);
    for (alphaPass = 0; alphaPass < 2; alphaPass++) {
        for (i = 0; i < nBoxes; i++) {
            int translucent = boxes[i].rgba[3] < 0.99f;
            if (translucent != alphaPass) continue;
            float useTex = (!translucent && boxes[i].pos[1] <= 0.1f && boxes[i].size[0] > 4.f && r->courtSRV) ? 1.f : 0.f;
            float mBox[16];
            pg_mat4_trs(mBox, boxes[i].pos[0], boxes[i].pos[1], boxes[i].pos[2], 0, 0, 0,
                        boxes[i].size[0], boxes[i].size[1], boxes[i].size[2]);
            draw_lit(r, &L, r->cube, r->cubeN, mBox,
                     Rgba{boxes[i].rgba[0], boxes[i].rgba[1], boxes[i].rgba[2], boxes[i].rgba[3]},
                     boxes[i].glow, translucent, useTex);
        }
    }
    /* Gradins 25° (même géométrie C que le Mac). */
    {
        int nStand = pg_stand_box_count();
        for (i = 0; i < nStand; i++) {
            PgStandBox sb = {};
            if (!pg_stand_box(i, &sb)) continue;
            Rgba sc = (sb.kind == PG_STAND_BOX_LIGHT) ? rgb3(pal.accent, 0.9f)
                    : (sb.kind == PG_STAND_BOX_NOSING) ? Rgba{0.42f, 0.44f, 0.50f, 1.f}
                    : (sb.kind == PG_STAND_BOX_RAIL) ? Rgba{0.35f, 0.38f, 0.44f, 0.85f}
                    : Rgba{0.12f, 0.14f, 0.19f, 1.f};
            float sg = (sb.kind == PG_STAND_BOX_LIGHT) ? 0.55f : 0.f;
            int sa = (sb.kind == PG_STAND_BOX_RAIL) ? 1 : 0;
            box_at(r, &L, sb.x, sb.y, sb.z, sb.sx, sb.sy, sb.sz, sc, sg, sa);
        }
        /* Spectateurs 3D + boissons dans les gradins (même grille que Mac). */
        int seatN = pg_stand_seat_count();
        int arenaIdx = pg_arena_current(game);
        float tNow = (float)view.time_sec;
        int stride = (pg_opt_get(game, PG_OPT_GFX) == PG_GFX_HARD) ? 3 : 6;
        for (int si = 0; si < seatN; si += stride) {
            PgStandSeat seat = {};
            if (!pg_stand_seat(si, &seat)) continue;
            float wave = sinf(tNow * 2.2f - seat.foot_z * 0.38f + (float)si * 0.13f);
            float bob = (wave > 0.f ? wave * wave * 0.08f : 0.f);
            Rgba shirt = (si % 3 == 0) ? rgb3(pal.paddle_l, 1.f)
                       : (si % 3 == 1) ? rgb3(pal.paddle_r, 1.f)
                       : rgb3(pal.accent, 1.f);
            box_at(r, &L, seat.foot_x, seat.foot_y + 0.56f + bob, seat.foot_z,
                   0.24f, 0.42f, 0.18f, shirt, 0.f, 0);
            box_at(r, &L, seat.foot_x, seat.foot_y + 0.88f + bob, seat.foot_z,
                   0.18f, 0.18f, 0.18f, Rgba{0.78f, 0.62f, 0.50f, 1.f}, 0.f, 0);
            if (seat.lod <= 1 && (si % 5 == 0)) {
                PgCrowdDrink dr = {};
                pg_crowd_drink((unsigned)(arenaIdx * 97 + 13), seat.global_row, 0, seat.slot, 0, &dr);
                if (dr.kind != PG_DRINK_NONE) {
                    Rgba dc = (dr.brand == PG_DRINK_GATORADE) ? Rgba{0.98f, 0.48f, 0.06f, 1.f} : Rgba{0.96f, 0.78f, 0.18f, 1.f};
                    box_at(r, &L, seat.foot_x + 0.16f, seat.foot_y + 0.62f + bob, seat.foot_z + 0.08f,
                           0.06f, 0.14f, 0.06f, dc, 0.08f, 0);
                }
            }
        }
    }
    /* Intro 3D : logo Krackhead Productions en volume & balle scénarisée. */
    if (view.phase == PG_PHASE_INTRO) {
        float tNow = (float)view.time_sec;
        float sp[3] = {};
        if (pg_intro_script_ball(view.intro_line, 0.5f, sp)) {
            sphere_at(r, &L, sp[0], sp[1], sp[2], 0.22f, Rgba{0.96f, 0.96f, 0.96f, 1.f}, 0.f, 0);
        }
        float spinY = tNow * 1.1f;
        float mLogo[16];
        pg_mat4_trs(mLogo, 0.f, 3.4f + sinf(tNow * 1.6f) * 0.18f, 0.f, 0.22f, spinY, 0.12f, 1.25f, 1.25f, 1.25f);
        draw_lit(r, &L, r->cube, r->cubeN, mLogo, rgb3(pal.accent, 1.f), 0.35f, 0);
        /* Couronne de blocs autour du logo Krackhead 3D. */
        for (int ki = 0; ki < 6; ki++) {
            float ka = spinY * 1.4f + (float)ki * 1.047197f;
            float kx = cosf(ka) * 1.55f, kz = sinf(ka) * 1.55f;
            float ky = 3.4f + sinf(tNow * 2.2f + (float)ki) * 0.25f;
            float mK[16];
            pg_mat4_trs(mK, kx, ky, kz, ka, spinY, 0.f, 0.34f, 0.34f, 0.34f);
            draw_lit(r, &L, r->cube, r->cubeN, mK, rgb3(pal.paddle_l, 1.f), 0.45f, 0);
        }
    }
    /* Joueurs 3D visibles et animés (foulée, inclinaison, frappe). */
    if (view.phase == PG_PHASE_PLAY || view.phase == PG_PHASE_PAUSE || view.phase == PG_PHASE_OVER ||
        view.phase == PG_PHASE_BRIEFING || view.phase == PG_PHASE_TRANSIT || view.phase == PG_PHASE_ARENA) {
        float tNow = (float)view.time_sec;
        float sideOff = (pg_opt_get(game, PG_OPT_CAMERA) == PG_CAM_DERRIERE) ? 1.25f : 0.f;
        for (int side = 0; side < 2; side++) {
            int cid = pg_char_id(game, side);
            const auto *ch = pg_char_get(cid);
            if (!ch) continue;
            float px = (side == 0) ? view.paddle_l[0] : view.paddle_r[0];
            float pz = (side == 0) ? (view.court_len * 0.5f + 1.6f) : (-view.court_len * 0.5f - 1.6f);
            if (side == 0 && sideOff > 0) px += (px >= 0 ? -sideOff : sideOff);
            float h = ch->body.height * 2.2f;
            float hit = pg_char_hit(game, side);
            float leg = sinf(tNow * 9.f + (float)cid) * 0.22f;
            float smash = hit * 0.65f;
            float arm = sinf(tNow * 5.f + (float)cid) * 0.22f + smash;
            Rgba cNeon = Rgba{((ch->neon >> 16) & 255) / 255.f, ((ch->neon >> 8) & 255) / 255.f, (ch->neon & 255) / 255.f, 1.f};
            Rgba cAcc = Rgba{((ch->accent >> 16) & 255) / 255.f, ((ch->accent >> 8) & 255) / 255.f, (ch->accent & 255) / 255.f, 1.f};
            float y0 = 0.15f + smash * 0.35f;
            box_at(r, &L, px, y0 + h * 0.55f, pz, 0.44f, 0.52f * h, 0.24f, cNeon, 0.12f, 0);
            box_at(r, &L, px - 0.16f, y0 + h * 0.22f, pz + leg, 0.12f, 0.40f * h, 0.12f, cNeon, 0.08f, 0);
            box_at(r, &L, px + 0.16f, y0 + h * 0.22f, pz - leg, 0.12f, 0.40f * h, 0.12f, cNeon, 0.08f, 0);
            box_at(r, &L, px - 0.36f, y0 + h * 0.56f + smash * 0.35f, pz + arm, 0.10f, 0.42f * h, 0.10f, cAcc, 0.12f, 0);
            box_at(r, &L, px + 0.36f, y0 + h * 0.56f, pz - arm * 0.6f, 0.10f, 0.42f * h, 0.10f, cAcc, 0.12f, 0);
            box_at(r, &L, px, y0 + h * 0.95f, pz, 0.30f, 0.30f, 0.30f, cAcc, 0.12f, 0);
        }
    }
    /* Mise au jeu avec Ozzy (pipe + boucane) + ventilateur 3D qui descend et souffle la balle. */
    if (view.phase == PG_PHASE_PLAY && view.serve_ms > 0) {
        float tNow = (float)view.time_sec;
        float uServe = 1.f - (float)view.serve_ms / (float)(PG_SERVE_HOLD_MS > 0 ? PG_SERVE_HOLD_MS : 1);
        float ox = view.court_wid * 0.5f + 2.0f, oy = 1.2f, oz = 0.f;
        box_at(r, &L, ox, oy + 0.72f, oz, 0.64f, 0.92f, 0.36f, Rgba{0.08f, 0.08f, 0.10f, 1}, 0, 0);
        box_at(r, &L, ox, oy + 1.42f, oz, 0.34f, 0.38f, 0.34f, Rgba{0.25f, 0.20f, 0.18f, 1}, 0, 0);
        box_at(r, &L, ox - 0.25f, oy + 1.31f, oz - 0.05f, 0.18f, 0.03f, 0.03f, Rgba{0.10f, 0.07f, 0.05f, 1}, 0, 0);
        box_at(r, &L, ox - 0.35f, oy + 1.34f, oz - 0.05f, 0.07f, 0.09f, 0.07f, Rgba{0.28f, 0.13f, 0.06f, 1}, 0, 0);
        box_at(r, &L, ox - 0.35f, oy + 1.39f, oz - 0.05f, 0.045f, 0.02f, 0.045f, Rgba{0.95f, 0.35f, 0.05f, 1}, 0.8f, 0);
        for (int k = 0; k < 6; k++) {
            float ph = fmodf(tNow * 0.85f + (float)k * 0.167f, 1.f);
            sphere_at(r, &L, ox - 0.35f - ph * 0.22f, oy + 1.42f + ph * 0.85f, oz - 0.05f,
                      0.07f + ph * 0.15f, Rgba{0.78f, 0.80f, 0.84f, (1.f - ph) * 0.38f}, 0.1f, 1);
        }
        float flight = clampf((uServe - 0.12f) / 0.40f, 0.f, 1.f);
        if (flight < 1.f) {
            float hx = ox - 0.45f, hy = oy + 1.35f, hz = oz;
            float bx = hx + (0.f - hx) * flight;
            float by = hy + (view.ball[1] - hy) * flight + sinf(flight * 3.14159f) * 1.35f;
            float bz = hz + (0.f - hz) * flight;
            sphere_at(r, &L, bx, by, bz, 0.16f, Rgba{0.85f, 0.75f, 0.58f, 1.f}, 0.f, 0);
        }
        if (uServe >= 0.40f) {
            float dropU = clampf((uServe - 0.40f) / 0.28f, 0.f, 1.f);
            float ease = 1.f - (1.f - dropU) * (1.f - dropU);
            float zDir = (view.serve_toward == PG_SIDE_LEFT) ? -1.f : 1.f;
            float fanY = 9.0f + (view.ball[1] + 0.38f - 9.0f) * ease;
            float fanZ = -zDir * 0.85f;
            float rodH = (9.6f - fanY > 0.2f) ? (9.6f - fanY) : 0.2f;
            box_at(r, &L, 0.f, fanY + rodH * 0.5f, fanZ, 0.10f, rodH, 0.10f, Rgba{0.24f, 0.26f, 0.30f, 1.f}, 0.f, 0);
            box_at(r, &L, 0.f, fanY, fanZ - zDir * 0.16f, 0.28f, 0.28f, 0.34f, Rgba{0.18f, 0.20f, 0.24f, 1.f}, 0.f, 0);
            box_at(r, &L, 0.f, fanY, fanZ + zDir * 0.04f, 0.74f, 0.74f, 0.12f, Rgba{0.36f, 0.39f, 0.44f, 0.88f}, 0.f, 1);
            float blowU = clampf((uServe - 0.65f) / 0.35f, 0.f, 1.f);
            float spinA = tNow * (8.f + 28.f * blowU);
            for (int b = 0; b < 2; b++) {
                float a = spinA + (float)b * 1.570796f;
                float m[16];
                pg_mat4_trs(m, 0.f, fanY, fanZ + zDir * 0.06f, 0.f, 0.f, a, 0.62f, 0.11f, 0.03f);
                draw_lit(r, &L, r->cube, r->cubeN, m, Rgba{0.85f, 0.52f, 0.14f, 1.f}, 0.f, 0);
            }
            if (blowU > 0.05f) {
                for (int w = 0; w < 6; w++) {
                    float wp = fmodf(uServe * 5.f + (float)w * 0.167f, 1.f);
                    box_at(r, &L, sinf((float)w * 2.1f + tNow * 9.f) * 0.18f, fanY - 0.12f, fanZ + zDir * (0.25f + wp * 2.4f),
                           0.06f, 0.06f, 0.38f, Rgba{0.72f, 0.90f, 1.f, (1.f - wp) * 0.55f * blowU}, 0.4f, 1);
                }
            }
        }
    }
    {
        Rgba cL = rgb3(pal.paddle_l, 1);
        Rgba cR = rgb3(pal.paddle_r, 1);
        float psx = view.paddle_size[0], psy = view.paddle_size[1], psz = view.paddle_size[2];
        if (psx < 0.05f) { psx = PG_PADDLE_W; psy = PG_PADDLE_H; psz = PG_PADDLE_T; }
        box_at(r, &L, view.paddle_l[0], view.paddle_l[1], view.paddle_l[2], psx, psy, psz, cL, 0.35f, 0);
        box_at(r, &L, view.paddle_r[0], view.paddle_r[1], view.paddle_r[2], psx, psy, psz, cR, 0.35f, 0);
        {
            float rad = view.ball_radius * (1.f + 0.28f * r->ballFlash);
            if (rad < 0.05f) rad = PG_BALL_RADIUS;
            float invR = 1.f / rad;
            r->ballRotX += (view.ball_spin[1] * 2.8f + view.ball_vel[2] * invR * 0.55f) * dt_sec;
            r->ballRotY += (view.ball_spin[0] * 3.0f + view.ball_vel[0] * invR * 0.45f) * dt_sec;
            r->ballRotZ += (-view.ball_vel[0] * invR * 0.45f + view.ball_spin[0] * 1.1f) * dt_sec;
            Rgba ball = Rgba{0.96f, 0.96f, 0.96f, 1.f};
            Rgba stripe = kBallStripeColors[r->ballStripeIndex % 7];
            /* Balle blanche non lumineuse (glow = 0) avec rotation 3D réelle, bandes et 6 repères colorés (touche B). */
            float mBall[16];
            pg_mat4_trs(mBall, view.ball[0], view.ball[1], view.ball[2],
                        r->ballRotX, r->ballRotY, r->ballRotZ, rad * 2.f, rad * 2.f, rad * 2.f);
            draw_lit(r, &L, r->sphere, r->sphereN, mBall, ball, 0.f, 0);
            float mBand1[16], mBand2[16];
            pg_mat4_trs(mBand1, view.ball[0], view.ball[1], view.ball[2],
                        r->ballRotX, r->ballRotY, r->ballRotZ, rad * 0.22f, rad * 2.10f, rad * 2.10f);
            draw_lit(r, &L, r->sphere, r->sphereN, mBand1, stripe, 0.f, 0);
            pg_mat4_trs(mBand2, view.ball[0], view.ball[1], view.ball[2],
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
                sphere_at(r, &L, view.ball[0] + x3 * rad * 0.94f,
                          view.ball[1] + y3 * rad * 0.94f,
                          view.ball[2] + z3 * rad * 0.94f, ms * 0.5f, stripe, 0.f, 0);
            }
            /* Traînée lumineuse de la grandeur de celle sur Mac derrière la balle. */
            float spd = sqrtf(view.ball_vel[0]*view.ball_vel[0] + view.ball_vel[1]*view.ball_vel[1] + view.ball_vel[2]*view.ball_vel[2]);
            if (spd > 0.5f) {
                float dx = view.ball_vel[0] / spd, dy = view.ball_vel[1] / spd, dz = view.ball_vel[2] / spd;
                float speedK = (spd / 24.f < 1.f) ? (spd / 24.f) : 1.f;
                for (int ti = 1; ti <= 5; ti++) {
                    float f = (float)ti;
                    float dist = rad * (1.4f + f * 1.35f * (0.6f + 0.8f * speedK));
                    float ts = rad * ((1.45f - f * 0.20f > 0.35f) ? (1.45f - f * 0.20f) : 0.35f);
                    float ta = (0.36f - f * 0.055f) * (0.5f + 0.5f * speedK);
                    sphere_at(r, &L, view.ball[0] - dx * dist, view.ball[1] - dy * dist, view.ball[2] - dz * dist,
                              ts * 0.5f, Rgba{stripe.r, stripe.g, stripe.b, (ta > 0.04f ? ta : 0.04f)}, 0.7f, 1);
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
            sphere_at(r, &L, view.ball[0], 0.05f, view.ball[2], rad * 1.15f,
                      Rgba{0, 0, 0, 0.35f}, 0, 1);
        }
    }
    if (view.phase == PG_PHASE_PLAY) {
        float pts[PG_AIM_MAX][3];
        int na = pg_aim_path(game, pts, PG_AIM_MAX);
        for (i = 0; i < na; i += 2) {
            box_at(r, &L, pts[i][0], pts[i][1], pts[i][2], 0.12f, 0.12f, 0.12f,
                   rgb3(pal.accent, 0.9f), 0.8f, 1);
        }
    }
    for (i = 1; i < r->trailN; i++) {
        float f = 1.f - (float)i / (float)r->trailN;
        box_at(r, &L, r->trail[i][0], r->trail[i][1], r->trail[i][2],
               0.12f * f + 0.04f, 0.12f * f + 0.04f, 0.12f * f + 0.04f,
               Rgba{pal.ball[0], pal.ball[1], pal.ball[2], 0.35f * f}, 0.4f, 1);
    }
    if (pg_opt_get(game, PG_OPT_PARTICLES)) {
        for (i = 0; i < r->partN; i++) {
            Part *p = &r->parts[i];
            float a = p->life / (p->maxl > 0.01f ? p->maxl : 0.01f);
            box_at(r, &L, p->x, p->y, p->z, p->s, p->s, p->s,
                   Rgba{p->r, p->g, p->b, 0.85f * a}, 0.6f, 1);
        }
    }

    switch (view.phase) {
    case PG_PHASE_INTRO:
        solid(r, 0, 0, W, 64.f * u, Rgba{0, 0, 0, 0.55f});
        solid(r, 0, H - 64.f * u, W, 64.f * u, Rgba{0, 0, 0, 0.55f});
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
    if (r->tourOpen) draw_tour(r, W, H, u, &pal);
    if (r->quitOpen) draw_quit(r, W, H, u, &pal);
    if (!r->version[0]) { /* déjà posé dans le HUD de jeu */ }
    else if (view.phase != PG_PHASE_PLAY && view.phase != PG_PHASE_PAUSE && view.phase != PG_PHASE_OVER)
        text_at(r, 12.f * u, H - 20.f * u, 12.f * u, r->version, Rgba{0.62f, 0.66f, 0.74f, 1});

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
