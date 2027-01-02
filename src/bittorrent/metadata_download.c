#include "metadata_download.h"

#include <string.h>

int ps5tc_metadata_download_init(ps5tc_metadata_download *d,
                                 ps5tc_metadata_assembler *a,
                                 uint32_t max_attempts,
                                 uint32_t timeout_ms) {
    if (!d || !a || a->block_count == 0 ||
        a->block_count > PS5TC_METADATA_MAX_BLOCKS ||
        max_attempts == 0 || max_attempts > UINT8_MAX || timeout_ms == 0)
        return -1;
    memset(d, 0, sizeof(*d));
    d->assembler = a;
    d->max_attempts = max_attempts;
    d->request_timeout_ms = timeout_ms;
    return 0;
}

int ps5tc_metadata_download_next(ps5tc_metadata_download *d,
                                 uint64_t now_ms, uint32_t *piece) {
    uint32_t scanned;
    if (!d || !d->assembler || !piece || d->failed) return -1;
    if (d->complete) return 0;
    for (scanned = 0; scanned < d->assembler->block_count; ++scanned) {
        uint32_t i = (d->next_piece + scanned) % d->assembler->block_count;
        uint64_t deadline;
        if (d->assembler->received_bitmap[i / 8u] & (uint8_t)(0x80u >> (i % 8u)))
            continue;
        if (d->rejected[i]) continue;
        if (d->in_flight[i] && now_ms < d->deadlines_ms[i]) continue;
        d->in_flight[i] = 0;
        if (d->attempts[i] >= d->max_attempts) {
            d->failed = 1;
            return -1;
        }
        ++d->attempts[i];
        deadline = now_ms > UINT64_MAX - d->request_timeout_ms
            ? UINT64_MAX : now_ms + d->request_timeout_ms;
        d->deadlines_ms[i] = deadline;
        d->in_flight[i] = 1;
        d->next_piece = (i + 1u) % d->assembler->block_count;
        *piece = i;
        return 1;
    }
    if (d->assembler->received_count == d->assembler->block_count) {
        if (ps5tc_metadata_assembler_verify(d->assembler) != 0) {
            d->failed = 1;
            return -1;
        }
        d->complete = 1;
        return 0;
    }
    /* All remaining blocks were explicitly rejected by this peer. */
    {
        uint32_t i;
        for (i = 0; i < d->assembler->block_count; ++i) {
            int received = (d->assembler->received_bitmap[i / 8u] &
                            (uint8_t)(0x80u >> (i % 8u))) != 0;
            if (!received && !d->rejected[i]) return 0;
        }
    }
    d->failed = 1;
    return -1;
}

int ps5tc_metadata_download_apply(ps5tc_metadata_download *d,
                                  const ps5tc_ut_metadata_message *m) {
    uint32_t piece;
    int added;
    if (!d || !d->assembler || !m || d->failed || d->complete ||
        m->piece >= d->assembler->block_count) return -1;
    piece = m->piece;
    if (d->attempts[piece] == 0) return -1;
    if (m->type == PS5TC_UT_METADATA_REJECT) {
        if (d->assembler->received_bitmap[piece / 8u] &
            (uint8_t)(0x80u >> (piece % 8u))) return -1;
        d->in_flight[piece] = 0;
        d->rejected[piece] = 1;
        return 0;
    }
    if (m->type != PS5TC_UT_METADATA_DATA || !m->block ||
        d->rejected[piece]) return -1;
    added = ps5tc_metadata_assembler_add(d->assembler, piece,
                                         m->block, m->block_size);
    if (added < 0) {
        d->failed = 1;
        return -1;
    }
    d->in_flight[piece] = 0;
    if (d->assembler->received_count == d->assembler->block_count) {
        if (ps5tc_metadata_assembler_verify(d->assembler) != 0) {
            d->failed = 1;
            return -1;
        }
        d->complete = 1;
    }
    return added;
}

uint32_t ps5tc_metadata_download_received(const ps5tc_metadata_download *d) {
    return d && d->assembler ? d->assembler->received_count : 0;
}
