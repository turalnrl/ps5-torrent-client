#include "peer_message.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    uint8_t buf[32];
    size_t written = 0;
    ps5tc_peer_message_view view;

    assert(ps5tc_peer_message_encode_control(PS5TC_PEER_INTERESTED,
                                              buf, sizeof(buf), &written) == 0);
    assert(written == 5);
    assert(ps5tc_peer_message_parse(buf, written, &view) == 0);
    assert(!view.keep_alive && view.id == PS5TC_PEER_INTERESTED);
    assert(view.payload_size == 0);

    assert(ps5tc_peer_message_encode_have(PS5TC_PEER_HAVE, 0x01020304,
                                           buf, sizeof(buf), &written) == 0);
    assert(ps5tc_peer_message_parse(buf, written, &view) == 0);
    assert(view.id == PS5TC_PEER_HAVE && view.payload_size == 4);
    assert(view.payload[0] == 1 && view.payload[3] == 4);

    assert(ps5tc_peer_message_encode_request(PS5TC_PEER_REQUEST, 7, 16384,
                                              16384, buf, sizeof(buf),
                                              &written) == 0);
    assert(written == 17);
    assert(ps5tc_peer_message_parse(buf, written, &view) == 0);
    assert(view.id == PS5TC_PEER_REQUEST && view.payload_size == 12);

    memset(buf, 0, 4); /* Keep-alive */
    assert(ps5tc_peer_message_parse(buf, 4, &view) == 0);
    assert(view.keep_alive);

    buf[3] = 2; buf[4] = PS5TC_PEER_CHOKE; buf[5] = 0;
    assert(ps5tc_peer_message_parse(buf, 6, &view) == -1); /* bad choke size */
    buf[3] = 1; buf[4] = 99;
    assert(ps5tc_peer_message_parse(buf, 5, &view) == -2); /* unknown ID */
    {\n        const uint8_t handshake[] = "d1:md11:ut_metadatai3eee";\n        assert(ps5tc_peer_message_encode_extended(0, handshake, sizeof(handshake)-1,\n                                                   buf, sizeof(buf), &written) == 0);\n        assert(ps5tc_peer_message_parse(buf, written, &view) == 0);\n        assert(view.id == PS5TC_PEER_EXTENDED);\n        assert(view.payload_size == sizeof(handshake));\n        assert(view.payload[0] == 0);\n        assert(memcmp(view.payload + 1, handshake, sizeof(handshake)-1) == 0);\n        assert(ps5tc_peer_message_encode_extended(1, handshake, sizeof(handshake)-1,\n                                                   buf, 5, &written) == -1);\n    }\n\n    assert(ps5tc_peer_message_encode_request(PS5TC_PEER_REQUEST, 1, 0,
                                              20000, buf, sizeof(buf),
                                              &written) == -1);
    return 0;
}
