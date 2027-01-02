#include "request_scheduler.h"
#include "piece_assembler.h"

#include <string.h>
#include <limits.h>

static int bit_get(const uint8_t *bitmap, size_t index)
{
    return (bitmap[index / 8U] & (uint8_t)(0x80U >> (index % 8U))) != 0;
}

static void bit_set(uint8_t *bitmap, size_t index)
{
    bitmap[index / 8U] |= (uint8_t)(0x80U >> (index % 8U));
}

static void bit_clear(uint8_t *bitmap, size_t index)
{
    bitmap[index / 8U] &= (uint8_t)~(uint8_t)(0x80U >> (index % 8U));
}

static int piece_size_for(const ps5tc_request_scheduler *s,
                          uint32_t piece_index, uint64_t *out_size)
{
    uint64_t offset;
    uint64_t remaining;

    if (s == NULL || out_size == NULL || piece_index >= s->piece_count ||
        s->piece_length == 0) {
        return -1;
    }
    offset = (uint64_t)piece_index * s->piece_length;
    if (offset >= s->total_length) {
        return -1;
    }
    remaining = s->total_length - offset;
    *out_size = remaining < s->piece_length ? remaining : s->piece_length;
    return 0;
}

static int block_slot(const ps5tc_request_scheduler *s, uint32_t piece_index,
                      uint32_t begin, uint32_t length, size_t *out_slot)
{
    uint64_t piece_size;
    uint32_t block_index;
    uint64_t expected;

    if (s == NULL || out_slot == NULL || s->block_size == 0 ||
        s->requested_bitmap == NULL || s->completed_bitmap == NULL ||
        piece_size_for(s, piece_index, &piece_size) != 0 ||
        begin % s->block_size != 0 || (uint64_t)begin >= piece_size) {
        return -1;
    }
    block_index = begin / s->block_size;
    expected = piece_size - begin;
    if (expected > s->block_size) {
        expected = s->block_size;
    }
    if (length == 0 || length != expected ||
        block_index >= s->blocks_per_piece) {
        return -1;
    }
    *out_slot = (size_t)piece_index * s->blocks_per_piece + block_index;
    return 0;
}

int ps5tc_request_scheduler_init(ps5tc_request_scheduler *s,
                                 uint32_t piece_count,
                                 uint64_t piece_length,
                                 uint64_t total_length,
                                 uint32_t block_size,
                                 uint8_t *requested_bitmap,
                                 uint8_t *completed_bitmap,
                                 size_t bitmap_capacity)
{
    uint64_t expected_pieces;
    uint64_t blocks;
    uint64_t slots;
    size_t needed;

    if (s == NULL || piece_count == 0 || piece_length == 0 ||
        total_length == 0 || block_size == 0 ||
        block_size > PS5TC_PIECE_BLOCK_MAX ||
        requested_bitmap == NULL || completed_bitmap == NULL ||
        requested_bitmap == completed_bitmap) {
        return -1;
    }
    expected_pieces = total_length / piece_length;
    if (total_length % piece_length != 0) {
        ++expected_pieces;
    }
    if (expected_pieces != piece_count) {
        return -1;
    }
    blocks = piece_length / block_size;
    if (piece_length % block_size != 0) {
        ++blocks;
    }
    if (blocks == 0 || blocks > UINT32_MAX ||
        (uint64_t)piece_count > UINT64_MAX / blocks) {
        return -1;
    }
    slots = (uint64_t)piece_count * blocks;
    if (slots > UINT64_MAX - 7U) {
        return -1;
    }
    {
        uint64_t needed64 = (slots + 7U) / 8U;
        if (needed64 > SIZE_MAX) {
            return -1;
        }
        needed = (size_t)needed64;
    }
    if (bitmap_capacity < needed) {
        return -1;
    }

    memset(requested_bitmap, 0, needed);
    memset(completed_bitmap, 0, needed);
    s->piece_count = piece_count;
    s->piece_length = piece_length;
    s->total_length = total_length;
    s->block_size = block_size;
    s->blocks_per_piece = (uint32_t)blocks;
    s->bitmap_size = needed;
    s->requested_bitmap = requested_bitmap;
    s->completed_bitmap = completed_bitmap;
    s->request_owner = NULL;
    s->request_owner_capacity = 0;
    s->next_peer_cursor = 0;
    return 0;
}

int ps5tc_request_scheduler_set_owner_storage(
    ps5tc_request_scheduler *s, uint32_t *owners, size_t capacity)
{
    size_t slots;
    if (s == NULL || owners == NULL || s->requested_bitmap == NULL ||
        s->blocks_per_piece == 0 ||
        (size_t)s->piece_count > SIZE_MAX / s->blocks_per_piece) {
        return -1;
    }
    slots = (size_t)s->piece_count * s->blocks_per_piece;
    if (capacity < slots) {
        return -1;
    }
    for (size_t i = 0; i < slots; ++i) {
        if (bit_get(s->requested_bitmap, i)) {
            return -1; /* Ownership cannot be attached retroactively. */
        }
    }
    for (size_t i = 0; i < slots; ++i) {
        owners[i] = UINT32_MAX;
    }
    s->request_owner = owners;
    s->request_owner_capacity = capacity;
    return 0;
}

int ps5tc_request_scheduler_release_peer(ps5tc_request_scheduler *s,
                                         size_t peer_index)
{
    size_t slots;
    int released = 0;
    if (s == NULL || s->requested_bitmap == NULL ||
        s->request_owner == NULL || s->blocks_per_piece == 0 ||
        peer_index > UINT32_MAX ||
        (size_t)s->piece_count > SIZE_MAX / s->blocks_per_piece) {
        return -1;
    }
    slots = (size_t)s->piece_count * s->blocks_per_piece;
    if (s->request_owner_capacity < slots) {
        return -1;
    }
    for (size_t i = 0; i < slots; ++i) {
        if (bit_get(s->requested_bitmap, i) &&
            s->request_owner[i] == (uint32_t)peer_index) {
            bit_clear(s->requested_bitmap, i);
            s->request_owner[i] = UINT32_MAX;
            ++released;
        }
    }
    return released;
}

int ps5tc_request_scheduler_next(ps5tc_request_scheduler *s,
                                 const ps5tc_peer_session *peers,
                                 size_t peer_count,
                                 const uint8_t *local_have_bitmap,
                                 size_t local_have_capacity,
                                 ps5tc_block_request *out)
{
    uint32_t piece;
    uint32_t selected_piece = 0;
    uint32_t selected_block = 0;
    size_t selected_peer = 0;
    size_t piece_bitmap_size;
    size_t best_availability = SIZE_MAX;
    int found = 0;

    if (s == NULL || peers == NULL || peer_count == 0 ||
        local_have_bitmap == NULL || out == NULL || peer_count > UINT32_MAX ||
        s->requested_bitmap == NULL || s->completed_bitmap == NULL) {
        return -1;
    }
    piece_bitmap_size = ((size_t)s->piece_count + 7U) / 8U;
    if (local_have_capacity < piece_bitmap_size) {
        return -1;
    }
    for (size_t p = 0; p < peer_count; ++p) {
        if (peers[p].piece_count != s->piece_count ||
            peers[p].piece_bitmap == NULL ||
            peers[p].piece_bitmap_size < piece_bitmap_size) {
            return -1;
        }
    }

    for (piece = 0; piece < s->piece_count; ++piece) {
        uint32_t block;
        uint32_t candidate_block = 0;
        size_t availability = 0;
        size_t peer_index = 0;
        int have_block = 0;

        if (bit_get(local_have_bitmap, piece)) {
            continue;
        }
        for (size_t offset = 0; offset < peer_count; ++offset) {
            size_t p = (s->next_peer_cursor + offset) % peer_count;
            if (!peers[p].peer_choking &&
                ps5tc_peer_session_has_piece(&peers[p], piece) == 1) {
                if (availability == 0) {
                    peer_index = p;
                }
                ++availability;
            }
        }
        if (availability == 0 || availability > best_availability) {
            continue;
        }
        for (block = 0; block < s->blocks_per_piece; ++block) {
            size_t slot = (size_t)piece * s->blocks_per_piece + block;
            uint64_t piece_size;
            uint64_t begin;
            if (piece_size_for(s, piece, &piece_size) != 0) {
                return -1;
            }
            begin = (uint64_t)block * s->block_size;
            if (begin >= piece_size) {
                break;
            }
            if (!bit_get(s->requested_bitmap, slot) &&
                !bit_get(s->completed_bitmap, slot)) {
                candidate_block = block;
                have_block = 1;
                break;
            }
        }
        if (!have_block) {
            continue;
        }
        if (!found || availability < best_availability) {
            found = 1;
            best_availability = availability;
            selected_piece = piece;
            selected_block = candidate_block;
            selected_peer = peer_index;
        }
    }
    if (!found) {
        return 0;
    }

    {
        uint64_t piece_size;
        uint64_t begin = (uint64_t)selected_block * s->block_size;
        uint64_t length;
        size_t slot = (size_t)selected_piece * s->blocks_per_piece +
                      selected_block;
        if (piece_size_for(s, selected_piece, &piece_size) != 0) {
            return -1;
        }
        length = piece_size - begin;
        if (length > s->block_size) {
            length = s->block_size;
        }
        bit_set(s->requested_bitmap, slot);
        if (s->request_owner != NULL) {
            if (s->request_owner_capacity <= slot) {
                bit_clear(s->requested_bitmap, slot);
                return -1;
            }
            s->request_owner[slot] = (uint32_t)selected_peer;
        }
        out->peer_index = selected_peer;
        s->next_peer_cursor = (selected_peer + 1U) % peer_count;
        out->piece_index = selected_piece;
        out->begin = (uint32_t)begin;
        out->length = (uint32_t)length;
    }
    return 1;
}

int ps5tc_request_scheduler_release(ps5tc_request_scheduler *s,
                                    uint32_t piece_index, uint32_t begin,
                                    uint32_t length)
{
    size_t slot;
    if (s == NULL || block_slot(s, piece_index, begin, length, &slot) != 0 ||
        !bit_get(s->requested_bitmap, slot)) {
        return -1;
    }
    bit_clear(s->requested_bitmap, slot);
    if (s->request_owner != NULL && slot < s->request_owner_capacity) {
        s->request_owner[slot] = UINT32_MAX;
    }
    return 0;
}

int ps5tc_request_scheduler_is_requested(
    const ps5tc_request_scheduler *s, uint32_t piece_index,
    uint32_t begin, uint32_t length)
{
    size_t slot;
    if (s == NULL || s->requested_bitmap == NULL ||
        block_slot(s, piece_index, begin, length, &slot) != 0) {
        return -1;
    }
    return bit_get(s->requested_bitmap, slot) ? 1 : 0;
}

int ps5tc_request_scheduler_is_requested_by_peer(
    const ps5tc_request_scheduler *s, size_t peer_index,
    uint32_t piece_index, uint32_t begin, uint32_t length)
{
    size_t slot;
    if (s == NULL || s->request_owner == NULL ||
        peer_index > UINT32_MAX ||
        block_slot(s, piece_index, begin, length, &slot) != 0 ||
        slot >= s->request_owner_capacity) {
        return -1;
    }
    return bit_get(s->requested_bitmap, slot) &&
           s->request_owner[slot] == (uint32_t)peer_index ? 1 : 0;
}

int ps5tc_request_scheduler_mark_received(ps5tc_request_scheduler *s,
                                          uint32_t piece_index,
                                          uint32_t begin, uint32_t length)
{
    size_t slot;
    if (s == NULL || block_slot(s, piece_index, begin, length, &slot) != 0 ||
        !bit_get(s->requested_bitmap, slot)) {
        return -1;
    }
    bit_clear(s->requested_bitmap, slot);
    if (s->request_owner != NULL && slot < s->request_owner_capacity) {
        s->request_owner[slot] = UINT32_MAX;
    }
    bit_set(s->completed_bitmap, slot);
    return 0;
}

int ps5tc_request_scheduler_piece_complete(
    const ps5tc_request_scheduler *s, uint32_t piece_index)
{
    uint64_t piece_size;
    uint32_t blocks;
    if (s == NULL || s->block_size == 0 || s->completed_bitmap == NULL ||
        piece_size_for(s, piece_index, &piece_size) != 0) {
        return -1;
    }
    blocks = (uint32_t)(piece_size / s->block_size +
                        (piece_size % s->block_size != 0));
    for (uint32_t block = 0; block < blocks; ++block) {
        size_t slot = (size_t)piece_index * s->blocks_per_piece + block;
        if (!bit_get(s->completed_bitmap, slot)) {
            return 0;
        }
    }
    return 1;
}

int ps5tc_request_scheduler_reset_piece(ps5tc_request_scheduler *s,
                                        uint32_t piece_index)
{
    uint64_t piece_size;
    uint32_t blocks;
    if (s == NULL || s->block_size == 0 || s->requested_bitmap == NULL ||
        s->completed_bitmap == NULL ||
        piece_size_for(s, piece_index, &piece_size) != 0) {
        return -1;
    }
    blocks = (uint32_t)(piece_size / s->block_size +
                        (piece_size % s->block_size != 0));
    for (uint32_t block = 0; block < blocks; ++block) {
        size_t slot = (size_t)piece_index * s->blocks_per_piece + block;
        bit_clear(s->requested_bitmap, slot);
        if (s->request_owner != NULL && slot < s->request_owner_capacity) {
            s->request_owner[slot] = UINT32_MAX;
        }
        bit_clear(s->completed_bitmap, slot);
    }
    return 0;
}
