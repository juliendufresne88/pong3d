/* Client Windows — multijoueur UDP IP à IP (Winsock2, hôte autoritaire).
 * Protocole binaire 100 % identique au client macOS (core/src/net.c, port 47474) :
 * compatible PC <-> PC et PC <-> Mac par IPv4 directe, IP:port ou code de salon.
 * Inclut une balise LAN UDP (port 47473) pour la découverte locale PC <-> PC. */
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

#include "platform.h"
#include "pong3d.h"

namespace {

constexpr uint16_t kDefaultPort = 47474;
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
    /* Empêche WSAECONNRESET sur paquet ICMP Port Unreachable (comportement Windows UDP). */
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

/* Détecte la meilleure IPv4 LAN locale (jamais 127.x ni 169.254.x). */
void best_lan_ipv4(char *out, size_t cap) {
    std::snprintf(out, cap, "127.0.0.1");
    ULONG len = 16384;
    IP_ADAPTER_ADDRESSES *buf = nullptr;
    ULONG ret = ERROR_BUFFER_OVERFLOW;
    for (int tries = 0; tries < 3 && ret == ERROR_BUFFER_OVERFLOW; tries++) {
        delete[] reinterpret_cast<uint8_t *>(buf);
        buf = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(new uint8_t[len]);
        ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, buf, &len);
    }
    if (ret != NO_ERROR || !buf) {
        delete[] reinterpret_cast<uint8_t *>(buf);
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
    /* Rogner espaces / fins de ligne. */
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
        pg_net_set_status(g, "Echec Winsock2.");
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
        pg_net_set_status(g, "Echec : ports UDP 47474-47480 occupes.");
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
    char msg[128];
    if (std::strcmp(lanIP, "127.0.0.1") == 0)
        std::snprintf(msg, sizeof(msg), "Ecoute 127.0.0.1:%u (aucune IP LAN).", (unsigned)boundPort);
    else
        std::snprintf(msg, sizeof(msg), "En ecoute UDP %u (%s).", (unsigned)boundPort, lanIP);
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
    /* Aussi tester localhost pour deux instances sur le même PC. */
    bc.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    (void)sendto(g_net.browseSock, kDiscoverMagic, (int)(sizeof(kDiscoverMagic) - 1), 0,
                 (const sockaddr *)&bc, (int)sizeof(bc));
}

void start_browse(PgGame *g) {
    stop_browse();
    g_net.lanN = 0;
    pg_net_menu_clear_lan(g);
    if (!ensure_wsa()) {
        pg_net_set_status(g, "Echec Winsock2.");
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
    pg_net_set_status(g, "Recherche sur le reseau local...");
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
            std::snprintf(msg, sizeof(msg), "%d partie(s) sur le reseau local.", g_net.lanN);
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
    int n = pg_net_pack_hello(buf, (int)sizeof(buf), 1);
    if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
}

void join_addr(PgGame *g, const char *ip, int port) {
    stop_browse();
    teardown(0);
    if (!ensure_wsa()) {
        pg_net_set_status(g, "Echec Winsock2.");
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
    std::snprintf(msg, sizeof(msg), "Connexion a %s:%d...", ip, port);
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
        pg_net_set_status(g, "Version de protocole differente.");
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
        PgNetSnap s;
        if (pg_net_unpack_snap(p, n, &s)) {
            pg_net_apply_snap(g, &s);
            mark_connected(g, "Connecte. L'hote lance la partie.", now);
        }
    } else if (typ == 3 && g_net.isHost) {
        PgNetInput inp;
        if (pg_net_unpack_input(p, n, &inp)) {
            pg_net_set_remote_input(g, &inp);
            mark_connected(g, "Adversaire connecte. Retour, puis Jouer.", now);
        }
    } else if (typ == 5) {
        uint32_t tms = 0;
        int pong = 0;
        if (pg_net_unpack_ping(p, n, &tms, &pong) && pong == 0) {
            uint8_t buf[16];
            int k = pg_net_pack_ping(buf, (int)sizeof(buf), tms, 1);
            if (k > 0) send_to_peer(g_net.sock, from, buf, k);
            mark_connected(g, g_net.isHost ? "Adversaire connecte. Retour, puis Jouer." : "Connecte.", now);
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
        PgNetWelcome w = {};
        w.ok = 1;
        w.side = PG_SIDE_RIGHT;
        uint8_t buf[128];
        int k = pg_net_pack_welcome(buf, (int)sizeof(buf), &w);
        if (k > 0) send_to_peer(g_net.sock, g_net.peer, buf, k);
        mark_connected(g, "Adversaire connecte. Retour, puis Jouer.", now);
    } else if (typ == 2 && !g_net.isHost) {
        PgNetWelcome w = {};
        if (pg_net_unpack_welcome(p, n, &w) && w.ok) {
            pg_net_apply_welcome(g, &w);
            mark_connected(g, "Connecte. L'hote lance la partie.", now);
        } else {
            pg_net_set_status(g, "L'hote a refuse la connexion.");
        }
    } else if (typ == 7) {
        disconnect_game(g, "L'adversaire a quitte.");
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
        disconnect_game(g, "Hebergement annule.");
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

} /* namespace */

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
            disconnect_game(g, "Connexion annulee.");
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
            std::snprintf(msg, sizeof(msg), "Pas de reponse (UDP %u / pare-feu).", (unsigned)g_net.sharePort);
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
        pg_net_local_input(g, keys, &inp);
        inp.seq = g_net.seq++;
        uint8_t buf[64];
        int n = pg_net_pack_input(buf, (int)sizeof(buf), &inp);
        if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
        g_net.lastSendMs = now;
    }
    if (role == PG_NET_HOST && g_net.connected && g_net.hasPeer && now - g_net.lastSnapMs >= 22) {
        PgNetSnap snap = {};
        pg_net_capture_snap(g, &snap);
        uint8_t buf[512];
        int n = pg_net_pack_snap(buf, (int)sizeof(buf), &snap);
        if (n > 0) send_to_peer(g_net.sock, g_net.peer, buf, n);
        g_net.lastSnapMs = now;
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

/* Auto-test Winsock2 UDP en boucle locale (127.0.0.1) : vérifie HELLO -> WELCOME -> INPUT -> SNAP -> PING/PONG -> BYE. */
extern "C" int pg_win_net_selftest(void) {
    if (!ensure_wsa()) {
        std::fprintf(stderr, "net_win selftest: WSAStartup echec\n");
        return 0;
    }
    SOCKET sh = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    SOCKET sc = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sh == INVALID_SOCKET || sc == INVALID_SOCKET) {
        close_sock(sh);
        close_sock(sc);
        WSACleanup();
        g_net.wsaReady = 0;
        std::fprintf(stderr, "net_win selftest: socket echec\n");
        return 0;
    }
    set_nonblocking(sh);
    set_nonblocking(sc);
    sockaddr_in ha = {}, ca = {};
    ha.sin_family = AF_INET;
    ha.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ha.sin_port = 0;
    ca.sin_family = AF_INET;
    ca.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ca.sin_port = 0;
    int ok = 0;
    PgGame *gh = pg_game_create(7);
    PgGame *gc = pg_game_create(7);
    if (gh && gc &&
        bind(sh, (const sockaddr *)&ha, (int)sizeof(ha)) == 0 &&
        bind(sc, (const sockaddr *)&ca, (int)sizeof(ca)) == 0) {
        int hlen = (int)sizeof(ha);
        (void)getsockname(sh, (sockaddr *)&ha, &hlen);
        int port = (int)ntohs(ha.sin_port);
        char code[16] = {}, dec_ip[48] = {}, err[128] = {};
        int dec_port = 0;
        if (pg_net_room_encode("127.0.0.1", port, code, (int)sizeof(code)) &&
            pg_net_join_target(code, dec_ip, (int)sizeof(dec_ip), &dec_port, err, (int)sizeof(err)) &&
            std::strcmp(dec_ip, "127.0.0.1") == 0 && dec_port == port) {
            uint8_t tx[512], rx[512];
            sockaddr_in from = {};
            int fl = (int)sizeof(from), n;
            /* 1. HELLO -> WELCOME */
            n = pg_net_pack_hello(tx, (int)sizeof(tx), 1);
            send_to_peer(sc, ha, tx, n);
            Sleep(10);
            n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
            uint32_t feat = 0;
            if (n > 0 && pg_net_unpack_hello(rx, n, &feat) && feat == 1) {
                PgNetWelcome w = {};
                w.ok = 1;
                w.side = PG_SIDE_RIGHT;
                n = pg_net_pack_welcome(tx, (int)sizeof(tx), &w);
                send_to_peer(sh, from, tx, n);
                Sleep(10);
                n = recvfrom(sc, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                PgNetWelcome gw = {};
                if (n > 0 && pg_net_unpack_welcome(rx, n, &gw) && gw.ok == 1) {
                    pg_net_apply_welcome(gc, &gw);
                    /* 2. INPUT -> host -> SNAP -> client */
                    pg_net_set_role(gh, PG_NET_HOST);
                    pg_net_set_peer(gh, 1);
                    pg_match_start(gh, 1);
                    PgNetInput inp = {};
                    pg_net_local_input(gc, PG_KEY_P1_UP, &inp);
                    inp.seq = 42;
                    n = pg_net_pack_input(tx, (int)sizeof(tx), &inp);
                    send_to_peer(sc, ha, tx, n);
                    Sleep(10);
                    fl = (int)sizeof(from);
                    n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                    PgNetInput rinp = {};
                    if (n > 0 && pg_net_unpack_input(rx, n, &rinp) && rinp.seq == 42) {
                        pg_net_set_remote_input(gh, &rinp);
                        pg_game_tick(gh, 0, 16);
                        PgNetSnap snap = {};
                        pg_net_capture_snap(gh, &snap);
                        n = pg_net_pack_snap(tx, (int)sizeof(tx), &snap);
                        send_to_peer(sh, from, tx, n);
                        Sleep(10);
                        fl = (int)sizeof(from);
                        n = recvfrom(sc, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                        PgNetSnap gsnap = {};
                        if (n > 0 && pg_net_unpack_snap(rx, n, &gsnap)) {
                            pg_net_apply_snap(gc, &gsnap);
                            PgView vc;
                            pg_view(gc, &vc);
                            /* 3. PING -> PONG -> BYE */
                            n = pg_net_pack_ping(tx, (int)sizeof(tx), 12345u, 0);
                            send_to_peer(sc, ha, tx, n);
                            Sleep(10);
                            fl = (int)sizeof(from);
                            n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                            uint32_t tms = 0;
                            int pong = 0;
                            if (vc.phase == PG_PHASE_PLAY && n > 0 &&
                                pg_net_unpack_ping(rx, n, &tms, &pong) && tms == 12345u && pong == 0) {
                                n = pg_net_pack_bye(tx, (int)sizeof(tx));
                                send_to_peer(sc, ha, tx, n);
                                Sleep(10);
                                fl = (int)sizeof(from);
                                n = recvfrom(sh, (char *)rx, (int)sizeof(rx), 0, (sockaddr *)&from, &fl);
                                if (n > 0 && pg_net_is_bye(rx, n)) ok = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    if (gh) pg_game_destroy(gh);
    if (gc) pg_game_destroy(gc);
    close_sock(sh);
    close_sock(sc);
    WSACleanup();
    g_net.wsaReady = 0;
    std::fprintf(stderr, ok ? "net_win selftest ok\n" : "net_win selftest ECHEC\n");
    return ok;
}
