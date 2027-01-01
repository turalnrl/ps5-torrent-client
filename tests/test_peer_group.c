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
} fake_io;

static int fake_send(void *context, const uint8_t *data, size_t length)
{
    fake_io *io = (fake_io *)context;
    if (io->fail_send || length > sizeof(io->sent)) return -1;
    memcpy(io->sent, data, length);
    io->sent_size = length;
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
    ps5tc_peer_coordinator peer0, peer1;
    ps5tc_peer_coordinator *peers[2] = {&peer0, &peer1};
    ps5tc_peer_session scratch[2];
    ps5tc_request_scheduler scheduler;
    uint8_t peer0_bits[1] = {0};
    uint8_t peer1_bits[1] = {0};
    uint8_t local_have[1] = {0};
    uint8_t stream0[PS5TC_PEER_STREAM_CAPACITY];
    uint8_t stream1[PS5TC_PEER_STREAM_CAPACITY];
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint32_t owners[2];
    uint8_t unchoke[5] = {0,0,0,1,PS5TC_PEER_UNCHOKE};
    uint8_t choke[5] = {0,0,0,1,PS5TC_PEER_CHOKE};
    uint8_t piece[15] = {0,0,0,11,PS5TC_PEER_PIECE,
                         0,0,0,0, 0,0,0,0, 'o','k'};
    fake_io io0 = {{0}, 0, 0, 0, NULL};
    fake_io io1 = {{0}, 0, 0, 0, NULL};

    assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
                                        requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners,
                                                      2) == 0);
    io0.scheduler = &scheduler;
    io1.scheduler = &scheduler;

    assert(ps5tc_peer_coordinator_init(&peer0, 1, peer0_bits,
                                       sizeof(peer0_bits), stream0,
                                       sizeof(stream0), &scheduler,
                                       local_have, sizeof(local_have),
                                       fake_send, &io0, accept_piece, &io0) == 0);
    assert(ps5tc_peer_coordinator_init(&peer1, 1, peer1_bits,
                                       sizeof(peer1_bits), stream1,
                                       sizeof(stream1), &scheduler,
                                       local_have, sizeof(local_have),
                                       fake_send, &io1, accept_piece, &io1) == 0);
    assert(ps5tc_peer_coordinator_set_peer_index(&peer0, 0) == 0);
    assert(ps5tc_peer_coordinator_set_peer_index(&peer1, 1) == 0);
    peer1_bits[0] = 0x80U;

    assert(ps5tc_peer_coordinator_feed(&peer1, unchoke, sizeof(unchoke)) == 1);
    assert(ps5tc_peer_group_request_next(peers, 2, scratch, 2) == 1);
    assert(io0.sent_size == 0);
    assert(io1.sent_size == 17 && io1.sent[4] == PS5TC_PEER_REQUEST);
    assert(owners[0] == 1);

    /* A different peer cannot satisfy a block reserved for peer 1. */
    assert(ps5tc_peer_coordinator_feed(&peer0, piece, sizeof(piece)) == -1);
    assert(io0.pieces == 0);
    assert(ps5tc_peer_coordinator_feed(&peer1, piece, sizeof(piece)) == 1);
    assert(io1.pieces == 1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 0, 2) == 0);

    /* A failed send rolls back its reservation and ownership. */
    io1.fail_send = 1;
    assert(ps5tc_peer_group_request_next(peers, 2, scratch, 2) == -1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 0);
    assert(owners[1] == UINT32_MAX);
    io1.fail_send = 0;

    /* CHOKE releases only requests owned by the peer that sent CHOKE. */
    assert(ps5tc_peer_group_request_next(peers, 2, scratch, 2) == 1);
    assert(owners[1] == 1);
    assert(ps5tc_peer_coordinator_feed(&peer1, choke, sizeof(choke)) == 1);
    assert(ps5tc_request_scheduler_is_requested(&scheduler, 0, 2, 2) == 0);
    assert(owners[1] == UINT32_MAX);

    puts("peer group tests passed");
    return 0;
}
