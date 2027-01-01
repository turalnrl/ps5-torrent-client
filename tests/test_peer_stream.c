#include "peer_stream.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint8_t storage[PS5TC_PEER_STREAM_CAPACITY];
    uint8_t input[10] = {
        0,0,0,1,PS5TC_PEER_UNCHOKE,
        0,0,0,1,PS5TC_PEER_INTERESTED
    };
    uint8_t keep_alive[4] = {0,0,0,0};
    uint8_t unknown[5] = {0,0,0,1,99};
    uint8_t oversized[4] = {0xff,0xff,0xff,0xff};
    ps5tc_peer_stream stream;
    ps5tc_peer_message_view message;

    assert(ps5tc_peer_stream_init(&stream, storage, sizeof(storage)) == 0);
    assert(ps5tc_peer_stream_feed(&stream, input, 2) == 0);
    assert(ps5tc_peer_stream_next(&stream, &message) == 0);
    assert(ps5tc_peer_stream_feed(&stream, input + 2, sizeof(input) - 2) == 0);

    assert(ps5tc_peer_stream_next(&stream, &message) == 1);
    assert(message.keep_alive == 0 && message.id == PS5TC_PEER_UNCHOKE);
    assert(ps5tc_peer_stream_consume(&stream) == 0);
    assert(ps5tc_peer_stream_next(&stream, &message) == 1);
    assert(message.id == PS5TC_PEER_INTERESTED);
    assert(ps5tc_peer_stream_consume(&stream) == 0);
    assert(stream.used == 0);

    assert(ps5tc_peer_stream_feed(&stream, keep_alive, sizeof(keep_alive)) == 0);
    assert(ps5tc_peer_stream_next(&stream, &message) == 1);
    assert(message.keep_alive == 1);
    assert(ps5tc_peer_stream_consume(&stream) == 0);

    assert(ps5tc_peer_stream_feed(&stream, unknown, sizeof(unknown)) == 0);
    assert(ps5tc_peer_stream_next(&stream, &message) == -2);
    assert(ps5tc_peer_stream_consume(&stream) == 0);

    assert(ps5tc_peer_stream_feed(&stream, oversized, sizeof(oversized)) == 0);
    assert(ps5tc_peer_stream_next(&stream, &message) == -1);
    ps5tc_peer_stream_reset(&stream);
    assert(stream.used == 0);

    puts("peer stream tests passed");
    return 0;
}
