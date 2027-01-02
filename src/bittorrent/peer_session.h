#ifndef PS5TC_PEER_SESSION_H
#define PS5TC_PEER_SESSION_H

#include "peer_message.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_peer_session {
    uint8_t *piece_bitmap;
    size_t piece_bitmap_size;
    uint32_t piece_count;
    int peer_choking;
    int peer_interested;
    int local_choking;
    int local_interested;
    int bitfield_received;
} ps5tc_peer_session;

typedef enum ps5tc_peer_event_type {
    PS5TC_PEER_EVENT_NONE = 0,
    PS5TC_PEER_EVENT_STATE_CHANGED,
    PS5TC_PEER_EVENT_HAVE,
    PS5TC_PEER_EVENT_BITFIELD,
    PS5TC_PEER_EVENT_PIECE,
    PS5TC_PEER_EVENT_REQUEST,
    PS5TC_PEER_EVENT_CANCEL,
    PS5TC_PEER_EVENT_EXTENDED
} ps5tc_peer_event_type;

typedef struct ps5tc_peer_event {
    ps5tc_peer_event_type type;
    uint32_t piece_index;
    uint32_t begin;
    uint32_t block_length;
    const uint8_t *block_data;
    uint8_t extension_id;
    const uint8_t *extension_payload;
    size_t extension_payload_size;
} ps5tc_peer_event;

/* Caller owns bitmap storage; bits are MSB-first as specified by BitTorrent. */
int ps5tc_peer_session_init(ps5tc_peer_session *session, uint32_t piece_count,
                            uint8_t *bitmap, size_t bitmap_capacity);

/* Applies one already-framed message. Returns -1 for malformed/out-of-range data. */
int ps5tc_peer_session_apply(ps5tc_peer_session *session,
                             const ps5tc_peer_message_view *message,
                             ps5tc_peer_event *event);

int ps5tc_peer_session_has_piece(const ps5tc_peer_session *session,
                                 uint32_t piece_index);
int ps5tc_peer_session_set_local_interest(ps5tc_peer_session *session,
                                          int interested);
int ps5tc_peer_session_set_local_choking(ps5tc_peer_session *session,
                                         int choking);

#ifdef __cplusplus
}
#endif
#endif
