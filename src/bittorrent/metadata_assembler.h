#ifndef PS5TC_METADATA_ASSEMBLER_H
#define PS5TC_METADATA_ASSEMBLER_H

#include <stddef.h>
#include <stdint.h>
#include "peer_extension.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_METADATA_MAX_BLOCKS (PS5TC_PEER_METADATA_MAX_SIZE / PS5TC_PEER_METADATA_BLOCK_SIZE)
#define PS5TC_METADATA_BITMAP_SIZE ((PS5TC_METADATA_MAX_BLOCKS + 7u) / 8u)

typedef struct ps5tc_metadata_assembler {
    uint8_t *buffer;
    size_t capacity;
    uint8_t *received_bitmap;
    size_t bitmap_capacity;
    uint8_t expected_hash[20];
    uint32_t metadata_size;
    uint32_t block_count;
    uint32_t received_count;
} ps5tc_metadata_assembler;

/* Caller owns buffer and bitmap; bitmap needs PS5TC_METADATA_BITMAP_SIZE bytes. */
int ps5tc_metadata_assembler_init(ps5tc_metadata_assembler *assembler,
                                  uint8_t *buffer, size_t buffer_capacity,
                                  uint8_t *bitmap, size_t bitmap_capacity,
                                  uint32_t metadata_size,
                                  const uint8_t expected_hash[20]);

/* Adds one validated metadata block. Returns 0 new, 1 identical duplicate, -1 invalid/conflicting. */
int ps5tc_metadata_assembler_add(ps5tc_metadata_assembler *assembler,
                                 uint32_t piece, const uint8_t *data,
                                 size_t size);

/* Returns 0 only when all blocks exist and SHA-1 matches expected_hash. */
int ps5tc_metadata_assembler_verify(const ps5tc_metadata_assembler *assembler);

/* Wraps the verified info dictionary in a minimal .torrent file and validates it. */
int ps5tc_metadata_assembler_build_torrent(
    const ps5tc_metadata_assembler *assembler, uint8_t *out,
    size_t capacity, size_t *written);

#ifdef __cplusplus
}
#endif
#endif
