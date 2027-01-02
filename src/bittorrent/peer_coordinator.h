#ifndef PS5TC_PEER_COORDINATOR_H
#define PS5TC_PEER_COORDINATOR_H

#include "peer_session.h"
#include "peer_transport.h"
#include "peer_stream.h"
#include "request_scheduler.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*ps5tc_peer_send_fn)(void *context,
                                  const uint8_t *data, size_t length);
typedef int (*ps5tc_peer_piece_fn)(void *context, uint32_t piece_index,
                                   uint32_t begin, const uint8_t *data,
                                   uint32_t length);
typedef int (*ps5tc_peer_extended_fn)(void *context, size_t peer_index,
                                      uint8_t extension_id,
                                      const uint8_t *payload, size_t length);

typedef struct ps5tc_peer_coordinator {
    ps5tc_peer_session session;
    size_t peer_index; /* Must match this peer's position in a peer group. */
    ps5tc_peer_stream stream;
    ps5tc_peer_connection *connection;
    ps5tc_request_scheduler *scheduler;
    const uint8_t *local_have_bitmap;
    size_t local_have_capacity;
    ps5tc_peer_send_fn send;
    void *send_context;
    ps5tc_peer_piece_fn on_piece;
    void *piece_context;
    ps5tc_peer_extended_fn on_extended;
    void *extended_context;
} ps5tc_peer_coordinator;

/*
 * Coordinates one already-handshaken peer. The scheduler must have owner
 * storage configured before requests are issued; this coordinator owns peer
 * index zero in that scheduler. The caller owns all supplied buffers/state.
 */
int ps5tc_peer_coordinator_init(ps5tc_peer_coordinator *coordinator,
                                uint32_t piece_count,
                                uint8_t *peer_bitmap,
                                size_t peer_bitmap_capacity,
                                uint8_t *stream_buffer,
                                size_t stream_capacity,
                                ps5tc_request_scheduler *scheduler,
                                const uint8_t *local_have_bitmap,
                                size_t local_have_capacity,
                                ps5tc_peer_send_fn send,
                                void *send_context,
                                ps5tc_peer_piece_fn on_piece,
                                void *piece_context);

/*
 * Binds an already-handshaken persistent connection to this coordinator.
 * Subsequent coordinator sends use this connection.
 */
int ps5tc_peer_coordinator_send_extension_handshake(
    ps5tc_peer_coordinator *coordinator);

int ps5tc_peer_coordinator_set_extended_handler(
    ps5tc_peer_coordinator *coordinator,
    ps5tc_peer_extended_fn handler, void *context);

int ps5tc_peer_coordinator_attach_connection(
    ps5tc_peer_coordinator *coordinator,
    ps5tc_peer_connection *connection);

/*
 * Reads one TCP chunk from the attached connection and feeds the peer stream.
 * Returns complete frames processed, 0 for an incomplete frame, -1 on error,
 * or -2 when the peer closes the connection.
 */
int ps5tc_peer_coordinator_poll_connection(
    ps5tc_peer_coordinator *coordinator,
    uint8_t *receive_buffer, size_t receive_capacity);

/*
 * Nonblocking receive pump for a group of peers. Each socket adapter must
 * return -2 from recv_bytes when no data is currently available. Buffers are
 * caller-owned, with receive_stride bytes reserved per peer. peer_results[i]
 * receives the per-peer result: frames processed (>= 0), -1 on error, or -2
 * on orderly disconnect. Returns total frames processed, or -1 for bad args.
 */
int ps5tc_peer_group_poll_connections(
    ps5tc_peer_coordinator *const *peers, size_t peer_count,
    uint8_t *receive_buffers, size_t receive_stride,
    size_t receive_capacity, int *peer_results, size_t results_capacity);

/* Assigns this peer's stable index before it participates in group scheduling. */
int ps5tc_peer_coordinator_set_peer_index(ps5tc_peer_coordinator *coordinator,
                                          size_t peer_index);

/* Schedules one request across a group of peers and sends it to the selected
 * peer. peers[i] must have peer_index == i and share scheduler/local bitmap.
 * session_scratch is caller-owned storage for peer_count session snapshots.
 * Returns 1 when sent, 0 when no block is available, -1 on error.
 */
int ps5tc_peer_group_request_next(ps5tc_peer_coordinator *const *peers,
                                  size_t peer_count,
                                  ps5tc_peer_session *session_scratch,
                                  size_t scratch_capacity);

/* Sets local interest and sends INTERESTED/NOT_INTERESTED. */
int ps5tc_peer_coordinator_set_interested(ps5tc_peer_coordinator *coordinator,
                                          int interested);

/*
 * Feed bytes received from the peer. Complete messages are processed in order;
 * unknown extension messages are skipped. Returns number of consumed frames,
 * or -1 for malformed input, callback failure, or buffer exhaustion.
 */
int ps5tc_peer_coordinator_feed(ps5tc_peer_coordinator *coordinator,
                                const uint8_t *data, size_t length);

/*
 * Selects and sends one block request for this peer. Returns 1 when sent,
 * 0 when no block is currently available or peer is choking, -1 on error.
 * Failed sends release the scheduler reservation.
 */
int ps5tc_peer_coordinator_request_next(ps5tc_peer_coordinator *coordinator);

#ifdef __cplusplus
}
#endif
#endif
