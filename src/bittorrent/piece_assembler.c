#include "piece_assembler.h"
#include "metainfo.h"

#include <string.h>

static int bit_is_set(const uint8_t *bitmap, size_t index) {
    return (bitmap[index / 8U] & (uint8_t)(0x80U >> (index % 8U))) != 0;
}

static void bit_set(uint8_t *bitmap, size_t index) {
    bitmap[index / 8U] |= (uint8_t)(0x80U >> (index % 8U));
}

int ps5tc_piece_assembler_init(ps5tc_piece_assembler *a,
                               uint8_t *piece_buffer, size_t piece_capacity,
                               uint8_t *received_bitmap, size_t bitmap_capacity,
                               size_t piece_size, size_t block_size,
                               const uint8_t expected_hash[20]) {
    size_t blocks, bitmap_bytes;
    if (!a || !piece_buffer || !received_bitmap || !expected_hash ||
        piece_size == 0 || piece_size > piece_capacity ||
        block_size == 0 || block_size > PS5TC_PIECE_BLOCK_MAX) return -1;
    blocks = 1U + (piece_size - 1U) / block_size;
    bitmap_bytes = 1U + (blocks - 1U) / 8U;
    if (bitmap_bytes > bitmap_capacity) return -1;
    memset(received_bitmap, 0, bitmap_bytes);
    a->buffer = piece_buffer;
    a->piece_size = piece_size;
    a->block_size = block_size;
    a->received_bitmap = received_bitmap;
    a->bitmap_size = bitmap_bytes;
    a->block_count = blocks;
    a->received_count = 0;
    a->expected_hash = expected_hash;
    return 0;
}

int ps5tc_piece_assembler_add_block(ps5tc_piece_assembler *a,
                                    uint32_t begin,
                                    const uint8_t *data, uint32_t length) {
    size_t offset, block_index, expected_length;
    uint8_t digest[20];
    if (!a || !a->buffer || !a->received_bitmap || !a->expected_hash ||
        !data || length == 0) return -1;
    offset = (size_t)begin;
    if (offset >= a->piece_size || offset % a->block_size != 0) return -1;
    block_index = offset / a->block_size;
    if (block_index >= a->block_count || bit_is_set(a->received_bitmap, block_index)) return -1;
    expected_length = a->piece_size - offset;
    if (expected_length > a->block_size) expected_length = a->block_size;
    if ((size_t)length != expected_length) return -1;

    memcpy(a->buffer + offset, data, expected_length);
    bit_set(a->received_bitmap, block_index);
    ++a->received_count;
    if (a->received_count != a->block_count) return 0;

    ps5tc_sha1_digest(a->buffer, a->piece_size, digest);
    if (memcmp(digest, a->expected_hash, sizeof(digest)) != 0) {
        memset(a->received_bitmap, 0, a->bitmap_size);
        a->received_count = 0;
        return -2;
    }
    return 1;
}
