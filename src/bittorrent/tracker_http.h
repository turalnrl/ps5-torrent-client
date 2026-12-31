#ifndef PS5TC_TRACKER_HTTP_H
#define PS5TC_TRACKER_HTTP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_TRACKER_PEER_ID_SIZE 20

typedef enum ps5tc_tracker_event {
    PS5TC_TRACKER_EVENT_NONE = 0,
    PS5TC_TRACKER_EVENT_STARTED,
    PS5TC_TRACKER_EVENT_COMPLETED,
    PS5TC_TRACKER_EVENT_STOPPED
} ps5tc_tracker_event;

/*
 * Builds an HTTP(S) tracker announce URL. Binary info-hash and peer-id bytes
 * are percent-encoded exactly; the caller performs the HTTP request and
 * parses the bencoded tracker response.
 * Returns 0 on success, -1 for invalid input or insufficient output capacity.
 */
int ps5tc_tracker_http_build_announce_url(
    const char *announce_url,
    const uint8_t info_hash[20],
    const uint8_t peer_id[PS5TC_TRACKER_PEER_ID_SIZE],
    uint16_t port,
    uint64_t uploaded,
    uint64_t downloaded,
    uint64_t left,
    ps5tc_tracker_event event,
    char *out,
    size_t out_capacity);

#ifdef __cplusplus
}
#endif
#endif
