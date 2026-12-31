#include "peer_wire.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t hash[20], local_id[20], remote_id[20], reserved[8];
    uint8_t parsed_reserved[8], parsed_id[20], wire[PS5TC_PEER_HANDSHAKE_SIZE];
    size_t i;
    for (i = 0; i < 20; ++i) { hash[i] = (uint8_t)i; local_id[i] = (uint8_t)(i + 20); }
    for (i = 0; i < 8; ++i) reserved[i] = (uint8_t)(0x80 + i);
    assert(ps5tc_peer_handshake_build(hash, local_id, reserved, wire) == 0);
    assert(wire[0] == 19 && memcmp(wire + 1, "BitTorrent protocol", 19) == 0);
    assert(ps5tc_peer_handshake_parse(wire, sizeof(wire), hash,
        parsed_reserved, parsed_id) == 0);
    assert(memcmp(parsed_reserved, reserved, 8) == 0);
    assert(memcmp(parsed_id, local_id, 20) == 0);
    wire[28] ^= 1;
    assert(ps5tc_peer_handshake_parse(wire, sizeof(wire), hash,
        parsed_reserved, parsed_id) != 0);
    assert(ps5tc_peer_handshake_parse(wire, sizeof(wire) - 1, hash,
        parsed_reserved, parsed_id) != 0);
    puts("peer handshake tests passed");
    return 0;
}
