#include "metadata_assembler.h"
#include "metainfo.h"

#include <string.h>

int ps5tc_metadata_assembler_init(ps5tc_metadata_assembler *a,
                                  uint8_t *buffer, size_t capacity,
                                  uint8_t *bitmap, size_t bitmap_capacity,
                                  uint32_t metadata_size,
                                  const uint8_t expected_hash[20]) {
    uint32_t blocks;
    size_t bitmap_size;
    if (!a || !buffer || !bitmap || !expected_hash || metadata_size == 0 ||
        metadata_size > PS5TC_PEER_METADATA_MAX_SIZE ||
        capacity < metadata_size) return -1;
    blocks = (metadata_size + PS5TC_PEER_METADATA_BLOCK_SIZE - 1u) /
             PS5TC_PEER_METADATA_BLOCK_SIZE;
    bitmap_size = (blocks + 7u) / 8u;
    if (bitmap_capacity < bitmap_size) return -1;
    memset(bitmap, 0, bitmap_size);
    a->buffer = buffer;
    a->capacity = capacity;
    a->received_bitmap = bitmap;
    a->bitmap_capacity = bitmap_capacity;
    memcpy(a->expected_hash, expected_hash, 20);
    a->metadata_size = metadata_size;
    a->block_count = blocks;
    a->received_count = 0;
    return 0;
}

int ps5tc_metadata_assembler_add(ps5tc_metadata_assembler *a,
                                 uint32_t piece, const uint8_t *data,
                                 size_t size) {
    size_t offset, expected;
    uint8_t mask;
    if (!a || !a->buffer || !a->received_bitmap || !data ||
        piece >= a->block_count) return -1;
    offset = (size_t)piece * PS5TC_PEER_METADATA_BLOCK_SIZE;
    expected = a->metadata_size - offset;
    if (expected > PS5TC_PEER_METADATA_BLOCK_SIZE)
        expected = PS5TC_PEER_METADATA_BLOCK_SIZE;
    if (size != expected) return -1;
    mask = (uint8_t)(1u << (piece & 7u));
    if (a->received_bitmap[piece >> 3] & mask)
        return memcmp(a->buffer + offset, data, size) == 0 ? 1 : -1;
    memcpy(a->buffer + offset, data, size);
    a->received_bitmap[piece >> 3] |= mask;
    ++a->received_count;
    return 0;
}

int ps5tc_metadata_assembler_verify(const ps5tc_metadata_assembler *a) {
    uint8_t digest[20];
    if (!a || !a->buffer || a->received_count != a->block_count ||
        a->capacity < a->metadata_size) return -1;
    ps5tc_sha1_digest(a->buffer, a->metadata_size, digest);
    return memcmp(digest, a->expected_hash, sizeof(digest)) == 0 ? 0 : -1;
}

int ps5tc_metadata_assembler_build_torrent(const ps5tc_metadata_assembler *a,
                                           uint8_t *out, size_t capacity,
                                           size_t *written) {
    static const uint8_t prefix[] = "d4:info";
    ps5tc_metainfo parsed;
    size_t total;
    if (!a || !out || !written || ps5tc_metadata_assembler_verify(a) != 0)
        return -1;
    if (a->metadata_size > SIZE_MAX - (sizeof(prefix) - 1u) - 1u)
        return -1;
    total = (sizeof(prefix) - 1u) + a->metadata_size + 1u;
    if (capacity < total) return -1;
    memcpy(out, prefix, sizeof(prefix) - 1u);
    memcpy(out + sizeof(prefix) - 1u, a->buffer, a->metadata_size);
    out[total - 1u] = 'e';
    if (ps5tc_metainfo_parse(out, total, &parsed) != 0 ||
        memcmp(parsed.info_hash, a->expected_hash, sizeof(a->expected_hash)) != 0)
        return -1;
    *written = total;
    return 0;
}
