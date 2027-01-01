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

int ps5tc_peer_handshake_exchange(
    const ps5tc_peer_socket_ops *ops, const char *ipv4, uint16_t port,
    uint32_t timeout_ms, const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    uint8_t remote_reserved[8],
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]) {
    uint8_t outgoing[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE];
    void *socket;
    int result = -3;

    if (!ops || !ops->connect_peer || !ops->send_bytes ||
        !ops->recv_bytes || !ops->close_peer || !ipv4 || !*ipv4 ||
        port == 0 || timeout_ms == 0 || !info_hash || !local_peer_id ||
        !remote_reserved || !remote_peer_id)
        return -1;

    if (ps5tc_peer_handshake_build(info_hash, local_peer_id, NULL, outgoing) != 0)
        return -1;

    socket = ops->connect_peer(ops->context, ipv4, port, timeout_ms);
    if (!socket) return -2;

    if (send_all(ops, socket, outgoing, sizeof(outgoing)) == 0 &&
        recv_exact(ops, socket, incoming, sizeof(incoming)) == 0) {
        result = ps5tc_peer_handshake_parse(incoming, sizeof(incoming),
                                            info_hash, remote_reserved,
                                            remote_peer_id) == 0 ? 0 : -4;
    }

    ops->close_peer(ops->context, socket);
    return result;
}
