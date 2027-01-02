#ifndef PS5TC_REQUEST_SCHEDULER_H
#define PS5TC_REQUEST_SCHEDULER_H

#include "peer_session.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_request_scheduler {
    uint32_t piece_count;
    uint64_t piece_length;
    uint64_t total_length;
    uint32_t block_size;
    uint32_t blocks_per_piece;
    size_t bitmap_size;
    uint8_t *requested_bitmap;
    uint8_t *completed_bitmap;
    uint32_t *request_owner;
    size_t request_owner_capacity;
    size_t next_peer_cursor; /* Round-robin peer selection cursor. */
} ps5tc_request_scheduler;

typedef struct ps5tc_block_request {
    size_t peer_index;
    uint32_t piece_index;
    uint32_t begin;
    uint32_t length;
} ps5tc_block_request;

/*
 * The caller owns both bitmaps and must keep them alive for the scheduler.
 * piece_count must equal ceil(total_length / piece_length). block_size must
 * be in [1, PS5TC_PIECE_BLOCK_MAX]. Bitmaps use MSB-first bit numbering.
 */
int ps5tc_request_scheduler_init(ps5tc_request_scheduler *scheduler,
                                 uint32_t piece_count,
                                 uint64_t piece_length,
                                 uint64_t total_length,
                                 uint32_t block_size,
                                 uint8_t *requested_bitmap,
                                 uint8_t *completed_bitmap,
                                 size_t bitmap_capacity);

/* Optional caller-owned array with one uint32_t owner per block slot.
 * UINT32_MAX means no owner. Must be configured before scheduling requests.
 */
int ps5tc_request_scheduler_set_owner_storage(
    ps5tc_request_scheduler *scheduler, uint32_t *owners, size_t capacity);

/* Releases all outstanding requests assigned to peer_index; completed blocks
 * are unaffected. Returns the number released, or -1 on invalid state.
 */
int ps5tc_request_scheduler_release_peer(ps5tc_request_scheduler *scheduler,
                                         size_t peer_index);

/*
 * Selects an unchoked peer and a missing block. Pieces are selected rarest
 * first among pieces advertised by at least one unchoked peer. Ties use the
 * lowest piece index. A selected block is marked requested before returning.
 * local_have_bitmap is the caller's verified-piece bitmap (MSB-first).
 * Returns 1 when a request is produced, 0 when none is currently available,
 * and -1 for invalid arguments or incompatible peer state.
 */
int ps5tc_request_scheduler_next(ps5tc_request_scheduler *scheduler,
                                 const ps5tc_peer_session *peers,
                                 size_t peer_count,
                                 const uint8_t *local_have_bitmap,
                                 size_t local_have_capacity,
                                 ps5tc_block_request *out);

/* Releases an outstanding request, e.g. after peer disconnect or timeout. */
int ps5tc_request_scheduler_release(ps5tc_request_scheduler *scheduler,
                                    uint32_t piece_index, uint32_t begin,
                                    uint32_t length);

/* Returns 1 if the exact block is outstanding, 0 otherwise, -1 on error. */
int ps5tc_request_scheduler_is_requested(
    const ps5tc_request_scheduler *scheduler, uint32_t piece_index,
    uint32_t begin, uint32_t length);

/* Returns 1 only when the outstanding block belongs to peer_index. */
int ps5tc_request_scheduler_is_requested_by_peer(
    const ps5tc_request_scheduler *scheduler, size_t peer_index,
    uint32_t piece_index, uint32_t begin, uint32_t length);

/* Marks a previously requested block as received. */
int ps5tc_request_scheduler_mark_received(ps5tc_request_scheduler *scheduler,
                                          uint32_t piece_index,
                                          uint32_t begin, uint32_t length);

/* Returns 1 if all blocks for the piece arrived, 0 otherwise, -1 on error. */
int ps5tc_request_scheduler_piece_complete(
    const ps5tc_request_scheduler *scheduler, uint32_t piece_index);

/* Clears received/requested block state for a piece after hash failure. */
int ps5tc_request_scheduler_reset_piece(ps5tc_request_scheduler *scheduler,
                                        uint32_t piece_index);

#ifdef __cplusplus
}
#endif
#endif
