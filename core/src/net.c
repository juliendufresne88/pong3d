/* Réseau : protocole binaire versionné (hôte autoritaire, état synchronisé).
 * Le code de salon encode l'IPv4 LAN + le port (Crockford). Sans serveur de
 * rendez-vous, ce code ne traverse pas Internet : deux machines hors LAN
 * doivent utiliser l'IP publique et une redirection UDP. Le serveur de
 * classement (en parallèle) pourra plus tard servir de relais : code court
 * aléatoire, échange d'adresses ou relais des paquets. Rien n'est déployé. */

#include "internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PG_NET_MAGIC 0x54334750u /* 'PG3T' little-endian */
#define PG_NET_HDR 8
#define PG_NET_MAX_PKT 512
#define PG_NET_QMAX 256

enum {
    PG_NET_HELLO = 1,
    PG_NET_WELCOME = 2,
    PG_NET_INPUT = 3,
    PG_NET_SNAP = 4,
    PG_NET_PING = 5,
    PG_NET_PONG = 6,
    PG_NET_BYE = 7
};

static void pg_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static void pg_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void pg_i16(uint8_t *p, int16_t v) { pg_u16(p, (uint16_t)v); }
static void pg_f32(uint8_t *p, float f) {
    union { float f; uint32_t u; } x;
    x.f = f;
    pg_u32(p, x.u);
}
static uint32_t pg_ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t pg_ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int16_t pg_ri16(const uint8_t *p) { return (int16_t)pg_ru16(p); }
static float pg_rf32(const uint8_t *p) {
    union { float f; uint32_t u; } x;
    x.u = pg_ru32(p);
    return x.f;
}

static int pg_hdr(uint8_t *out, int cap, int type, int payload) {
    int n = PG_NET_HDR + payload;
    if (!out || cap < n) return -1;
    pg_u32(out, PG_NET_MAGIC);
    out[4] = (uint8_t)PG_NET_VERSION;
    out[5] = (uint8_t)type;
    pg_u16(out + 6, (uint16_t)n);
    return n;
}
static int pg_chk(const uint8_t *p, int n, int type, int minlen) {
    if (!p || n < PG_NET_HDR) return 0;
    if (pg_ru32(p) != PG_NET_MAGIC) return 0;
    if (p[4] != (uint8_t)PG_NET_VERSION) return 0;
    if (type >= 0 && p[5] != (uint8_t)type) return 0;
    if (pg_ru16(p + 6) > (uint16_t)n || n < minlen) return 0;
    return 1;
}

int pg_net_pack_hello(uint8_t *out, int cap, uint32_t feat) {
    int n = pg_hdr(out, cap, PG_NET_HELLO, 8);
    if (n < 0) return -1;
    pg_u32(out + 8, feat);
    pg_u32(out + 12, 0);
    return n;
}
int pg_net_unpack_hello(const uint8_t *p, int n, uint32_t *feat) {
    if (!pg_chk(p, n, PG_NET_HELLO, 16)) return 0;
    if (feat) *feat = pg_ru32(p + 8);
    return 1;
}

uint32_t pg_net_feat_local(void) { return (uint32_t)(PG_NET_FEAT_V1 | PG_NET_FEAT_ARENA | PG_NET_FEAT_BALLPHYS | PG_NET_FEAT_SMASH); }

static int pg_ball_negotiated(const PgGame *g) {
    return (g->net_peer_feat & pg_net_feat_local() & PG_NET_FEAT_BALLPHYS) != 0;
}

int pg_net_smash_negotiated(const PgGame *g) {
    return g && (g->net_peer_feat & pg_net_feat_local() & PG_NET_FEAT_SMASH) != 0;
}

void pg_net_smash_notice(PgGame *g) {
    int stage;
    if (!g || (g->net_role != PG_NET_HOST && g->net_role != PG_NET_CLIENT)) return;
    if (!g->net_ball_peer && !g->net_peer_ok) return;
    if (pg_net_smash_negotiated(g)) {
        if (g->net_smash_notice) pg_lan_smash_notice(0);
        g->net_smash_notice = 0;
        return;
    }
    g->smash_ms[0] = g->smash_ms[1] = 0;
    g->net_smash_remote_pending = 0;
    g->net_remote_keys &= ~(uint32_t)PG_KEY_SMASH;
    if (!g->opt[PG_OPT_SMASH]) return;
    stage = g->phase == PG_PHASE_PLAY ? 2 : 1;
    if (stage > g->net_smash_notice) {
        pg_lan_smash_notice(1);
        g->net_smash_notice = stage;
    }
}

static void pg_net_clear_smash(PgGame *g) {
    if (g->net_smash_notice) pg_lan_smash_notice(0);
    g->net_smash_notice = 0;
    g->net_smash_enabled = 0;
    g->net_replay_enabled = 1;
    g->net_smash_remote_pending = 0;
    g->net_smash_client_pending = 0;
    g->net_smash_local_prev = 0;
    g->net_smash_remote_prev = 0;
    g->net_smash_seen = 0;
    g->net_smash_flash[0] = g->net_smash_flash[1] = 0.0f;
    g->smash_ms[0] = g->smash_ms[1] = 0;
    g->smash_fx = 0.0f;
}

void pg_net_ball_notice(PgGame *g) {
    int stage;
    if (!g || (g->net_role != PG_NET_HOST && g->net_role != PG_NET_CLIENT)) return;
    pg_net_smash_notice(g);
    if (!g->net_ball_peer) return;
    if (pg_ball_negotiated(g)) {
        if (g->net_ball_notice) pg_lan_physics_notice(0);
        g->net_ball_notice = 0;
        return;
    }
    stage = g->phase == PG_PHASE_PLAY ? 2 : 1;
    if (stage > g->net_ball_notice) {
        pg_lan_physics_notice(1);
        g->net_ball_notice = stage;
    }
}

void pg_net_set_peer_feat(PgGame *g, uint32_t feat) {
    if (!g) return;
    g->net_peer_feat = feat;
    if (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT) {
        g->net_ball_peer = 1;
        pg_net_ball_notice(g);
    }
}

uint32_t pg_net_peer_feat(const PgGame *g) { return g ? g->net_peer_feat : 0; }

/* WELCOME conserve les 27 options d'origine, puis l'arène de #79.
 * Le mode de physique voyage dans les snapshots. */
#define PG_NET_WELCOME_OPTS 27
int pg_net_pack_welcome(uint8_t *out, int cap, const PgNetWelcome *w) {
    int n, i, extra;
    if (!w) return -1;
    extra = (w->arena >= 0) ? 2 : 0;
    n = pg_hdr(out, cap, PG_NET_WELCOME, 4 + 8 + PG_NET_WELCOME_OPTS * 2 + extra);
    if (n < 0) return -1;
    pg_u32(out + 8, w->seed);
    out[12] = (uint8_t)w->side;
    out[13] = (uint8_t)w->char_id;
    out[14] = (uint8_t)w->paddle_model;
    out[15] = (uint8_t)w->ok;
    for (i = 0; i < PG_NET_WELCOME_OPTS && i < 64; i++)
        pg_u16(out + 16 + i * 2, (uint16_t)w->opt[i]);
    if (extra) pg_u16(out + 16 + PG_NET_WELCOME_OPTS * 2, (uint16_t)w->arena);
    return n;
}
int pg_net_unpack_welcome(const uint8_t *p, int n, PgNetWelcome *w) {
    int i;
    if (!w || !pg_chk(p, n, PG_NET_WELCOME, 16)) return 0;
    memset(w, 0, sizeof(*w));
    w->seed = pg_ru32(p + 8);
    w->side = p[12];
    w->char_id = p[13];
    w->paddle_model = p[14];
    w->ok = p[15];
    w->arena = -1;
    for (i = 0; i < PG_NET_WELCOME_OPTS && i < 64 && 16 + i * 2 + 2 <= n; i++)
        w->opt[i] = (int)pg_ri16(p + 16 + i * 2);
    /* v1 : en-tête 8 + charge 12 + PG_NET_WELCOME_OPTS*2. La salle n'existe que si le paquet est plus long. */
    if ((int)pg_ru16(p + 6) >= 8 + 12 + PG_NET_WELCOME_OPTS * 2 + 2)
        w->arena = (int)pg_ri16(p + 16 + PG_NET_WELCOME_OPTS * 2);
    return 1;
}

int pg_net_pack_input(uint8_t *out, int cap, const PgNetInput *in) {
    int n;
    if (!in) return -1;
    n = pg_hdr(out, cap, PG_NET_INPUT, 20);
    if (n < 0) return -1;
    pg_u32(out + 8, in->seq);
    pg_u32(out + 12, in->keys);
    pg_f32(out + 16, in->paddle_x);
    pg_f32(out + 20, in->paddle_y);
    out[24] = in->ptr_on ? 1 : 0;
    out[25] = (uint8_t)in->char_id;
    out[26] = (uint8_t)in->paddle_model;
    out[27] = 0;
    return n;
}
int pg_net_unpack_input(const uint8_t *p, int n, PgNetInput *in) {
    if (!in || !pg_chk(p, n, PG_NET_INPUT, 28)) return 0;
    in->seq = pg_ru32(p + 8);
    in->keys = pg_ru32(p + 12);
    in->paddle_x = pg_rf32(p + 16);
    in->paddle_y = pg_rf32(p + 20);
    in->ptr_on = p[24];
    in->char_id = p[25];
    in->paddle_model = p[26];
    return 1;
}

int pg_net_pack_snap(uint8_t *out, int cap, const PgNetSnap *s) {
    int n, i;
    uint8_t *q;
    if (!s) return -1;
    n = pg_hdr(out, cap, PG_NET_SNAP, 4 + 4 + 8 * 4 + 6 * 4 + 6 * 4 + 4 * 4 + 16);
    if (n < 0) return -1;
    q = out + 8;
    pg_u32(q, s->tick); q += 4;
    pg_u32(q, s->ack_seq); q += 4;
    for (i = 0; i < 3; i++) { pg_f32(q, s->ball[i]); q += 4; }
    for (i = 0; i < 3; i++) { pg_f32(q, s->ball_vel[i]); q += 4; }
    pg_f32(q, s->ball_spin[0]); q += 4;
    pg_f32(q, s->ball_spin[1]); q += 4;
    for (i = 0; i < 3; i++) { pg_f32(q, s->paddle_l[i]); q += 4; }
    for (i = 0; i < 3; i++) { pg_f32(q, s->paddle_r[i]); q += 4; }
    pg_f32(q, s->paddle_vel_l[0]); q += 4;
    pg_f32(q, s->paddle_vel_l[1]); q += 4;
    pg_f32(q, s->paddle_vel_r[0]); q += 4;
    pg_f32(q, s->paddle_vel_r[1]); q += 4;
    pg_i16(q, (int16_t)s->score_l); q += 2;
    pg_i16(q, (int16_t)s->score_r); q += 2;
    pg_i16(q, (int16_t)s->games_l); q += 2;
    pg_i16(q, (int16_t)s->games_r); q += 2;
    pg_i16(q, (int16_t)s->phase); q += 2;
    pg_i16(q, (int16_t)s->rally); q += 2;
    q[0] = (uint8_t)s->char_l; q[1] = (uint8_t)s->char_r;
    q[2] = (uint8_t)s->paddle_model; q[3] = (uint8_t)s->events;
    q[4] = (uint8_t)s->series_done; q[5] = s->serve_units; q[6] = s->ball_physics; q[7] = s->ball_features;
    if (s->ext) {
        int iwear;
        if (cap < n + 12) return -1;
        out[6] = (uint8_t)((n + 12) & 0xFF);
        out[7] = (uint8_t)(((n + 12) >> 8) & 0xFF);
        q = out + n;
        pg_u16(q, (uint16_t)s->arena); q += 2;
        for (iwear = 0; iwear < 4; iwear++) {
            int w = s->wall_wear[iwear];
            if (w < 0) w = 0;
            if (w > 65535) w = 65535;
            pg_u16(q, (uint16_t)w); q += 2;
        }
        n += 12;
    }
    return n;
}
int pg_net_unpack_snap(const uint8_t *p, int n, PgNetSnap *s) {
    const uint8_t *q;
    int i;
    if (!s || !pg_chk(p, n, PG_NET_SNAP, 16)) return 0;
    memset(s, 0, sizeof(*s));
    q = p + 8;
    s->tick = pg_ru32(q); q += 4;
    s->ack_seq = pg_ru32(q); q += 4;
    for (i = 0; i < 3; i++) { s->ball[i] = pg_rf32(q); q += 4; }
    for (i = 0; i < 3; i++) { s->ball_vel[i] = pg_rf32(q); q += 4; }
    s->ball_spin[0] = pg_rf32(q); q += 4;
    s->ball_spin[1] = pg_rf32(q); q += 4;
    for (i = 0; i < 3; i++) { s->paddle_l[i] = pg_rf32(q); q += 4; }
    for (i = 0; i < 3; i++) { s->paddle_r[i] = pg_rf32(q); q += 4; }
    s->paddle_vel_l[0] = pg_rf32(q); q += 4;
    s->paddle_vel_l[1] = pg_rf32(q); q += 4;
    s->paddle_vel_r[0] = pg_rf32(q); q += 4;
    s->paddle_vel_r[1] = pg_rf32(q); q += 4;
    s->score_l = pg_ri16(q); q += 2;
    s->score_r = pg_ri16(q); q += 2;
    s->games_l = pg_ri16(q); q += 2;
    s->games_r = pg_ri16(q); q += 2;
    s->phase = pg_ri16(q); q += 2;
    s->rally = pg_ri16(q); q += 2;
    if (q + 8 <= p + n) {
        s->char_l = q[0]; s->char_r = q[1];
        s->paddle_model = q[2]; s->events = q[3];
        s->series_done = q[4];
        s->serve_units = q[5];
        s->ball_physics = q[6];
        s->ball_features = q[7];
    }
    s->ext = 0;
    s->arena = -1;
    if ((int)pg_ru16(p + 6) >= PG_NET_HDR + 4 + 4 + 8 * 4 + 6 * 4 + 6 * 4 + 4 * 4 + 16 + 12) {
        const uint8_t *e = p + (PG_NET_HDR + 4 + 4 + 8 * 4 + 6 * 4 + 6 * 4 + 4 * 4 + 16);
        int iwear;
        s->ext = 1;
        s->arena = (int)pg_ri16(e); e += 2;
        for (iwear = 0; iwear < 4; iwear++) {
            s->wall_wear[iwear] = (int)pg_ru16(e); e += 2;
        }
    }
    return 1;
}

int pg_net_pack_ping(uint8_t *out, int cap, uint32_t t_ms, int pong) {
    int n = pg_hdr(out, cap, pong ? PG_NET_PONG : PG_NET_PING, 4);
    if (n < 0) return -1;
    pg_u32(out + 8, t_ms);
    return n;
}
int pg_net_unpack_ping(const uint8_t *p, int n, uint32_t *t_ms, int *pong) {
    int typ;
    if (!pg_chk(p, n, -1, 12)) return 0;
    typ = p[5];
    if (typ != PG_NET_PING && typ != PG_NET_PONG) return 0;
    if (t_ms) *t_ms = pg_ru32(p + 8);
    if (pong) *pong = (typ == PG_NET_PONG);
    return 1;
}
int pg_net_pack_bye(uint8_t *out, int cap) { return pg_hdr(out, cap, PG_NET_BYE, 0); }
int pg_net_is_bye(const uint8_t *p, int n) { return pg_chk(p, n, PG_NET_BYE, PG_NET_HDR); }
int pg_net_pkt_type(const uint8_t *p, int n) {
    if (!pg_chk(p, n, -1, PG_NET_HDR)) return 0;
    return (int)p[5];
}
int pg_net_header_problem(const uint8_t *p, int n) {
    if (!p || n < PG_NET_HDR) return 1;
    if (pg_ru32(p) != PG_NET_MAGIC) return 2;
    if (p[4] != (uint8_t)PG_NET_VERSION) return 3;
    if (pg_ru16(p + 6) > (uint16_t)n) return 4;
    return 0;
}

/* Crockford base32 (sans I, L, O, U). 6 octets IPv4+port → 10 caractères. */
static const char kB32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static int pg_b32v(int c) {
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c == 'I' || c == 'L') c = '1';
    if (c == 'O') c = '0';
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'H') return 10 + (c - 'A');
    if (c == 'J') return 18;
    if (c == 'K') return 19;
    if (c == 'M') return 20;
    if (c == 'N') return 21;
    if (c >= 'P' && c <= 'T') return 22 + (c - 'P');
    if (c >= 'V' && c <= 'Z') return 27 + (c - 'V');
    return -1;
}

int pg_net_room_encode(const char *ipv4, int port, char *out, int cap) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    uint8_t raw[6];
    int i, j, bit, v;
    if (!ipv4 || !out || cap < 11) return 0;
    if (port < 1 || port > 65535) return 0;
    if (sscanf(ipv4, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 0;
    if (a > 255 || b > 255 || c > 255 || d > 255) return 0;
    raw[0] = (uint8_t)a; raw[1] = (uint8_t)b; raw[2] = (uint8_t)c; raw[3] = (uint8_t)d;
    raw[4] = (uint8_t)(port >> 8); raw[5] = (uint8_t)port;
    /* 48 bits → 10 * 5 bits (2 bits de padding). */
    bit = 0;
    for (i = 0; i < 10; i++) {
        v = 0;
        for (j = 0; j < 5; j++, bit++) {
            int byte = bit / 8, off = 7 - (bit % 8);
            if (byte < 6) v = (v << 1) | ((raw[byte] >> off) & 1);
            else v <<= 1;
        }
        out[i] = kB32[v & 31];
    }
    out[10] = 0;
    return 1;
}

int pg_net_room_decode(const char *code, char *ip, int ip_cap, int *port) {
    uint8_t raw[6];
    int i, j, bit, n, v, a, b, c, d, po;
    const char *s, *colon;
    if (!code) return 0;
    /* Accepte aussi « a.b.c.d:port ». */
    colon = strchr(code, ':');
    if (colon && sscanf(code, "%d.%d.%d.%d:%d", &a, &b, &c, &d, &po) == 5) {
        if (a < 0 || a > 255 || po < 1 || po > 65535) return 0;
        if (ip && ip_cap >= 16) snprintf(ip, (size_t)ip_cap, "%d.%d.%d.%d", a, b, c, d);
        if (port) *port = po;
        return 1;
    }
    /* Ignorer tirets / espaces. */
    n = 0;
    {
        char buf[16];
        for (s = code; *s && n < 10; s++) {
            if (*s == '-' || *s == ' ') continue;
            if (pg_b32v((unsigned char)*s) < 0) return 0;
            buf[n++] = *s;
        }
        if (n != 10) return 0;
        memset(raw, 0, 6);
        bit = 0;
        for (i = 0; i < 10; i++) {
            v = pg_b32v((unsigned char)buf[i]);
            for (j = 4; j >= 0; j--, bit++) {
                int byte = bit / 8, off = 7 - (bit % 8);
                if (byte < 6 && ((v >> j) & 1)) raw[byte] = (uint8_t)(raw[byte] | (1u << off));
            }
        }
    }
    if (ip && ip_cap >= 16)
        snprintf(ip, (size_t)ip_cap, "%u.%u.%u.%u", raw[0], raw[1], raw[2], raw[3]);
    po = ((int)raw[4] << 8) | raw[5];
    if (po < 1) return 0;
    if (port) *port = po;
    return 1;
}

void pg_net_capture_snap(const PgGame *g, PgNetSnap *s) {
    int i;
    if (!s) return;
    memset(s, 0, sizeof(*s));
    if (!g) return;
    s->tick = g->net_tick;
    s->ack_seq = g->net_in_seq;
    for (i = 0; i < 3; i++) { s->ball[i] = g->ball[i]; s->ball_vel[i] = g->ball_vel[i]; }
    s->ball_spin[0] = g->ball_spin[0]; s->ball_spin[1] = g->ball_spin[1];
    for (i = 0; i < 3; i++) { s->paddle_l[i] = g->paddle_l[i]; s->paddle_r[i] = g->paddle_r[i]; }
    s->paddle_vel_l[0] = g->paddle_vel_l[0]; s->paddle_vel_l[1] = g->paddle_vel_l[1];
    s->paddle_vel_r[0] = g->paddle_vel_r[0]; s->paddle_vel_r[1] = g->paddle_vel_r[1];
    s->score_l = (int16_t)g->score_l; s->score_r = (int16_t)g->score_r;
    s->games_l = (int16_t)g->games_l; s->games_r = (int16_t)g->games_r;
    s->phase = (int16_t)g->phase; s->rally = (int16_t)g->rally;
    if (g->net_role == PG_NET_HOST && pg_ball_negotiated(g)) {
        s->ball_features = (uint8_t)PG_NET_FEAT_BALLPHYS;
        s->ball_physics = (uint8_t)pg_ball_pingpong(g);
    }
    s->char_l = (uint8_t)g->char_id[0]; s->char_r = (uint8_t)g->char_id[1];
    s->paddle_model = (uint8_t)pg_opt_get(g, PG_OPT_PADDLE_MODEL);
    s->events = (uint8_t)(g->net_event_flags & PG_NET_EV_BASE);
    if (g->net_role == PG_NET_HOST && pg_net_smash_negotiated(g)) {
        s->ball_features |= (uint8_t)PG_NET_FEAT_SMASH;
        if (g->opt[PG_OPT_SMASH]) {
            s->ball_features |= PG_NET_OPT_SMASH_ON;
            if (g->net_smash_flash[0] > 0.0f) s->events |= PG_NET_EV_SMASH_L;
            if (g->net_smash_flash[1] > 0.0f) s->events |= PG_NET_EV_SMASH_R;
            if (g->smash_ms[0] > 0) s->events |= PG_NET_EV_ARMED_L;
            if (g->smash_ms[1] > 0) s->events |= PG_NET_EV_ARMED_R;
        }
        if (g->opt[PG_OPT_REPLAY]) s->ball_features |= PG_NET_OPT_REPLAY_ON;
    }
    s->series_done = (uint8_t)g->series_done;
    {
        int u = (g->serve_ms + 7) / 8;
        if (u < 0) u = 0;
        if (u > 255) u = 255;
        s->serve_units = (uint8_t)u;
    }
    s->ext = 0;
    s->arena = -1;
    if (g->net_peer_feat & PG_NET_FEAT_ARENA) {
        s->ext = 1;
        s->arena = pg_arena_current(g);
        for (i = 0; i < PG_WALL_COUNT; i++) s->wall_wear[i] = g->wall_wear[i];
    }
}

void pg_net_apply_snap(PgGame *g, const PgNetSnap *s) {
    int i;
    if (!g || !s) return;
    for (i = 0; i < 3; i++) { g->ball[i] = s->ball[i]; g->ball_vel[i] = s->ball_vel[i]; }
    g->ball_spin[0] = s->ball_spin[0]; g->ball_spin[1] = s->ball_spin[1];
    for (i = 0; i < 3; i++) { g->paddle_l[i] = s->paddle_l[i]; g->paddle_r[i] = s->paddle_r[i]; }
    g->paddle_vel_l[0] = s->paddle_vel_l[0]; g->paddle_vel_l[1] = s->paddle_vel_l[1];
    g->paddle_vel_r[0] = s->paddle_vel_r[0]; g->paddle_vel_r[1] = s->paddle_vel_r[1];
    g->score_l = s->score_l; g->score_r = s->score_r;
    g->games_l = s->games_l; g->games_r = s->games_r;
    if (s->phase >= PG_PHASE_TITLE && s->phase <= PG_PHASE_TRANSIT) g->phase = s->phase;
    g->rally = s->rally;
    if (s->char_l < PG_CHAR_COUNT) g->char_id[0] = s->char_l;
    if (s->char_r < PG_CHAR_COUNT) g->char_id[1] = s->char_r;
    if (s->paddle_model <= 5) pg_opt_set(g, PG_OPT_PADDLE_MODEL, s->paddle_model);
    g->series_done = s->series_done;
    g->serve_ms = (int)s->serve_units * 8;
    if (g->net_role == PG_NET_CLIENT) {
        g->net_ball_peer = 1;
        if ((s->ball_features & pg_net_feat_local() & PG_NET_FEAT_BALLPHYS) != 0) {
            g->net_peer_feat |= (uint32_t)PG_NET_FEAT_BALLPHYS;
            g->net_ball_physics = s->ball_physics <= 1 ? s->ball_physics : 1;
        } else {
            g->net_peer_feat &= ~(uint32_t)PG_NET_FEAT_BALLPHYS;
            g->net_ball_physics = 1;
        }
    }
    if (g->net_role == PG_NET_CLIENT) {
        if ((s->ball_features & pg_net_feat_local() & PG_NET_FEAT_SMASH) != 0) {
            int flash = s->events & (PG_NET_EV_SMASH_L | PG_NET_EV_SMASH_R);
            g->net_peer_feat |= (uint32_t)PG_NET_FEAT_SMASH;
            g->net_smash_enabled = (s->ball_features & PG_NET_OPT_SMASH_ON) != 0;
            g->net_replay_enabled = (s->ball_features & PG_NET_OPT_REPLAY_ON) != 0;
            for (i = 0; i < 2; i++) {
                int bit = i == 0 ? PG_NET_EV_SMASH_L : PG_NET_EV_SMASH_R;
                int armed = i == 0 ? PG_NET_EV_ARMED_L : PG_NET_EV_ARMED_R;
                g->smash_ms[i] = g->net_smash_enabled && (s->events & armed) ? 170 : 0;
                if (g->net_smash_enabled && (flash & bit) && !(g->net_smash_seen & bit)) {
                    g->smash_fx = 1.0f;
                    g->char_hit[i] = 0.45f;
                    pg_audio_capture(g, PG_EVT_HIT, i, 1);
                    pg_audio_trigger(g, PG_EVT_HIT, i, 1);
                    if (g->ev_n < PG_EV_CAP) {
                        int k = (g->ev_h + g->ev_n) % PG_EV_CAP;
                        g->ev[k].type = PG_EVT_HIT;
                        g->ev[k].a = i;
                        g->ev[k].b = 1;
                        g->ev_n++;
                    }
                }
            }
            g->net_smash_seen = flash;
            if (!g->net_smash_enabled) g->smash_fx = 0.0f;
        } else {
            g->net_peer_feat &= ~(uint32_t)PG_NET_FEAT_SMASH;
            g->net_smash_enabled = 0;
            g->net_smash_seen = 0;
            g->smash_fx = 0.0f;
        }
        g->net_event_flags = s->events;
    } else {
        g->net_event_flags = s->events;
    }
    if (g->net_role == PG_NET_CLIENT) pg_net_ball_notice(g);
    g->net_tick = s->tick;
    if (s->ext && g->net_role == PG_NET_CLIENT) {
        int w;
        if (s->arena >= 0 && s->arena < PG_ARENA_COUNT) g->arena_sel = s->arena;
        for (w = 0; w < PG_WALL_COUNT; w++) g->wall_wear[w] = s->wall_wear[w];
    }
}

void pg_net_set_remote_input(PgGame *g, const PgNetInput *in) {
    if (!g || !in) return;
    /* Le distant ne pilote que sa raquette : jamais pause, retour, valider ni touches du J1. */
    {
        uint32_t mask = PG_NET_REMOTE_KEYS;
        uint32_t incoming;
        if (g->net_role == PG_NET_HOST && pg_net_smash_negotiated(g))
            mask |= (uint32_t)PG_KEY_SMASH;
        incoming = in->keys & mask;
        if ((incoming & PG_KEY_SMASH) && !(g->net_remote_keys & PG_KEY_SMASH))
            g->net_smash_remote_pending = 1;
        g->net_remote_keys = incoming;
    }
    g->net_remote_ptr = in->ptr_on != 0 && isfinite(in->paddle_x) && isfinite(in->paddle_y);
    g->net_remote_x = g->net_remote_ptr ? in->paddle_x : 0.0f;
    g->net_remote_y = g->net_remote_ptr ? in->paddle_y : 0.0f;
    g->net_in_seq = in->seq;
    if (in->char_id >= 0 && in->char_id < PG_CHAR_COUNT)
        g->char_id[g->net_role == PG_NET_HOST ? 1 : 0] = in->char_id;
}

void pg_net_local_input(const PgGame *g, uint32_t keys, PgNetInput *in) {
    if (!in) return;
    memset(in, 0, sizeof(*in));
    if (!g) return;
    /* Flèches / liaisons J1 ou J2 : tout part en bits J2 (le client est la raquette distante). */
    in->keys = (((keys & PG_NET_P1_MOVE) << 4) | (keys & PG_NET_P2_MOVE)) & PG_NET_REMOTE_KEYS;
    if (g->net_role == PG_NET_CLIENT && pg_net_smash_negotiated(g) && pg_opt_get(g, PG_OPT_SMASH)) {
        if ((keys & (PG_KEY_SMASH | PG_KEY_OK)) || g->net_smash_client_pending)
            in->keys |= (uint32_t)PG_KEY_SMASH;
        /* g est constant : le verrou du clic est consommé par cet envoi. */
        ((PgGame *)g)->net_smash_client_pending = 0;
    }
    in->ptr_on = g->ptr_on ? 1 : 0;
    in->paddle_x = g->ptr_on ? g->ptr_x : 0.0f;
    in->paddle_y = g->ptr_on ? g->ptr_y : 0.0f;
    in->char_id = g->char_id[PG_SIDE_RIGHT];
    in->paddle_model = pg_opt_get(g, PG_OPT_PADDLE_MODEL);
}

void pg_net_set_role(PgGame *g, int role) {
    if (!g) return;
    if ((role == PG_NET_HOST || role == PG_NET_CLIENT) && g->net_role == PG_NET_OFF)
        g->net_saved_players = g->players >= 1 ? g->players : 1;
    if (g->net_role != role) {
        if (g->net_ball_notice) pg_lan_physics_notice(0);
        g->net_ball_physics = 0;
        g->net_ball_peer = 0;
        g->net_ball_notice = 0;
        g->net_peer_feat &= ~(uint32_t)(PG_NET_FEAT_BALLPHYS | PG_NET_FEAT_SMASH);
        pg_net_clear_smash(g);
    }
    g->net_role = role;
    /* Deux raquettes humaines : l'ordinateur ne joue pas à la place du distant. */
    if (role == PG_NET_HOST || role == PG_NET_CLIENT)
        g->players = 2;
    if (role == PG_NET_OFF) {
        g->net_remote_keys = 0;
        g->net_remote_ptr = 0;
        g->net_ping_ms = -1;
        g->net_peer_ok = 0;
        g->net_peer_feat = 0;
        if (g->net_saved_players == 1 || g->net_saved_players == 2)
            g->players = g->net_saved_players;
    }
}

int pg_net_role(const PgGame *g) { return g ? g->net_role : PG_NET_OFF; }
int pg_net_ping_ms(const PgGame *g) { return g ? g->net_ping_ms : -1; }
void pg_net_set_ping(PgGame *g, int ms) { if (g) g->net_ping_ms = ms; }
void pg_net_set_peer(PgGame *g, int ok) {
    if (!g) return;
    g->net_peer_ok = ok ? 1 : 0;
    if (g->net_peer_ok && (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT))
        g->players = 2;
    if (g->net_role == PG_NET_HOST && g->net_peer_ok) {
        g->net_ball_peer = 1;
        pg_net_ball_notice(g);
    } else if (!g->net_peer_ok) {
        if (g->net_ball_notice) pg_lan_physics_notice(0);
        g->net_ball_peer = 0;
        g->net_ball_notice = 0;
        g->net_ball_physics = 0;
        if (g->net_role == PG_NET_HOST || g->net_role == PG_NET_CLIENT) {
            g->net_peer_feat &= ~(uint32_t)PG_NET_FEAT_SMASH;
            pg_net_clear_smash(g);
        }
    }
}

static void pg_net_copy(char *dst, int cap, const char *text) {
    if (!dst || cap <= 0) return;
    dst[0] = 0;
    if (!text || cap == 1) return;
    strncpy(dst, text, (size_t)cap - 1);
    dst[cap - 1] = 0;
}

void pg_net_set_status(PgGame *g, const char *text) {
    if (!g) return;
    pg_net_copy(g->net_status, (int)sizeof(g->net_status), text);
}
const char *pg_net_status(const PgGame *g) { return g ? g->net_status : ""; }
void pg_net_set_public(PgGame *g, const char *ip) {
    if (!g) return;
    pg_net_copy(g->net_pub, (int)sizeof(g->net_pub), ip);
}
const char *pg_net_public(const PgGame *g) { return g ? g->net_pub : ""; }

int pg_net_join_edit(PgGame *g, int ch) {
    size_t n;
    int ok;
    if (!g) return 0;
    if (ch == 0) {
        if (!g->net_join[0]) return 0;
        g->net_join[0] = 0;
        return 1;
    }
    if (ch == 8 || ch == 127) {
        n = strlen(g->net_join);
        if (n == 0) return 0;
        g->net_join[n - 1] = 0;
        return 1;
    }
    ok = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
        || ch == '.' || ch == ':' || ch == '-' || ch == '[' || ch == ']';
    if (!ok) return 0;
    n = strlen(g->net_join);
    if (n + 1 >= sizeof(g->net_join)) return 0;
    g->net_join[n] = (char)ch;
    g->net_join[n + 1] = 0;
    return 1;
}

int pg_net_code_row(const PgGame *g) {
    int i;
    if (!g || g->phase != PG_PHASE_TITLE || g->menu_page != PG_PAGE_NET) return 0;
    i = g->menu_cursor;
    return pg_menu_kind(g, i) == PG_ITEM_NET && pg_menu_arg(g, i) == PG_NET_ACT_CODE;
}

int pg_net_join_target(const char *text, char *ip, int ip_cap, int *port, char *err, int err_cap) {
    char buf[64];
    const char *end;
    int n, a, b, c, d;
    if (err && err_cap > 0) err[0] = 0;
    if (!text) text = "";
    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\n' || end[-1] == '\r')) end--;
    n = (int)(end - text);
    if (n <= 0) {
        if (err && err_cap > 0)
            snprintf(err, (size_t)err_cap, "Champ vide. Tapez un code ou une IP, puis Entrée.");
        return 0;
    }
    if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
    memcpy(buf, text, (size_t)n);
    buf[n] = 0;
    if (pg_net_room_decode(buf, ip, ip_cap, port)) return 1;
    if (strchr(buf, ':') == NULL && sscanf(buf, "%d.%d.%d.%d", &a, &b, &c, &d) == 4
        && a >= 0 && a <= 255 && b >= 0 && b <= 255 && c >= 0 && c <= 255 && d >= 0 && d <= 255) {
        if (ip && ip_cap >= 16) snprintf(ip, (size_t)ip_cap, "%d.%d.%d.%d", a, b, c, d);
        if (port) *port = PG_NET_PORT_DEFAULT;
        return 1;
    }
    if (err && err_cap > 0)
        snprintf(err, (size_t)err_cap, "Code ou adresse illisible.");
    return 0;
}

void pg_net_apply_welcome(PgGame *g, const PgNetWelcome *w) {
    if (!g || !w || !w->ok) return;
    /* Pas de pg_opt_set : le côté et la raquette ne doivent pas s'écrire dans les préférences. */
    g->players = 2;
    g->net_peer_ok = 1;
    if (w->arena >= 0 && w->arena < PG_ARENA_COUNT) {
        g->arena_sel = w->arena;
        g->net_peer_feat |= PG_NET_FEAT_ARENA;
    }
}
int pg_net_peer_ok(const PgGame *g) { return g ? g->net_peer_ok : 0; }

/* File à délai + pertes pour le test en boucle locale. */
typedef struct {
    int due_ms, n;
    uint8_t data[PG_NET_MAX_PKT];
} PgNetQItem;
typedef struct { PgNetQItem it[PG_NET_QMAX]; int n; } PgNetQ;

static void pg_q_push(PgNetQ *q, const uint8_t *p, int n, int due) {
    PgNetQItem *e;
    if (!q || n <= 0 || n > PG_NET_MAX_PKT || q->n >= PG_NET_QMAX) return;
    e = &q->it[q->n++];
    e->due_ms = due;
    e->n = n;
    memcpy(e->data, p, (size_t)n);
}

static int pg_q_pop_due(PgNetQ *q, int now, uint8_t *out, int cap) {
    int i, best = -1, bn;
    if (!q) return 0;
    for (i = 0; i < q->n; i++)
        if (q->it[i].due_ms <= now && (best < 0 || q->it[i].due_ms < q->it[best].due_ms)) best = i;
    if (best < 0) return 0;
    bn = q->it[best].n;
    if (out && cap >= bn) memcpy(out, q->it[best].data, (size_t)bn);
    q->it[best] = q->it[q->n - 1];
    q->n--;
    return bn;
}

int pg_net_loopback_test(int duration_ms, int latency_ms, int loss_pct, char *err, int err_cap) {
    PgGame *host, *cli;
    PgNetQ to_h = {0}, to_c = {0};
    uint32_t rng = 0xC0FFEEu;
    int t, drops = 0, sent = 0, ok = 0;
    uint8_t buf[PG_NET_MAX_PKT];
    uint32_t seq = 1;
    if (err && err_cap > 0) err[0] = 0;
    if (duration_ms < 100) duration_ms = 100;
    if (latency_ms < 0) latency_ms = 0;
    if (loss_pct < 0) loss_pct = 0;
    if (loss_pct > 90) loss_pct = 90;
    host = pg_game_create(7);
    cli = pg_game_create(7);
    if (!host || !cli) {
        if (err) snprintf(err, (size_t)err_cap, "create");
        if (host) pg_game_destroy(host);
        if (cli) pg_game_destroy(cli);
        return 0;
    }
    pg_opt_set(host, PG_OPT_PLAYERS, 2);
    pg_opt_set(cli, PG_OPT_PLAYERS, 2);
    pg_opt_set(host, PG_OPT_SIDE, PG_SIDE_LEFT);
    pg_opt_set(cli, PG_OPT_SIDE, PG_SIDE_RIGHT);
    pg_char_set(host, PG_SIDE_LEFT, 0);
    pg_char_set(host, PG_SIDE_RIGHT, 7);
    pg_char_set(cli, PG_SIDE_LEFT, 0);
    pg_char_set(cli, PG_SIDE_RIGHT, 7);
    pg_net_set_role(host, PG_NET_HOST);
    pg_net_set_role(cli, PG_NET_CLIENT);
    /* Garde les snapshots v1 de ce test, avec la physique négociée. */
    pg_net_set_peer_feat(host, PG_NET_FEAT_V1 | PG_NET_FEAT_BALLPHYS);
    pg_net_set_peer_feat(cli, PG_NET_FEAT_V1 | PG_NET_FEAT_BALLPHYS);
    pg_net_set_peer(host, 1);
    pg_net_set_peer(cli, 1);
    pg_match_start(host, 1);
    pg_match_start(cli, 1);

    for (t = 0; t <= duration_ms; t += 16) {
        PgNetInput inp;
        PgNetSnap snap, got;
        int n, k;
        uint32_t keys = 0;
        /* Entrées simulées du client (J2). */
        if (((t / 160) % 2) == 0) keys |= PG_KEY_P2_LEFT | PG_KEY_P2_UP;
        else keys |= PG_KEY_P2_RIGHT | PG_KEY_P2_DOWN;
        memset(&inp, 0, sizeof(inp));
        inp.seq = seq++;
        inp.keys = keys;
        inp.paddle_x = cli->paddle_r[0];
        inp.paddle_y = cli->paddle_r[1];
        inp.char_id = (uint8_t)cli->char_id[1];
        inp.paddle_model = (uint8_t)pg_opt_get(cli, PG_OPT_PADDLE_MODEL);
        n = pg_net_pack_input(buf, (int)sizeof(buf), &inp);
        sent++;
        rng = rng * 1664525u + 1013904223u;
        if ((int)(rng % 100u) < loss_pct) drops++;
        else if (n > 0) pg_q_push(&to_h, buf, n, t + latency_ms);

        while ((n = pg_q_pop_due(&to_h, t, buf, (int)sizeof(buf))) > 0) {
            PgNetInput rec;
            if (pg_net_unpack_input(buf, n, &rec)) {
                /* Sur l'hôte, J2 est le distant : même filtrage que les entrées réseau normales. */
                pg_net_set_remote_input(host, &rec);
                host->net_in_seq = rec.seq;
            }
        }
        /* L'hôte applique ses touches (aucune) + les touches distantes. */
        {
            uint32_t hk = host->net_remote_keys;
            pg_game_tick(host, hk, 16);
            host->net_tick++;
        }
        pg_net_capture_snap(host, &snap);
        n = pg_net_pack_snap(buf, (int)sizeof(buf), &snap);
        sent++;
        rng = rng * 1664525u + 1013904223u;
        if ((int)(rng % 100u) < loss_pct) drops++;
        else if (n > 0) pg_q_push(&to_c, buf, n, t + latency_ms);

        k = 0;
        while ((n = pg_q_pop_due(&to_c, t, buf, (int)sizeof(buf))) > 0) {
            if (pg_net_unpack_snap(buf, n, &got)) {
                pg_net_apply_snap(cli, &got);
                k++;
            }
        }
        /* Prédiction locale : la raquette du client (droite) suit encore ses touches. */
        if (cli->phase == PG_PHASE_PLAY)
            pg_paddles_tick(cli, keys, 16);
        if (!isfinite(host->ball[0]) || !isfinite(cli->ball[0])) {
            if (err) snprintf(err, (size_t)err_cap, "nan t=%d", t);
            goto done;
        }
        (void)k;
    }
    /* Après le délai, le client doit avoir le même pointage que l'hôte. */
    {
        float dx = host->ball[0] - cli->ball[0];
        float dy = host->ball[1] - cli->ball[1];
        float dz = host->ball[2] - cli->ball[2];
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (host->score_l != cli->score_l || host->score_r != cli->score_r) {
            if (err) snprintf(err, (size_t)err_cap, "score h=%d-%d c=%d-%d",
                              host->score_l, host->score_r, cli->score_l, cli->score_r);
            goto done;
        }
        if (host->phase != cli->phase) {
            if (err) snprintf(err, (size_t)err_cap, "phase h=%d c=%d", host->phase, cli->phase);
            goto done;
        }
        /* 80 ms de retard + pertes : une tolérance d'une longueur de terrain. */
        if (dist > 14.0f) {
            if (err) snprintf(err, (size_t)err_cap, "diverge dist=%.2f", (double)dist);
            goto done;
        }
    }
    ok = 1;
done:
    pg_game_destroy(host);
    pg_game_destroy(cli);
    (void)drops;
    (void)sent;
    return ok;
}

void pg_net_menu_set_host_info(PgGame *g, const char *ip, int port, const char *code) {
    if (!g) return;
    g->net_port = port;
    g->net_ip[0] = 0;
    g->net_code[0] = 0;
    if (ip) {
        strncpy(g->net_ip, ip, sizeof(g->net_ip) - 1);
        g->net_ip[sizeof(g->net_ip) - 1] = 0;
    }
    if (code) {
        strncpy(g->net_code, code, sizeof(g->net_code) - 1);
        g->net_code[sizeof(g->net_code) - 1] = 0;
    }
}
void pg_net_menu_clear_lan(PgGame *g) { if (g) g->net_lan_n = 0; }
void pg_net_menu_set_lan(PgGame *g, int index, const char *name, const char *addr) {
    if (!g || index < 0 || index >= 8) return;
    if (index >= g->net_lan_n) g->net_lan_n = index + 1;
    g->net_lan_name[index][0] = 0;
    g->net_lan_addr[index][0] = 0;
    if (name) {
        strncpy(g->net_lan_name[index], name, 47);
        g->net_lan_name[index][47] = 0;
    }
    if (addr) {
        strncpy(g->net_lan_addr[index], addr, 63);
        g->net_lan_addr[index][63] = 0;
    }
}
int pg_net_lan_count(const PgGame *g) { return g ? g->net_lan_n : 0; }
const char *pg_net_lan_addr(const PgGame *g, int index) {
    if (!g || index < 0 || index >= g->net_lan_n) return "";
    return g->net_lan_addr[index];
}
const char *pg_net_host_code(const PgGame *g) { return g ? g->net_code : ""; }
void pg_net_set_join_text(PgGame *g, const char *text) {
    if (!g) return;
    g->net_join[0] = 0;
    if (text) {
        strncpy(g->net_join, text, sizeof(g->net_join) - 1);
        g->net_join[sizeof(g->net_join) - 1] = 0;
    }
}
const char *pg_net_join_text(const PgGame *g) { return g ? g->net_join : ""; }
int pg_net_menu_action(const PgGame *g) { return g ? g->net_action : -1; }
void pg_net_menu_ack(PgGame *g) { if (g) g->net_action = -1; }
