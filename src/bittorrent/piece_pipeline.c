#include "piece_pipeline.h"

#include <string.h>

static int local_piece_is_set(const uint8_t *bitmap, uint32_t piece)
{
    return (bitmap[piece / 8U] & (uint8_t)(0x80U >> (piece % 8U))) != 0;
}

static void local_piece_set(uint8_t *bitmap, uint32_t piece)
{
    bitmap[piece / 8U] |= (uint8_t)(0x80U >> (piece % 8U));
}

int ps5tc_piece_pipeline_init(ps5tc_piece_pipeline *p,
                              ps5tc_request_scheduler *scheduler,
                              ps5tc_piece_assembler *assembler,
                              uint32_t piece_index,
                              const ps5tc_storage_file *files,
                              size_t file_count,
                              uint8_t *local_have_bitmap,
                              size_t local_have_capacity,
                              ps5tc_storage_write_at_fn write_at,
                              void *write_context)
{
    uint64_t piece_offset;
    uint64_t piece_size;
    size_t needed_have;

    if (p == NULL || scheduler == NULL || assembler == NULL ||
        files == NULL || file_count == 0 || local_have_bitmap == NULL ||
        write_at == NULL || piece_index >= scheduler->piece_count ||
        scheduler->piece_length == 0 || assembler->buffer == NULL ||
        assembler->piece_size == 0) {
        return -1;
    }
    needed_have = ((size_t)scheduler->piece_count + 7U) / 8U;
    if (local_have_capacity < needed_have) {
        return -1;
    }
    piece_offset = (uint64_t)piece_index * scheduler->piece_length;
    if (piece_offset >= scheduler->total_length) {
        return -1;
    }
    piece_size = scheduler->total_length - piece_offset;
    if (piece_size > scheduler->piece_length) {
        piece_size = scheduler->piece_length;
    }
    if (piece_size != assembler->piece_size ||
        assembler->block_size != scheduler->block_size ||
        assembler->expected_hash == NULL ||
        local_piece_is_set(local_have_bitmap, piece_index)) {
        return -1;
    }

    memset(p, 0, sizeof(*p));
    p->scheduler = scheduler;
    p->assembler = assembler;
    p->files = files;
    p->file_count = file_count;
    p->local_have_bitmap = local_have_bitmap;
    p->local_have_capacity = local_have_capacity;
    p->write_at = write_at;
    p->write_context = write_context;
    p->piece_index = piece_index;
    return 0;
}

int ps5tc_piece_pipeline_accept_block(ps5tc_piece_pipeline *p,
                                      uint32_t begin,
                                      const uint8_t *data, uint32_t length)
{
    int result;

    if (p == NULL || p->scheduler == NULL || p->assembler == NULL ||
        p->verified || data == NULL ||
        ps5tc_request_scheduler_is_requested(p->scheduler, p->piece_index,
                                             begin, length) != 1) {
        return -1;
    }

    result = ps5tc_piece_assembler_add_block(p->assembler, begin, data, length);
    if (result == -1) {
        return -1;
    }
    if (result == -2) {
        if (ps5tc_request_scheduler_reset_piece(p->scheduler,
                                                p->piece_index) != 0) {
            return -1;
        }
        return -2;
    }
    if (ps5tc_request_scheduler_mark_received(p->scheduler, p->piece_index,
                                              begin, length) != 0) {
        return -1;
    }
    if (result == 1) {
        if (ps5tc_request_scheduler_piece_complete(p->scheduler,
                                                   p->piece_index) != 1) {
            return -1;
        }
        p->verified = 1;
        return 1;
    }
    return 0;
}


int ps5tc_piece_pipeline_peer_callback(void *context, uint32_t piece_index,
                                       uint32_t begin, const uint8_t *data,
                                       uint32_t length)
{
    ps5tc_piece_pipeline_group *group =
        (ps5tc_piece_pipeline_group *)context;
    ps5tc_piece_pipeline *pipeline;
    int result;

    if (group == NULL || group->pipelines == NULL ||
        piece_index >= group->pipeline_count) {
        return -1;
    }
    pipeline = group->pipelines[piece_index];
    if (pipeline == NULL || pipeline->piece_index != piece_index ||
        pipeline->verified) {
        return -1;
    }

    result = ps5tc_piece_pipeline_accept_block(pipeline, begin, data, length);
    if (result == -2) {
        /* Bad piece hash: the assembler and scheduler have been reset. */
        return 0;
    }
    if (result < 0) {
        return -1;
    }
    if (result == 1 && ps5tc_piece_pipeline_commit(pipeline) != 0) {
        /* Keep verified bytes in memory; the caller can retry commit. */
        return 1;
    }
    return 0;
}


int ps5tc_piece_pipeline_group_retry_commits(
    ps5tc_piece_pipeline_group *group,
    size_t *committed_count, size_t *pending_count)
{
    size_t i;
    size_t committed = 0;
    size_t pending = 0;

    if (group == NULL || group->pipelines == NULL ||
        committed_count == NULL || pending_count == NULL) {
        return -1;
    }
    for (i = 0; i < group->pipeline_count; ++i) {
        ps5tc_piece_pipeline *pipeline = group->pipelines[i];
        if (pipeline != NULL && pipeline->verified) {
            if (ps5tc_piece_pipeline_commit(pipeline) == 0) {
                ++committed;
            } else {
                ++pending;
            }
        }
    }
    *committed_count = committed;
    *pending_count = pending;
    return pending == 0 ? 0 : 1;
}

int ps5tc_piece_pipeline_commit(ps5tc_piece_pipeline *p)
{
    uint64_t piece_offset;
    if (p == NULL || !p->verified || p->scheduler == NULL ||
        p->assembler == NULL || p->write_at == NULL ||
        ps5tc_request_scheduler_piece_complete(p->scheduler,
                                               p->piece_index) != 1) {
        return -1;
    }
    piece_offset = (uint64_t)p->piece_index * p->scheduler->piece_length;
    if (ps5tc_storage_write_range(p->files, p->file_count, piece_offset,
                                  p->assembler->buffer,
                                  p->assembler->piece_size, p->write_at,
                                  p->write_context) != 0) {
        return -1;
    }
    local_piece_set(p->local_have_bitmap, p->piece_index);
    p->verified = 0;
    return 0;
}
