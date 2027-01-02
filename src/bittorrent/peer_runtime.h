#ifndef PS5TC_PEER_RUNTIME_H
#define PS5TC_PEER_RUNTIME_H

#include "peer_coordinator.h"
#include "peer_pool.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_peer_runtime ps5tc_peer_runtime;

typedef struct ps5tc_peer_listener_ops {
    void *context;
    void *(*open_listener)(void *context, uint16_t port, uint32_t backlog);
    /* Returns 1 for an accepted socket, 0 for would-block, -1 on error. */
    int (*accept_peer)(void *context, void *listener, void **accepted_socket,
                       char ipv4[16], uint16_t *port, uint32_t handshake_timeout_ms);
    void (*close_listener)(void *context, void *listener);
} ps5tc_peer_listener_ops;

typedef struct ps5tc_peer_runtime_config {
    size_t max_peers;
    uint16_t listen_port; /* Zero disables inbound peers. */
    uint32_t connect_timeout_ms;
    uint32_t max_connect_attempts;
    uint32_t initial_backoff_ms;
    uint32_t max_backoff_ms;
    uint32_t max_requests_per_pump;
    size_t stream_capacity;
    size_t receive_capacity;
} ps5tc_peer_runtime_config;

typedef struct ps5tc_peer_runtime_stats {
    size_t known_peers;
    size_t connected_peers;
    int frames_processed;
    int requests_sent;
} ps5tc_peer_runtime_stats;

/* Creates a peer runtime. The scheduler, local bitmap and callbacks remain
 * caller-owned and must outlive the runtime. Scheduler owner storage must
 * already be configured. When listen_port is nonzero, listener_ops must be
 * supplied and the runtime accepts inbound peers on that port. The runtime
 * allocates its peer/session buffers. */
int ps5tc_peer_runtime_create(
    ps5tc_peer_runtime **out,
    ps5tc_request_scheduler *scheduler,
    const uint8_t *local_have_bitmap, size_t local_have_capacity,
    const ps5tc_peer_socket_ops *socket_ops,
    const ps5tc_peer_listener_ops *listener_ops,
    const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    ps5tc_peer_piece_fn on_piece, void *piece_context,
    const ps5tc_peer_runtime_config *config);

/* Closes active sockets and releases all runtime-owned memory. */
void ps5tc_peer_runtime_destroy(ps5tc_peer_runtime *runtime);

/* Installs or clears the callback for BEP 10 extended messages on all peers. */
int ps5tc_peer_runtime_set_extended_handler(
    ps5tc_peer_runtime *runtime, ps5tc_peer_extended_fn handler,
    void *context);

/* Adds compact IPv4 peers returned by a tracker. Duplicate endpoints are ignored. */
int ps5tc_peer_runtime_add_peers(ps5tc_peer_runtime *runtime,
                                 const ps5tc_tracker_peer *peers,
                                 size_t peer_count);

/* Connects eligible peers, pumps peer-wire input and sends scheduled requests.
 * Returns 0 on a successful pump, -1 for invalid state or fatal scheduler error.
 * A disconnected peer is closed and placed into bounded retry backoff. */
int ps5tc_peer_runtime_pump(ps5tc_peer_runtime *runtime, uint64_t now_ms,
                            ps5tc_peer_runtime_stats *stats);

#ifdef __cplusplus
}
#endif
#endif
