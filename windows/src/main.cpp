/* Client Windows.
 * Boucle minimale : COM, fenêtre, tick du cœur, pompe XAudio2.
 * L'intro est peinte depuis PgView. Le rendu D3D11 3D reste un squelette.
 */
#include "pong3d.h"
#include "platform.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

#include <cstring>

static PgGame *g_game = nullptr;
static PgView g_paint;
static int g_paint_ready = 0;

static int any_key_down(const bool down[256]) {
    int i;
    for (i = 0; i < 256; ++i) if (down[i]) return 1;
    return 0;
}

/* Cartouche d'intro : uniquement PG_PHASE_INTRO, textes du cœur
 * (intro_text et PG_UI_SKIP_HINT). Hors intro, le fond redevient noir. */
static void paint_intro(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc;
    RECT rc, title, hint_rc;
    HFONT title_font = nullptr;
    HFONT hint_font = nullptr;
    HGDIOBJ old = nullptr;
    const char *line;
    const char *hint;
    int title_px;

    dc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &rc);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    if (g_paint_ready && g_paint.phase == PG_PHASE_INTRO) {
        line = g_paint.intro_text ? g_paint.intro_text : "";
        hint = pg_ui(PG_UI_SKIP_HINT);
        title_px = g_paint.intro_line <= 0 ? 36 : 56;
        title_font = CreateFontW(-title_px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(230, 232, 236));
        old = GetCurrentObject(dc, OBJ_FONT);
        if (title_font) SelectObject(dc, title_font);
        title = rc;
        title.top = rc.top + (rc.bottom - rc.top) * 2 / 5;
        title.bottom = title.top + title_px + 16;
        DrawTextA(dc, line, -1, &title, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        if (g_paint.time_sec > 0.55f && hint && hint[0]) {
            hint_font = CreateFontW(-18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            if (hint_font) SelectObject(dc, hint_font);
            SetTextColor(dc, RGB(198, 208, 230));
            hint_rc = rc;
            hint_rc.top = rc.bottom - 72;
            hint_rc.bottom = rc.bottom - 28;
            DrawTextA(dc, hint, -1, &hint_rc, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        }
        if (old) SelectObject(dc, old);
        if (title_font) DeleteObject(title_font);
        if (hint_font) DeleteObject(hint_font);
    }
    EndPaint(hwnd, &ps);
}

/* Masque prototype : codes virtuels Windows, pas les keycodes macOS des binds. */
static uint32_t key_mask(const bool down[256]) {
    uint32_t m = 0;
    if (down['W'] || down[VK_UP]) m |= PG_KEY_P1_UP;
    if (down['S'] || down[VK_DOWN]) m |= PG_KEY_P1_DOWN;
    if (down['A'] || down[VK_LEFT]) m |= PG_KEY_P1_LEFT;
    if (down['D'] || down[VK_RIGHT]) m |= PG_KEY_P1_RIGHT;
    if (down[VK_RETURN] || down[VK_SPACE]) m |= PG_KEY_OK;
    if (down[VK_ESCAPE]) m |= PG_KEY_BACK;
    if (down['P']) m |= PG_KEY_PAUSE;
    if (down['Q']) m |= PG_KEY_QUITMENU;
    if (m) m |= PG_KEY_ANY;
    return m;
}

static LRESULT CALLBACK pg_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect((HDC)wp, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    }
    case WM_PAINT:
        paint_intro(hwnd);
        return 0;
    case WM_SIZE:
        /* Pas de destruction des voix : Stop à la minimisation, Start au retour. */
        pg_win_audio_set_suspended(wp == SIZE_MINIMIZED ? 1 : 0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    HRESULT com;
    WNDCLASSW wc;
    HWND hwnd;
    LARGE_INTEGER freq, now, t0;
    uint32_t seed;
    bool down[256];
    bool esc_down = false;
    bool quit_posted = false;
    (void)prev;
    (void)cmd;
    (void)show;

    com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return 1;

    std::memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = pg_wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"Pong3DWindow";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }

    hwnd = CreateWindowExW(0, L"Pong3DWindow", L"Pong 3D", WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
                            nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }
    ShowWindow(hwnd, show ? show : SW_SHOW);
    UpdateWindow(hwnd);

    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    seed = (uint32_t)t0.QuadPart;
    if (seed == 0) seed = 1;
    g_game = pg_game_create(seed);
    if (!g_game) {
        DestroyWindow(hwnd);
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }
    /* 0 : pas de périphérique, le jeu continue muet. Aucun dialogue bloquant. */
    (void)pg_win_audio_start(g_game);

    std::memset(down, 0, sizeof(down));
    now = t0;
    for (;;) {
        MSG msg;
        LARGE_INTEGER t1;
        double dt_ms;
        int dt;
        uint32_t keys;
        int esc_edge;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit_posted = true;
                break;
            }
            if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                unsigned vk = (unsigned)msg.wParam;
                if (vk < 256) down[vk] = true;
            } else if (msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) {
                unsigned vk = (unsigned)msg.wParam;
                if (vk < 256) down[vk] = false;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit_posted) break;

        QueryPerformanceCounter(&t1);
        dt_ms = (double)(t1.QuadPart - now.QuadPart) * 1000.0 / (double)freq.QuadPart;
        now = t1;
        if (dt_ms < 0.0) dt_ms = 0.0;
        if (dt_ms > 50.0) dt_ms = 50.0; /* plafond de frame : l'audio ne saute pas d'un bloc */
        dt = (int)dt_ms;
        if (dt < 1) dt = 1;

        {
            PgView view;
            int on_title_main;
            pg_view(g_game, &view);
            on_title_main = (view.phase == PG_PHASE_TITLE && pg_menu_page(g_game) == PG_PAGE_MAIN);
            esc_edge = down[VK_ESCAPE] && !esc_down ? 1 : 0;
            esc_down = down[VK_ESCAPE];
            keys = key_mask(down);
            /* Le cœur saute l'intro sur n'importe quel front de touche. */
            if (view.phase == PG_PHASE_INTRO && any_key_down(down)) keys |= PG_KEY_ANY;
            pg_game_tick(g_game, keys, dt);
            while (pg_poll_event(g_game)) {
                /* Effets visuels : encore côté D3D11. Le son part du cœur. */
            }
            pg_view(g_game, &g_paint);
            g_paint_ready = 1;
            InvalidateRect(hwnd, nullptr, FALSE);
            pg_win_audio_pump();
            /* Échap sur le menu principal ferme la fenêtre. Dans un sous-menu, c'est Retour. */
            if (esc_edge && on_title_main) DestroyWindow(hwnd);
        }
        Sleep(1);
    }

    pg_win_audio_stop();
    pg_game_destroy(g_game);
    g_game = nullptr;
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
