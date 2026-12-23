/* Client Windows — sockets UDP du multijoueur LAN.
 * Le protocole (types de paquets, version, port 47474) reste celui du cœur C. */
#ifndef PONG3D_NET_WIN_H
#define PONG3D_NET_WIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct PgGame;

void pg_win_net_init(void);
void pg_win_net_tick(struct PgGame *g, uint32_t keys);
int pg_win_net_paste(struct PgGame *g);
void pg_win_net_shutdown(struct PgGame *g);

/* Auto-test Winsock : handshake, code de salon, partie en boucle locale. */
int pg_win_net_selftest(void);

/* Deux processus : l'hôte écoute, le client rejoint par IP ou code. */
int pg_win_net_peer_host(void);
int pg_win_net_peer_join(const char *target);

#ifdef __cplusplus
}
#endif

#endif
