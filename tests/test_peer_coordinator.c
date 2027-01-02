#include "peer_coordinator.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct fake_io {
    uint8_t sent[32];
    size_t sent_size;
    int fail_send;
    int pieces;
    ps5tc_request_scheduler *scheduler;
    int extensions;
} fake_io;

static int fake_send(void *context, const uint8_t *data, size_t length)
{
    fake_io *io = (fake_io *)context;
    if (io->fail_send || length > sizeof(io->sent)) return -1;
    memcpy(io->sent, data, length);
    io->sent_size = length;
    return 0;
}

static int accept_extended(void *context, size_t peer_index, uint8_t extension_id,
                           const uint8_t *payload, size_t length)
{
    fake_io *io = (fake_io *)context;
    assert(peer_index == 0 && extension_id == 3);
    assert(length == 2 && memcmp(payload, "xy", 2) == 0);
    ++io->extensions;
    return 0;
}

static int accept_piece(void *context, uint32_t piece, uint32_t begin,
                        const uint8_t *data, uint32_t length)
{
    fake_io *io = (fake_io *)context;
    assert(piece == 0);
    assert(data != NULL && length == 2);
    assert(begin == 0);
    ++io->pieces;
    return ps5tc_request_scheduler_mark_received(io->scheduler, piece,
                                                 begin, length);
}

int main(void)
{
    ps5tc_peer_coordinator coordinator;
    ps5tc_request_scheduler scheduler;
    uint8_t peer_bits[1] = {0};
    uint8_t local_have[1] = {0};
    uint8_t stream_buffer[PS5TC_PEER_STREAM_CAPACITY];
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint32_t owners[2];
    uint8_t unchoke[5] = {0,0,0,1,PS5TC_PEER_UNCHOKE};
    uint8_t choke[5] = {0,0,0,1,PS5TC_PEER_CHOKE};
    uint8_t piece[15] = {0,0,0,11,PS5TC_PEER_PIECE,
                         0,0,0,0, 0,0,0,0, 'o','k'};
    fake_io io = {{0}, 0, 0, 0, NULL, 0};

    assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
                                        requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners,
                                                      2) == 0);
    io.scheduler = &scheduler;
    assert(ps5tc_peer_coordinator_init(&coordinator, 1, peer_bits,
                                       sizeof(peer_bits), stream_buffer,
                                       sizeof(stream_buffer), &scheduler,
                                       local_have, sizeof(local_have),
                                       fake_send, &io, accept_piece, &io) == 0);
    assert(ps5tc_peer_coordinator_set_extended_handler(
        &coordinator, accept_extended, &io) == 0);
    {
        const uint8_t extended[] = {0,0,0,4,PS5TC_PEER_EXTENDED,3,'x','y'};
        assert(ps5tc_peer_coordinator_feed(&coordinator, extended,
                                           sizeof(extended)) == 1);
        assert(io.extensions == 1);
    }
    peer_bits[0] = 0x80U;
    assert(ps5tc_peer_coordinator_set_interested(&coordinator, 1) == 0);
    assert(io.sent_size == 5 && io.sent[4] == PS5TC_PEER_INTERESTED);

    assert(ps5tc_peer_coordinator_feed(&coordinator, unchoke, 2) == 0);
    assert(ps5tc_peer_coordinator_feed(&coordinator, unchoke + 2, 3) == 1);
    assert(coordinator.session.peer_choking == 0);
    assert(ps5tc_peer_coordinator_request_next(&coordinator) == 1);
    assert(io.sent_size == 17 && io.sent[4] == PS5TC_PEER_REQUEST);
    assert(owners[0] == 0);

    assert(ps5tc_peer_coordinator_feed(&coordinator, piece, sizeof(piece)) == 1);
    assert(io.pieces == 1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 0, 2) == 0);
    assert(ps5tc_request_scheduler_piece_complete(&scheduler, 0) == 0);

    io.fail_send = 1;
    assert(ps5tc_peer_coordinator_request_next(&coordinator) == -1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 0);
    io.fail_send = 0;
    assert(ps5tc_peer_coordinator_request_next(&coordinator) == 1);
    assert(ps5tc_peer_coordinator_feed(&coordinator, choke, sizeof(choke)) == 1);
    assert(coordinator.session.peer_choking == 1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 0);

    puts("peer coordinator tests passed");
    return 0;
}
