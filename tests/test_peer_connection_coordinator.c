#include "peer_coordinator.h"
#include "piece_pipeline.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct fake_socket {
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE + 64];
    size_t incoming_size;
    size_t received;
    uint8_t outgoing[128];
    size_t sent;
    int closed;
    int would_block;
} fake_socket;

typedef struct memory_output {
    uint8_t bytes[4];
} memory_output;

static void *fake_connect(void *context, const char *ip, uint16_t port,
                          uint32_t timeout_ms)
{
    fake_socket *socket = (fake_socket *)context;
    assert(strcmp(ip, "127.0.0.1") == 0);
    assert(port == 6881 && timeout_ms == 1000);
    return socket;
}

static ptrdiff_t fake_send(void *context, void *handle,
                           const uint8_t *data, size_t length)
{
    fake_socket *socket = (fake_socket *)context;
    assert(handle == socket);
    if (length > 3) length = 3; /* Exercise partial TCP writes. */
    assert(length <= sizeof(socket->outgoing) - socket->sent);
    memcpy(socket->outgoing + socket->sent, data, length);
    socket->sent += length;
    return (ptrdiff_t)length;
}

static ptrdiff_t fake_receive(void *context, void *handle,
                              uint8_t *data, size_t capacity)
{
    fake_socket *socket = (fake_socket *)context;
    size_t remaining;
    assert(handle == socket);
    if (socket->would_block) return -2;
    remaining = socket->incoming_size - socket->received;
    if (capacity > 2) capacity = 2; /* Exercise fragmented peer messages. */
    if (capacity > remaining) capacity = remaining;
    if (capacity == 0) return 0;
    memcpy(data, socket->incoming + socket->received, capacity);
    socket->received += capacity;
    return (ptrdiff_t)capacity;
}

static void fake_close(void *context, void *handle)
{
    fake_socket *socket = (fake_socket *)context;
    assert(handle == socket);
    ++socket->closed;
}

static int write_memory(void *context, const char *path, uint64_t offset,
                        const uint8_t *data, size_t length)
{
    memory_output *output = (memory_output *)context;
    if (strcmp(path, "payload.bin") != 0 || offset > sizeof(output->bytes) ||
        length > sizeof(output->bytes) - (size_t)offset) {
        return -1;
    }
    memcpy(output->bytes + (size_t)offset, data, length);
    return 0;
}

static void append_piece_message(fake_socket *socket, uint32_t begin,
                                 const uint8_t data[2])
{
    uint8_t frame[15] = {
        0, 0, 0, 11, /* length: ID + piece index + begin + two data bytes */
        PS5TC_PEER_PIECE,
        0, 0, 0, 0,  /* piece index */
        0, 0, 0, 0,  /* begin, filled below */
        0, 0
    };
    frame[9] = (uint8_t)(begin >> 24);
    frame[10] = (uint8_t)(begin >> 16);
    frame[11] = (uint8_t)(begin >> 8);
    frame[12] = (uint8_t)begin;
    frame[13] = data[0];
    frame[14] = data[1];
    assert(sizeof(frame) <= sizeof(socket->incoming) - socket->incoming_size);
    memcpy(socket->incoming + socket->incoming_size, frame, sizeof(frame));
    socket->incoming_size += sizeof(frame);
}

static int unused_send(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    (void)data;
    (void)length;
    return -1;
}

static int accept_piece(void *context, uint32_t piece, uint32_t begin,
                        const uint8_t *data, uint32_t length)
{
    (void)context;
    (void)piece;
    (void)begin;
    (void)data;
    (void)length;
    return 0;
}

int main(void)
{
    fake_socket socket;
    ps5tc_peer_socket_ops ops;
    ps5tc_peer_connection connection = {0};
    ps5tc_peer_coordinator coordinator;
    ps5tc_peer_coordinator *peer_group[1] = {&coordinator};
    ps5tc_request_scheduler scheduler;
    ps5tc_piece_assembler assembler;
    ps5tc_piece_pipeline pipeline;
    ps5tc_piece_pipeline_group pipeline_group;
    ps5tc_storage_file files[1] = {{"payload.bin", 4}};
    memory_output output = {{0}};
    uint8_t hash[20] = {0};
    uint8_t piece_hash[20] = {0x81,0xfe,0x8b,0xfe,0x87,0x57,0x6c,0x3e,0xcb,0x22,0x42,0x6f,0x8e,0x57,0x84,0x73,0x82,0x91,0x7a,0xcf};
    uint8_t local_id[PS5TC_PEER_ID_SIZE] = {1};
    uint8_t remote_id[PS5TC_PEER_ID_SIZE];
    uint8_t reserved[8];
    uint8_t peer_bits[1] = {0};
    uint8_t local_have[1] = {0};
    uint8_t stream_buffer[PS5TC_PEER_STREAM_CAPACITY];
    uint8_t receive_buffer[16];
    uint8_t group_receive_buffer[16];
    int peer_results[1] = {99};
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint8_t piece_buffer[4] = {0};
    uint8_t assembler_bitmap[1] = {0};
    uint32_t owners[2];
    const uint8_t block_one[2] = {'a', 'b'};
    const uint8_t block_two[2] = {'c', 'd'};
    size_t poll_index;
    uint8_t unchoke[5] = {0, 0, 0, 1, PS5TC_PEER_UNCHOKE};
    size_t i;

    memset(&socket, 0, sizeof(socket));
    for (i = 0; i < 20; ++i) remote_id[i] = (uint8_t)(90 + i);
    assert(ps5tc_peer_handshake_build(hash, remote_id, NULL,
                                      socket.incoming) == 0);
    memcpy(socket.incoming + PS5TC_PEER_HANDSHAKE_SIZE,
           unchoke, sizeof(unchoke));
    socket.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE + sizeof(unchoke);

    ops.context = &socket;
    ops.connect_peer = fake_connect;
    ops.send_bytes = fake_send;
    ops.recv_bytes = fake_receive;
    ops.close_peer = fake_close;

    assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
                                        requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners, 2) == 0);
    assert(ps5tc_piece_assembler_init(&assembler, piece_buffer,
        sizeof(piece_buffer), assembler_bitmap, sizeof(assembler_bitmap),
        sizeof(piece_buffer), 2, piece_hash) == 0);
    assert(ps5tc_piece_pipeline_init(&pipeline, &scheduler, &assembler, 0,
        files, 1, local_have, sizeof(local_have), write_memory, &output) == 0);
    pipeline_group.pipelines = &pipeline;
    pipeline_group.pipeline_count = 1;
    assert(ps5tc_peer_coordinator_init(&coordinator, 1, peer_bits,
        sizeof(peer_bits), stream_buffer, sizeof(stream_buffer), &scheduler,
        local_have, sizeof(local_have), unused_send, NULL,
        ps5tc_piece_pipeline_peer_callback, &pipeline_group) == 0);

    assert(ps5tc_peer_connection_open(&connection, &ops, "127.0.0.1", 6881,
        1000, hash, local_id, reserved, remote_id) == 0);
    assert(socket.closed == 0);
    /* Exclude the already-sent handshake from subsequent message assertions. */
    socket.sent = 0;
    peer_bits[0] = 0x80U;
    assert(ps5tc_peer_coordinator_attach_connection(&coordinator,
                                                     &connection) == 0);
    assert(ps5tc_peer_coordinator_set_interested(&coordinator, 1) == 0);
    assert(socket.sent == 5 && socket.outgoing[4] == PS5TC_PEER_INTERESTED);

    /* Fragmented TCP reads are accumulated by the peer stream. */
    assert(ps5tc_peer_coordinator_poll_connection(&coordinator,
        receive_buffer, sizeof(receive_buffer)) == 0);
    assert(ps5tc_peer_coordinator_poll_connection(&coordinator,
        receive_buffer, sizeof(receive_buffer)) == 0);
    assert(ps5tc_peer_coordinator_poll_connection(&coordinator,
        receive_buffer, sizeof(receive_buffer)) == 1);
    assert(coordinator.session.peer_choking == 0);

    assert(ps5tc_peer_coordinator_request_next(&coordinator) == 1);
    assert(socket.sent == 22);
    assert(socket.outgoing[9] == PS5TC_PEER_REQUEST);

    /* A nonblocking multi-peer pump treats would-block as an idle peer. */
    socket.would_block = 1;
    assert(ps5tc_peer_group_poll_connections(peer_group, 1,
        group_receive_buffer, sizeof(group_receive_buffer),
        sizeof(group_receive_buffer), peer_results, 1) == 0);
    assert(peer_results[0] == 0);
    socket.would_block = 0;

    /* First requested block travels through coordinator -> pipeline. */
    append_piece_message(&socket, 0, block_one);
    for (poll_index = 0; poll_index < 8; ++poll_index) {
        int frames = ps5tc_peer_group_poll_connections(peer_group, 1,
            group_receive_buffer, sizeof(group_receive_buffer),
            sizeof(group_receive_buffer), peer_results, 1);
        assert(frames >= 0);
        if (poll_index == 7) assert(frames == 1);
    }
    assert(ps5tc_peer_coordinator_request_next(&coordinator) == 1);
    assert(socket.sent == 39);
    assert(socket.outgoing[26] == PS5TC_PEER_REQUEST);

    /* Second block completes SHA-1 verification and commits to storage. */
    append_piece_message(&socket, 2, block_two);
    for (poll_index = 0; poll_index < 8; ++poll_index) {
        int frames = ps5tc_peer_group_poll_connections(peer_group, 1,
            group_receive_buffer, sizeof(group_receive_buffer),
            sizeof(group_receive_buffer), peer_results, 1);
        assert(frames >= 0);
        if (poll_index == 7) assert(frames == 1);
    }
    assert(local_have[0] == 0x80U);
    assert(memcmp(output.bytes, "abcd", 4) == 0);

    assert(ps5tc_peer_coordinator_poll_connection(&coordinator,
        receive_buffer, sizeof(receive_buffer)) == -2);
    assert(coordinator.session.peer_choking == 1);
    /* Disconnect releases the peer's outstanding block reservation. */
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 0, 2) == 0);
    ps5tc_peer_connection_close(&connection);
    assert(socket.closed == 1);
    return 0;
}
