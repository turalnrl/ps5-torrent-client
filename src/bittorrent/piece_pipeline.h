#ifndef PS5TC_PIECE_PIPELINE_H
#define PS5TC_PIECE_PIPELINE_H

#include "piece_assembler.h"
#include "request_scheduler.h"
#include "storage_write.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_piece_pipeline {
    ps5tc_request_scheduler *scheduler;
    ps5tc_piece_assembler *assembler;
    const ps5tc_storage_file *files;
    size_t file_count;
    uint8_t *local_have_bitmap;
    size_t local_have_capacity;
    ps5tc_storage_write_at_fn write_at;
    void *write_context;
    uint32_t piece_index;
    int verified;
} ps5tc_piece_pipeline;

/*
 * Binds one initialized piece assembler to the request scheduler and storage
 * callback. The caller owns all referenced objects/buffers for the pipeline
 * lifetime. The assembler must represent this piece's exact (possibly short)
 * size and expected SHA-1.
 */
int ps5tc_piece_pipeline_init(ps5tc_piece_pipeline *pipeline,
                              ps5tc_request_scheduler *scheduler,
                              ps5tc_piece_assembler *assembler,
                              uint32_t piece_index,
                              const ps5tc_storage_file *files,
                              size_t file_count,
                              uint8_t *local_have_bitmap,
                              size_t local_have_capacity,
                              ps5tc_storage_write_at_fn write_at,
                              void *write_context);

/*
 * Accepts a block only if it is currently outstanding in the scheduler.
 * Returns 0 while assembling, 1 when SHA-1 verified and ready to commit,
 * -2 on SHA-1 mismatch (scheduler state for this piece is reset), -1 on
 * invalid/unrequested input.
 */
int ps5tc_piece_pipeline_accept_block(ps5tc_piece_pipeline *pipeline,
                                      uint32_t begin,
                                      const uint8_t *data, uint32_t length);

/*
 * A caller-owned sparse, piece-indexed table. pipelines[i] points to an
 * initialized pipeline for piece i, or is NULL when that piece is not
 * currently active. This avoids allocating a full piece buffer for every
 * torrent piece. It can be installed as a coordinator's on_piece context.
 */
typedef struct ps5tc_piece_pipeline_group {
    ps5tc_piece_pipeline **pipelines;
    size_t pipeline_count;
} ps5tc_piece_pipeline_group;

/*
 * Peer-coordinator callback: routes a received block to its piece pipeline,
 * verifies the complete piece, and commits it through the configured storage
 * callback. Returns 0 for accepted/incomplete blocks, 1 when the piece is
 * verified but storage failed (retry commit via pipelines[piece].verified),
 * and -1 for invalid or unsolicited data. SHA-1 mismatch resets the piece
 * for another download and is not treated as a peer protocol error.
 */
int ps5tc_piece_pipeline_peer_callback(void *context, uint32_t piece_index,
                                       uint32_t begin, const uint8_t *data,
                                       uint32_t length);

/*
 * Retries commits for every active pipeline whose piece is already verified.
 * committed_count and pending_count are always initialized on valid input.
 * Returns 0 when all pending commits succeeded, 1 when some remain retryable,
 * and -1 for invalid arguments.
 */
int ps5tc_piece_pipeline_group_retry_commits(
    ps5tc_piece_pipeline_group *group,
    size_t *committed_count, size_t *pending_count);

/*
 * Persists the verified piece through the secure platform callback and only
 * then marks it present in local_have_bitmap. Returns 0 on success, -1 on
 * invalid state or storage failure. On storage failure, verified data remains
 * available so the caller can retry this commit.
 */
int ps5tc_piece_pipeline_commit(ps5tc_piece_pipeline *pipeline);

#ifdef __cplusplus
}
#endif
#endif
