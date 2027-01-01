#include "tracker_http.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t hash[20], peer_id[20];
    char url[1024], failure[64];
    ps5tc_tracker_peer peers[4];
    ps5tc_tracker_response response;
    static const uint8_t body[] =
        "d8:completei12e10:incompletei3e8:intervali1800e"
        "5:peers12:" "\x7f\x00\x00\x01\x1a\xe1"
        "\xc0\xa8\x01\x02\x1a\xe2" "e";
    static const uint8_t failed[] = "d14:failure reason12:unregisterede";
    size_t i;

    for (i = 0; i < 20; ++i) {
        hash[i] = (uint8_t)i;
        peer_id[i] = (uint8_t)(0xF0 + i);
    }
    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/announce", hash, peer_id, 51413,
        123, 456, 789, PS5TC_TRACKER_EVENT_STARTED, url, sizeof(url)) == 0);
    assert(strstr(url, "?info_hash=%00%01%02%03") != NULL);
    assert(strstr(url, "&peer_id=%F0%F1%F2%F3") != NULL);
    assert(strstr(url, "&port=51413&uploaded=123&downloaded=456&left=789") != NULL);
    assert(strstr(url, "&compact=1&numwant=50&event=started") != NULL);
    assert(ps5tc_tracker_http_build_announce_url(
        "http://tracker.example/announce?passkey=abc", hash, peer_id, 6881,
        0, 0, 100, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) == 0);
    assert(strstr(url, "?passkey=abc&info_hash=") != NULL);
    assert(strstr(url, "&event=") == NULL);
    assert(ps5tc_tracker_http_build_announce_url(
        "udp://tracker.example/announce", hash, peer_id, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) != 0);
    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/a#fragment", hash, peer_id, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) != 0);
    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/a", hash, peer_id, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, 8) != 0);

    assert(ps5tc_tracker_http_parse_response(body, sizeof(body) - 1,
        peers, 4, &response, failure, sizeof(failure)) == 0);
    assert(response.interval == 1800 && response.complete == 12 &&
           response.incomplete == 3 && response.peer_count == 2);
    assert(peers[0].ip[0] == 127 && peers[0].ip[3] == 1 && peers[0].port == 6881);
    assert(peers[1].ip[0] == 192 && peers[1].ip[1] == 168 &&
           peers[1].ip[3] == 2 && peers[1].port == 6882);
    assert(ps5tc_tracker_http_parse_response(body, sizeof(body) - 1,
        peers, 1, &response, failure, sizeof(failure)) != 0);
    assert(ps5tc_tracker_http_parse_response(failed, sizeof(failed) - 1,
        peers, 4, &response, failure, sizeof(failure)) == -2);
    assert(strcmp(failure, "unregistered") == 0);
    {
        static const uint8_t zero_port[] =
            "d8:intervali60e5:peers12:" "\\x01\\x02\\x03\\x04\\x00\\x00"
            "\\x05\\x06\\x07\\x08\\x1a\\xe1" "e";
        assert(ps5tc_tracker_http_parse_response(zero_port, sizeof(zero_port) - 1,
            peers, 4, &response, NULL, 0) == 0);
        assert(response.peer_count == 1 && peers[0].ip[0] == 5);
    }
    puts("tracker HTTP tests passed");
    return 0;
}
