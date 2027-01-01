#ifndef PS5TC_TRACKER_HTTP_H
#define PS5TC_TRACKER_HTTP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_TRACKER_PEER_ID_SIZE 20
#define PS5TC_TRACKER_MAX_FAILURE_REASON 255

typedef enum ps5tc_tracker_event {
    PS5TC_TRACKER_EVENT_NONE = 0,
    PS5TC_TRACKER_EVENT_STARTED,
    PS5TC_TRACKER_EVENT_COMPLETED,
    PS5TC_TRACKER_EVENT_STOPPED
} ps5tc_tracker_event;

typedef struct ps5tc_tracker_peer {
    uint8_t ip[4];
    uint16_t port;
} ps5tc_tracker_peer;

typedef struct ps5tc_tracker_response {
    uint32_t interval;
    uint32_t min_interval;
    uint32_t complete;
    uint32_t incomplete;
    size_t peer_count;
} ps5tc_tracker_response;

/* Builds an HTTP(S) announce URL. The caller performs the HTTP request. */
int ps5tc_tracker_http_build_announce_url(
    const char *announce_url, const uint8_t info_hash[20],
    const uint8_t peer_id[PS5TC_TRACKER_PEER_ID_SIZE], uint16_t port,
    uint64_t uploaded, uint64_t downloaded, uint64_t left,
    ps5tc_tracker_event event, char *out, size_t out_capacity);

/*
 * Parses a bencoded HTTP tracker response with compact IPv4 peers.
 * peer_count is always set to the number parsed when the response is valid.
 * If that number exceeds peer_capacity, returns -1 without writing past peers.
 * failure_reason may be NULL; otherwise it receives a NUL-terminated reason.
 */
int ps5tc_tracker_http_parse_response(
    const uint8_t *data, size_t size, ps5tc_tracker_peer *peers,
    size_t peer_capacity, ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity);

#ifdef __cplusplus
}
#endif
#endif
