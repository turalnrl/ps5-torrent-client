#ifndef PS5TC_PEER_EXTENSION_H
#define PS5TC_PEER_EXTENSION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PEER_METADATA_MAX_SIZE (4u * 1024u * 1024u)

typedef struct ps5tc_peer_extension_handshake {
    uint8_t ut_metadata_id;
    uint32_t metadata_size;
} ps5tc_peer_extension_handshake;

/*
 * Parses a BEP 10 extended handshake payload (the bencoded body, excluding
 * the peer-wire extension ID). Requires a valid m.ut_metadata mapping and a
 * metadata_size in the supported range. Returns 0 on success, -1 on malformed
 * or unsupported input.
 */
int ps5tc_peer_extension_parse_handshake(
    const uint8_t *data, size_t size,
    ps5tc_peer_extension_handshake *out);

#ifdef __cplusplus
}
#endif
#endif
