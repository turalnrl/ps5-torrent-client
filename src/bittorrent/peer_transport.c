#include "peer_transport.h"

#include <string.h>

static int send_all(const ps5tc_peer_socket_ops *ops, void *socket,
                    const uint8_t *data, size_t size) {
    size_t offset = 0;
    while (offset < size) {
        ptrdiff_t n = ops->send_bytes(ops->context, socket,
                                      data + offset, size - offset);
        if (n <= 0 || (size_t)n > size - offset) return -1;
        offset += (size_t)n;
    }
    return 0;
}

static int recv_exact(const ps5tc_peer_socket_ops *ops, void *socket,
                      uint8_t *data, size_t size) {
    size_t offset = 0;
    while (offset < size) {
        ptrdiff_t n = ops->recv_bytes(ops->context, socket,
                                      data + offset, size - offset);
        if (n <= 0 || (size_t)n > size - offset) return -1;
        offset += (size_t)n;
    }
    return 0;
}

int ps5tc_peer_connection_open(
    ps5tc_peer_connection *connection,
    const ps5tc_peer_socket_ops *ops, const char *ipv4, uint16_t port,
    uint32_t timeout_ms, const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]) {
    uint8_t outgoing[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE];
    void *socket;
    int result = -3;

    if (!connection || connection->active || !ops || !ops->connect_peer ||
        !ops->send_bytes || !ops->recv_bytes || !ops->close_peer ||
        !ipv4 || !*ipv4 || port == 0 || timeout_ms == 0 || !info_hash ||
        !local_peer_id || !remote_reserved || !remote_peer_id)
        return -1;

    if (ps5tc_peer_handshake_build(info_hash, local_peer_id, NULL, outgoing) != 0)
        return -1;

    socket = ops->connect_peer(ops->context, ipv4, port, timeout_ms);
    if (!socket) return -2;

    if (send_all(ops, socket, outgoing, sizeof(outgoing)) == 0 &&
        recv_exact(ops, socket, incoming, sizeof(incoming)) == 0) {
        if (ps5tc_peer_handshake_parse(incoming, sizeof(incoming), info_hash,
                                       remote_reserved, remote_peer_id) == 0) {
            connection->ops = *ops;
            connection->socket = socket;
            connection->active = 1;
            return 0;
        }
        result = -4;
    }

    ops->close_peer(ops->context, socket);
    return result;
}

int ps5tc_peer_connection_accept(
    ps5tc_peer_connection *connection,
    const ps5tc_peer_socket_ops *ops, void *accepted_socket,
    const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]) {
    uint8_t outgoing[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE];
    if (!connection || connection->active || !ops || !accepted_socket ||
        !ops->send_bytes || !ops->recv_bytes || !ops->close_peer ||
        !info_hash || !local_peer_id || !remote_reserved || !remote_peer_id) {
        if (ops && accepted_socket && ops->close_peer)
            ops->close_peer(ops->context, accepted_socket);
        return -1;
    }
    if (recv_exact(ops, accepted_socket, incoming, sizeof(incoming)) != 0) {
        ops->close_peer(ops->context, accepted_socket);
        return -2;
    }
    if (ps5tc_peer_handshake_parse(incoming, sizeof(incoming), info_hash,
                                   remote_reserved, remote_peer_id) != 0) {
        ops->close_peer(ops->context, accepted_socket);
        return -3;
    }
    if (ps5tc_peer_handshake_build(info_hash, local_peer_id, NULL, outgoing) != 0 ||
        send_all(ops, accepted_socket, outgoing, sizeof(outgoing)) != 0) {
        ops->close_peer(ops->context, accepted_socket);
        return -4;
    }
    connection->ops = *ops;
    connection->socket = accepted_socket;
    connection->active = 1;
    return 0;
}

int ps5tc_peer_connection_send(ps5tc_peer_connection *connection,
                               const uint8_t *data, size_t length) {
    if (!connection || !connection->active || !connection->socket ||
        (!data && length != 0))
        return -1;
    return send_all(&connection->ops, connection->socket, data, length);
}

ptrdiff_t ps5tc_peer_connection_receive(ps5tc_peer_connection *connection,
                                        uint8_t *buffer, size_t capacity) {
    ptrdiff_t received;
    if (!connection || !connection->active || !connection->socket ||
        !buffer || capacity == 0)
        return -1;
    received = connection->ops.recv_bytes(connection->ops.context,
                                          connection->socket, buffer, capacity);
    if (received == -2) return -2; /* Nonblocking socket: no data yet. */
    if (received < 0 || (size_t)received > capacity) return -1;
    return received;
}

void ps5tc_peer_connection_close(ps5tc_peer_connection *connection) {
    if (!connection) return;
    if (connection->active && connection->socket && connection->ops.close_peer)
        connection->ops.close_peer(connection->ops.context, connection->socket);
    connection->socket = NULL;
    connection->active = 0;
    memset(&connection->ops, 0, sizeof(connection->ops));
}

int ps5tc_peer_handshake_exchange(
    const ps5tc_peer_socket_ops *ops, const char *ipv4, uint16_t port,
    uint32_t timeout_ms, const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]) {
    ps5tc_peer_connection connection;
    int result;
    memset(&connection, 0, sizeof(connection));
    result = ps5tc_peer_connection_open(&connection, ops, ipv4, port,
                                        timeout_ms, info_hash, local_peer_id,
                                        remote_reserved, remote_peer_id);
    ps5tc_peer_connection_close(&connection);
    return result;
}
