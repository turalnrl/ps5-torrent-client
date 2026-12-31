#include "tracker_http.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t hash[20], peer[20];
    char url[1024];
    size_t i;
    for (i = 0; i < 20; ++i) { hash[i] = (uint8_t)i; peer[i] = (uint8_t)(0xF0 + i); }

    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/announce", hash, peer, 51413,
        123, 456, 789, PS5TC_TRACKER_EVENT_STARTED, url, sizeof(url)) == 0);
    assert(strstr(url, "?info_hash=%00%01%02%03") != NULL);
    assert(strstr(url, "&peer_id=%F0%F1%F2%F3") != NULL);
    assert(strstr(url, "&port=51413&uploaded=123&downloaded=456&left=789") != NULL);
    assert(strstr(url, "&compact=1&numwant=50&event=started") != NULL);

    assert(ps5tc_tracker_http_build_announce_url(
        "http://tracker.example/announce?passkey=abc", hash, peer, 6881,
        0, 0, 100, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) == 0);
    assert(strstr(url, "?passkey=abc&info_hash=") != NULL);
    assert(strstr(url, "&event=") == NULL);

    assert(ps5tc_tracker_http_build_announce_url(
        "udp://tracker.example:80/announce", hash, peer, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) != 0);
    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/a#fragment", hash, peer, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, sizeof(url)) != 0);
    assert(ps5tc_tracker_http_build_announce_url(
        "https://tracker.example/a", hash, peer, 51413,
        0, 0, 1, PS5TC_TRACKER_EVENT_NONE, url, 8) != 0);
    puts("tracker HTTP announce URL tests passed");
    return 0;
}
