#include "tracker_transport.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct fake_http {
    const uint8_t *reply;
    size_t reply_size;
    unsigned status;
    int fail;
    int called;
} fake_http;

static int fake_get(void *context, const char *url, uint32_t timeout_ms,
                    uint8_t *body, size_t capacity, size_t *body_size,
                    unsigned *status_code) {
    fake_http *f = (fake_http *)context;
    assert(strstr(url, "info_hash=") != NULL);
    assert(timeout_ms == 5000);
    f->called++;
    if (f->fail) return -1;
    assert(f->reply_size <= capacity);
    memcpy(body, f->reply, f->reply_size);
    *body_size = f->reply_size;
    *status_code = f->status;
    return 0;
}

int main(void) {
    uint8_t hash[20] = {0}, peer_id[20] = {0}, body[256];
    ps5tc_tracker_peer peers[2];
    ps5tc_tracker_response response;
    fake_http f;
    static const uint8_t reply[] =
        "d8:completei2e10:incompletei1e8:intervali900e5:peers6:"
        "\x7f\x00\x00\x01\x1a\xe1" "e";

    memset(&f, 0, sizeof(f));
    f.reply = reply; f.reply_size = sizeof(reply) - 1; f.status = 200;
    assert(ps5tc_tracker_http_announce(fake_get, &f, 5000,
        "http://tracker.test/announce", hash, peer_id, 51413, 0, 0, 10,
        PS5TC_TRACKER_EVENT_STARTED, body, sizeof(body), peers, 2,
        &response, NULL, 0) == 0);
    assert(f.called == 1 && response.interval == 900 &&
           response.peer_count == 1 && peers[0].port == 6881);

    f.status = 503;
    assert(ps5tc_tracker_http_announce(fake_get, &f, 5000,
        "http://tracker.test/announce", hash, peer_id, 51413, 0, 0, 10,
        PS5TC_TRACKER_EVENT_NONE, body, sizeof(body), peers, 2,
        &response, NULL, 0) == -3);
    f.fail = 1;
    assert(ps5tc_tracker_http_announce(fake_get, &f, 5000,
        "http://tracker.test/announce", hash, peer_id, 51413, 0, 0, 10,
        PS5TC_TRACKER_EVENT_NONE, body, sizeof(body), peers, 2,
        &response, NULL, 0) == -2);
    puts("tracker transport tests passed");
    return 0;
}
