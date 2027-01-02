#ifndef PS5TC_PS5_TRACKER_HTTP_POSIX_H
#define PS5TC_PS5_TRACKER_HTTP_POSIX_H

#include "bittorrent/tracker_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Plain HTTP/1.0/1.1 GET transport for PS5 POSIX sockets. HTTPS URLs are
 * rejected; use a TLS-capable platform callback for HTTPS-only trackers. */
int ps5tc_ps5_http_get(void *context, const char *url, uint32_t timeout_ms,
                       uint8_t *body, size_t body_capacity,
                       size_t *body_size, unsigned *status_code);

#ifdef __cplusplus
}
#endif
#endif
