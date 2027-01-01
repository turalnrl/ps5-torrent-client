#ifndef PS5TC_PEER_WIRE_H
#define PS5TC_PEER_WIRE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PEER_ID_SIZE 20
#define PS5TC_PEER_HANDSHAKE_SIZE 68
#define PS5TC_PEER_PROTOCOL_NAME "BitTorrent protocol"

/* Serializes the fixed 68-byte BitTorrent v1 peer handshake. */
int ps5tc_peer_handshake_build(
    const uint8_t info_hash[20], const uint8_t peer_id[PS5TC_PEER_ID_SIZE],
    const uint8_t reserved[8], uint8_t out[PS5TC_PEER_HANDSHAKE_SIZE]);

/* Validates a received handshake and extracts reserved bits and remote peer id. */
int ps5tc_peer_handshake_parse(
    const uint8_t *data, size_t size, const uint8_t expected_info_hash[20],
    uint8_t reserved_out[8], uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]);

#ifdef __cplusplus
}
#endif
#endif
