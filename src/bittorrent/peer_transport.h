#ifndef PS5TC_PEER_TRANSPORT_H
#define PS5TC_PEER_TRANSPORT_H

#include "peer_wire.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Platform socket adapter. Callbacks return a positive byte count on progress,
 * zero on orderly EOF, and a negative value on error. connect_peer returns
 * NULL on failure. The adapter owns any handle returned by connect_peer until
 * close_peer is called.
 */
typedef struct ps5tc_peer_socket_ops {
    void *context;
    void *(*connect_peer)(void *context, const char *ipv4, uint16_t port,
                          uint32_t timeout_ms);
    ptrdiff_t (*send_bytes)(void *context, void *socket,
                            const uint8_t *data, size_t size);
    ptrdiff_t (*recv_bytes)(void *context, void *socket,
                            uint8_t *data, size_t capacity);
    void (*close_peer)(void *context, void *socket);
} ps5tc_peer_socket_ops;

/*
 * Connects to an IPv4 peer and completes the BitTorrent v1 handshake.
 * Returns 0 on success, -1 for invalid arguments, -2 for connect failure,
 * -3 for send/receive failure, and -4 for an invalid/rejected handshake.
 * The socket is closed on every exit path after a successful connect.
 */
int ps5tc_peer_handshake_exchange(
    const ps5tc_peer_socket_ops *ops, const char *ipv4, uint16_t port,
    uint32_t timeout_ms, const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]);

#ifdef __cplusplus
}
#endif
#endif
