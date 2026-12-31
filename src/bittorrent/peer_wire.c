#include "peer_wire.h"

#include <string.h>

int ps5tc_peer_handshake_build(
    const uint8_t info_hash[20], const uint8_t peer_id[PS5TC_PEER_ID_SIZE],
    const uint8_t reserved[8], uint8_t out[PS5TC_PEER_HANDSHAKE_SIZE]) {
    static const uint8_t protocol[] = PS5TC_PEER_PROTOCOL_NAME;
    if (!info_hash || !peer_id || !out) return -1;
    out[0] = (uint8_t)(sizeof(protocol) - 1);
    memcpy(out + 1, protocol, sizeof(protocol) - 1);
    if (reserved) memcpy(out + 20, reserved, 8);
    else memset(out + 20, 0, 8);
    memcpy(out + 28, info_hash, 20);
    memcpy(out + 48, peer_id, PS5TC_PEER_ID_SIZE);
    return 0;
}

int ps5tc_peer_handshake_parse(
    const uint8_t *data, size_t size, const uint8_t expected_info_hash[20],
    uint8_t reserved_out[8], uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE]) {
    static const uint8_t protocol[] = PS5TC_PEER_PROTOCOL_NAME;
    if (!data || !expected_info_hash || !reserved_out || !remote_peer_id ||
        size != PS5TC_PEER_HANDSHAKE_SIZE ||
        data[0] != sizeof(protocol) - 1 ||
        memcmp(data + 1, protocol, sizeof(protocol) - 1) != 0 ||
        memcmp(data + 28, expected_info_hash, 20) != 0)
        return -1;
    memcpy(reserved_out, data + 20, 8);
    memcpy(remote_peer_id, data + 48, PS5TC_PEER_ID_SIZE);
    return 0;
}
