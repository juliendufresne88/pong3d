/* Client Windows — multijoueur UDP (Winsock2, hôte autoritaire).
 * Paquets, version PG_NET_VERSION et port 47474 : inchangés, identiques au
 * client macOS. Compatible PC <-> PC et PC <-> Mac par IPv4, IP:port ou code.
 * Balise LAN UDP 47473 : découverte locale Windows uniquement, hors protocole. */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "net_win.h"
#include "pg_nibbles.h"
#include "pong3d.h"
#include "win_parity.h"

namespace {

constexpr uint16_t kDefaultPort = (uint16_t)PG_NET_PORT_DEFAULT;
constexpr uint16_t kMaxPort = 47480;
constexpr uint16_t kLanBeaconPort = 47473;
constexpr char kDiscoverMagic[] = "PG3D_DISCOVER";
constexpr char kHostReplyPrefix[] = "PG3D_HOST:";

struct LanEntry {
    char name[48];
    char addr[64];
};

struct WinNetState {
    int wsaReady = 0;
    SOCKET sock = INVALID_SOCKET;
    SOCKET beacon = INVALID_SOCKET;
    SOCKET browseSock = INVALID_SOCKET;
    int isHost = 0;
    int connected = 0;
    int hasPeer = 0;
    sockaddr_in peer = {};
    uint16_t sharePort = kDefaultPort;
    uint32_t seq = 1;
    uint64_t lastSendMs = 0;
    uint64_t lastSnapMs = 0;
    uint64_t lastPingMs = 0;
    uint64_t lastRxMs = 0;
    uint64_t helloDueMs = 0;
    int helloTries = 0;
    uint64_t browseEndMs = 0;
    uint64_t browseProbeMs = 0;
    int browsing = 0;
    int nibblesMode = 0;
    uint64_t lastNibSnapMs = 0;
    uint32_t nibRng = 0;
    int nibLen = 0;
    uint32_t nibRemoteKeys = 0;
    uint32_t nibRemoteSeq = 0;
    LanEntry lan[8];
    int lanN = 0;
};

WinNetState g_net;

uint64_t now_ms(void) {
    return (uint64_t)GetTickCount64();
}

int ensure_wsa(void) {
    if (g_net.wsaReady) return 1;
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return 0;
    g_net.wsaReady = 1;
    return 1;
}

void set_nonblocking(SOCKET s) {
    u_long mode = 1;
    (void)ioctlsocket(s, FIONBIO, &mode);
    /* Empêche WSAECONNRESET sur ICMP Port Unreachable (UDP Windows). */
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
    BOOL bNewBehavior = FALSE;
    DWORD dwBytesReturned = 0;
    (void)WSAIoctl(s, SIO_UDP_CONNRESET, &bNewBehavior, sizeof(bNewBehavior),
                   nullptr, 0, &dwBytesReturned, nullptr, nullptr);
}

void close_sock(SOCKET &s) {
    if (s != INVALID_SOCKET) {
        closesocket(s);
        s = INVALID_SOCKET;
    }
}

void send_to_peer(SOCKET s, const sockaddr_in &dst, const uint8_t *buf, int len) {
    if (s == INVALID_SOCKET || !buf || len <= 0) return;
    (void)sendto(s, (const char *)buf, len, 0, (const sockaddr *)&dst, (int)sizeof(dst));
}

void stop_browse(void) {
    close_sock(g_net.browseSock);
    g_net.browsing = 0;
    g_net.browseEndMs = 0;
}

void teardown(int sendBye) {
    if (g_net.sock != INVALID_SOCKET && g_net.hasPeer && sendBye) {
        uint8_t buf[16];
        int k = pg_net_pack_bye(buf, (int)sizeof(buf));
        if (k > 0) send_to_peer(g_net.sock, g_net.peer, buf, k);
    }
    close_sock(g_net.sock);
    close_sock(g_net.beacon);
    g_net.isHost = 0;
    g_net.connected = 0;
    g_net.hasPeer = 0;
    g_net.nibblesMode = 0;
    g_net.lastNibSnapMs = 0;
    g_net.nibRng = 0;
    g_net.nibLen = 0;
    g_net.nibRemoteKeys = 0;
    g_net.nibRemoteSeq = 0;
    g_net.helloTries = 0;
    g_net.helloDueMs = 0;
    g_net.lastRxMs = 0;
    std::memset(&g_net.peer, 0, sizeof(g_net.peer));
}

void disconnect_game(PgGame *g, const char *reason) {
    PgView v;
    teardown(1);
    stop_browse();
    if (!g) return;
    pg_net_set_role(g, PG_NET_OFF);
    pg_net_set_peer(g, 0);
    if (reason && reason[0]) pg_net_set_status(g, reason);
    pg_view(g, &v);
    if (v.phase != PG_PHASE_TITLE) pg_debug_set_phase(g, PG_PHASE_TITLE);
}

void best_lan_ipv4_fallback(char *out, size_t cap) {
    char host[128] = {};
    addrinfo hints = {}, *res = nullptr;
    std::snprintf(out, cap, "127.0.0.1");
    if (gethostname(host, (int)sizeof(host)) != 0) return;
    hints.ai_family = AF_INET;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0) return;
    for (addrinfo *p = res; p; p = p->ai_next) {
        sockaddr_in *sa = reinterpret_cast<sockaddr_in *>(p->ai_addr);
        char ip[64] = {};
        uint32_t addr;
        if (!sa || !inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof(ip))) continue;
        addr = ntohl(sa->sin_addr.s_addr);
        if ((addr >> 24) == 127 || (addr >> 16) == 0xA9FE) continue;
        std::snprintf(out, cap, "%s", ip);
        break;
    }
    freeaddrinfo(res);
}

void best_lan_ipv4(char *out, size_t cap) {
    /* IPHLPAPI est une DLL système Windows : chargement dynamique pour que le
     * paquet MinGW n'exige pas de la copier à côté de l'exe. */
    typedef ULONG (WINAPI *PFN_GetAdaptersAddresses)(ULONG, ULONG, PVOID, IP_ADAPTER_ADDRESSES *, PULONG);
    HMODULE iphlp;
    PFN_GetAdaptersAddresses get_addrs;
    std::snprintf(out, cap, "127.0.0.1");
    iphlp = LoadLibraryW(L"iphlpapi.dll");
    get_addrs = iphlp ? (PFN_GetAdaptersAddresses)(void *)GetProcAddress(iphlp, "GetAdaptersAddresses") : nullptr;
    if (!get_addrs) {
        if (iphlp) FreeLibrary(iphlp);
        best_lan_ipv4_fallback(out, cap);
        return;
    }
    ULONG len = 16384;
    IP_ADAPTER_ADDRESSES *buf = nullptr;
    ULONG ret = ERROR_BUFFER_OVERFLOW;
    for (int tries = 0; tries < 3 && ret == ERROR_BUFFER_OVERFLOW; tries++) {
        delete[] reinterpret_cast<uint8_t *>(buf);
        buf = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(new uint8_t[len]);
        ret = get_addrs(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, buf, &len);
    }
    if (ret != NO_ERROR || !buf) {
        delete[] reinterpret_cast<uint8_t *>(buf);
        FreeLibrary(iphlp);
        best_lan_ipv4_fallback(out, cap);
        return;
    }
    int bestScore = -1;
    for (IP_ADAPTER_ADDRESSES *a = buf; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL) continue;
        int hasGw = (a->FirstGatewayAddress != nullptr) ? 1 : 0;
        for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
            sockaddr_in *sin = reinterpret_cast<sockaddr_in *>(u->Address.lpSockaddr);
            char ip[64] = {};
            if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) continue;
            if (std::strncmp(ip, "127.", 4) == 0 || std::strncmp(ip, "169.254.", 8) == 0) continue;
            int score = 10 + (hasGw ? 50 : 0);
            if (a->IfType == IF_TYPE_ETHERNET_CSMACD) score += 30;
            else if (a->IfType == IF_TYPE_IEEE80211) score += 25;
            if (score > bestScore) {
                bestScore = score;
                std::snprintf(out, cap, "%s", ip);
            }
        }
    }
    delete[] reinterpret_cast<uint8_t *>(buf);
    FreeLibrary(iphlp);
    if (bestScore < 0) best_lan_ipv4_fallback(out, cap);
}

int read_clipboard_ascii(char *out, size_t cap) {
    if (!out || cap < 2) return 0;
    out[0] = 0;
    if (!OpenClipboard(nullptr)) return 0;
    int got = 0;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t *ws = static_cast<const wchar_t *>(GlobalLock(h));
        if (ws) {
            int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, (int)cap, nullptr, nullptr);
            if (n > 1) got = 1;
            GlobalUnlock(h);
        }
    }
    if (!got) {
        HANDLE ha = GetClipboardData(CF_TEXT);
        if (ha) {
            const char *s = static_cast<const char *>(GlobalLock(ha));
            if (s && s[0]) {
                std::snprintf(out, cap, "%s", s);
                got = 1;
            }
            GlobalUnlock(ha);
        }
    }
    CloseClipboard();
    if (!got) return 0;
    size_t start = 0;
    while (out[start] == ' ' || out[start] == '\t' || out[start] == '\r' || out[start] == '\n') start++;
    if (start > 0) std::memmove(out, out + start, std::strlen(out + start) + 1);
    size_t len = std::strlen(out);
    while (len > 0 && (out[len - 1] == ' ' || out[len - 1] == '\t' || out[len - 1] == '\r' || out[len - 1] == '\n'))
        out[--len] = 0;
    return len > 0 ? 1 : 0;
}

void start_host_beacon(void) {
    close_sock(g_net.beacon);
    SOCKET b = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (b == INVALID_SOCKET) return;
    BOOL reuse = TRUE;
    (void)setsockopt(b, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, (int)sizeof(reuse));
    set_nonblocking(b);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(kLanBeaconPort);
    if (bind(b, (const sockaddr *)&addr, (int)sizeof(addr)) == SOCKET_ERROR) {
        closesocket(b);
        return;
    }
    g_net.beacon = b;
}

void pump_host_beacon(void) {
    if (!g_net.isHost || g_net.beacon == INVALID_SOCKET) return;
    char buf[64];
    for (int i = 0; i < 8; i++) {
        sockaddr_in from = {};
        int fromLen = (int)sizeof(from);
        int n = recvfrom(g_net.beacon, buf, (int)sizeof(buf) - 1, 0, (sockaddr *)&from, &fromLen);
        if (n <= 0) break;
        buf[n] = 0;
        if (std::strncmp(buf, kDiscoverMagic, sizeof(kDiscoverMagic) - 1) == 0) {
            char comp[32] = "PC";
            DWORD csz = (DWORD)sizeof(comp);
            (void)GetComputerNameA(comp, &csz);
            char reply[96];
            int rn = std::snprintf(reply, sizeof(reply), "%s%u:%s", kHostReplyPrefix, (unsigned)g_net.sharePort, comp);
            if (rn > 0) (void)sendto(g_net.beacon, reply, rn, 0, (const sockaddr *)&from, fromLen);
        }
    }
}

void start_host(PgGame *g) {
    stop_browse();
    teardown(0);
    if (!ensure_wsa()) {
        pg_net_set_role(g, PG_NET_OFF);
        pg_net_set_status(g, "Échec Winsock2.");
        return;
    }
    SOCKET s = INVALID_SOCKET;
    uint16_t boundPort = 0;
    for (uint16_t port = kDefaultPort; port <= kMaxPort; port++) {
        SOCKET cand = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (cand == INVALID_SOCKET) continue;
        set_nonblocking(cand);
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        if (bind(cand, (const sockaddr *)&addr, (int)sizeof(addr)) == 0) {
            s = cand;
            boundPort = port;
            break;
        }
        closesocket(cand);
    }
    if (s == INVALID_SOCKET) {
        pg_net_set_role(g, PG_NET_OFF);
        pg_net_set_status(g, "Échec : ports UDP 47474-47480 occupés.");
        return;
    }
    g_net.sock = s;
    g_net.sharePort = boundPort;
    g_net.isHost = 1;
    g_net.connected = 0;
    g_net.hasPeer = 0;
    g_net.lastRxMs = 0;
    pg_net_set_role(g, PG_NET_HOST);
    pg_net_set_peer(g, 0);
    pg_net_set_public(g, "");
    char lanIP[64] = {};
    char code[16] = {};
    best_lan_ipv4(lanIP, sizeof(lanIP));
    (void)pg_net_room_encode(lanIP, (int)boundPort, code, (int)sizeof(code));
    pg_net_menu_set_host_info(g, lanIP, (int)boundPort, code);
    char msg[160];
    if (std::strcmp(lanIP, "127.0.0.1") == 0)
        std::snprintf(msg, sizeof(msg), "Écoute 127.0.0.1:%u (aucune IP LAN).", (unsigned)boundPort);
    else
        std::snprintf(msg, sizeof(msg), "En écoute UDP %u (%s) — code %s", (unsigned)boundPort, lanIP, code);
    pg_net_set_status(g, msg);
    start_host_beacon();
}

void send_lan_probe(void) {
    if (g_net.browseSock == INVALID_SOCKET) return;
    sockaddr_in bc = {};
    bc.sin_family = AF_INET;
    bc.sin_port = htons(kLanBeaconPort);
    bc.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    (void)sendto(g_net.browseSock, kDiscoverMagic, (int)(sizeof(kDiscoverMagic) - 1), 0,
                 (const sockaddr *)&bc, (int)sizeof(bc));
    bc.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    (void)sendto(g_net.browseSock, kDiscoverMagic, (int)(sizeof(kDiscoverMagic) - 1), 0,
                 (const sockaddr *)&bc, (int)sizeof(bc));
}

void start_browse(PgGame *g) {
    stop_browse();
    g_net.lanN = 0;
    pg_net_menu_clear_lan(g);
    if (!ensure_wsa()) {
        pg_net_set_status(g, "Échec Winsock2.");
        return;
    }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        pg_net_set_status(g, "Recherche locale impossible.");
        return;
    }
    BOOL bc = TRUE;
    (void)setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&bc, (int)sizeof(bc));
    set_nonblocking(s);
    sockaddr_in local = {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = 0;
    if (bind(s, (const sockaddr *)&local, (int)sizeof(local)) == SOCKET_ERROR) {
        closesocket(s);
        pg_net_set_status(g, "Recherche locale impossible.");
        return;
    }
    g_net.browseSock = s;
    g_net.browsing = 1;
    uint64_t t = now_ms();
    g_net.browseEndMs = t + 1600;
    g_net.browseProbeMs = t + 450;
    pg_net_set_status(g, "Recherche sur le réseau local…");
    send_lan_probe();
}

void pump_browse(PgGame *g, uint64_t now) {
    if (!g_net.browsing || g_net.browseSock == INVALID_SOCKET) return;
    if (now >= g_net.browseProbeMs && now < g_net.browseEndMs) {
        send_lan_probe();
        g_net.browseProbeMs = now + 500;
    }
    char buf[128];
    for (int i = 0; i < 16; i++) {
        sockaddr_in from = {};
        int fromLen = (int)sizeof(from);
        int n = recvfrom(g_net.browseSock, buf, (int)sizeof(buf) - 1, 0, (sockaddr *)&from, &fromLen);
        if (n <= 0) break;
        buf[n] = 0;
        const size_t pfxLen = sizeof(kHostReplyPrefix) - 1;
        if (std::strncmp(buf, kHostReplyPrefix, pfxLen) != 0) continue;
        const char *rest = buf + pfxLen;
        char *colon = nullptr;
        long port = std::strtol(rest, &colon, 10);
        if (port < 1 || port > 65535) continue;
        const char *hostName = (colon && *colon == ':') ? (colon + 1) : "Pong 3D";
        char ip[64] = {};
        if (!inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip))) continue;
        char addr[64];
        std::snprintf(addr, sizeof(addr), "%s:%ld", ip, port);
        int dup = 0;
        for (int k = 0; k < g_net.lanN; k++) {
            if (std::strcmp(g_net.lan[k].addr, addr) == 0) { dup = 1; break; }
        }
        if (!dup && g_net.lanN < 8) {
            std::snprintf(g_net.lan[g_net.lanN].name, sizeof(g_net.lan[0].name), "Pong 3D (%s)", hostName);
            std::snprintf(g_net.lan[g_net.lanN].addr, sizeof(g_net.lan[0].addr), "%s", addr);
            pg_net_menu_set_lan(g, g_net.lanN, g_net.lan[g_net.lanN].name, g_net.lan[g_net.lanN].addr);
            g_net.lanN++;
            char msg[96];
            std::snprintf(msg, sizeof(msg), "%d partie(s) sur le réseau local.", g_net.lanN);
            pg_net_set_status(g, msg);
        }
    }
    if (now >= g_net.browseEndMs) {
        stop_browse();
        if (g_net.lanN == 0)
            pg_net_set_status(g, "Aucune partie locale. Tapez le code ou l'IP.");
    }
}

void send_hello(void) {
    if (g_net.sock == INVALID_SOCKET || !g_net.hasPeer) return;
    uint8_t buf[32];
    int n = pg_net_pack_hello(buf, (int)sizeof(buf), pg_net_feat_local());
    if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
}

void join_addr(PgGame *g, const char *ip, int port) {
    stop_browse();
    teardown(0);
    if (!ensure_wsa()) {
        pg_net_set_status(g, "Échec Winsock2.");
        return;
    }
    sockaddr_in dst = {};
    dst.sin_family = AF_INET;
    dst.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &dst.sin_addr) != 1) {
        pg_net_set_status(g, "Adresse IPv4 invalide.");
        return;
    }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        pg_net_set_status(g, "Socket UDP impossible.");
        return;
    }
    set_nonblocking(s);
    sockaddr_in local = {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = 0;
    if (bind(s, (const sockaddr *)&local, (int)sizeof(local)) == SOCKET_ERROR) {
        closesocket(s);
        pg_net_set_status(g, "Bind UDP client impossible.");
        return;
    }
    g_net.sock = s;
    g_net.peer = dst;
    g_net.hasPeer = 1;
    g_net.isHost = 0;
    g_net.connected = 0;
    g_net.sharePort = (uint16_t)port;
    g_net.helloTries = 1;
    g_net.helloDueMs = now_ms() + 500;
    g_net.lastRxMs = 0;
    pg_net_set_role(g, PG_NET_CLIENT);
    pg_net_set_peer(g, 0);
    char msg[128];
    std::snprintf(msg, sizeof(msg), "Connexion à %s:%d…", ip, port);
    pg_net_set_status(g, msg);
    send_hello();
}

void join_from_text(PgGame *g) {
    char text[96] = {};
    const char *cur = pg_net_join_text(g);
    if (cur && cur[0]) std::snprintf(text, sizeof(text), "%s", cur);
    if (!text[0]) {
        if (read_clipboard_ascii(text, sizeof(text)))
            pg_net_set_join_text(g, text);
    }
    char ip[48] = {};
    char err[160] = {};
    int port = 0;
    if (!pg_net_join_target(text, ip, (int)sizeof(ip), &port, err, (int)sizeof(err))) {
        pg_net_set_status(g, err[0] ? err : "Code ou adresse illisible.");
        return;
    }
    join_addr(g, ip, port);
}

constexpr uint32_t kNibMagic = 0x3142494Eu; /* 'NIB1' little-endian */
constexpr uint32_t kNib2Magic = 0x3242494Eu; /* 'NIB2' : suite de segments, hors lecteur NIB1 */
constexpr uint32_t kNetMagic = 0x54334750u; /* 'PG3T', même en-tête que le cœur */
/* PG_NIB_NET_* : constantes du cœur (pg_nibbles.h). */

void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
void wr_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

int nibbles_payload_max_len(void) {
    /* 8 octets d'en-tête + magie + 12 champs + longueur envoyée + 4 octets/segment. */
    return (512 - 8 - 4 - 48 - 4) / 4;
}

int pack_nibbles_snap(uint8_t *out, int cap, const PgNibbles *n) {
    int len, send, payload, total, i;
    uint8_t *q;
    if (!out || !n || cap < 64) return -1;
    len = n->len;
    if (len < 0) len = 0;
    if (len > PG_NIBBLES_MAX_LEN) len = PG_NIBBLES_MAX_LEN;
    send = len;
    if (send > nibbles_payload_max_len()) send = nibbles_payload_max_len();
    payload = 4 + 48 + 4 + send * 4;
    total = 8 + payload;
    if (total > cap || total > 512) return -1;
    wr_u32(out, kNetMagic);
    out[4] = (uint8_t)PG_NET_VERSION;
    out[5] = 4; /* PG_NET_SNAP : même type de paquet, charge Nibbles Windows. */
    wr_u16(out + 6, (uint16_t)total);
    q = out + 8;
    wr_u32(q, kNibMagic); q += 4;
    wr_u32(q, n->rng); q += 4;
    wr_u32(q, (uint32_t)n->phase); q += 4;
    wr_u32(q, (uint32_t)n->level); q += 4;
    wr_u32(q, (uint32_t)n->lives); q += 4;
    wr_u32(q, (uint32_t)n->score); q += 4;
    wr_u32(q, (uint32_t)n->bats_eaten); q += 4;
    wr_u32(q, (uint32_t)n->dir); q += 4;
    wr_u32(q, (uint32_t)n->next_dir); q += 4;
    wr_u32(q, (uint32_t)len); q += 4;
    wr_u32(q, (uint32_t)n->grow); q += 4;
    wr_u32(q, (uint32_t)n->bat_x); q += 4;
    wr_u32(q, (uint32_t)n->bat_y); q += 4;
    wr_u32(q, (uint32_t)send); q += 4;
    for (i = 0; i < send; i++) {
        wr_u16(q, (uint16_t)n->sx[i]); q += 2;
        wr_u16(q, (uint16_t)n->sy[i]); q += 2;
    }
    return total;
}

int is_nibbles_snap(const uint8_t *p, int n) {
    if (!p || n < 12) return 0;
    if (pg_net_pkt_type(p, n) != 4) return 0;
    return rd_u32(p + 8) == kNibMagic;
}

int apply_nibbles_snap(const uint8_t *p, int n) {
    PgNibbles *dst;
    const uint8_t *q;
    int send, i, len;
    if (!is_nibbles_snap(p, n) || n < 8 + 4 + 48 + 4) return 0;
    win_nibbles_boot(0);
    dst = const_cast<PgNibbles *>(win_nibbles_state());
    if (!dst) return 0;
    q = p + 12;
    dst->rng = rd_u32(q); q += 4;
    dst->phase = (int)rd_u32(q); q += 4;
    dst->level = (int)rd_u32(q); q += 4;
    dst->lives = (int)rd_u32(q); q += 4;
    dst->score = (int)rd_u32(q); q += 4;
    dst->bats_eaten = (int)rd_u32(q); q += 4;
    dst->dir = (int)rd_u32(q); q += 4;
    dst->next_dir = (int)rd_u32(q); q += 4;
    len = (int)rd_u32(q); q += 4;
    dst->grow = (int)rd_u32(q); q += 4;
    dst->bat_x = (int)rd_u32(q); q += 4;
    dst->bat_y = (int)rd_u32(q); q += 4;
    send = (int)rd_u32(q); q += 4;
    if (len < 0) len = 0;
    if (len > PG_NIBBLES_MAX_LEN) len = PG_NIBBLES_MAX_LEN;
    if (send < 0) send = 0;
    if (send > len) send = len;
    if (8 + 4 + 48 + 4 + send * 4 > n) return 0;
    dst->len = len;
    for (i = 0; i < send; i++) {
        dst->sx[i] = (int16_t)rd_u16(q); q += 2;
        dst->sy[i] = (int16_t)rd_u16(q); q += 2;
    }
    g_net.nibblesMode = 1;
    g_net.nibRng = dst->rng;
    g_net.nibLen = len;
    return 1;
}

int is_nibbles_ext(const uint8_t *p, int n) {
    if (!p || n < 12) return 0;
    if (pg_net_pkt_type(p, n) != 4) return 0;
    return rd_u32(p + 8) == kNib2Magic;
}

int apply_nibbles_ext(const uint8_t *p, int n) {
    PgNibbles *dst;
    const uint8_t *q;
    uint32_t rng, offset, count, i;
    if (!is_nibbles_ext(p, n) || n < 8 + 16) return 0;
    q = p + 12;
    rng = rd_u32(q); q += 4;
    offset = rd_u32(q); q += 4;
    count = rd_u32(q); q += 4;
    if (rng != g_net.nibRng || (int)offset > g_net.nibLen) return 0;
    if (count > 122) return 0;
    if (8 + 16 + (int)count * 4 > n) return 0;
    if ((int)(offset + count) > PG_NIBBLES_MAX_LEN) return 0;
    win_nibbles_boot(0);
    dst = const_cast<PgNibbles *>(win_nibbles_state());
    if (!dst) return 0;
    for (i = 0; i < count; i++) {
        dst->sx[offset + i] = (int16_t)rd_u16(q); q += 2;
        dst->sy[offset + i] = (int16_t)rd_u16(q); q += 2;
    }
    if ((int)(offset + count) > dst->len) dst->len = (int)(offset + count);
    return 1;
}

int pack_nibbles_ext(uint8_t *out, int cap, const PgNibbles *n, int offset, int count) {
    int total, i;
    uint8_t *q;
    if (!out || !n || offset < 0 || count <= 0) return -1;
    if (offset + count > n->len || offset + count > PG_NIBBLES_MAX_LEN) return -1;
    total = 8 + 16 + count * 4;
    if (total > cap || total > 512) return -1;
    wr_u32(out, kNetMagic);
    out[4] = (uint8_t)PG_NET_VERSION;
    out[5] = 4;
    wr_u16(out + 6, (uint16_t)total);
    q = out + 8;
    wr_u32(q, kNib2Magic); q += 4;
    wr_u32(q, n->rng); q += 4;
    wr_u32(q, (uint32_t)offset); q += 4;
    wr_u32(q, (uint32_t)count); q += 4;
    for (i = 0; i < count; i++) {
        wr_u16(q, (uint16_t)n->sx[offset + i]); q += 2;
        wr_u16(q, (uint16_t)n->sy[offset + i]); q += 2;
    }
    return total;
}

void send_nibbles_state(const PgNibbles *n) {
    uint8_t buf[512];
    int sent, nbyte, chunk;
    if (!n) return;
    nbyte = pack_nibbles_snap(buf, (int)sizeof(buf), n);
    if (nbyte > 0) send_to_peer(g_net.sock, g_net.peer, buf, nbyte);
    sent = n->len;
    if (sent < 0) sent = 0;
    if (sent > nibbles_payload_max_len()) sent = nibbles_payload_max_len();
    while (sent < n->len && sent < PG_NIBBLES_MAX_LEN) {
        chunk = n->len - sent;
        if (chunk > 122) chunk = 122;
        nbyte = pack_nibbles_ext(buf, (int)sizeof(buf), n, sent, chunk);
        if (nbyte <= 0) break;
        send_to_peer(g_net.sock, g_net.peer, buf, nbyte);
        sent += chunk;
    }
}

void apply_nibbles_remote_keys(uint32_t keys) {
    PgNibbles *n;
    if (!win_nibbles_active()) return;
    n = const_cast<PgNibbles *>(win_nibbles_state());
    if (!n) return;
    if (keys & PG_NIB_NET_UP) pg_nibbles_set_dir(n, PG_NIB_DIR_UP);
    else if (keys & PG_NIB_NET_DOWN) pg_nibbles_set_dir(n, PG_NIB_DIR_DOWN);
    else if (keys & PG_NIB_NET_LEFT) pg_nibbles_set_dir(n, PG_NIB_DIR_LEFT);
    else if (keys & PG_NIB_NET_RIGHT) pg_nibbles_set_dir(n, PG_NIB_DIR_RIGHT);
    if (keys & PG_NIB_NET_ACTION) pg_nibbles_action(n);
}

int env_nibbles_peer(void) {
    const char *v = std::getenv("PONG3D_NET_NIBBLES");
    return v && v[0] && v[0] != '0';
}

void mark_connected(PgGame *g, const char *msg, uint64_t now) {
    if (!g_net.connected) {
        g_net.connected = 1;
        pg_net_set_peer(g, 1);
        pg_net_set_status(g, msg);
    }
    g_net.lastRxMs = now;
}

void handle_packet(PgGame *g, const uint8_t *p, int n, const sockaddr_in &from, uint64_t now) {
    int problem = pg_net_header_problem(p, n);
    if (problem == 3) {
        pg_net_set_status(g, "Version de protocole différente. Mettez les deux jeux à jour.");
        return;
    }
    if (problem != 0) return;
    int typ = pg_net_pkt_type(p, n);
    if (g_net.isHost) {
        if (!g_net.hasPeer) {
            if (typ != 1 && typ != 3 && typ != 5) return;
            g_net.peer = from;
            g_net.hasPeer = 1;
        } else if (from.sin_addr.s_addr != g_net.peer.sin_addr.s_addr || from.sin_port != g_net.peer.sin_port) {
            return;
        }
    }
    if (typ == 4 && !g_net.isHost) {
        if (is_nibbles_snap(p, n)) {
            if (apply_nibbles_snap(p, n))
                mark_connected(g, "Nibbles 3D LAN : plateau synchronisé.", now);
        } else if (is_nibbles_ext(p, n)) {
            if (apply_nibbles_ext(p, n))
                mark_connected(g, "Nibbles 3D LAN : plateau synchronisé.", now);
        } else {
            PgNetSnap s;
            if (pg_net_unpack_snap(p, n, &s)) {
                pg_net_apply_snap(g, &s);
                mark_connected(g, "Connecté. L'hôte lance la partie (Retour, puis Jouer).", now);
            }
        }
    } else if (typ == 3 && g_net.isHost) {
        PgNetInput inp;
        if (pg_net_unpack_input(p, n, &inp)) {
            if (win_nibbles_active() || g_net.nibblesMode) {
                g_net.nibRemoteKeys = inp.keys;
                g_net.nibRemoteSeq = inp.seq;
                apply_nibbles_remote_keys(inp.keys);
            } else {
                pg_net_set_remote_input(g, &inp);
            }
            mark_connected(g, "Adversaire connecté. Retour, puis Jouer.", now);
        }
    } else if (typ == 5) {
        uint32_t tms = 0;
        int pong = 0;
        if (pg_net_unpack_ping(p, n, &tms, &pong) && pong == 0) {
            uint8_t buf[16];
            int k = pg_net_pack_ping(buf, (int)sizeof(buf), tms, 1);
            if (k > 0) send_to_peer(g_net.sock, from, buf, k);
            mark_connected(g, g_net.isHost ? "Adversaire connecté. Retour, puis Jouer." : "Connecté.", now);
        }
    } else if (typ == 6) {
        uint32_t tms = 0;
        int pong = 0;
        if (pg_net_unpack_ping(p, n, &tms, &pong)) {
            uint32_t rtt = (uint32_t)now - tms;
            if (rtt > 9999u) rtt = 9999u;
            pg_net_set_ping(g, (int)rtt);
            g_net.lastRxMs = now;
        }
    } else if (typ == 1 && g_net.isHost) {
        uint32_t feat = 0;
        PgNetWelcome w = {};
        pg_net_unpack_hello(p, n, &feat);
        pg_net_set_peer_feat(g, feat);
        w.ok = 1;
        w.side = PG_SIDE_RIGHT;
        w.arena = -1;
        if (feat & PG_NET_FEAT_ARENA) w.arena = pg_arena_current(g);
        uint8_t buf[256];
        int k = pg_net_pack_welcome(buf, (int)sizeof(buf), &w);
        if (k > 0) send_to_peer(g_net.sock, g_net.peer, buf, k);
        mark_connected(g, "Adversaire connecté. Retour, puis Jouer.", now);
    } else if (typ == 2 && !g_net.isHost) {
        PgNetWelcome w = {};
        if (pg_net_unpack_welcome(p, n, &w) && w.ok) {
            pg_net_apply_welcome(g, &w);
            mark_connected(g, "Connecté. L'hôte lance la partie (Retour, puis Jouer).", now);
        } else {
            pg_net_set_status(g, "L'hôte a refusé la connexion.");
        }
    } else if (typ == 7) {
        disconnect_game(g, "L'adversaire a quitté.");
    }
}

void pump_packets(PgGame *g, uint64_t now) {
    if (g_net.sock == INVALID_SOCKET) return;
    uint8_t buf[600];
    for (int i = 0; i < 32; i++) {
        sockaddr_in from = {};
        int fromLen = (int)sizeof(from);
        int n = recvfrom(g_net.sock, (char *)buf, (int)sizeof(buf), 0, (sockaddr *)&from, &fromLen);
        if (n <= 0) {
            int err = WSAGetLastError();
            if (err == WSAECONNRESET) continue;
            break;
        }
        handle_packet(g, buf, n, from, now);
        if (g_net.sock == INVALID_SOCKET) break;
    }
}

void handle_action(PgGame *g, int act) {
    if (act == PG_NET_ACT_HOST) {
        start_host(g);
    } else if (act == PG_NET_ACT_LAN) {
        start_browse(g);
    } else if (act == PG_NET_ACT_CODE) {
        join_from_text(g);
    } else if (act == PG_NET_ACT_CANCEL) {
        disconnect_game(g, "Hébergement annulé.");
    } else if (act >= PG_NET_ACT_JOIN && act < PG_NET_ACT_JOIN + 8) {
        const char *addr = pg_net_lan_addr(g, act - PG_NET_ACT_JOIN);
        char ip[48] = {};
        char err[160] = {};
        int port = 0;
        if (pg_net_join_target(addr, ip, (int)sizeof(ip), &port, err, (int)sizeof(err)))
            join_addr(g, ip, port);
        else
            pg_net_set_status(g, err[0] ? err : "Adresse locale invalide.");
    }
}

int wait_readable(SOCKET s, int timeout_ms) {
    fd_set fds;
    timeval tv;
    if (s == INVALID_SOCKET) return 0;
    FD_ZERO(&fds);
    FD_SET(s, &fds);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    return select(0, &fds, nullptr, nullptr, &tv) > 0;
}

int loopback_match_test(char *err, int err_cap, uint32_t hello_feat) {
    SOCKET sh = INVALID_SOCKET, sc = INVALID_SOCKET;
    sockaddr_in ha = {}, ca = {};
    PgGame *host = nullptr, *cli = nullptr;
    uint8_t tx[512], rx[512];
    int ok = 0;
    uint32_t seq = 1;
    if (err && err_cap > 0) err[0] = 0;
    sh = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sc = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sh == INVALID_SOCKET || sc == INVALID_SOCKET) {
        if (err) std::snprintf(err, (size_t)err_cap, "socket");
        goto done;
    }
    set_nonblocking(sh);
    set_nonblocking(sc);
    ha.sin_family = AF_INET;
    ha.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ha.sin_port = 0;
    ca.sin_family = AF_INET;
    ca.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ca.sin_port = 0;
    if (bind(sh, (const sockaddr *)&ha, (int)sizeof(ha)) != 0 ||
        bind(sc, (const sockaddr *)&ca, (int)sizeof(ca)) != 0) {
        if (err) std::snprintf(err, (size_t)err_cap, "bind");
        goto done;
    }
    {
        int hlen = (int)sizeof(ha), clen = (int)sizeof(ca);
        (void)getsockname(sh, (sockaddr *)&ha, &hlen);
        (void)getsockname(sc, (sockaddr *)&ca, &clen);
    }
    host = pg_game_create(11);
    cli = pg_game_create(11);
    if (!host || !cli) {
        if (err) std::snprintf(err, (size_t)err_cap, "create");
        goto done;
    }
    pg_net_set_role(host, PG_NET_HOST);
    pg_net_set_role(cli, PG_NET_CLIENT);
    pg_arena_set_choice(host, 18);
    pg_arena_set_choice(cli, 0);
    {
        int n = pg_net_pack_hello(tx, (int)sizeof(tx), hello_feat);
        send_to_peer(sc, ha, tx, n);
        if (!wait_readable(sh, 500)) {
            if (err) std::snprintf(err, (size_t)err_cap, "hello timeout");
            goto done;
        }
        sockaddr_in from = {};
        int fl = (int)sizeof(from);
        n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
        uint32_t feat = 0;
        if (n <= 0 || !pg_net_unpack_hello(rx, n, &feat) || (feat & 1u) == 0) {
            if (err) std::snprintf(err, (size_t)err_cap, "hello");
            goto done;
        }
        pg_net_set_peer_feat(host, feat);
        PgNetWelcome w = {};
        w.ok = 1;
        w.side = PG_SIDE_RIGHT;
        /* Cas v1 : arena reste -1, le paquet WELCOME garde la taille d'origine. */
        w.arena = -1;
        if ((hello_feat & PG_NET_FEAT_ARENA) && (feat & PG_NET_FEAT_ARENA))
            w.arena = pg_arena_current(host);
        n = pg_net_pack_welcome(tx, (int)sizeof(tx), &w);
        send_to_peer(sh, from, tx, n);
        if (!wait_readable(sc, 500)) {
            if (err) std::snprintf(err, (size_t)err_cap, "welcome timeout");
            goto done;
        }
        fl = (int)sizeof(from);
        n = recvfrom(sc, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
        PgNetWelcome gw = {};
        if (n <= 0 || !pg_net_unpack_welcome(rx, n, &gw) || !gw.ok) {
            if (err) std::snprintf(err, (size_t)err_cap, "welcome");
            goto done;
        }
        pg_net_apply_welcome(cli, &gw);
        if (hello_feat & PG_NET_FEAT_ARENA) {
            if (gw.arena != 18 || pg_arena_current(cli) != 18) {
                if (err) std::snprintf(err, (size_t)err_cap, "salle welcome h=18 c=%d pkt=%d",
                                       pg_arena_current(cli), gw.arena);
                goto done;
            }
        } else if (gw.arena != -1 || pg_arena_choice(cli) == 18) {
            if (err) std::snprintf(err, (size_t)err_cap, "salle v1 alteree");
            goto done;
        }
        pg_net_set_peer(host, 1);
        pg_net_set_peer(cli, 1);
        pg_match_start(host, 1);
        pg_match_start(cli, 1);
        for (int step = 0; step < 180; step++) {
            uint32_t keys = ((step / 10) % 2) ? (PG_KEY_P1_UP | PG_KEY_P1_LEFT) : (PG_KEY_P1_DOWN | PG_KEY_P1_RIGHT);
            PgNetInput inp = {};
            pg_net_local_input(cli, keys, &inp);
            inp.seq = seq++;
            n = pg_net_pack_input(tx, (int)sizeof(tx), &inp);
            send_to_peer(sc, ha, tx, n);
            if (wait_readable(sh, 40)) {
                fl = (int)sizeof(from);
                n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                PgNetInput rec = {};
                if (n > 0 && pg_net_unpack_input(rx, n, &rec))
                    pg_net_set_remote_input(host, &rec);
            }
            pg_game_tick(host, 0, 16);
            PgNetSnap snap = {};
            pg_net_capture_snap(host, &snap);
            n = pg_net_pack_snap(tx, (int)sizeof(tx), &snap);
            send_to_peer(sh, ca, tx, n);
            pg_game_tick(cli, keys, 16);
            if (wait_readable(sc, 40)) {
                fl = (int)sizeof(from);
                n = recvfrom(sc, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                PgNetSnap got = {};
                if (n > 0 && pg_net_unpack_snap(rx, n, &got))
                    pg_net_apply_snap(cli, &got);
            }
        }
        PgView hv, cv;
        pg_view(host, &hv);
        pg_view(cli, &cv);
        if (hv.score_l != cv.score_l || hv.score_r != cv.score_r) {
            if (err) std::snprintf(err, (size_t)err_cap, "score h=%d-%d c=%d-%d",
                                   hv.score_l, hv.score_r, cv.score_l, cv.score_r);
            goto done;
        }
        if (hv.phase != cv.phase) {
            if (err) std::snprintf(err, (size_t)err_cap, "phase h=%d c=%d", hv.phase, cv.phase);
            goto done;
        }
        {
            float pos[3] = {PG_COURT_WID * 0.5f - PG_BALL_RADIUS - 0.10f, 1.2f, 0.0f};
            float vel[3] = {22.0f, 0.0f, 0.0f};
            PgNetSnap snap = {};
            PgNetSnap got = {};
            int wear_h, wear_c0 = pg_wall_wear(cli, PG_WALL_SIDE_R);
            pg_debug_begin_play(host);
            pg_ball_set(host, pos, vel);
            for (int k = 0; k < 12; k++) pg_physics_tick(host, 8);
            wear_h = pg_wall_wear(host, PG_WALL_SIDE_R);
            if (wear_h <= 0) {
                if (err) std::snprintf(err, (size_t)err_cap, "usure hote absente");
                goto done;
            }
            pg_net_capture_snap(host, &snap);
            n = pg_net_pack_snap(tx, (int)sizeof(tx), &snap);
            send_to_peer(sh, ca, tx, n);
            if (!wait_readable(sc, 500)) {
                if (err) std::snprintf(err, (size_t)err_cap, "snap usure timeout");
                goto done;
            }
            fl = (int)sizeof(from);
            n = recvfrom(sc, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
            if (n <= 0 || !pg_net_unpack_snap(rx, n, &got)) {
                if (err) std::snprintf(err, (size_t)err_cap, "snap usure");
                goto done;
            }
            pg_net_apply_snap(cli, &got);
            if (hello_feat & PG_NET_FEAT_ARENA) {
                if (!got.ext || pg_arena_current(cli) != 18 ||
                    pg_wall_wear(cli, PG_WALL_SIDE_R) != wear_h) {
                    if (err) std::snprintf(err, (size_t)err_cap, "usure ARENA h=%d c=%d salle=%d",
                                           wear_h, pg_wall_wear(cli, PG_WALL_SIDE_R), pg_arena_current(cli));
                    goto done;
                }
            } else if (got.ext || pg_wall_wear(cli, PG_WALL_SIDE_R) != wear_c0) {
                if (err) std::snprintf(err, (size_t)err_cap, "snap v1 a change l'usure");
                goto done;
            }
        }
        {
            float dx = hv.ball[0] - cv.ball[0];
            float dy = hv.ball[1] - cv.ball[1];
            float dz = hv.ball[2] - cv.ball[2];
            float dist = dx * dx + dy * dy + dz * dz;
            if (dist > 4.0f) {
                if (err) std::snprintf(err, (size_t)err_cap, "balle diverge");
                goto done;
            }
        }
        n = pg_net_pack_bye(tx, (int)sizeof(tx));
        send_to_peer(sc, ha, tx, n);
        if (!wait_readable(sh, 500)) {
            if (err) std::snprintf(err, (size_t)err_cap, "bye timeout");
            goto done;
        }
        fl = (int)sizeof(from);
        n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
        if (n <= 0 || !pg_net_is_bye(rx, n)) {
            if (err) std::snprintf(err, (size_t)err_cap, "bye");
            goto done;
        }
    }
    ok = 1;
done:
    if (host) pg_game_destroy(host);
    if (cli) pg_game_destroy(cli);
    close_sock(sh);
    close_sock(sc);
    return ok;
}

void print_state(const char *who, PgGame *g) {
    PgView v;
    pg_view(g, &v);
    std::fprintf(stderr, "%s phase=%d score=%d-%d ball=%.3f,%.3f,%.3f peer=%d ping=%d\n",
                 who, (int)v.phase, v.score_l, v.score_r,
                 (double)v.ball[0], (double)v.ball[1], (double)v.ball[2],
                 pg_net_peer_ok(g), pg_net_ping_ms(g));
}

void open_net_page(PgGame *g) {
    int i, n;
    if (!g) return;
    pg_debug_set_phase(g, PG_PHASE_TITLE);
    n = pg_menu_count(g);
    for (i = 0; i < n; i++) {
        if (pg_menu_kind(g, i) == PG_ITEM_PAGE && pg_menu_arg(g, i) == PG_PAGE_NET) {
            (void)pg_menu_set_cursor(g, i);
            break;
        }
    }
    pg_game_tick(g, PG_KEY_OK, 16);
    pg_game_tick(g, 0, 16);
}

} /* namespace */

extern "C" void pg_win_net_init(void) {
    (void)ensure_wsa();
}

extern "C" void pg_win_net_tick(struct PgGame *g, uint32_t keys) {
    if (!g) return;
    int act = pg_net_menu_action(g);
    if (act >= 0) {
        handle_action(g, act);
        pg_net_menu_ack(g);
    }
    uint64_t now = now_ms();
    pump_browse(g, now);
    pump_host_beacon();
    pump_packets(g, now);

    int role = pg_net_role(g);
    if (!g_net.connected && g_net.sock != INVALID_SOCKET && role != PG_NET_HOST) {
        PgView v;
        pg_view(g, &v);
        if (v.phase == PG_PHASE_TITLE && pg_menu_page(g) != PG_PAGE_NET) {
            disconnect_game(g, "Connexion annulée.");
            return;
        }
    }
    if (role == PG_NET_OFF || g_net.sock == INVALID_SOCKET) return;
    if (g_net.connected && g_net.lastRxMs > 0 && now - g_net.lastRxMs > 8000) {
        disconnect_game(g, "Plus de nouvelles de l'adversaire.");
        return;
    }
    if (role == PG_NET_CLIENT && !g_net.connected) {
        if (g_net.helloTries >= 16) {
            char msg[128];
            std::snprintf(msg, sizeof(msg), "Pas de réponse (UDP %u / pare-feu).", (unsigned)g_net.sharePort);
            disconnect_game(g, msg);
            return;
        }
        if (now >= g_net.helloDueMs) {
            send_hello();
            g_net.helloTries++;
            g_net.helloDueMs = now + 500;
        }
    }
    if (g_net.connected && g_net.hasPeer && now - g_net.lastPingMs >= 1000) {
        uint8_t buf[16];
        int n = pg_net_pack_ping(buf, (int)sizeof(buf), (uint32_t)now, 0);
        if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
        g_net.lastPingMs = now;
    }
    if (role == PG_NET_CLIENT && g_net.hasPeer && now - g_net.lastSendMs >= 16) {
        PgNetInput inp = {};
        if (win_nibbles_active() || g_net.nibblesMode) {
            inp.keys = keys;
        } else {
            pg_net_local_input(g, keys, &inp);
        }
        inp.seq = g_net.seq++;
        uint8_t buf[64];
        int n = pg_net_pack_input(buf, (int)sizeof(buf), &inp);
        if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
        g_net.lastSendMs = now;
    }
    if (role == PG_NET_HOST && g_net.connected && g_net.hasPeer && win_nibbles_active()) {
        g_net.nibblesMode = 1;
        if (g_net.nibRemoteKeys)
            apply_nibbles_remote_keys(g_net.nibRemoteKeys);
        if (now - g_net.lastNibSnapMs >= 33) {
            send_nibbles_state(win_nibbles_state());
            g_net.lastNibSnapMs = now;
        }
    } else if (role == PG_NET_HOST && g_net.connected && g_net.hasPeer && now - g_net.lastSnapMs >= 22) {
        PgNetSnap snap = {};
        pg_net_capture_snap(g, &snap);
        uint8_t buf[512];
        int n = pg_net_pack_snap(buf, (int)sizeof(buf), &snap);
        if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
        g_net.lastSnapMs = now;
    }
    if (role == PG_NET_CLIENT && g_net.nibblesMode && win_nibbles_active()) {
        /* Le client affiche l'état hôte ; le tick local est recalé au prochain SNAP. */
    }
}

extern "C" int pg_win_net_paste(struct PgGame *g) {
    char clip[96];
    if (!g || !read_clipboard_ascii(clip, sizeof(clip))) return 0;
    pg_net_set_join_text(g, clip);
    return 1;
}

extern "C" void pg_win_net_shutdown(struct PgGame *g) {
    teardown(1);
    stop_browse();
    if (g) {
        pg_net_set_role(g, PG_NET_OFF);
        pg_net_set_peer(g, 0);
    }
    if (g_net.wsaReady) {
        WSACleanup();
        g_net.wsaReady = 0;
    }
}

extern "C" int pg_win_net_selftest(void) {
    if (!ensure_wsa()) {
        std::fprintf(stderr, "net_win selftest: WSAStartup échec\n");
        return 0;
    }
    char code[16] = {}, ip[48] = {}, err[160] = {};
    int port = 0;
    if (!pg_net_room_encode("127.0.0.1", (int)kDefaultPort, code, (int)sizeof(code)) ||
        !pg_net_join_target(code, ip, (int)sizeof(ip), &port, err, (int)sizeof(err)) ||
        std::strcmp(ip, "127.0.0.1") != 0 || port != (int)kDefaultPort) {
        std::fprintf(stderr, "net_win selftest: code de salon ECHEC\n");
        return 0;
    }
    if (!pg_net_join_target("127.0.0.1:47474", ip, (int)sizeof(ip), &port, err, (int)sizeof(err)) ||
        port != 47474) {
        std::fprintf(stderr, "net_win selftest: IP:port ECHEC\n");
        return 0;
    }
    if (!loopback_match_test(err, (int)sizeof(err), pg_net_feat_local())) {
        std::fprintf(stderr, "net_win selftest: boucle ARENA ECHEC (%s)\n", err);
        return 0;
    }
    std::fprintf(stderr, "net_win selftest: arena ok\n");
    if (!loopback_match_test(err, (int)sizeof(err), PG_NET_FEAT_V1)) {
        std::fprintf(stderr, "net_win selftest: boucle v1 ECHEC (%s)\n", err);
        return 0;
    }
    {
        PgNibbles hostNib, cliNib;
        uint8_t pkt[512];
        int n;
        pg_nibbles_start(&hostNib, 0xC0FFEEu);
        for (int i = 0; i < 40; i++) pg_nibbles_tick(&hostNib, 0.05f);
        n = pack_nibbles_snap(pkt, (int)sizeof(pkt), &hostNib);
        if (n <= 0 || !apply_nibbles_snap(pkt, n)) {
            std::fprintf(stderr, "net_win selftest: snap Nibbles ECHEC\n");
            return 0;
        }
        cliNib = *win_nibbles_state();
        if (cliNib.score != hostNib.score || cliNib.len != hostNib.len ||
            cliNib.sx[0] != hostNib.sx[0] || cliNib.sy[0] != hostNib.sy[0] ||
            cliNib.bat_x != hostNib.bat_x || cliNib.bat_y != hostNib.bat_y) {
            std::fprintf(stderr, "net_win selftest: état Nibbles divergent\n");
            return 0;
        }
        pg_nibbles_stop(const_cast<PgNibbles *>(win_nibbles_state()));
        g_net.nibblesMode = 0;
    }
    {
        PgNibbles hostNib;
        uint8_t pkt[512];
        int n, i, first;
        pg_nibbles_start(&hostNib, 0xC0FFEEu);
        hostNib.phase = PG_NIB_PLAY;
        hostNib.len = 200;
        for (i = 0; i < hostNib.len; i++) {
            hostNib.sx[i] = (int16_t)(i % 40);
            hostNib.sy[i] = (int16_t)(i / 40);
        }
        n = pack_nibbles_snap(pkt, (int)sizeof(pkt), &hostNib);
        if (n <= 0 || !is_nibbles_snap(pkt, n) || !apply_nibbles_snap(pkt, n)) {
            std::fprintf(stderr, "net_win selftest: NIB1 long ECHEC\n");
            return 0;
        }
        first = win_nibbles_state()->len;
        if (first != 200) {
            std::fprintf(stderr, "net_win selftest: len NIB1 %d\n", first);
            return 0;
        }
        /* Un lecteur NIB1 n'a que les premiers segments ; la suite arrive en NIB2. */
        i = nibbles_payload_max_len();
        while (i < hostNib.len) {
            int chunk = hostNib.len - i;
            if (chunk > 122) chunk = 122;
            n = pack_nibbles_ext(pkt, (int)sizeof(pkt), &hostNib, i, chunk);
            if (n <= 0 || is_nibbles_snap(pkt, n) || !is_nibbles_ext(pkt, n) || !apply_nibbles_ext(pkt, n)) {
                std::fprintf(stderr, "net_win selftest: NIB2 ECHEC\n");
                return 0;
            }
            i += chunk;
        }
        {
            const PgNibbles *cli = win_nibbles_state();
            if (cli->len != 200) {
                std::fprintf(stderr, "net_win selftest: serpent long tronqué (%d)\n", cli->len);
                return 0;
            }
            for (i = 0; i < 200; i++) {
                if (cli->sx[i] != hostNib.sx[i] || cli->sy[i] != hostNib.sy[i]) {
                    std::fprintf(stderr, "net_win selftest: segment %d divergent\n", i);
                    return 0;
                }
            }
        }
        pg_nibbles_stop(const_cast<PgNibbles *>(win_nibbles_state()));
        g_net.nibblesMode = 0;
        std::fprintf(stderr, "net_win selftest: serpent 200 segments ok\n");
    }
    std::fprintf(stderr, "net_win selftest ok (protocole v%d, port %u)\n",
                 PG_NET_VERSION, (unsigned)kDefaultPort);
    return 1;
}

extern "C" int pg_win_net_peer_host(void) {
    PgGame *g = pg_game_create(3);
    uint64_t t0, match0 = 0;
    int started = 0, mid = 0;
    if (!g) return 1;
    open_net_page(g);
    start_host(g);
    if (pg_net_role(g) != PG_NET_HOST) {
        std::fprintf(stderr, "peer-host: écoute impossible (%s)\n", pg_net_status(g));
        pg_game_destroy(g);
        return 1;
    }
    std::fprintf(stderr, "peer-host: %s code=%s\n", pg_net_status(g), pg_net_host_code(g));
    t0 = now_ms();
    while (now_ms() - t0 < 15000) {
        pg_game_tick(g, 0, 16);
        pg_win_net_tick(g, 0);
        if (!started && pg_net_peer_ok(g)) {
            if (env_nibbles_peer()) {
                win_nibbles_boot(0);
                pg_nibbles_start(const_cast<PgNibbles *>(win_nibbles_state()), 0x51A7E001u);
                pg_nibbles_action(const_cast<PgNibbles *>(win_nibbles_state()));
                std::fprintf(stderr, "peer-host: adversaire connecté, Nibbles 3D lancé\n");
            } else {
                pg_match_start(g, 1);
                std::fprintf(stderr, "peer-host: adversaire connecté, manche lancée\n");
            }
            started = 1;
            match0 = now_ms();
        }
        if (started && env_nibbles_peer()) {
            PgNibbles *nb = const_cast<PgNibbles *>(win_nibbles_state());
            win_nibbles_tick(0.016f);
            if (nb && nb->phase == PG_NIB_INTRO && nb->phase_sec > 0.6f)
                pg_nibbles_action(nb);
        }
        if (started && !mid && now_ms() - match0 >= 2000) {
            if (env_nibbles_peer()) {
                const PgNibbles *nb = win_nibbles_state();
                std::fprintf(stderr, "peer-host-mid nib phase=%d score=%d len=%d head=%d,%d dir=%d next=%d bat=%d,%d remote=%u\n",
                             nb->phase, nb->score, nb->len, (int)nb->sx[0], (int)nb->sy[0],
                             nb->dir, nb->next_dir, nb->bat_x, nb->bat_y, (unsigned)g_net.nibRemoteKeys);
            } else {
                print_state("peer-host-mid", g);
            }
            mid = 1;
        }
        if (started && now_ms() - match0 >= 3500) break;
        Sleep(16);
    }
    if (env_nibbles_peer()) {
        const PgNibbles *nb = win_nibbles_state();
        std::fprintf(stderr, "peer-host nib phase=%d score=%d len=%d head=%d,%d dir=%d next=%d bat=%d,%d remote=%u\n",
                     nb->phase, nb->score, nb->len, (int)nb->sx[0], (int)nb->sy[0],
                     nb->dir, nb->next_dir, nb->bat_x, nb->bat_y, (unsigned)g_net.nibRemoteKeys);
    } else {
        print_state("peer-host", g);
    }
    int ok = started;
    if (env_nibbles_peer() && g_net.nibRemoteKeys == 0) ok = 0;
    pg_win_net_shutdown(g);
    pg_game_destroy(g);
    return ok ? 0 : 1;
}

extern "C" int pg_win_net_peer_join(const char *target) {
    PgGame *g = pg_game_create(5);
    char ip[48] = {}, err[160] = {};
    int port = 0;
    uint64_t t0, match0 = 0;
    int started = 0, mid = 0;
    if (!g) return 1;
    if (!target || !pg_net_join_target(target, ip, (int)sizeof(ip), &port, err, (int)sizeof(err))) {
        std::fprintf(stderr, "peer-join: cible illisible (%s)\n", err[0] ? err : target ? target : "");
        pg_game_destroy(g);
        return 1;
    }
    open_net_page(g);
    join_addr(g, ip, port);
    t0 = now_ms();
    while (now_ms() - t0 < 15000) {
        uint32_t keys = ((now_ms() / 160) % 2) ? PG_KEY_P1_UP : PG_KEY_P1_DOWN;
        if (env_nibbles_peer())
            keys = win_nibbles_active() ? PG_NIB_NET_UP : 0;
        pg_game_tick(g, keys, 16);
        pg_win_net_tick(g, keys);
        PgView v;
        pg_view(g, &v);
        if (!started && env_nibbles_peer() && win_nibbles_active()) {
            started = 1;
            match0 = now_ms();
            std::fprintf(stderr, "peer-join: Nibbles 3D reçu de l'hôte\n");
        } else if (!started && !env_nibbles_peer() && pg_net_peer_ok(g) && v.phase == PG_PHASE_PLAY) {
            started = 1;
            match0 = now_ms();
            std::fprintf(stderr, "peer-join: manche reçue de l'hôte\n");
        }
        if (started && env_nibbles_peer())
            win_nibbles_tick(0.016f);
        if (started && !mid && now_ms() - match0 >= 2000) {
            if (env_nibbles_peer()) {
                const PgNibbles *nb = win_nibbles_state();
                std::fprintf(stderr, "peer-join-mid nib phase=%d score=%d len=%d head=%d,%d bat=%d,%d\n",
                             nb->phase, nb->score, nb->len, (int)nb->sx[0], (int)nb->sy[0], nb->bat_x, nb->bat_y);
            } else {
                print_state("peer-join-mid", g);
            }
            mid = 1;
        }
        if (started && now_ms() - match0 >= 3500) break;
        Sleep(16);
    }
    if (env_nibbles_peer()) {
        const PgNibbles *nb = win_nibbles_state();
        std::fprintf(stderr, "peer-join nib phase=%d score=%d len=%d head=%d,%d bat=%d,%d\n",
                     nb->phase, nb->score, nb->len, (int)nb->sx[0], (int)nb->sy[0], nb->bat_x, nb->bat_y);
    } else {
        print_state("peer-join", g);
    }
    int ok = started;
    pg_win_net_shutdown(g);
    pg_game_destroy(g);
    return ok ? 0 : 1;
}
