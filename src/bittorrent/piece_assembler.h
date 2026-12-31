#ifndef PS5TC_PIECE_ASSEMBLER_H
#define PS5TC_PIECE_ASSEMBLER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PIECE_BLOCK_MAX 16384U

typedef struct ps5tc_piece_assembler {
    uint8_t *buffer;
    size_t piece_size;
    size_t block_size;
    uint8_t *received_bitmap;
    size_t bitmap_size;
    size_t block_count;
    size_t received_count;
    const uint8_t *expected_hash;
} ps5tc_piece_assembler;

/*
 * Initializes an assembler for one piece. The caller owns and must keep all
 * supplied buffers and expected_hash alive until the assembler is discarded.
 * piece_size is the actual size of this piece (the final torrent piece may be
 * shorter than the metainfo piece length).
 */
int ps5tc_piece_assembler_init(ps5tc_piece_assembler *assembler,
                               uint8_t *piece_buffer, size_t piece_capacity,
                               uint8_t *received_bitmap, size_t bitmap_capacity,
                               size_t piece_size, size_t block_size,
                               const uint8_t expected_hash[20]);

/*
 * Adds one exact block. Returns 0 while incomplete, 1 when the complete piece
 * passes SHA-1, -1 for invalid/duplicate input, and -2 on hash mismatch.
 * A hash mismatch resets the received-block bitmap so the piece can be retried.
 */
int ps5tc_piece_assembler_add_block(ps5tc_piece_assembler *assembler,
                                    uint32_t begin,
                                    const uint8_t *data, uint32_t length);

#ifdef __cplusplus
}
#endif
#endif
