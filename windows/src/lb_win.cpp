/* Classement Windows : fichier classement.json + client WinHTTP non bloquant.
 * Sans PONG_LEADERBOARD_URL, le jeu reste sur le classement local, sans erreur. */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "win_parity.h"

namespace {

constexpr int kJsonCap = 16384;
constexpr DWORD kTimeoutMs = 4000;

char g_status[160] = "Hors ligne — classement de cet appareil";
wchar_t g_file[MAX_PATH] = {};
char g_endpoint[256] = {};
char g_key[128] = "dev-pong3d-build-key";
int g_opened = 0;
int g_online = 0;
int g_fetch_flight = 0;
int g_post_flight = 0;

CRITICAL_SECTION g_cs;
int g_cs_ok = 0;
HANDLE g_thread = nullptr;
volatile int g_stop = 0;
volatile int g_job = 0; /* 1 fetch, 2 post */
volatile int g_busy = 0;
char g_job_url[512] = {};
char g_job_body[1024] = {};
char g_job_sign[80] = {};
char g_result[kJsonCap] = {};
int g_result_code = 0;
volatile int g_result_ready = 0;
int g_result_kind = 0;

void set_status(const char *s) {
    std::snprintf(g_status, sizeof(g_status), "%s", s ? s : "");
}

void refresh_status(PgGame *game) {
    if (!g_endpoint[0]) {
        set_status(pg_lb_view_is_remote(game) ? "Hors ligne — dernier classement enregistré"
                                              : "Hors ligne — classement de cet appareil");
        return;
    }
    if (g_fetch_flight) {
        set_status("Chargement du classement mondial…");
        return;
    }
    if (g_online) set_status("Classement mondial");
    else if (pg_lb_view_is_remote(game)) set_status("Hors ligne — dernier classement enregistré");
    else set_status("Hors ligne — classement de cet appareil");
}

void ensure_dir_and_file(void) {
    wchar_t env[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"PONG_LEADERBOARD_FILE", env, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        wcsncpy(g_file, env, MAX_PATH - 1);
        g_file[MAX_PATH - 1] = 0;
        return;
    }
    wchar_t app[MAX_PATH];
    n = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    g_file[0] = 0;
    if (!n || n >= MAX_PATH) return;
    wchar_t dir[MAX_PATH];
    if (swprintf(dir, MAX_PATH, L"%s\\Pong3D", app) < 0) return;
    CreateDirectoryW(dir, nullptr);
    swprintf(g_file, MAX_PATH, L"%s\\classement.json", dir);
}

void read_env_ascii(const wchar_t *name, char *out, int cap) {
    wchar_t w[512];
    DWORD n = GetEnvironmentVariableW(name, w, 512);
    out[0] = 0;
    if (!n || n >= 512) return;
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, nullptr, nullptr);
    /* Rogner les espaces. */
    int a = 0;
    while (out[a] == ' ' || out[a] == '\t') a++;
    if (a) std::memmove(out, out + a, std::strlen(out + a) + 1);
    int L = (int)std::strlen(out);
    while (L > 0 && (out[L - 1] == ' ' || out[L - 1] == '\t' || out[L - 1] == '\r' || out[L - 1] == '\n'))
        out[--L] = 0;
}

int read_file_utf8(const wchar_t *path, char *buf, int cap) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD n = 0;
    BOOL ok = ReadFile(f, buf, (DWORD)(cap - 1), &n, nullptr);
    CloseHandle(f);
    if (!ok) return 0;
    buf[n] = 0;
    return (int)n;
}

int write_file_utf8(const wchar_t *path, const char *buf, int n) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD wrote = 0;
    BOOL ok = WriteFile(f, buf, (DWORD)n, &wrote, nullptr);
    CloseHandle(f);
    return ok && (int)wrote == n;
}

int http_once(const char *url, const char *method, const char *body, const char *sign,
              char *out, int out_cap, int *status_code) {
    if (status_code) *status_code = 0;
    if (out && out_cap > 0) out[0] = 0;
    wchar_t wurl[512];
    if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 512)) return 0;
    URL_COMPONENTS uc;
    std::memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {}, path[512] = {}, extra[256] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 512;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 256;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return 0;
    wchar_t fullpath[768];
    _snwprintf(fullpath, 768, L"%s%s", path, extra);
    fullpath[767] = 0;

    HINTERNET ses = WinHttpOpen(L"Pong3D/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return 0;
    WinHttpSetTimeouts(ses, kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) {
        WinHttpCloseHandle(ses);
        return 0;
    }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    wchar_t wmethod[8];
    MultiByteToWideChar(CP_UTF8, 0, method, -1, wmethod, 8);
    HINTERNET req = WinHttpOpenRequest(con, wmethod, fullpath, nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) {
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(ses);
        return 0;
    }
    BOOL ok;
    if (body && body[0]) {
        wchar_t hdr[256];
        if (sign && sign[0]) {
            wchar_t wsign[96];
            MultiByteToWideChar(CP_UTF8, 0, sign, -1, wsign, 96);
            _snwprintf(hdr, 256, L"Content-Type: application/json\r\nX-Pong-Sign: %s\r\n", wsign);
        } else {
            wcscpy(hdr, L"Content-Type: application/json\r\n");
        }
        hdr[255] = 0;
        DWORD blen = (DWORD)std::strlen(body);
        ok = WinHttpSendRequest(req, hdr, (DWORD)-1L, (LPVOID)body, blen, blen, 0);
    } else {
        ok = WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    }
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    DWORD code = 0, sz = sizeof(code);
    if (ok) WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
    if (status_code) *status_code = (int)code;
    int n = 0;
    if (ok && out && out_cap > 1) {
        for (;;) {
            DWORD avail = 0, got = 0;
            if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
            if (n + (int)avail >= out_cap - 1) avail = (DWORD)(out_cap - 1 - n);
            if (avail == 0) break;
            if (!WinHttpReadData(req, out + n, avail, &got) || got == 0) break;
            n += (int)got;
        }
        out[n] = 0;
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok ? 1 : 0;
}

DWORD WINAPI worker_main(LPVOID) {
    while (!g_stop) {
        int job = 0;
        char url[512], body[1024], sign[80];
        EnterCriticalSection(&g_cs);
        job = g_job;
        if (job && !g_result_ready) {
            std::memcpy(url, g_job_url, sizeof(url));
            std::memcpy(body, g_job_body, sizeof(body));
            std::memcpy(sign, g_job_sign, sizeof(sign));
            g_job = 0;
            g_busy = 1;
        } else {
            job = 0;
        }
        LeaveCriticalSection(&g_cs);
        if (!job) {
            Sleep(15);
            continue;
        }
        char buf[kJsonCap];
        int code = 0;
        const char *method = (job == 2) ? "POST" : "GET";
        http_once(url, method, job == 2 ? body : nullptr, job == 2 ? sign : nullptr, buf, kJsonCap, &code);
        EnterCriticalSection(&g_cs);
        std::memcpy(g_result, buf, sizeof(g_result));
        g_result_code = code;
        g_result_kind = job;
        g_result_ready = 1;
        g_busy = 0;
        LeaveCriticalSection(&g_cs);
    }
    return 0;
}

void start_worker(void) {
    if (g_thread) return;
    if (!g_cs_ok) {
        InitializeCriticalSection(&g_cs);
        g_cs_ok = 1;
    }
    g_stop = 0;
    g_thread = CreateThread(nullptr, 0, worker_main, nullptr, 0, nullptr);
}

int queue_job(int kind, const char *url, const char *body, const char *sign) {
    if (!g_thread) start_worker();
    EnterCriticalSection(&g_cs);
    if (g_job || g_busy || g_result_ready) {
        LeaveCriticalSection(&g_cs);
        return 0;
    }
    g_job = kind;
    std::snprintf(g_job_url, sizeof(g_job_url), "%s", url ? url : "");
    std::snprintf(g_job_body, sizeof(g_job_body), "%s", body ? body : "");
    std::snprintf(g_job_sign, sizeof(g_job_sign), "%s", sign ? sign : "");
    LeaveCriticalSection(&g_cs);
    return 1;
}

const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

int parse_string(const char **pp, char *out, int cap) {
    const char *p = skip_ws(*pp);
    if (*p != '"') return 0;
    p++;
    int n = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) c = *p++;
        if (n < cap - 1) out[n++] = c;
    }
    if (*p != '"') return 0;
    out[n] = 0;
    *pp = p + 1;
    return 1;
}

int parse_int_field(const char *obj, const char *key, int fallback) {
    char pat[48];
    std::snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = std::strstr(obj, pat);
    if (!p) return fallback;
    p = std::strchr(p + std::strlen(pat), ':');
    if (!p) return fallback;
    return std::atoi(p + 1);
}

int parse_str_field(const char *obj, const char *key, char *out, int cap) {
    char pat[48];
    std::snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = std::strstr(obj, pat);
    if (!p) return 0;
    p = std::strchr(p + std::strlen(pat), ':');
    if (!p) return 0;
    p++;
    return parse_string(&p, out, cap);
}

int apply_leaderboard_json(PgGame *game, const char *json) {
    if (!json || !std::strstr(json, "\"ok\"")) return 0;
    if (!std::strstr(json, "true") && !std::strstr(json, "True")) {
        /* ok peut être true sans être le premier champ. */
    }
    const char *okp = std::strstr(json, "\"ok\"");
    if (!okp) return 0;
    okp = std::strchr(okp, ':');
    if (!okp) return 0;
    okp = skip_ws(okp + 1);
    if (std::strncmp(okp, "true", 4) != 0) return 0;
    const char *ent = std::strstr(json, "\"entries\"");
    if (!ent) return 0;
    const char *arr = std::strchr(ent, '[');
    if (!arr) return 0;
    arr++;
    pg_lb_remote_begin(game);
    int added = 0;
    while (*arr && added < 10) {
        arr = skip_ws(arr);
        if (*arr == ']') break;
        if (*arr != '{') break;
        const char *end = std::strchr(arr, '}');
        if (!end) break;
        char obj[512];
        int L = (int)(end - arr + 1);
        if (L > 511) L = 511;
        std::memcpy(obj, arr, (size_t)L);
        obj[L] = 0;
        char name[40] = {}, cc[8] = {};
        if (parse_str_field(obj, "name", name, sizeof(name)) &&
            parse_str_field(obj, "country", cc, sizeof(cc))) {
            int score = parse_int_field(obj, "score", 0);
            int wins = parse_int_field(obj, "wins", 0);
            int losses = parse_int_field(obj, "losses", 0);
            int played = parse_int_field(obj, "played", 0);
            int sets = parse_int_field(obj, "sets_won", 0);
            pg_lb_remote_add(game, name, cc, score, wins, losses, played, sets);
            added++;
        }
        arr = end + 1;
        arr = skip_ws(arr);
        if (*arr == ',') arr++;
    }
    pg_lb_remote_end(game);
    return added >= 0;
}

void consume_result(PgGame *game) {
    if (!g_cs_ok) return;
    EnterCriticalSection(&g_cs);
    int ready = g_result_ready;
    int kind = g_result_kind;
    int code = g_result_code;
    char payload[kJsonCap];
    if (ready) std::memcpy(payload, g_result, sizeof(payload));
    if (ready) g_result_ready = 0;
    LeaveCriticalSection(&g_cs);
    if (!ready) return;
    if (kind == 1) {
        g_fetch_flight = 0;
        if (code == 200 && apply_leaderboard_json(game, payload)) {
            g_online = 1;
            win_lb_save(game);
        } else {
            g_online = 0;
        }
    } else if (kind == 2) {
        g_post_flight = 0;
        if (code == 200) g_opened = 0;
    }
}

void fetch_board(PgGame *game) {
    if (!g_endpoint[0] || g_fetch_flight) return;
    char url[512];
    std::snprintf(url, sizeof(url), "%s/v1/leaderboard", g_endpoint);
    if (queue_job(1, url, nullptr, nullptr)) g_fetch_flight = 1;
    refresh_status(game);
}

void submit_if_needed(PgGame *game) {
    if (g_post_flight || !pg_lb_pending(game)) return;
    PgLbSubmit sub = {};
    if (!pg_lb_take_pending(game, &sub)) return;
    win_lb_save(game);
    if (!g_endpoint[0]) return;
    char json[1024], hex[80];
    int n = pg_lb_pack(&sub, g_key, json, (int)sizeof(json), hex, (int)sizeof(hex));
    if (n <= 0) return;
    char url[512];
    std::snprintf(url, sizeof(url), "%s/v1/matches", g_endpoint);
    if (queue_job(2, url, json, hex)) g_post_flight = 1;
}

}  // namespace

extern "C" void win_lb_boot(PgGame *game) {
    ensure_dir_and_file();
    read_env_ascii(L"PONG_LEADERBOARD_URL", g_endpoint, (int)sizeof(g_endpoint));
    char key[128];
    read_env_ascii(L"PONG_LEADERBOARD_KEY", key, (int)sizeof(key));
    if (key[0]) std::snprintf(g_key, sizeof(g_key), "%s", key);
    /* Couper un slash final pour coller /v1/... */
    int L = (int)std::strlen(g_endpoint);
    while (L > 0 && g_endpoint[L - 1] == '/') g_endpoint[--L] = 0;
    start_worker();
    win_lb_load(game);
    refresh_status(game);
}

extern "C" void win_lb_load(PgGame *game) {
    if (!game || !g_file[0]) return;
    char buf[kJsonCap];
    if (!read_file_utf8(g_file, buf, kJsonCap)) {
        refresh_status(game);
        return;
    }
    if (pg_lb_import(game, buf) != 0) {
        wchar_t bak[MAX_PATH];
        wcsncpy(bak, g_file, MAX_PATH - 1);
        bak[MAX_PATH - 1] = 0;
        wchar_t *dot = wcsrchr(bak, L'.');
        if (dot) wcscpy(dot, L".json.bak");
        DeleteFileW(bak);
        MoveFileW(g_file, bak);
    }
    pg_lb_clear_dirty(game);
    refresh_status(game);
}

extern "C" void win_lb_save(PgGame *game) {
    if (!game || !g_file[0] || !pg_lb_dirty(game)) return;
    char buf[kJsonCap];
    int n = pg_lb_export(game, buf, kJsonCap);
    if (n <= 0) return;
    if (write_file_utf8(g_file, buf, n)) pg_lb_clear_dirty(game);
}

extern "C" void win_lb_service(PgGame *game) {
    if (!game) return;
    consume_result(game);
    int page = pg_menu_page(game);
    if (page == PG_PAGE_BOARD) {
        if (!g_opened) {
            g_opened = 1;
            fetch_board(game);
        }
    } else {
        g_opened = 0;
    }
    submit_if_needed(game);
    refresh_status(game);
}

extern "C" void win_lb_shutdown(PgGame *game) {
    win_lb_save(game);
    g_stop = 1;
    if (g_thread) {
        WaitForSingleObject(g_thread, 1500);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    if (g_cs_ok) {
        DeleteCriticalSection(&g_cs);
        g_cs_ok = 0;
    }
}

extern "C" const char *win_lb_status(void) { return g_status; }
