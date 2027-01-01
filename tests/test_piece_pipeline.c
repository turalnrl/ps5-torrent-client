#include "piece_pipeline.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct memory_files {
    uint8_t first[1];
    uint8_t second[2];
    int fail_next;
} memory_files;

static int write_memory(void *context, const char *path, uint64_t offset,
                        const uint8_t *data, size_t length)
{
    memory_files *m = (memory_files *)context;
    uint8_t *target;
    if (m->fail_next) {
        m->fail_next = 0;
        return -1;
    }
    size_t capacity;
    if (strcmp(path, "first.bin") == 0) {
        target = m->first;
        capacity = sizeof(m->first);
    } else if (strcmp(path, "second.bin") == 0) {
        target = m->second;
        capacity = sizeof(m->second);
    } else {
        return -1;
    }
    if (offset > capacity || length > capacity - (size_t)offset) {
        return -1;
    }
    memcpy(target + (size_t)offset, data, length);
    return 0;
}

static void set_piece(uint8_t *bitmap)
{
    bitmap[0] |= 0x80U;
}

int main(void)
{
    static const uint8_t expected_hash[20] = {
        0xa9,0x99,0x3e,0x36,0x47,0x06,0x81,0x6a,0xba,0x3e,
        0x25,0x71,0x78,0x50,0xc2,0x6c,0x9c,0xd0,0xd8,0x9d
    };
    static const uint8_t first_block[2] = {'a','b'};
    static const uint8_t final_block[1] = {'c'};
    ps5tc_peer_session peer;
    ps5tc_request_scheduler scheduler;
    ps5tc_piece_assembler assembler;
    ps5tc_piece_pipeline pipeline;
    ps5tc_piece_pipeline_group pipeline_group;
    ps5tc_piece_pipeline *pipeline_slots[1];
    ps5tc_storage_file files[2] = {
        {"first.bin", 1}, {"second.bin", 2}
    };
    ps5tc_block_request request;
    uint8_t peer_bitmap[1] = {0};
    uint8_t local_have[1] = {0};
    uint8_t requested[1] = {0};
    uint8_t completed[1] = {0};
    uint8_t piece_buffer[3] = {0};
    uint8_t assembler_bitmap[1] = {0};
    memory_files output = {{0}, {0}, 1};
    size_t committed_count = 0;
    size_t pending_count = 0;

    assert(ps5tc_peer_session_init(&peer, 1, peer_bitmap,
                                   sizeof(peer_bitmap)) == 0);
    set_piece(peer_bitmap);
    peer.peer_choking = 0;
    assert(ps5tc_request_scheduler_init(&scheduler, 1, 3, 3, 2,
                                        requested, completed,
                                        sizeof(requested)) == 0);
    assert(ps5tc_piece_assembler_init(&assembler, piece_buffer,
                                      sizeof(piece_buffer), assembler_bitmap,
                                      sizeof(assembler_bitmap), 3, 2,
                                      expected_hash) == 0);
    assert(ps5tc_piece_pipeline_init(&pipeline, &scheduler, &assembler, 0,
                                     files, 2, local_have,
                                     sizeof(local_have), write_memory,
                                     &output) == 0);
    pipeline_slots[0] = &pipeline;
    pipeline_group.pipelines = pipeline_slots;
    pipeline_group.pipeline_count = 1;

    assert(ps5tc_piece_pipeline_peer_callback(&pipeline_group, 0, 0,
                                               first_block, 2) == -1);
    assert(ps5tc_request_scheduler_next(&scheduler, &peer, 1, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.begin == 0 && request.length == 2);
    assert(ps5tc_piece_pipeline_peer_callback(&pipeline_group, 0,
        request.begin, first_block, request.length) == 0);
    assert(ps5tc_request_scheduler_next(&scheduler, &peer, 1, local_have,
                                        sizeof(local_have), &request) == 1);
    assert(request.begin == 2 && request.length == 1);
    /* Storage fails once: callback retains verified data for commit retry. */
    assert(ps5tc_piece_pipeline_peer_callback(&pipeline_group, 0,
        request.begin, final_block, request.length) == 1);
    assert(pipeline.verified == 1);
    assert(local_have[0] == 0);
    /* Retry the verified write through the active-pipeline group. */
    assert(ps5tc_piece_pipeline_group_retry_commits(&pipeline_group,
        &committed_count, &pending_count) == 0);
    assert(committed_count == 1 && pending_count == 0);
    assert(local_have[0] == 0x80U);
    assert(output.first[0] == 'a');
    assert(output.second[0] == 'b' && output.second[1] == 'c');

    puts("piece pipeline tests passed");
    return 0;
}
