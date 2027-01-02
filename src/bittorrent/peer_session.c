#include "peer_session.h"

#include <string.h>

static uint32_t read_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static int bit_is_set(const uint8_t *bits, uint32_t index) {
    return (bits[index / 8] & (uint8_t)(0x80u >> (index % 8))) != 0;
}
static void bit_set(uint8_t *bits, uint32_t index) {
    bits[index / 8] |= (uint8_t)(0x80u >> (index % 8));
}

int ps5tc_peer_session_init(ps5tc_peer_session *s, uint32_t count,
                            uint8_t *bitmap, size_t capacity) {
    size_t needed = ((size_t)count + 7u) / 8u;
    if (!s || (needed && !bitmap) || capacity < needed) return -1;
    if (needed) memset(bitmap, 0, needed);
    s->piece_bitmap = bitmap;
    s->piece_bitmap_size = needed;
    s->piece_count = count;
    s->peer_choking = 1;
    s->peer_interested = 0;
    s->local_choking = 1;
    s->local_interested = 0;
    s->bitfield_received = 0;
    return 0;
}

int ps5tc_peer_session_has_piece(const ps5tc_peer_session *s, uint32_t index) {
    if (!s || index >= s->piece_count || !s->piece_bitmap) return 0;
    return bit_is_set(s->piece_bitmap, index);
}

int ps5tc_peer_session_set_local_interest(ps5tc_peer_session *s, int interested) {
    if (!s) return -1;
    s->local_interested = interested != 0;
    return 0;
}
int ps5tc_peer_session_set_local_choking(ps5tc_peer_session *s, int choking) {
    if (!s) return -1;
    s->local_choking = choking != 0;
    return 0;
}

int ps5tc_peer_session_apply(ps5tc_peer_session *s,
                             const ps5tc_peer_message_view *m,
                             ps5tc_peer_event *e) {
    uint32_t index, begin, length;
    size_t expected;
    if (!s || !m || !e) return -1;
    memset(e, 0, sizeof(*e));
    if (m->keep_alive) return 0;
    if (m->payload_size && !m->payload) return -1;

    switch (m->id) {
    case PS5TC_PEER_CHOKE:
        s->peer_choking = 1; e->type = PS5TC_PEER_EVENT_STATE_CHANGED; return 0;
    case PS5TC_PEER_UNCHOKE:
        s->peer_choking = 0; e->type = PS5TC_PEER_EVENT_STATE_CHANGED; return 0;
    case PS5TC_PEER_INTERESTED:
        s->peer_interested = 1; e->type = PS5TC_PEER_EVENT_STATE_CHANGED; return 0;
    case PS5TC_PEER_NOT_INTERESTED:
        s->peer_interested = 0; e->type = PS5TC_PEER_EVENT_STATE_CHANGED; return 0;
    case PS5TC_PEER_HAVE:
        if (m->payload_size != 4) return -1;
        index = read_u32(m->payload);
        if (index >= s->piece_count) return -1;
        bit_set(s->piece_bitmap, index);
        e->type = PS5TC_PEER_EVENT_HAVE; e->piece_index = index; return 0;
    case PS5TC_PEER_BITFIELD:
        expected = s->piece_bitmap_size;
        if (s->bitfield_received || m->payload_size != expected) return -1;
        if (expected && (s->piece_count % 8u) != 0) {
            uint8_t unused_mask = (uint8_t)((1u << (8u - (s->piece_count % 8u))) - 1u);
            if ((m->payload[expected - 1] & unused_mask) != 0) return -1;
        }
        if (expected) memcpy(s->piece_bitmap, m->payload, expected);
        s->bitfield_received = 1;
        e->type = PS5TC_PEER_EVENT_BITFIELD; return 0;
    case PS5TC_PEER_REQUEST:
    case PS5TC_PEER_CANCEL:
        if (m->payload_size != 12) return -1;
        index = read_u32(m->payload);
        begin = read_u32(m->payload + 4);
        length = read_u32(m->payload + 8);
        if (index >= s->piece_count || length == 0 || length > 16384) return -1;
        e->type = m->id == PS5TC_PEER_REQUEST ?
            PS5TC_PEER_EVENT_REQUEST : PS5TC_PEER_EVENT_CANCEL;
        e->piece_index = index; e->begin = begin; e->block_length = length;
        return 0;
    case PS5TC_PEER_EXTENDED:
        if (m->payload_size < 1) return -1;
        e->type = PS5TC_PEER_EVENT_EXTENDED;
        e->extension_id = m->payload[0];
        e->extension_payload = m->payload + 1;
        e->extension_payload_size = m->payload_size - 1u;
        return 0;
    case PS5TC_PEER_PIECE:
        if (m->payload_size < 9) return -1;
        index = read_u32(m->payload);
        begin = read_u32(m->payload + 4);
        if (index >= s->piece_count) return -1;
        e->type = PS5TC_PEER_EVENT_PIECE;
        e->piece_index = index; e->begin = begin;
        e->block_data = m->payload + 8;
        e->block_length = m->payload_size - 8;
        return 0;
    default:
        return -1;
    }
}
