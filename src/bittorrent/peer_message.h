#ifndef PS5TC_PEER_MESSAGE_H
#define PS5TC_PEER_MESSAGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PEER_MESSAGE_HEADER_SIZE 4
#define PS5TC_PEER_MESSAGE_MAX_SIZE (1024u * 1024u)

typedef enum ps5tc_peer_message_id {
    PS5TC_PEER_CHOKE = 0,
    PS5TC_PEER_UNCHOKE = 1,
    PS5TC_PEER_INTERESTED = 2,
    PS5TC_PEER_NOT_INTERESTED = 3,
    PS5TC_PEER_HAVE = 4,
    PS5TC_PEER_BITFIELD = 5,
    PS5TC_PEER_REQUEST = 6,
    PS5TC_PEER_PIECE = 7,
    PS5TC_PEER_CANCEL = 8,
    PS5TC_PEER_EXTENDED = 20
} ps5tc_peer_message_id;

typedef struct ps5tc_peer_message_view {
    int keep_alive;
    uint8_t id;
    const uint8_t *payload;
    uint32_t payload_size;
} ps5tc_peer_message_view;

/* Parses one complete length-prefixed peer-wire message; no input is copied. */
int ps5tc_peer_message_parse(const uint8_t *data, size_t size,
                             ps5tc_peer_message_view *out);

/* Encodes common control messages and fixed-width HAVE/REQUEST/CANCEL messages. */
/* Encodes BEP 10 extension messages: length, id=20, extension id, payload. */
int ps5tc_peer_message_encode_extended(uint8_t extension_id,
                                       const uint8_t *payload,
                                       size_t payload_size,
                                       uint8_t *out, size_t capacity,
                                       size_t *written);
int ps5tc_peer_message_encode_control(uint8_t id, uint8_t *out,
                                      size_t capacity, size_t *written);
int ps5tc_peer_message_encode_have(uint8_t id, uint32_t piece_index,
                                   uint8_t *out, size_t capacity,
                                   size_t *written);
int ps5tc_peer_message_encode_request(uint8_t id, uint32_t piece_index,
                                      uint32_t begin, uint32_t length,
                                      uint8_t *out, size_t capacity,
                                      size_t *written);

#ifdef __cplusplus
}
#endif
#endif
