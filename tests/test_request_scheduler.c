#include "request_scheduler.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void set_piece(uint8_t *bitmap, uint32_t piece)
{
    bitmap[piece / 8U] |= (uint8_t)(0x80U >> (piece % 8U));
}

int main(void)
{
    ps5tc_peer_session peers[2];
    ps5tc_request_scheduler scheduler;
    ps5tc_block_request request;
    uint8_t peer_a_bits[1] = {0};
    uint8_t peer_b_bits[1] = {0};
    uint8_t local_have[1] = {0};
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint32_t owners[6];

    assert(ps5tc_peer_session_init(&peers[0], 3, peer_a_bits,
                                   sizeof(peer_a_bits)) == 0);
    assert(ps5tc_peer_session_init(&peers[1], 3, peer_b_bits,
                                   sizeof(peer_b_bits)) == 0);
    set_piece(peer_a_bits, 0);
    set_piece(peer_a_bits, 1);
    set_piece(peer_b_bits, 1);
    set_piece(peer_b_bits, 2);
    peers[0].peer_choking = 0;
    peers[1].peer_choking = 0;

    assert(ps5tc_request_scheduler_init(&scheduler, 3, 32768, 73728,
                                        16384, requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners,
                                                     5) == -1);
    assert(ps5tc_request_scheduler_set_owner_storage(&scheduler, owners,
                                                     6) == 0);

    /* Piece 0 and 2 are rarest (one peer); lowest index wins. */
    assert(ps5tc_request_scheduler_next(&scheduler, peers, 2, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.peer_index == 0);
    assert(request.piece_index == 0);
    assert(request.begin == 0 && request.length == 16384);
    assert(owners[0] == 0);

    /* A second request cannot duplicate the outstanding first block. */
    assert(ps5tc_request_scheduler_next(&scheduler, peers, 2, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.piece_index == 0 && request.begin == 16384);
    assert(owners[1] == 0);
    assert(ps5tc_request_scheduler_mark_received(&scheduler, 0, 0, 16384) == 0);
    assert(ps5tc_request_scheduler_mark_received(&scheduler, 0, 16384, 16384) == 0);
    assert(ps5tc_request_scheduler_piece_complete(&scheduler, 0) == 1);
    set_piece(local_have, 0);

    /* Peer 1 owns the next rare-piece request; releasing peer 0 must not
       disturb it or already completed blocks. */
    /* Piece 2 is now rarer than piece 1, and the final piece is short. */
    assert(ps5tc_request_scheduler_next(&scheduler, peers, 2, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.piece_index == 2 && request.peer_index == 1);
    assert(request.begin == 0 && request.length == 8192);
    assert(owners[4] == 1);
    assert(ps5tc_request_scheduler_release_peer(&scheduler, SIZE_MAX) == -1);
    assert(ps5tc_request_scheduler_release_peer(&scheduler, 0) == 0);
    assert(ps5tc_request_scheduler_release_peer(&scheduler, 1) == 1);
    assert(owners[4] == UINT32_MAX);
    assert(ps5tc_request_scheduler_release(&scheduler, 2, 0, 8192) == -1);
    assert(ps5tc_request_scheduler_next(&scheduler, peers, 2, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.piece_index == 2 && request.begin == 0 && request.length == 8192);

    /* Disconnect/timeout releases the request; reset clears partial progress. */
    assert(ps5tc_request_scheduler_reset_piece(&scheduler, 2) == 0);
    assert(ps5tc_request_scheduler_piece_complete(&scheduler, 2) == 0);

    peers[0].peer_choking = 1;
    peers[1].peer_choking = 1;
    assert(ps5tc_request_scheduler_next(&scheduler, peers, 2, local_have,
                                        sizeof(local_have), &request) == 0);

    assert(ps5tc_request_scheduler_init(&scheduler, 3, 32768, 73728,
                                        16384, requested, completed, 0) == -1);
    {
        ps5tc_peer_session fair_peers[2];
        uint8_t fair_bits_a[1] = {0x80};
        uint8_t fair_bits_b[1] = {0x80};
        uint8_t fair_requested[1] = {0};
        uint8_t fair_completed[1] = {0};
        uint8_t fair_have[1] = {0};
        uint32_t fair_owners[2];
        assert(ps5tc_peer_session_init(&fair_peers[0], 1, fair_bits_a, 1) == 0);
        assert(ps5tc_peer_session_init(&fair_peers[1], 1, fair_bits_b, 1) == 0);
        set_piece(fair_bits_a, 0);
        set_piece(fair_bits_b, 0);
        fair_peers[0].peer_choking = 0;
        fair_peers[1].peer_choking = 0;
        assert(ps5tc_request_scheduler_init(&scheduler, 1, 4, 4, 2,
            fair_requested, fair_completed, sizeof(fair_requested)) == 0);
        assert(ps5tc_request_scheduler_set_owner_storage(&scheduler,
            fair_owners, 2) == 0);
        assert(ps5tc_request_scheduler_next(&scheduler, fair_peers, 2,
            fair_have, sizeof(fair_have), &request) == 1);
        assert(request.peer_index == 0 && request.begin == 0);
        assert(ps5tc_request_scheduler_next(&scheduler, fair_peers, 2,
            fair_have, sizeof(fair_have), &request) == 1);
        assert(request.peer_index == 1 && request.begin == 2);
        assert(fair_owners[0] == 0 && fair_owners[1] == 1);
    }

    puts("request scheduler tests passed");
    return 0;
}
