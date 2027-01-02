#ifndef PS5TC_DOWNLOAD_SESSION_H
#define PS5TC_DOWNLOAD_SESSION_H

#include "metainfo.h"
#include "peer_runtime.h"
#include "storage_write.h"
#include "tracker_transport.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_download_session ps5tc_download_session;

typedef struct ps5tc_download_session_config {
    uint32_t block_size;
    ps5tc_peer_runtime_config peer_runtime;
} ps5tc_download_session_config;

typedef struct ps5tc_download_progress {
    uint32_t total_pieces;
    uint32_t completed_pieces;
    uint64_t total_bytes;
    uint64_t downloaded_bytes;
    uint64_t verified_bytes;
    size_t connected_peers;
    size_t known_peers;
    int complete;
} ps5tc_download_progress;

/* Creates a peer download session from a .torrent byte buffer.
 * Torrent bytes are copied and may be released after return. write_at must
 * securely write beneath its configured root. read_at is optional; when
 * supplied, existing files are re-read and SHA-1 checked to resume verified
 * pieces. read_at and write_at share write_context. listener_ops is required
 * when peer_runtime.listen_port is nonzero. */
int ps5tc_download_session_create(
    ps5tc_download_session **out,
    const uint8_t *torrent_data, size_t torrent_size,
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    const ps5tc_peer_socket_ops *socket_ops,
    const ps5tc_peer_listener_ops *listener_ops,
    ps5tc_storage_read_at_fn read_at,
    ps5tc_storage_write_at_fn write_at, void *write_context,
    const ps5tc_download_session_config *config);

void ps5tc_download_session_destroy(ps5tc_download_session *session);

int ps5tc_download_session_add_peers(ps5tc_download_session *session,
                                     const ps5tc_tracker_peer *peers,
                                     size_t peer_count);

/* Performs a started/periodic/completed HTTP tracker announce through a
 * caller-provided HTTP(S) GET adapter, then adds returned compact IPv4 peers.
 * The session must have been created with listener_ops and a matching
 * peer_runtime.listen_port; it opens and manages that inbound listener.
 * Returns the number
 * of newly added peers, or the tracker transport/parser error. */
int ps5tc_download_session_announce(
    ps5tc_download_session *session,
    ps5tc_http_get_fn get, void *http_context, uint32_t timeout_ms,
    const char *announce_url, uint16_t listen_port,
    ps5tc_tracker_event event,
    uint8_t *response_body, size_t response_body_capacity,
    ps5tc_tracker_peer *peers, size_t peer_capacity,
    ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity);


/* Pumps peer sockets, block requests and verified piece commits. */
int ps5tc_download_session_pump(ps5tc_download_session *session,
                                uint64_t now_ms,
                                ps5tc_download_progress *progress);

const ps5tc_metainfo *ps5tc_download_session_metainfo(
    const ps5tc_download_session *session);

#ifdef __cplusplus
}
#endif
#endif
