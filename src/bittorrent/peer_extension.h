#ifndef PS5TC_PEER_EXTENSION_H
#define PS5TC_PEER_EXTENSION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PEER_METADATA_MAX_SIZE (4u * 1024u * 1024u)
#define PS5TC_PEER_METADATA_BLOCK_SIZE 16384u

typedef struct ps5tc_peer_extension_handshake {
    uint8_t ut_metadata_id;
    uint32_t metadata_size;
} ps5tc_peer_extension_handshake;

typedef enum ps5tc_ut_metadata_type {
    PS5TC_UT_METADATA_REQUEST = 0,
    PS5TC_UT_METADATA_DATA = 1,
    PS5TC_UT_METADATA_REJECT = 2
} ps5tc_ut_metadata_type;

typedef struct ps5tc_ut_metadata_message {
    ps5tc_ut_metadata_type type;
    uint32_t piece;
    const uint8_t *block;
    size_t block_size;
} ps5tc_ut_metadata_message;

int ps5tc_peer_extension_parse_handshake(
    const uint8_t *data, size_t size,
    ps5tc_peer_extension_handshake *out);

/* Parses a ut_metadata payload. DATA messages expose the trailing raw block. */
int ps5tc_ut_metadata_parse(const uint8_t *data, size_t size,
                            ps5tc_ut_metadata_message *out);

/* Encodes REQUEST or REJECT messages; DATA requires a block and is not encoded here. */
int ps5tc_ut_metadata_encode_control(ps5tc_ut_metadata_type type,
                                     uint32_t piece,
                                     uint8_t *out, size_t capacity,
                                     size_t *written);

#ifdef __cplusplus
}
#endif
#endif
