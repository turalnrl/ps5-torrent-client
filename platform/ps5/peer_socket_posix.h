#ifndef PS5TC_PS5_PEER_SOCKET_POSIX_H
#define PS5TC_PS5_PEER_SOCKET_POSIX_H

#include "peer_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initializes the BitTorrent peer socket callbacks with the PS5 SDK's
 * BSD/POSIX IPv4 socket interface.
 *
 * Connections are blocking for connect/send (connect has timeout_ms) and
 * nonblocking for receive: recv_bytes returns -2 when no bytes are ready.
 * The returned socket handle is owned by ps5tc_peer_connection and released
 * through close_peer.
 *
 * Returns 0 on success, -1 for invalid arguments.
 */
int ps5tc_ps5_peer_socket_ops_init(ps5tc_peer_socket_ops *ops);

/* Initializes the optional inbound listener callbacks used by peer runtime. */
int ps5tc_ps5_peer_listener_ops_init(ps5tc_peer_listener_ops *ops);

#ifdef __cplusplus
}
#endif

#endif
