#include "peer_runtime.h"
#include "peer_stream.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct fake_socket {
    uint8_t incoming[256];
    size_t incoming_size;
    size_t received;
    uint8_t outgoing[256];
    size_t sent;
    int closed;
    int eof;
} fake_socket;

typedef struct fake_listener {
    fake_socket *peer;
    int accepted;
    int closed;
} fake_listener;

static void *fake_open_listener(void *context, uint16_t port, uint32_t backlog) {
    assert(port == 6881 && backlog == 2);
    return context;
}

static int fake_accept_peer(void *context, void *listener, void **accepted,
                            char ipv4[16], uint16_t *port,
                            uint32_t timeout_ms) {
    fake_listener *state = (fake_listener *)context;
    assert(listener == context && timeout_ms == 1000);
    if (state->accepted) return 0;
    state->accepted = 1;
    *accepted = state->peer;
    strcpy(ipv4, "192.0.2.11");
    *port = 51414;
    return 1;
}

static void fake_close_listener(void *context, void *listener) {
    fake_listener *state = (fake_listener *)context;
    assert(context == listener);
    ++state->closed;
}

static void *fake_connect(void *context, const char *ip, uint16_t port,
                          uint32_t timeout_ms) {
    fake_socket *socket = (fake_socket *)context;
    assert(strcmp(ip, "192.0.2.10") == 0);
    assert(port == 51413 && timeout_ms == 1000);
    return socket;
}

static ptrdiff_t fake_send(void *context, void *handle,
                           const uint8_t *data, size_t length) {
    fake_socket *socket = (fake_socket *)handle;
    (void)context;
    if (length > sizeof(socket->outgoing) - socket->sent) return -1;
    memcpy(socket->outgoing + socket->sent, data, length);
    socket->sent += length;
    return (ptrdiff_t)length;
}

static ptrdiff_t fake_receive(void *context, void *handle,
                              uint8_t *data, size_t capacity) {
    fake_socket *socket = (fake_socket *)handle;
    size_t remaining;
    (void)context;
    if (socket->received == socket->incoming_size)
        return socket->eof ? 0 : -2;
    remaining = socket->incoming_size - socket->received;
    if (capacity > remaining) capacity = remaining;
    memcpy(data, socket->incoming + socket->received, capacity);
    socket->received += capacity;
    return (ptrdiff_t)capacity;
}

static void fake_close(void *context, void *handle) {
    fake_socket *socket = (fake_socket *)handle;
    (void)context;
    ++socket->closed;
}

static int extended_message(void *context, size_t peer_index, uint8_t extension_id,
                            const uint8_t *payload, size_t length) {
    int *seen = (int *)context;
    assert(peer_index == 0 && extension_id == 0);
    assert(payload != NULL && length > 0);
    ++*seen;
    return 0;
}

static int accept_piece(void *context, uint32_t piece, uint32_t begin,
                        const uint8_t *data, uint32_t length) {
    (void)context;
    (void)piece;
    (void)begin;
    (void)data;
    (void)length;
    return 0;
}

int main(void) {
    fake_socket socket;
    ps5tc_peer_socket_ops ops;
    ps5tc_peer_runtime *runtime = NULL;
    ps5tc_peer_runtime_config config;
    ps5tc_peer_runtime_stats stats;
    ps5tc_request_scheduler scheduler;
    ps5tc_tracker_peer endpoint = {{192, 0, 2, 10}, 51413};
    uint8_t info_hash[20] = {0};
    uint8_t peer_id[PS5TC_PEER_ID_SIZE] = {1};
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE] = {7};
    uint8_t local_have[1] = {0};
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint32_t owners[2];
    uint8_t bitfield[] = {0, 0, 0, 2, PS5TC_PEER_BITFIELD, 0x80};
    uint8_t unchoke[] = {0, 0, 0, 1, PS5TC_PEER_UNCHOKE};
    uint8_t extended[] = {0, 0, 0, 4, PS5TC_PEER_EXTENDED, 0, 'd', 'e'};
    int extended_seen = 0;

    memset(&socket, 0, sizeof(socket));
    assert(ps5tc_peer_handshake_build(info_hash, remote_peer_id, NULL,
                                      socket.incoming) == 0);
    socket.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE;
    ops.context = &socket;
    ops.connect_peer = fake_connect;
    ops.send_bytes = fake_send;
    ops.recv_bytes = fake_receive;
    ops.close_peer = fake_close;

    assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
                                        requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners, 2) == 0);

    memset(&config, 0, sizeof(config));
    config.max_peers = 2;
    config.connect_timeout_ms = 1000;
    config.max_connect_attempts = 2;
    config.initial_backoff_ms = 100;
    config.max_backoff_ms = 400;
    config.max_requests_per_pump = 2;
    config.stream_capacity = PS5TC_PEER_STREAM_CAPACITY;
    config.receive_capacity = 64;

    assert(ps5tc_peer_runtime_create(&runtime, &scheduler, local_have,
        sizeof(local_have), &ops, NULL, info_hash, peer_id, accept_piece, NULL,
        &config) == 0);
    assert(ps5tc_peer_runtime_set_extended_handler(runtime, extended_message,
                                                    &extended_seen) == 0);
    assert(ps5tc_peer_runtime_add_peers(runtime, &endpoint, 1) == 1);

    assert(ps5tc_peer_runtime_pump(runtime, 0, &stats) == 0);
    assert(stats.known_peers == 1 && stats.connected_peers == 1);
    assert(socket.sent == PS5TC_PEER_HANDSHAKE_SIZE + 29 + 5);
    assert(socket.outgoing[PS5TC_PEER_HANDSHAKE_SIZE + 4] ==
           PS5TC_PEER_EXTENDED);
    assert(socket.outgoing[PS5TC_PEER_HANDSHAKE_SIZE + 5] == 0);
    assert(socket.outgoing[PS5TC_PEER_HANDSHAKE_SIZE + 29 + 4] ==
           PS5TC_PEER_INTERESTED);

    memcpy(socket.incoming + socket.incoming_size, bitfield, sizeof(bitfield));
    socket.incoming_size += sizeof(bitfield);
    memcpy(socket.incoming + socket.incoming_size, unchoke, sizeof(unchoke));
    socket.incoming_size += sizeof(unchoke);
    memcpy(socket.incoming + socket.incoming_size, extended, sizeof(extended));
    socket.incoming_size += sizeof(extended);

    assert(ps5tc_peer_runtime_pump(runtime, 10, &stats) == 0);
    assert(stats.connected_peers == 1);
    assert(stats.frames_processed == 3);
    assert(extended_seen == 1);
    assert(stats.requests_sent == 2);
    assert(socket.sent == PS5TC_PEER_HANDSHAKE_SIZE + 29 + 5 + 2 * 17);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 0, 2) == 1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 1);

    socket.eof = 1;
    assert(ps5tc_peer_runtime_pump(runtime, 100, &stats) == 0);
    assert(stats.connected_peers == 0);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 0, 2) == 0);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 0);

    ps5tc_peer_runtime_destroy(runtime);
    assert(socket.closed == 1);

    {
        fake_socket outbound;
        fake_socket inbound;
        fake_listener listener;
        ps5tc_peer_runtime *inbound_runtime = NULL;
        ps5tc_peer_listener_ops listener_ops;
        ps5tc_peer_runtime_config inbound_config = config;
        ps5tc_peer_runtime_stats inbound_stats;
        uint8_t remote_id_a[PS5TC_PEER_ID_SIZE] = {2};
        uint8_t remote_id_b[PS5TC_PEER_ID_SIZE] = {3};
        memset(&outbound, 0, sizeof(outbound));
        memset(&inbound, 0, sizeof(inbound));
        memset(&listener, 0, sizeof(listener));
        listener.peer = &inbound;
        assert(ps5tc_peer_handshake_build(info_hash, remote_id_a, NULL,
                                          outbound.incoming) == 0);
        outbound.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE;
        assert(ps5tc_peer_handshake_build(info_hash, remote_id_b, NULL,
                                          inbound.incoming) == 0);
        inbound.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE;
        memset(&listener_ops, 0, sizeof(listener_ops));
        listener_ops.context = &listener;
        listener_ops.open_listener = fake_open_listener;
        listener_ops.accept_peer = fake_accept_peer;
        listener_ops.close_listener = fake_close_listener;
        inbound_config.max_peers = 2;
        inbound_config.listen_port = 6881;
        ops.context = &outbound;
        assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
            requested, completed, sizeof(requested)) == 0);
        assert(ps5tc_request_scheduler_set_owner_storage(&scheduler,
            owners, 2) == 0);
        assert(ps5tc_peer_runtime_create(&inbound_runtime, &scheduler,
            local_have, sizeof(local_have), &ops, &listener_ops,
            info_hash, peer_id, accept_piece, NULL, &inbound_config) == 0);
        assert(ps5tc_peer_runtime_add_peers(inbound_runtime, &endpoint, 1) == 1);
        assert(ps5tc_peer_runtime_pump(inbound_runtime, 0, &inbound_stats) == 0);
        assert(inbound_stats.connected_peers == 2);
        memcpy(outbound.incoming + outbound.incoming_size,
               bitfield, sizeof(bitfield));
        outbound.incoming_size += sizeof(bitfield);
        memcpy(outbound.incoming + outbound.incoming_size,
               unchoke, sizeof(unchoke));
        outbound.incoming_size += sizeof(unchoke);
        memcpy(inbound.incoming + inbound.incoming_size,
               bitfield, sizeof(bitfield));
        inbound.incoming_size += sizeof(bitfield);
        memcpy(inbound.incoming + inbound.incoming_size,
               unchoke, sizeof(unchoke));
        inbound.incoming_size += sizeof(unchoke);
        assert(ps5tc_peer_runtime_pump(inbound_runtime, 10, &inbound_stats) == 0);
        assert(inbound_stats.connected_peers == 2);
        assert(inbound_stats.requests_sent == 2);
        assert(outbound.sent == PS5TC_PEER_HANDSHAKE_SIZE + 29 + 5 + 17);
        assert(inbound.sent == PS5TC_PEER_HANDSHAKE_SIZE + 5 + 17);
        outbound.eof = 1;
        inbound.eof = 1;
        assert(ps5tc_peer_runtime_pump(inbound_runtime, 20, &inbound_stats) == 0);
        assert(inbound_stats.connected_peers == 0);
        ps5tc_peer_runtime_destroy(inbound_runtime);
        assert(outbound.closed == 1 && inbound.closed == 1);
        assert(listener.closed == 1);
    }
    return 0;
}
