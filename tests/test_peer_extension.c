#include "peer_extension.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    static const uint8_t valid[] =
        "d1:md11:ut_metadatai3ee13:metadata_sizei12345ee";
    static const uint8_t missing_size[] = "d1:md11:ut_metadatai3eee";
    static const uint8_t bad_id[] =
        "d1:md11:ut_metadatai256ee13:metadata_sizei12345ee";
    static const uint8_t oversized[] =
        "d1:md11:ut_metadatai3ee13:metadata_sizei4194305ee";
    static const uint8_t malformed[] = "d1:md11:ut_metadatai3e";
    ps5tc_peer_extension_handshake handshake;

    memset(&handshake, 0, sizeof(handshake));
    assert(ps5tc_peer_extension_parse_handshake(valid, sizeof(valid) - 1,
                                                 &handshake) == 0);
    assert(handshake.ut_metadata_id == 3);
    assert(handshake.metadata_size == 12345);

    assert(ps5tc_peer_extension_parse_handshake(missing_size,
             sizeof(missing_size) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(bad_id,
             sizeof(bad_id) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(oversized,
             sizeof(oversized) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(malformed,
             sizeof(malformed) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(NULL, 0, &handshake) == -1);
    return 0;
}
