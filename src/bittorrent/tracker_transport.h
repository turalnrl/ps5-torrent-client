#ifndef PS5TC_TRACKER_TRANSPORT_H
#define PS5TC_TRACKER_TRANSPORT_H

#include "tracker_http.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_TRACKER_HTTP_MAX_BODY (1024U * 1024U)

/*
 * Platform adapter contract. Implementations perform one HTTP GET, follow
 * policy configured by the platform, and write the response body into body.
 * Return 0 on transport success; set status_code and body_size.
 * Never log the full URL: tracker URLs may contain private passkeys.
 */
typedef int (*ps5tc_http_get_fn)(
    void *context, const char *url, uint32_t timeout_ms,
    uint8_t *body, size_t body_capacity, size_t *body_size,
    unsigned *status_code);

/* Builds and sends one HTTP(S) announce through the supplied platform adapter. */
int ps5tc_tracker_http_announce(
    ps5tc_http_get_fn get, void *context, uint32_t timeout_ms,
    const char *announce_url, const uint8_t info_hash[20],
    const uint8_t peer_id[PS5TC_TRACKER_PEER_ID_SIZE], uint16_t port,
    uint64_t uploaded, uint64_t downloaded, uint64_t left,
    ps5tc_tracker_event event, uint8_t *body, size_t body_capacity,
    ps5tc_tracker_peer *peers, size_t peer_capacity,
    ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity);

#ifdef __cplusplus
}
#endif
#endif
