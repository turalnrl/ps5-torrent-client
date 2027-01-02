#include "peer_extension.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    static const uint8_t valid[] = "d1:md11:ut_metadatai3ee13:metadata_sizei12345ee";
    static const uint8_t missing_size[] = "d1:md11:ut_metadatai3eee";
    static const uint8_t bad_id[] = "d1:md11:ut_metadatai256ee13:metadata_sizei12345ee";
    static const uint8_t oversized[] = "d1:md11:ut_metadatai3ee13:metadata_sizei4194305ee";
    static const uint8_t malformed[] = "d1:md11:ut_metadatai3e";
    static const uint8_t request[] = "d8:msg_typei0e5:piecei12ee";
    static const uint8_t reject[] = "d8:msg_typei2e5:piecei7ee";
    static const uint8_t data[] = "d8:msg_typei1e5:piecei2eeDATA";
    static const uint8_t bad_type[] = "d8:msg_typei3e5:piecei2ee";
    ps5tc_peer_extension_handshake handshake;
    ps5tc_ut_metadata_message message;
    uint8_t encoded[64];
    size_t written = 0;

    memset(&handshake, 0, sizeof(handshake));
    assert(ps5tc_peer_extension_parse_handshake(valid, sizeof(valid) - 1, &handshake) == 0);
    assert(handshake.ut_metadata_id == 3 && handshake.metadata_size == 12345);
    assert(ps5tc_peer_extension_parse_handshake(missing_size, sizeof(missing_size) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(bad_id, sizeof(bad_id) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(oversized, sizeof(oversized) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(malformed, sizeof(malformed) - 1, &handshake) == -1);
    assert(ps5tc_peer_extension_parse_handshake(NULL, 0, &handshake) == -1);

    assert(ps5tc_ut_metadata_parse(request, sizeof(request) - 1, &message) == 0);
    assert(message.type == PS5TC_UT_METADATA_REQUEST && message.piece == 12);
    assert(message.block == NULL && message.block_size == 0);
    assert(ps5tc_ut_metadata_parse(reject, sizeof(reject) - 1, &message) == 0);
    assert(message.type == PS5TC_UT_METADATA_REJECT && message.piece == 7);
    assert(ps5tc_ut_metadata_parse(data, sizeof(data) - 1, &message) == 0);
    assert(message.type == PS5TC_UT_METADATA_DATA && message.piece == 2);
    assert(message.block_size == 4 && memcmp(message.block, "DATA", 4) == 0);
    assert(ps5tc_ut_metadata_parse(bad_type, sizeof(bad_type) - 1, &message) == -1);

    assert(ps5tc_ut_metadata_encode_control(PS5TC_UT_METADATA_REQUEST, 12,
                                            encoded, sizeof(encoded), &written) == 0);
    assert(written == sizeof(request) - 1);
    assert(memcmp(encoded, request, written) == 0);
    assert(ps5tc_ut_metadata_encode_control(PS5TC_UT_METADATA_REJECT, 7,
                                            encoded, sizeof(encoded), &written) == 0);
    assert(written == sizeof(reject) - 1);
    assert(memcmp(encoded, reject, written) == 0);
    assert(ps5tc_ut_metadata_encode_control(PS5TC_UT_METADATA_DATA, 0,
                                            encoded, sizeof(encoded), &written) == -1);
    assert(ps5tc_ut_metadata_encode_control(PS5TC_UT_METADATA_REQUEST, 12,
                                            encoded, 2, &written) == -1);
    return 0;
}
