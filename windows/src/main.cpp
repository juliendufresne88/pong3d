/* Client Windows — fenêtre, clavier, XInput, XAudio2, rendu D3D11.
 * La partie (rebonds, points, menus, IA) est le cœur C partagé avec macOS.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <xinput.h>
#include <objbase.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "platform.h"
#include "pong3d.h"
#include "version.gen.h"
#include "win_cli.h"
#include "win_parity.h"
#include "win_tour.h"

static PgGame *g_game = nullptr;
static PgWinRenderer *g_rend = nullptr;
static HWND g_hwnd = nullptr;
static bool g_down[256];
static int g_edge_vk = -1;
static int g_mx = 0, g_my = 0;
static int g_click = 0;
static int g_mouse_moved = 0;
static LARGE_INTEGER g_mouse_qpc = {};
static int g_quit_open = 0;
static int g_quit_sel = 1;
static int g_fs = 0;
static WINDOWPLACEMENT g_place;
static LONG g_style = 0;
static wchar_t g_prefs[MAX_PATH];

/* ---------- Réseau UDP Winsock2 (hôte + rejoindre par code/IP) ---------- */
struct WinNet {
    SOCKET sock = INVALID_SOCKET;
    sockaddr_in peer = {};
    int has_peer = 0;
    int is_host = 0;
    int connected = 0;
    int wsa_ok = 0;
    uint16_t port = 47474;
    uint32_t seq = 1;
    double last_rx = 0, last_send = 0, last_snap = 0, last_ping = 0, hello_due = 0;
    int hello_tries = 0;

    void init() {
        WSADATA wsa;
        wsa_ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    void close_sock() {
        if (sock != INVALID_SOCKET) { closesocket(sock); sock = INVALID_SOCKET; }
        has_peer = 0; is_host = 0; connected = 0; hello_tries = 0;
    }
    void send_pkt(const uint8_t *buf, int n) {
        if (sock == INVALID_SOCKET || !has_peer || n <= 0) return;
        sendto(sock, (const char *)buf, n, 0, (const sockaddr *)&peer, sizeof(peer));
    }
    void send_bye() {
        uint8_t b[16];
        int n = pg_net_pack_bye(b, sizeof(b));
        if (n > 0) send_pkt(b, n);
    }
    void disconnect(PgGame *g, const char *why) {
        if (connected) send_bye();
        close_sock();
        pg_net_set_role(g, PG_NET_OFF);
        pg_net_set_peer(g, 0);
        pg_net_set_status(g, why);
        pg_win_renderer_set_note(g_rend, why);
    }
    static void lan_ip(char *out, int cap) {
        char host[128] = {};
        std::snprintf(out, (size_t)cap, "127.0.0.1");
        if (gethostname(host, sizeof(host)) != 0) return;
        addrinfo hints = {}, *res = nullptr;
        hints.ai_family = AF_INET;
        if (getaddrinfo(host, nullptr, &hints, &res) != 0) return;
        for (addrinfo *p = res; p; p = p->ai_next) {
            auto *sa = (sockaddr_in *)p->ai_addr;
            uint32_t ip = ntohl(sa->sin_addr.s_addr);
            if ((ip >> 24) == 127) continue;
            inet_ntop(AF_INET, &sa->sin_addr, out, (socklen_t)cap);
            break;
        }
        freeaddrinfo(res);
    }
    int open_udp(uint16_t bind_port) {
        close_sock();
        if (!wsa_ok) return 0;
        sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sock == INVALID_SOCKET) return 0;
        u_long nb = 1;
        ioctlsocket(sock, FIONBIO, &nb);
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(bind_port);
        if (bind(sock, (const sockaddr *)&addr, sizeof(addr)) != 0) {
            close_sock();
            return 0;
        }
        return 1;
    }
    void start_host(PgGame *g, double now) {
        for (uint16_t p = 47474; p <= 47480; p++) {
            if (open_udp(p)) {
                is_host = 1; port = p; last_rx = now;
                pg_net_set_role(g, PG_NET_HOST);
                pg_net_set_peer(g, 0);
                char ip[48], code[16] = {};
                lan_ip(ip, sizeof(ip));
                pg_net_room_encode(ip, (int)p, code, sizeof(code));
                pg_net_menu_set_host_info(g, ip, (int)p, code);
                char msg[128];
                std::snprintf(msg, sizeof(msg), "En écoute UDP %u (%s) — code %s", (unsigned)p, ip, code);
                pg_net_set_status(g, msg);
                pg_win_renderer_set_note(g_rend, msg);
                return;
            }
        }
        pg_net_set_role(g, PG_NET_OFF);
        pg_net_set_status(g, "Échec ouverture port UDP 47474-47480.");
        pg_win_renderer_set_note(g_rend, "Échec ouverture port UDP.");
    }
    void join_text(PgGame *g, double now) {
        const char *txt = pg_net_join_text(g);
        char ip[48] = {}, err[160] = {};
        int p = 0;
        if (!pg_net_join_target(txt, ip, sizeof(ip), &p, err, sizeof(err))) {
            pg_net_set_status(g, err[0] ? err : "Code ou adresse illisible.");
            pg_win_renderer_set_note(g_rend, err[0] ? err : "Code ou adresse illisible.");
            return;
        }
        if (!open_udp(0)) {
            pg_net_set_status(g, "Socket UDP impossible.");
            return;
        }
        peer = {};
        peer.sin_family = AF_INET;
        peer.sin_port = htons((uint16_t)p);
        if (inet_pton(AF_INET, ip, &peer.sin_addr) != 1) {
            close_sock();
            pg_net_set_status(g, "Adresse IPv4 invalide.");
            return;
        }
        has_peer = 1; is_host = 0; connected = 0; port = (uint16_t)p;
        hello_tries = 0; hello_due = now; last_rx = now;
        pg_net_set_role(g, PG_NET_CLIENT);
        pg_net_set_peer(g, 0);
        char msg[128];
        std::snprintf(msg, sizeof(msg), "Connexion à %s:%d…", ip, p);
        pg_net_set_status(g, msg);
        pg_win_renderer_set_note(g_rend, msg);
    }
    void tick(PgGame *g, uint32_t keys, double now) {
        int act = pg_net_menu_action(g);
        if (act >= 0) {
            if (act == PG_NET_ACT_HOST) start_host(g, now);
            else if (act == PG_NET_ACT_CODE) join_text(g, now);
            else if (act == PG_NET_ACT_CANCEL) disconnect(g, "Hébergement annulé.");
            else if (act == PG_NET_ACT_LAN) pg_net_set_status(g, "Sur Windows, utilisez le code ou l'IP:port.");
            pg_net_menu_ack(g);
        }
        int role = pg_net_role(g);
        if (role == PG_NET_OFF || sock == INVALID_SOCKET) return;
        uint8_t buf[512];
        for (;;) {
            sockaddr_in from = {};
            int flen = sizeof(from);
            int n = recvfrom(sock, (char *)buf, sizeof(buf), 0, (sockaddr *)&from, &flen);
            if (n <= 0) break;
            if (pg_net_header_problem(buf, n) != 0) continue;
            last_rx = now;
            if (is_host && !has_peer) { peer = from; has_peer = 1; }
            int typ = pg_net_pkt_type(buf, n);
            if (typ == 1 && is_host) {
                peer = from; has_peer = 1;
                PgNetWelcome w = {}; w.ok = 1; w.side = PG_SIDE_RIGHT;
                uint8_t out[128];
                int k = pg_net_pack_welcome(out, sizeof(out), &w);
                if (k > 0) send_pkt(out, k);
                connected = 1; pg_net_set_peer(g, 1);
                pg_net_set_status(g, "Adversaire connecté. Retour, puis Jouer.");
                pg_win_renderer_set_note(g_rend, "Adversaire connecté. Retour, puis Jouer.");
            } else if (typ == 2 && !is_host) {
                PgNetWelcome w = {};
                if (pg_net_unpack_welcome(buf, n, &w) && w.ok) {
                    pg_net_apply_welcome(g, &w);
                    connected = 1; pg_net_set_peer(g, 1);
                    pg_net_set_status(g, "Connecté. L'hôte lance la partie (Retour, puis Jouer).");
                    pg_win_renderer_set_note(g_rend, "Connecté. L'hôte lance la partie.");
                }
            } else if (typ == 3 && is_host) {
                PgNetInput inp = {};
                if (pg_net_unpack_input(buf, n, &inp)) {
                    pg_net_set_remote_input(g, &inp);
                    if (!connected) { connected = 1; pg_net_set_peer(g, 1); }
                }
            } else if (typ == 4 && !is_host) {
                PgNetSnap s = {};
                if (pg_net_unpack_snap(buf, n, &s)) {
                    pg_net_apply_snap(g, &s);
                    if (!connected) { connected = 1; pg_net_set_peer(g, 1); }
                }
            } else if (typ == 5) {
                uint32_t tms = 0; int pong = 0;
                if (pg_net_unpack_ping(buf, n, &tms, &pong) && pong == 0) {
                    uint8_t out[16]; int k = pg_net_pack_ping(out, sizeof(out), tms, 1);
                    if (k > 0) send_pkt(out, k);
                }
            } else if (typ == 6) {
                uint32_t tms = 0; int pong = 0;
                if (pg_net_unpack_ping(buf, n, &tms, &pong)) {
                    uint32_t cur = (uint32_t)(now * 1000.0);
                    pg_net_set_ping(g, (int)(cur - tms));
                }
            } else if (typ == 7) {
                disconnect(g, "L'adversaire a quitté.");
                return;
            }
        }
        if (connected && now - last_rx > 8.0) {
            disconnect(g, "Plus de nouvelles de l'adversaire.");
            return;
        }
        if (role == PG_NET_CLIENT && !connected) {
            if (hello_tries >= 16) {
                disconnect(g, "Pas de réponse de l'hôte.");
                return;
            }
            if (now >= hello_due) {
                uint8_t out[32]; int k = pg_net_pack_hello(out, sizeof(out), 1);
                if (k > 0) send_pkt(out, k);
                hello_tries++;
                hello_due = now + 0.5;
            }
        }
        if (connected && now - last_ping > 1.0) {
            uint8_t out[16]; int k = pg_net_pack_ping(out, sizeof(out), (uint32_t)(now * 1000.0), 0);
            if (k > 0) send_pkt(out, k);
            last_ping = now;
        }
        if (role == PG_NET_CLIENT && now - last_send > 1.0 / 60.0) {
            PgNetInput inp = {};
            pg_net_local_input(g, keys, &inp);
            inp.seq = seq++;
            uint8_t out[64]; int k = pg_net_pack_input(out, sizeof(out), &inp);
            if (k > 0) send_pkt(out, k);
            last_send = now;
        }
        if (role == PG_NET_HOST && connected && now - last_snap > 1.0 / 45.0) {
            PgNetSnap s = {};
            pg_net_capture_snap(g, &s);
            uint8_t out[512]; int k = pg_net_pack_snap(out, sizeof(out), &s);
            if (k > 0) send_pkt(out, k);
            last_snap = now;
        }
    }
};
static WinNet g_net;

static int vk_to_mac(unsigned vk) {
    if (vk >= 'A' && vk <= 'Z') {
        static const int kLetter[26] = {
            /* A */ 0, /* B */ 11, /* C */ 8, /* D */ 2, /* E */ 14, /* F */ 3, /* G */ 5,
            /* H */ 4, /* I */ 34, /* J */ 38, /* K */ 40, /* L */ 37, /* M */ 46, /* N */ 45,
            /* O */ 31, /* P */ 35, /* Q */ 12, /* R */ 15, /* S */ 1, /* T */ 17, /* U */ 32,
            /* V */ 9, /* W */ 13, /* X */ 7, /* Y */ 16, /* Z */ 6};
        return kLetter[vk - 'A'];
    }
    switch (vk) {
    case '0': return 29; case '1': return 18; case '2': return 19; case '3': return 20;
    case '4': return 21; case '5': return 23; case '6': return 22; case '7': return 26;
    case '8': return 28; case '9': return 25;
    case VK_OEM_MINUS: return 27; case VK_OEM_PLUS: return 24;
    case VK_OEM_4: return 33; case VK_OEM_6: return 30; case VK_OEM_5: return 42;
    case VK_OEM_1: return 41; case VK_OEM_7: return 39;
    case VK_OEM_COMMA: return 43; case VK_OEM_PERIOD: return 47; case VK_OEM_2: return 44;
    case VK_OEM_3: return 50;
    case VK_RETURN: return 36; case VK_TAB: return 48; case VK_SPACE: return 49;
    case VK_BACK: return 51; case VK_ESCAPE: return 53;
    case VK_LEFT: return 123; case VK_RIGHT: return 124; case VK_DOWN: return 125; case VK_UP: return 126;
    case VK_HOME: return 115; case VK_END: return 119; case VK_PRIOR: return 116; case VK_NEXT: return 121;
    case VK_DELETE: return 117;
    case VK_F1: return 122; case VK_F2: return 120; case VK_F3: return 99; case VK_F4: return 118;
    case VK_F5: return 96; case VK_F6: return 97; case VK_F7: return 98; case VK_F8: return 100;
    case VK_F9: return 101; case VK_F10: return 109; case VK_F11: return 103; case VK_F12: return 111;
    case VK_NUMPAD0: return 82; case VK_NUMPAD1: return 83; case VK_NUMPAD2: return 84;
    case VK_NUMPAD3: return 85; case VK_NUMPAD4: return 86; case VK_NUMPAD5: return 87;
    case VK_NUMPAD6: return 88; case VK_NUMPAD7: return 89; case VK_NUMPAD8: return 91;
    case VK_NUMPAD9: return 92;
    default: break;
    }
    if (vk == VK_SEPARATOR) return 76;
    return -1;
}

using PFN_XInputGetState = DWORD (WINAPI *)(DWORD, XINPUT_STATE *);
static PFN_XInputGetState g_xinput = nullptr;
static HMODULE g_xinput_dll = nullptr;

static void xinput_load(void) {
    g_xinput_dll = LoadLibraryW(L"xinput1_4.dll");
    if (!g_xinput_dll) g_xinput_dll = LoadLibraryW(L"xinput9_1_0.dll");
    if (!g_xinput_dll) return;
    g_xinput = (PFN_XInputGetState)(void *)GetProcAddress(g_xinput_dll, "XInputGetState");
}

static int xinput_raw(float *sx, float *sy, unsigned *buttons, unsigned *extra) {
    XINPUT_STATE st;
    unsigned b = 0, x = 0;
    DWORD i;
    if (sx) *sx = 0.f;
    if (sy) *sy = 0.f;
    if (buttons) *buttons = 0;
    if (extra) *extra = 0;
    if (!g_xinput) return 0;
    for (i = 0; i < 4; i++) {
        std::memset(&st, 0, sizeof(st));
        if (g_xinput(i, &st) != ERROR_SUCCESS) continue;
        if (sx) *sx = st.Gamepad.sThumbLX / 32767.f;
        if (sy) *sy = st.Gamepad.sThumbLY / 32767.f;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_UP) b |= PG_PAD_UP;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) b |= PG_PAD_DOWN;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_LEFT) b |= PG_PAD_LEFT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) b |= PG_PAD_RIGHT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_A) b |= PG_PAD_A;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_B) b |= PG_PAD_B;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_START) b |= PG_PAD_MENU;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) b |= PG_PAD_LEFT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) b |= PG_PAD_RIGHT;
        if (st.Gamepad.wButtons & XINPUT_GAMEPAD_Y) x |= 1;
        if (buttons) *buttons = b;
        if (extra) *extra = x;
        return 1;
    }
    return 0;
}

static uint32_t xinput_mask(PgGame *g) {
    float sx, sy;
    unsigned b = 0;
    if (!g) return 0;
    if (!xinput_raw(&sx, &sy, &b, nullptr)) return 0;
    return pg_pad_mask(g, sx, sy, b);
}

static void prefs_path(void) {
    wchar_t app[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    g_prefs[0] = 0;
    if (!n || n >= MAX_PATH) return;
    wchar_t dir[MAX_PATH];
    if (swprintf(dir, MAX_PATH, L"%s\\Pong3D", app) < 0) return;
    CreateDirectoryW(dir, nullptr);
    if (swprintf(g_prefs, MAX_PATH, L"%s\\prefs.txt", dir) < 0) g_prefs[0] = 0;
}

static void prefs_load(PgGame *g) {
    HANDLE f;
    char buf[8192];
    DWORD n = 0;
    if (!g || !g_prefs[0]) return;
    f = CreateFileW(g_prefs, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    if (ReadFile(f, buf, sizeof(buf) - 1, &n, nullptr)) {
        buf[n] = 0;
        (void)pg_prefs_load(g, buf);
    }
    CloseHandle(f);
    pg_prefs_clear_dirty(g);
}

static void prefs_save(PgGame *g) {
    char buf[8192];
    int n;
    HANDLE f;
    DWORD wrote = 0;
    if (!g || !g_prefs[0] || !pg_prefs_dirty(g)) return;
    n = pg_prefs_save(g, buf, (int)sizeof(buf));
    if (n < 0) return;
    f = CreateFileW(g_prefs, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, buf, (DWORD)n, &wrote, nullptr);
    CloseHandle(f);
    pg_prefs_clear_dirty(g);
}

static void set_fullscreen(HWND hwnd, int on) {
    if (!hwnd || on == g_fs) return;
    if (on) {
        HMONITOR mon;
        MONITORINFO mi;
        g_place.length = sizeof(g_place);
        GetWindowPlacement(hwnd, &g_place);
        g_style = GetWindowLongW(hwnd, GWL_STYLE);
        mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(mon, &mi)) return;
        SetWindowLongW(hwnd, GWL_STYLE, (LONG)(WS_POPUP | WS_VISIBLE));
        SetWindowPos(hwnd, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_fs = 1;
    } else {
        SetWindowLongW(hwnd, GWL_STYLE, g_style ? g_style : (LONG)WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &g_place);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        g_fs = 0;
    }
}

static void sync_fullscreen(PgGame *g, HWND hwnd) {
    int want;
    if (!g || !hwnd) return;
    want = pg_opt_get(g, PG_OPT_FULLSCREEN) ? 1 : 0;
    if (want != g_fs) set_fullscreen(hwnd, want);
}

static LRESULT CALLBACK pg_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (g_rend && wp != SIZE_MINIMIZED)
            pg_win_renderer_resize(g_rend, LOWORD(lp), HIWORD(lp));
        pg_win_audio_set_suspended(wp == SIZE_MINIMIZED ? 1 : 0);
        return 0;
    case WM_MOUSEMOVE:
        g_mx = GET_X_LPARAM(lp);
        g_my = GET_Y_LPARAM(lp);
        g_mouse_moved = 1;
        QueryPerformanceCounter(&g_mouse_qpc);
        return 0;
    case WM_LBUTTONDOWN:
        g_mx = GET_X_LPARAM(lp);
        g_my = GET_Y_LPARAM(lp);
        g_click = 1;
        g_mouse_moved = 1;
        SetCapture(hwnd);
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) ReleaseCapture();
        return 0;
    case WM_KILLFOCUS:
        std::memset(g_down, 0, sizeof(g_down));
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = 960;
        mm->ptMinTrackSize.y = 600;
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void attach_parent_console(void) {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    FILE *out = freopen("CONOUT$", "w", stdout);
    FILE *err = freopen("CONOUT$", "w", stderr);
    (void)out;
    (void)err;
}

static void path_insert(const wchar_t *shot, const wchar_t *suf, wchar_t *out, int cap) {
    int n = 0, dot = -1, i, sl = 0, e = 0, p;
    wchar_t ext[16];
    if (!out || cap < 8) return;
    out[0] = 0;
    if (!shot) return;
    while (suf && suf[sl]) sl++;
    while (shot[n] && n < cap - 1) {
        out[n] = shot[n];
        if (shot[n] == L'.') dot = n;
        n++;
    }
    out[n] = 0;
    if (dot < 0 || dot + sl + 6 >= cap) dot = n;
    for (i = dot; shot[i] && e < 15; i++) ext[e++] = shot[i];
    ext[e] = 0;
    p = dot;
    for (i = 0; i < sl && p < cap - 1; i++) out[p++] = suf[i];
    for (i = 0; i < e && p < cap - 1; i++) out[p++] = ext[i];
    out[p] = 0;
}

static HANDLE g_log = INVALID_HANDLE_VALUE;

static void log_open_near(const wchar_t *shot) {
    wchar_t path[MAX_PATH];
    int n = 0, slash = -1, i, p;
    const wchar_t *name = L"pong3d.log";
    if (!shot || !shot[0]) return;
    while (shot[n] && n < MAX_PATH - 20) {
        path[n] = shot[n];
        if (shot[n] == L'\\' || shot[n] == L'/') slash = n;
        n++;
    }
    p = slash + 1;
    for (i = 0; name[i] && p < MAX_PATH - 1; i++) path[p++] = name[i];
    path[p] = 0;
    g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

static void log_msg(const char *s) {
    DWORD wrote = 0;
    if (!s) return;
    std::fprintf(stderr, "%s\n", s);
    if (g_log == INVALID_HANDLE_VALUE) return;
    WriteFile(g_log, s, (DWORD)std::strlen(s), &wrote, nullptr);
    WriteFile(g_log, "\r\n", 2, &wrote, nullptr);
}

static void path_txt(const wchar_t *shot, wchar_t *out, int cap) {
    int n = 0;
    if (!out || cap < 6) return;
    while (shot && shot[n] && n < cap - 5) {
        out[n] = shot[n];
        n++;
    }
    out[n++] = L'.';
    out[n++] = L't';
    out[n++] = L'x';
    out[n++] = L't';
    out[n] = 0;
}

static uint32_t demo_keys(PgGame *g, int frame, int *playFrames) {
    PgView v;
    int pulse = (frame % 2) == 0;
    pg_view(g, &v);
    if (v.phase == PG_PHASE_INTRO) return pulse ? (uint32_t)PG_KEY_OK : 0;
    if (v.phase == PG_PHASE_TITLE || v.phase == PG_PHASE_SELECT || v.phase == PG_PHASE_ARENA ||
        v.phase == PG_PHASE_BRIEFING || v.phase == PG_PHASE_TRANSIT)
        return pulse ? (uint32_t)PG_KEY_OK : 0;
    if (v.phase == PG_PHASE_PLAY) {
        if (playFrames) *playFrames += 1;
        return (frame / 30) % 2 ? (uint32_t)PG_KEY_P1_UP : (uint32_t)PG_KEY_P1_DOWN;
    }
    return 0;
}

static void enable_dpi(void) {
    HMODULE user = GetModuleHandleW(L"user32.dll");
    if (user) {
        typedef BOOL (WINAPI *SetCtx)(HANDLE);
        SetCtx fn = (SetCtx)(void *)GetProcAddress(user, "SetProcessDpiAwarenessContext");
        if (fn) {
            /* PER_MONITOR_AWARE_V2 = (HANDLE)-4 */
            if (fn((HANDLE)(intptr_t)-4)) return;
        }
    }
    SetProcessDPIAware();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    HRESULT com;
    WNDCLASSW wc;
    HWND hwnd;
    LARGE_INTEGER freq, now, t0;
    uint32_t seed;
    int demo, fresh, novsync, noaudio, audio_ok = 0;
    int frame = 0, playFrames = 0, bright = 0, menuSaved = 0;
    wchar_t shot[MAX_PATH];
    wchar_t menuShot[MAX_PATH];
    wchar_t title[160];
    int quit_posted = 0;
    int exit_code = 0;
    WinCli cli;
    unsigned pad_menu_prev = 0;
    (void)prev;

    win_cli_parse_w(cmd, &cli);
    attach_parent_console();
    /* Sur Wine sans bureau, SetProcessDpiAwarenessContext peut faire echouer
     * CreateWindow. Le test de capture n'a pas besoin du DPI physique. */
    if (!cli.screenshot) enable_dpi();
    demo = cli.demo;
    fresh = cli.fresh;
    novsync = cli.novsync;
    noaudio = cli.noaudio;
    shot[0] = 0;
    menuShot[0] = 0;
    if (cli.screenshot) {
        MultiByteToWideChar(CP_UTF8, 0, cli.screenshot_path, -1, shot, MAX_PATH);
        if (!shot[0]) wcscpy(shot, L"pong3d-shot.bmp");
        path_insert(shot, L"-menu", menuShot, MAX_PATH);
        log_open_near(shot);
    }
    log_msg("Pong 3D demarre");

    com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) {
        log_msg("CoInitialize a echoue");
        return 1;
    }

    std::memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = pg_wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"Pong3DWindow";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        log_msg("RegisterClass a echoue");
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }

    {
        wchar_t ver[96];
        MultiByteToWideChar(CP_UTF8, 0, PG_WIN_VERSION_FULL, -1, ver, 96);
        wcscpy(title, L"Pong 3D  ");
        wcsncat(title, ver, 120);
    }
    hwnd = CreateWindowExW(0, L"Pong3DWindow", title, WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
                            nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        char err[80];
        std::snprintf(err, sizeof(err), "CreateWindow a echoue (erreur %lu)", (unsigned long)GetLastError());
        log_msg(err);
        hwnd = CreateWindowExW(0, L"Pong3DWindow", title, WS_POPUP | WS_VISIBLE,
                                40, 40, 1280, 720,
                                nullptr, nullptr, inst, nullptr);
    }
    if (!hwnd) {
        char err[80];
        std::snprintf(err, sizeof(err), "CreateWindow repli a echoue (erreur %lu)", (unsigned long)GetLastError());
        log_msg(err);
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }
    g_hwnd = hwnd;
    g_style = GetWindowLongW(hwnd, GWL_STYLE);
    g_place.length = sizeof(g_place);
    GetWindowPlacement(hwnd, &g_place);
    ShowWindow(hwnd, show ? show : SW_SHOW);
    UpdateWindow(hwnd);

    g_rend = pg_win_renderer_create(hwnd, novsync ? 0 : 1);
    if (!g_rend) {
        {
            char line[560];
            const char *why = pg_win_renderer_last_error();
            std::snprintf(line, sizeof(line), "Rendu D3D11 indisponible. %s", why ? why : "");
            log_msg(line);
        }
        if (!demo)
            MessageBoxW(hwnd, L"Direct3D 11 indisponible sur cette machine.", L"Pong 3D", MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd);
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }
    std::fprintf(stderr, "Pong 3D %s\n", PG_WIN_VERSION_FULL);

    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    seed = (uint32_t)(t0.QuadPart & 0x7fffffff);
    if (seed == 0) seed = 1;
    if (demo) seed = 1;
    g_game = pg_game_create(seed);
    if (!g_game) {
        pg_win_renderer_destroy(g_rend);
        g_rend = nullptr;
        DestroyWindow(hwnd);
        if (SUCCEEDED(com)) CoUninitialize();
        return 1;
    }
    win_nibbles_boot(fresh ? 0 : 1);
    win_tour_boot();
    if (!fresh) {
        prefs_path();
        prefs_load(g_game);
        win_lb_boot(g_game);
        win_tour_load();
    } else {
        win_lb_boot(g_game);
    }
    win_nibbles_bind_game(g_game);
    if (cli.fullscreen) pg_opt_set(g_game, PG_OPT_FULLSCREEN, 1);
    if (!cli.screenshot && !cli.no_intro) pg_intro_start(g_game);
    if (cli.game == WIN_CLI_GAME_NIBBLES && !demo) {
        (void)pg_intro_skip(g_game);
        win_nibbles_start();
        log_msg("Nibbles 3D (--game nibbles)");
    }
    pg_win_renderer_set_version(g_rend, PG_WIN_VERSION_FULL);
    if (noaudio) {
        log_msg("audio: saute (--noaudio)");
        audio_ok = 0;
    } else {
        audio_ok = pg_win_audio_start(g_game);
        g_net.init();
        log_msg(audio_ok ? "audio: XAudio2" : "audio: silence (aucun peripherique, jeu muet)");
    }
    xinput_load();
    std::memset(g_down, 0, sizeof(g_down));
    now = t0;

    while (!quit_posted) {
        MSG msg;
        LARGE_INTEGER t1;
        double dt_ms;
        int dt;
        uint32_t keys = 0;
        int edge;
        PgView view;
        g_edge_vk = -1;
        g_click = 0;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit_posted = 1;
                break;
            }
            if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                unsigned vk = (unsigned)msg.wParam;
                int repeat = (msg.lParam & (1 << 30)) != 0;
                if (vk < 256) {
                    if (!repeat) g_edge_vk = (int)vk;
                    g_down[vk] = true;
                }
            } else if (msg.message == WM_CHAR && g_game) {
                unsigned ch = (unsigned)msg.wParam;
                if (pg_net_code_row(g_game)) {
                    if (ch == 8 || (ch >= 32 && ch < 127)) (void)pg_net_join_edit(g_game, (int)ch);
                } else if (pg_lb_name_row(g_game)) {
                    if (ch == 8 || (ch >= 32 && ch < 127)) (void)pg_lb_name_edit(g_game, (int)ch);
                }
            } else if (msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) {
                unsigned vk = (unsigned)msg.wParam;
                if (vk < 256) g_down[vk] = false;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit_posted) break;

        QueryPerformanceCounter(&t1);
        dt_ms = (double)(t1.QuadPart - now.QuadPart) * 1000.0 / (double)freq.QuadPart;
        now = t1;
        if (dt_ms < 0) dt_ms = 0;
        if (demo) dt_ms = 16.0;
        if (dt_ms > 50.0) dt_ms = 50.0;
        dt = (int)dt_ms;
        if (dt < 1) dt = 1;

        pg_view(g_game, &view);
        edge = g_edge_vk;
        win_nibbles_tick((float)dt / 1000.f);
        pg_win_renderer_set_lb_status(g_rend, win_lb_status());

        if (edge == (int)VK_F11 || (edge == (int)VK_RETURN && (GetKeyState(VK_MENU) & 0x8000))) {
            int cur = pg_opt_get(g_game, PG_OPT_FULLSCREEN);
            pg_opt_set(g_game, PG_OPT_FULLSCREEN, cur ? 0 : 1);
            edge = -1;
            g_down[VK_RETURN] = false;
            g_down[VK_F11] = false;
        }
        if (edge == 'B' && pg_bind_capturing(g_game) < 0 && !pg_net_code_row(g_game) && !pg_lb_name_row(g_game) &&
            !win_nibbles_active() && !win_nibbles_options_open()) {
            pg_win_renderer_cycle_ball_stripe(g_rend);
        }

        if (!demo && !g_quit_open && !win_tour_open() && edge == (int)VK_ESCAPE &&
            view.phase == PG_PHASE_TITLE && pg_menu_page(g_game) == PG_PAGE_MAIN &&
            pg_bind_capturing(g_game) < 0 && !win_nibbles_options_open()) {
            g_quit_open = 1;
            g_quit_sel = 1;
            g_down[VK_ESCAPE] = false;
            edge = -1;
        }
        if (!demo && !g_quit_open && edge >= 0 &&
            win_tour_try_t(edge, view.phase == PG_PHASE_TITLE && pg_menu_page(g_game) == PG_PAGE_MAIN)) {
            edge = -1;
        }

        if (g_quit_open) {
            if (edge == (int)VK_LEFT || edge == (int)VK_RIGHT || edge == (int)'A' || edge == (int)'D')
                g_quit_sel = 1 - g_quit_sel;
            if (edge == (int)VK_RETURN || edge == (int)VK_SPACE) {
                if (g_quit_sel == 0) {
                    DestroyWindow(hwnd);
                    continue;
                }
                g_quit_open = 0;
            } else if (edge == (int)VK_ESCAPE) {
                g_quit_open = 0;
            }
            if (g_click) {
                int kind = 0, id = 0;
                if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id) && kind == 3) {
                    g_quit_sel = id;
                    if (id == 0) { DestroyWindow(hwnd); continue; }
                    g_quit_open = 0;
                }
            }
            keys = 0;
        } else if (win_tour_open()) {
            if (edge >= 0) (void)win_tour_key(g_game, edge);
            win_tour_pad(g_game, xinput_mask(g_game));
            if (g_click) {
                int kind = 0, id = 0;
                if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id))
                    win_tour_click(g_game, kind, id);
            }
            keys = 0;
        } else if (demo) {
            keys = demo_keys(g_game, frame, &playFrames);
        } else if (win_nibbles_options_open()) {
            float psx = 0.f, psy = 0.f;
            unsigned pb = 0, pxb = 0;
            unsigned pedge;
            static unsigned opt_pad_prev = 0;
            if (edge == (int)VK_ESCAPE || edge == (int)'O') {
                win_nibbles_options_save();
                win_nibbles_options_set_open(0);
            } else if (edge == (int)VK_UP || edge == (int)'W') {
                win_nibbles_options_move(-1);
            } else if (edge == (int)VK_DOWN || edge == (int)'S') {
                win_nibbles_options_move(1);
            } else if (edge == (int)VK_LEFT || edge == (int)'A') {
                win_nibbles_options_adjust(-1);
            } else if (edge == (int)VK_RIGHT || edge == (int)'D') {
                win_nibbles_options_adjust(1);
            } else if (edge == (int)VK_RETURN || edge == (int)VK_SPACE) {
                win_nibbles_options_activate();
            }
            if (xinput_raw(&psx, &psy, &pb, &pxb)) {
                pedge = pb & ~opt_pad_prev;
                opt_pad_prev = pb;
                if (pedge & PG_PAD_UP) win_nibbles_options_move(-1);
                if (pedge & PG_PAD_DOWN) win_nibbles_options_move(1);
                if (pedge & PG_PAD_LEFT) win_nibbles_options_adjust(-1);
                if (pedge & PG_PAD_RIGHT) win_nibbles_options_adjust(1);
                if (pedge & PG_PAD_A) win_nibbles_options_activate();
                if (pedge & (PG_PAD_B | PG_PAD_MENU)) {
                    win_nibbles_options_save();
                    win_nibbles_options_set_open(0);
                }
            }
            if (g_click) {
                int kind = 0, id = 0;
                if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id) && kind == 7) {
                    win_nibbles_options_set_sel(id);
                    if (id >= 3) {
                        win_nibbles_options_save();
                        win_nibbles_options_set_open(0);
                    } else {
                        win_nibbles_options_adjust(1);
                    }
                }
            }
            keys = 0;
        } else if (win_nibbles_active()) {
            float psx = 0.f, psy = 0.f;
            unsigned pb = 0, pxb = 0;
            if (edge >= 0) (void)win_nibbles_key(edge, 1);
            if (xinput_raw(&psx, &psy, &pb, &pxb)) (void)win_nibbles_pad(psx, psy, pb);
            if (g_click) {
                int kind = 0, id = 0;
                if (win_nibbles_paused() && pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id) && kind == 6) {
                    win_nibbles_pause_set_sel(id);
                    win_nibbles_pause_activate();
                }
            }
            keys = 0;
        } else {
            uint16_t held[32];
            int nh = 0, vk;
            int kind = 0, id = 0;
            if (pg_bind_capturing(g_game) >= 0 && edge >= 0) {
                if (edge == (int)VK_ESCAPE) pg_bind_capture_cancel(g_game);
                else {
                    int mac = vk_to_mac((unsigned)edge);
                    if (mac >= 0) (void)pg_bind_capture_key(g_game, mac);
                }
            }
            for (vk = 0; vk < 256; vk++) {
                int mac;
                if (!g_down[vk]) continue;
                mac = vk_to_mac((unsigned)vk);
                if (mac >= 0 && nh < 32) held[nh++] = (uint16_t)mac;
            }
            keys = pg_bind_mask(g_game, held, nh);
            keys |= xinput_mask(g_game);
            if (view.phase == PG_PHASE_TITLE && pg_menu_page(g_game) == PG_PAGE_MAIN &&
                pg_bind_capturing(g_game) < 0) {
                float psx = 0.f, psy = 0.f;
                unsigned pb = 0, pxb = 0;
                unsigned yedge;
                (void)xinput_raw(&psx, &psy, &pb, &pxb);
                yedge = pxb & ~pad_menu_prev;
                pad_menu_prev = pxb;
                if (edge == (int)'N' || (yedge & 1)) {
                    win_nibbles_start();
                    keys = 0;
                    edge = -1;
                } else if (edge == (int)'O') {
                    win_nibbles_options_set_open(1);
                    keys = 0;
                    edge = -1;
                }
            } else {
                pad_menu_prev = 0;
            }
            if (g_mouse_moved && view.phase == PG_PHASE_TITLE && pg_bind_capturing(g_game) < 0) {
                if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id)) {
                    if (kind == 1) (void)pg_menu_set_cursor(g_game, id);
                    win_nibbles_set_menu_hot(kind == 5 && id == 50);
                } else {
                    win_nibbles_set_menu_hot(0);
                }
            }
            if (g_mouse_moved && view.phase == PG_PHASE_PAUSE) {
                if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id) && kind == 2)
                    (void)pg_pause_set_cursor(g_game, id);
            }
            if (g_click) {
                kind = 0; id = 0;
                float vp[16];
                int vw = 0, vh = 0;
                pg_win_renderer_viewproj(g_rend, vp);
                pg_win_renderer_view_size(g_rend, &vw, &vh);
                if (win_nibbles_mouse(g_mx, g_my, vw, vh, vp)) {
                    /* Clic Ozzy (1..5) ou partie Nibbles : ne pas traverser le menu. */
                } else if (pg_win_renderer_hit(g_rend, g_mx, g_my, &kind, &id)) {
                    if (kind == 5 && id == 50) {
                        win_nibbles_start();
                        keys = 0;
                    } else if (kind == 5 && id == 51) {
                        win_nibbles_options_set_open(1);
                        keys = 0;
                    } else if (kind == 1) {
                        (void)pg_menu_set_cursor(g_game, id);
                        keys |= PG_KEY_OK | PG_KEY_ANY;
                    } else if (kind == 4) {
                        keys |= PG_KEY_BACK | PG_KEY_ANY;
                    } else if (kind == 2) {
                        (void)pg_pause_set_cursor(g_game, id);
                        keys |= PG_KEY_OK | PG_KEY_ANY;
                    }
                }
            }
            if (view.phase == PG_PHASE_PLAY && g_mouse_moved) {
                LARGE_INTEGER q;
                double age;
                QueryPerformanceCounter(&q);
                age = (double)(q.QuadPart - g_mouse_qpc.QuadPart) * 1000.0 / (double)freq.QuadPart;
                if (age < 1500.0) {
                    float px = 0, py = 0;
                    if (pg_win_renderer_pointer(g_rend, g_game, g_mx, g_my, &px, &py))
                        pg_pointer_set(g_game, 1, px, py);
                    else
                        pg_pointer_set(g_game, 0, 0, 0);
                } else {
                    pg_pointer_set(g_game, 0, 0, 0);
                }
            } else if (view.phase != PG_PHASE_PLAY) {
                pg_pointer_set(g_game, 0, 0, 0);
            }
        }

        pg_win_renderer_set_quit(g_rend, g_quit_open, g_quit_sel);
        pg_win_renderer_set_tour(g_rend, 1);
        if (win_nibbles_active() || win_nibbles_options_open()) keys = 0;
        pg_game_tick(g_game, keys, dt);

        if (pg_pause_take_quit_request(g_game)) {
            g_quit_open = 1;
            g_quit_sel = 1;
            std::memset(g_down, 0, sizeof(g_down));
        }
        if (pg_menu_take_tournament_request(g_game)) {
            win_tour_request_open();
            std::memset(g_down, 0, sizeof(g_down));
        }
        win_tour_after_tick(g_game);
        g_net.tick(g_game, keys, (double)now.QuadPart / (double)freq.QuadPart);
        win_lb_service(g_game);

        pg_view(g_game, &view);
        while (pg_poll_event(g_game)) {
            int type = pg_event_type(g_game);
            int a = pg_event_a(g_game);
            float cr = 1, cg = 1, cb = 1, power = 0.6f;
            if (type == PG_EVT_HIT) {
                if (a == PG_SIDE_LEFT) { cr = 0.2f; cg = 0.85f; cb = 1.f; power = 1.1f; }
                else if (a == PG_SIDE_RIGHT) { cr = 1.f; cg = 0.25f; cb = 0.55f; power = 1.1f; }
                else { cr = 0.9f; cg = 0.9f; cb = 0.95f; power = 0.45f; }
                pg_win_renderer_burst(g_rend, view.ball[0], view.ball[1], view.ball[2], cr, cg, cb, power);
            } else if (type == PG_EVT_SCORE || type == PG_EVT_GAMEOVER) {
                pg_win_renderer_burst(g_rend, view.ball[0], view.ball[1], view.ball[2], 1.f, 0.85f, 0.3f, 1.6f);
            }
        }
        pg_win_audio_pump();
        sync_fullscreen(g_game, hwnd);

        {
            const wchar_t *shotNow = nullptr;
            int done = 0;
            if (shot[0] && !menuSaved && view.phase == PG_PHASE_TITLE) {
                shotNow = menuShot;
                menuSaved = 1;
            } else if (shot[0] && view.phase == PG_PHASE_PLAY && playFrames >= 40) {
                shotNow = shot;
                done = 1;
            } else if (shot[0] && frame > 700) {
                shotNow = shot;
                done = 1;
            }
            if (!pg_win_renderer_frame(g_rend, g_game, (float)dt / 1000.f, shotNow, shotNow ? &bright : nullptr)) {
                std::fprintf(stderr, "Perte du peripherique D3D11.\n");
                DestroyWindow(hwnd);
                exit_code = 1;
                break;
            }
            if (done) {
                wchar_t status[MAX_PATH];
                char line[256];
                HANDLE f;
                DWORD wrote = 0;
                int n;
                std::snprintf(line, sizeof(line),
                              "version=%s\nphase=%d\nbright=%d\naudio=%d\nframes=%d\nplay_frames=%d\n",
                              PG_WIN_VERSION_FULL, view.phase, bright, audio_ok, frame, playFrames);
                path_txt(shot, status, MAX_PATH);
                if (status[0]) {
                    f = CreateFileW(status, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (f != INVALID_HANDLE_VALUE) {
                        n = (int)std::strlen(line);
                        WriteFile(f, line, (DWORD)n, &wrote, nullptr);
                        CloseHandle(f);
                    }
                }
                std::fprintf(stderr, "%s", line);
                if (view.phase == PG_PHASE_PLAY && bright > 500) exit_code = 0;
                else if (bright > 500) exit_code = 2;
                else exit_code = 3;
                DestroyWindow(hwnd);
                break;
            }
        }

        if (!fresh && frame % 60 == 0) {
            prefs_save(g_game);
            win_lb_save(g_game);
            win_nibbles_save_record();
            win_nibbles_options_save();
            win_tour_save();
        }
        frame++;
        if (!novsync) {
            double left = 16.0 - dt_ms;
            if (left > 1.0 && left < 16.0) Sleep((DWORD)left);
        } else if (demo) {
            Sleep(1);
        }
    }

    if (!fresh) prefs_save(g_game);
    win_nibbles_save_record();
    win_nibbles_options_save();
    win_tour_save();
    win_lb_shutdown(g_game);
    g_net.close_sock();
    if (g_net.wsa_ok) WSACleanup();
    pg_win_audio_stop();
    if (g_xinput_dll) { FreeLibrary(g_xinput_dll); g_xinput_dll = nullptr; g_xinput = nullptr; }
    pg_win_renderer_destroy(g_rend);
    g_rend = nullptr;
    pg_game_destroy(g_game);
    g_game = nullptr;
    if (g_log != INVALID_HANDLE_VALUE) {
        CloseHandle(g_log);
        g_log = INVALID_HANDLE_VALUE;
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return exit_code;
}
