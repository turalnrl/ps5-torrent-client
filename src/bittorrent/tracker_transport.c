#include "tracker_transport.h"

#include <stdlib.h>

int ps5tc_tracker_http_announce(
    ps5tc_http_get_fn get, void *context, uint32_t timeout_ms,
    const char *announce_url, const uint8_t info_hash[20],
    const uint8_t peer_id[PS5TC_TRACKER_PEER_ID_SIZE], uint16_t port,
    uint64_t uploaded, uint64_t downloaded, uint64_t left,
    ps5tc_tracker_event event, uint8_t *body, size_t body_capacity,
    ps5tc_tracker_peer *peers, size_t peer_capacity,
    ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity) {
    size_t url_capacity = 8192, body_size = 0;
    char *url;
    unsigned status_code = 0;
    int parsed;

    if (!get || timeout_ms == 0 || !body || body_capacity == 0 ||
        body_capacity > PS5TC_TRACKER_HTTP_MAX_BODY || !response)
        return -1;

    url = (char *)malloc(url_capacity);
    if (!url) return -1;
    if (ps5tc_tracker_http_build_announce_url(
            announce_url, info_hash, peer_id, port, uploaded, downloaded,
            left, event, url, url_capacity) != 0) {
        free(url);
        return -1;
    }

    if (get(context, url, timeout_ms, body, body_capacity,
            &body_size, &status_code) != 0) {
        free(url);
        return -2;
    }
    free(url);

    if (body_size > body_capacity) return -1;
    if (status_code < 200 || status_code >= 300) return -3;

    parsed = ps5tc_tracker_http_parse_response(
        body, body_size, peers, peer_capacity, response,
        failure_reason, failure_reason_capacity);
    return parsed;
}
