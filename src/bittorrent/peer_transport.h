#ifndef PS5TC_PEER_TRANSPORT_H
#define PS5TC_PEER_TRANSPORT_H

#include "peer_wire.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Platform socket adapter. Callbacks return a positive byte count on progress, zero on orderly EOF,
 * -2 when a nonblocking receive would block, and -1 on other errors.
 * connect_peer returns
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
 * A successfully opened connection retains its socket after the handshake.
 * The object is caller-owned and must be zero-initialized before first open.
 * Do not copy an active connection object.
 */
typedef struct ps5tc_peer_connection {
    ps5tc_peer_socket_ops ops;
    void *socket;
    int active;
} ps5tc_peer_connection;

/*
 * Connects and completes the BitTorrent v1 handshake, retaining the socket.
 * Returns 0 on success, -1 for invalid arguments, -2 for connect failure,
 * -3 for send/receive failure, and -4 for an invalid/rejected handshake.
 * On failure, any socket created by connect_peer is closed.
 */
int ps5tc_peer_connection_open(
    ps5tc_peer_connection *connection,
    const ps5tc_peer_socket_ops *ops, const char *ipv4, uint16_t port,
    uint32_t timeout_ms, const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]);

/* Completes the handshake on an already accepted socket. The accepted socket
 * is closed on failure and retained in connection on success. */
int ps5tc_peer_connection_accept(
    ps5tc_peer_connection *connection,
    const ps5tc_peer_socket_ops *ops, void *accepted_socket,
    const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]);

/* Sends the complete buffer, retrying partial writes. Returns 0 or -1. */
int ps5tc_peer_connection_send(ps5tc_peer_connection *connection,
                               const uint8_t *data, size_t length);

/*
 * Performs one receive operation. Returns bytes received, 0 on orderly EOF,
 * or -1 on invalid arguments/socket error. A short read is normal for TCP.
 */
ptrdiff_t ps5tc_peer_connection_receive(ps5tc_peer_connection *connection,
                                        uint8_t *buffer, size_t capacity);

/* Closes an active socket. Safe to call on an inactive initialized object. */
void ps5tc_peer_connection_close(ps5tc_peer_connection *connection);

/*
 * Legacy one-shot helper. Performs a handshake and closes the socket on exit.
 * Prefer ps5tc_peer_connection_open when subsequent peer-wire traffic follows.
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
