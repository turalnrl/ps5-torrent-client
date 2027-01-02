#ifndef PS5TC_TRACKER_CURL_H
#define PS5TC_TRACKER_CURL_H

#include "tracker_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Desktop/host HTTP(S) transport backed by libcurl. This is not the PS5
 * platform adapter; the PS5 title must provide its own TLS-capable callback. */
int ps5tc_curl_http_get(void *context, const char *url, uint32_t timeout_ms,
                        uint8_t *body, size_t body_capacity,
                        size_t *body_size, unsigned *status_code);

#ifdef __cplusplus
}
#endif
#endif
