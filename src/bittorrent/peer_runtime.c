#include "peer_runtime.h"

#include "peer_stream.h"

#include <arpa/inet.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct peer_runtime_slot {
    ps5tc_peer_connection connection;
    ps5tc_peer_coordinator coordinator;
    size_t pool_index;
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE];
    int inbound;
    int active;
    int peer_index_assigned;
} peer_runtime_slot;

struct ps5tc_peer_runtime {
    ps5tc_request_scheduler *scheduler;
    const uint8_t *local_have_bitmap;
    size_t local_have_capacity;
    ps5tc_peer_socket_ops socket_ops;
    ps5tc_peer_listener_ops listener_ops;
    void *listener;
    uint8_t info_hash[20];
    uint8_t local_peer_id[PS5TC_PEER_ID_SIZE];
    ps5tc_peer_piece_fn on_piece;
    void *piece_context;
    ps5tc_peer_runtime_config config;
    ps5tc_peer_extended_fn on_extended;
    void *extended_context;

    ps5tc_peer_pool pool;
    ps5tc_peer_pool_entry *pool_entries;
    peer_runtime_slot *slots;
    ps5tc_peer_coordinator **active_peers;
    ps5tc_peer_session *session_scratch;
    int *peer_results;
    uint8_t *peer_bitmaps;
    uint8_t *stream_buffers;
    uint8_t *receive_buffers;
    size_t peer_bitmap_size;
    size_t active_count;
};

static int multiply_size(size_t a, size_t b, size_t *out) {
    if (!out || (a != 0 && b > SIZE_MAX / a)) return -1;
    *out = a * b;
    return 0;
}

static int unused_send(void *context, const uint8_t *data, size_t length) {
    (void)context;
    (void)data;
    (void)length;
    return -1;
}

static size_t find_free_slot(const ps5tc_peer_runtime *runtime) {
    size_t i;
    for (i = 0; i < runtime->config.max_peers; ++i) {
        if (!runtime->slots[i].active) return i;
    }
    return runtime->config.max_peers;
}

static void close_slot(ps5tc_peer_runtime *runtime, peer_runtime_slot *slot,
                       uint64_t now_ms, int retry) {
    if (!slot || !slot->active) return;
    if (slot->peer_index_assigned) {
        (void)ps5tc_request_scheduler_release_peer(runtime->scheduler,
                                                   slot->coordinator.peer_index);
    }
    ps5tc_peer_connection_close(&slot->connection);
    if (retry && !slot->inbound && slot->pool_index != SIZE_MAX) {
        (void)ps5tc_peer_pool_mark_failed(&runtime->pool, slot->pool_index,
                                          now_ms);
    }
    slot->active = 0;
    slot->inbound = 0;
    slot->peer_index_assigned = 0;
    memset(slot->remote_peer_id, 0, sizeof(slot->remote_peer_id));
    if (runtime->active_count > 0) --runtime->active_count;
}

static int connect_one(ps5tc_peer_runtime *runtime, uint64_t now_ms) {
    size_t slot_index = find_free_slot(runtime);
    size_t pool_index = 0;
    ps5tc_tracker_peer endpoint;
    peer_runtime_slot *slot;
    char ipv4[16];
    uint8_t remote_reserved[8];
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE];
    int result;

    if (slot_index == runtime->config.max_peers) return 0;
    result = ps5tc_peer_pool_next(&runtime->pool, now_ms, &pool_index,
                                  &endpoint);
    if (result <= 0) return result;

    slot = &runtime->slots[slot_index];
    (void)snprintf(ipv4, sizeof(ipv4), "%u.%u.%u.%u",
                   (unsigned)endpoint.ip[0], (unsigned)endpoint.ip[1],
                   (unsigned)endpoint.ip[2], (unsigned)endpoint.ip[3]);
    memset(&slot->connection, 0, sizeof(slot->connection));
    result = ps5tc_peer_connection_open(
        &slot->connection, &runtime->socket_ops, ipv4, endpoint.port,
        runtime->config.connect_timeout_ms, runtime->info_hash,
        runtime->local_peer_id, remote_reserved, remote_peer_id);
    if (result != 0) {
        (void)ps5tc_peer_pool_mark_failed(&runtime->pool, pool_index, now_ms);
        return 0;
    }
    if (memcmp(remote_peer_id, runtime->local_peer_id, PS5TC_PEER_ID_SIZE) == 0) {
        ps5tc_peer_connection_close(&slot->connection);
        (void)ps5tc_peer_pool_mark_failed(&runtime->pool, pool_index, now_ms);
        return 0;
    }
    {
        size_t existing;
        for (existing = 0; existing < runtime->config.max_peers; ++existing) {
            if (runtime->slots[existing].active &&
                memcmp(runtime->slots[existing].remote_peer_id, remote_peer_id,
                       PS5TC_PEER_ID_SIZE) == 0) {
                ps5tc_peer_connection_close(&slot->connection);
                (void)ps5tc_peer_pool_mark_failed(&runtime->pool, pool_index, now_ms);
                return 0;
            }
        }
    }

    if (ps5tc_peer_coordinator_init(
            &slot->coordinator, runtime->scheduler->piece_count,
            runtime->peer_bitmaps + slot_index * runtime->peer_bitmap_size,
            runtime->peer_bitmap_size,
            runtime->stream_buffers + slot_index * runtime->config.stream_capacity,
            runtime->config.stream_capacity,
            runtime->scheduler, runtime->local_have_bitmap,
            runtime->local_have_capacity, unused_send, NULL,
            runtime->on_piece, runtime->piece_context) != 0 ||
        ps5tc_peer_coordinator_attach_connection(&slot->coordinator,
                                                &slot->connection) != 0 ||
        ps5tc_peer_coordinator_send_extension_handshake(&slot->coordinator) != 0 ||
        ps5tc_peer_coordinator_set_interested(&slot->coordinator, 1) != 0 ||
        ps5tc_peer_coordinator_set_extended_handler(&slot->coordinator,
            runtime->on_extended, runtime->extended_context) != 0) {
        ps5tc_peer_connection_close(&slot->connection);
        (void)ps5tc_peer_pool_mark_failed(&runtime->pool, pool_index, now_ms);
        return 0;
    }

    if (ps5tc_peer_pool_mark_connected(&runtime->pool, pool_index) != 0) {
        ps5tc_peer_connection_close(&slot->connection);
        return -1;
    }
    slot->pool_index = pool_index;
    memcpy(slot->remote_peer_id, remote_peer_id, PS5TC_PEER_ID_SIZE);
    slot->inbound = 0;
    slot->active = 1;
    slot->peer_index_assigned = 0;
    ++runtime->active_count;
    return 1;
}

static int accept_one(ps5tc_peer_runtime *runtime) {
    size_t slot_index = find_free_slot(runtime);
    peer_runtime_slot *slot;
    void *accepted_socket = NULL;
    char ipv4[16];
    uint16_t port = 0;
    uint8_t remote_reserved[8];
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE];
    int result;
    size_t i;

    if (!runtime->listener || slot_index == runtime->config.max_peers)
        return 0;
    result = runtime->listener_ops.accept_peer(
        runtime->listener_ops.context, runtime->listener, &accepted_socket,
        ipv4, &port, runtime->config.connect_timeout_ms);
    if (result <= 0) return result;
    if (!accepted_socket) return 1;

    slot = &runtime->slots[slot_index];
    memset(&slot->connection, 0, sizeof(slot->connection));
    result = ps5tc_peer_connection_accept(
        &slot->connection, &runtime->socket_ops, accepted_socket,
        runtime->info_hash, runtime->local_peer_id,
        remote_reserved, remote_peer_id);
    if (result != 0) return 1;

    if (memcmp(remote_peer_id, runtime->local_peer_id,
               PS5TC_PEER_ID_SIZE) == 0) {
        ps5tc_peer_connection_close(&slot->connection);
        return 1;
    }
    for (i = 0; i < runtime->config.max_peers; ++i) {
        if (runtime->slots[i].active &&
            memcmp(runtime->slots[i].remote_peer_id, remote_peer_id,
                   PS5TC_PEER_ID_SIZE) == 0) {
            ps5tc_peer_connection_close(&slot->connection);
            return 1;
        }
    }

    if (ps5tc_peer_coordinator_init(
            &slot->coordinator, runtime->scheduler->piece_count,
            runtime->peer_bitmaps + slot_index * runtime->peer_bitmap_size,
            runtime->peer_bitmap_size,
            runtime->stream_buffers + slot_index * runtime->config.stream_capacity,
            runtime->config.stream_capacity,
            runtime->scheduler, runtime->local_have_bitmap,
            runtime->local_have_capacity, unused_send, NULL,
            runtime->on_piece, runtime->piece_context) != 0 ||
        ps5tc_peer_coordinator_attach_connection(&slot->coordinator,
                                                &slot->connection) != 0 ||
        ps5tc_peer_coordinator_send_extension_handshake(&slot->coordinator) != 0 ||
        ps5tc_peer_coordinator_set_interested(&slot->coordinator, 1) != 0 ||
        ps5tc_peer_coordinator_set_extended_handler(&slot->coordinator,
            runtime->on_extended, runtime->extended_context) != 0) {
        ps5tc_peer_connection_close(&slot->connection);
        return 1;
    }

    slot->pool_index = SIZE_MAX;
    memcpy(slot->remote_peer_id, remote_peer_id, PS5TC_PEER_ID_SIZE);
    slot->inbound = 1;
    slot->active = 1;
    slot->peer_index_assigned = 0;
    ++runtime->active_count;
    (void)ipv4;
    (void)port;
    return 1;
}

static size_t rebuild_active_list(ps5tc_peer_runtime *runtime) {
    size_t i, count = 0;
    for (i = 0; i < runtime->config.max_peers; ++i) {
        peer_runtime_slot *slot = &runtime->slots[i];
        if (!slot->active) continue;
        if (slot->peer_index_assigned &&
            slot->coordinator.peer_index != count) {
            /* Ownership indexes change when an earlier slot disappears.
               Release old reservations before assigning the compact index. */
            (void)ps5tc_request_scheduler_release_peer(
                runtime->scheduler, slot->coordinator.peer_index);
        }
        if (ps5tc_peer_coordinator_set_peer_index(&slot->coordinator,
                                                  count) != 0) {
            return SIZE_MAX;
        }
        slot->peer_index_assigned = 1;
        runtime->active_peers[count] = &slot->coordinator;
        ++count;
    }
    return count;
}

int ps5tc_peer_runtime_create(
    ps5tc_peer_runtime **out,
    ps5tc_request_scheduler *scheduler,
    const uint8_t *local_have_bitmap, size_t local_have_capacity,
    const ps5tc_peer_socket_ops *socket_ops,
    const ps5tc_peer_listener_ops *listener_ops,
    const uint8_t info_hash[20],
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    ps5tc_peer_piece_fn on_piece, void *piece_context,
    const ps5tc_peer_runtime_config *config) {
    ps5tc_peer_runtime *runtime;
    size_t bitmap_bytes, stream_bytes, receive_bytes;

    if (!out) return -1;
    *out = NULL;
    if (!scheduler || !local_have_bitmap || !socket_ops ||
        !socket_ops->connect_peer || !socket_ops->send_bytes ||
        !socket_ops->recv_bytes || !socket_ops->close_peer ||
        !info_hash || !local_peer_id || !on_piece || !config ||
        config->max_peers == 0 || config->max_peers > UINT32_MAX ||
        config->connect_timeout_ms == 0 || config->max_connect_attempts == 0 ||
        config->initial_backoff_ms == 0 ||
        config->max_backoff_ms < config->initial_backoff_ms ||
        config->max_requests_per_pump == 0 ||
        config->stream_capacity < PS5TC_PEER_STREAM_CAPACITY ||
        config->receive_capacity == 0 || config->max_requests_per_pump > INT_MAX ||
        (config->listen_port != 0 && (!listener_ops || !listener_ops->open_listener ||
         !listener_ops->accept_peer || !listener_ops->close_listener)) ||
        scheduler->piece_count == 0 || scheduler->blocks_per_piece == 0 ||
        (size_t)scheduler->piece_count > SIZE_MAX / scheduler->blocks_per_piece ||
        scheduler->request_owner == NULL ||
        scheduler->request_owner_capacity <
            (size_t)scheduler->piece_count * scheduler->blocks_per_piece ||
        local_have_capacity < ((size_t)scheduler->piece_count + 7U) / 8U)
        return -1;

    runtime = (ps5tc_peer_runtime *)calloc(1, sizeof(*runtime));
    if (!runtime) return -1;
    runtime->scheduler = scheduler;
    runtime->local_have_bitmap = local_have_bitmap;
    runtime->local_have_capacity = local_have_capacity;
    runtime->socket_ops = *socket_ops;
    if (listener_ops) runtime->listener_ops = *listener_ops;
    memcpy(runtime->info_hash, info_hash, sizeof(runtime->info_hash));
    memcpy(runtime->local_peer_id, local_peer_id, sizeof(runtime->local_peer_id));
    runtime->on_piece = on_piece;
    runtime->piece_context = piece_context;
    runtime->config = *config;
    runtime->peer_bitmap_size = ((size_t)scheduler->piece_count + 7U) / 8U;

    if (multiply_size(config->max_peers, runtime->peer_bitmap_size,
                      &bitmap_bytes) != 0 ||
        multiply_size(config->max_peers, config->stream_capacity,
                      &stream_bytes) != 0 ||
        multiply_size(config->max_peers, config->receive_capacity,
                      &receive_bytes) != 0) {
        ps5tc_peer_runtime_destroy(runtime);
        return -1;
    }

    runtime->pool_entries = (ps5tc_peer_pool_entry *)calloc(
        config->max_peers, sizeof(*runtime->pool_entries));
    runtime->slots = (peer_runtime_slot *)calloc(
        config->max_peers, sizeof(*runtime->slots));
    runtime->active_peers = (ps5tc_peer_coordinator **)calloc(
        config->max_peers, sizeof(*runtime->active_peers));
    runtime->session_scratch = (ps5tc_peer_session *)calloc(
        config->max_peers, sizeof(*runtime->session_scratch));
    runtime->peer_results = (int *)calloc(config->max_peers,
                                          sizeof(*runtime->peer_results));
    runtime->peer_bitmaps = (uint8_t *)calloc(bitmap_bytes, 1);
    runtime->stream_buffers = (uint8_t *)malloc(stream_bytes);
    runtime->receive_buffers = (uint8_t *)malloc(receive_bytes);
    if (!runtime->pool_entries || !runtime->slots || !runtime->active_peers ||
        !runtime->session_scratch || !runtime->peer_results ||
        !runtime->peer_bitmaps || !runtime->stream_buffers ||
        !runtime->receive_buffers ||
        ps5tc_peer_pool_init(&runtime->pool, runtime->pool_entries,
                             config->max_peers, config->max_connect_attempts,
                             config->initial_backoff_ms,
                             config->max_backoff_ms) != 0) {
        ps5tc_peer_runtime_destroy(runtime);
        return -1;
    }

    if (config->listen_port != 0) {
        runtime->listener = runtime->listener_ops.open_listener(
            runtime->listener_ops.context, config->listen_port,
            (uint32_t)config->max_peers);
        if (!runtime->listener) {
            ps5tc_peer_runtime_destroy(runtime);
            return -1;
        }
    }
    *out = runtime;
    return 0;
}

int ps5tc_peer_runtime_set_extended_handler(
    ps5tc_peer_runtime *runtime, ps5tc_peer_extended_fn handler, void *context) {
    size_t i;
    if (!runtime) return -1;
    runtime->on_extended = handler;
    runtime->extended_context = context;
    for (i = 0; i < runtime->config.max_peers; ++i) {
        if (runtime->slots[i].active &&
            ps5tc_peer_coordinator_set_extended_handler(
                &runtime->slots[i].coordinator, handler, context) != 0)
            return -1;
    }
    return 0;
}

void ps5tc_peer_runtime_destroy(ps5tc_peer_runtime *runtime) {
    size_t i;
    if (!runtime) return;
    if (runtime->slots) {
        for (i = 0; i < runtime->config.max_peers; ++i) {
            if (runtime->slots[i].active)
                ps5tc_peer_connection_close(&runtime->slots[i].connection);
        }
    }
    if (runtime->listener && runtime->listener_ops.close_listener)
        runtime->listener_ops.close_listener(runtime->listener_ops.context,
                                             runtime->listener);
    free(runtime->pool_entries);
    free(runtime->slots);
    free(runtime->active_peers);
    free(runtime->session_scratch);
    free(runtime->peer_results);
    free(runtime->peer_bitmaps);
    free(runtime->stream_buffers);
    free(runtime->receive_buffers);
    free(runtime);
}

int ps5tc_peer_runtime_add_peers(ps5tc_peer_runtime *runtime,
                                 const ps5tc_tracker_peer *peers,
                                 size_t peer_count) {
    if (!runtime) return -1;
    return ps5tc_peer_pool_add(&runtime->pool, peers, peer_count);
}

int ps5tc_peer_runtime_pump(ps5tc_peer_runtime *runtime, uint64_t now_ms,
                            ps5tc_peer_runtime_stats *stats) {
    size_t i;
    int frames = 0;
    int requests = 0;
    int result;
    size_t active;

    if (!runtime || !stats) return -1;
    memset(stats, 0, sizeof(*stats));

    /* Bound each pump to one new connect and one inbound handshake so a
       slow endpoint cannot stall the UI/event loop for an entire peer batch. */
    if (runtime->active_count < runtime->config.max_peers) {
        result = connect_one(runtime, now_ms);
        if (result < 0) return -1;
    }
    if (runtime->active_count < runtime->config.max_peers) {
        result = accept_one(runtime);
        if (result < 0) return -1;
    }

    active = rebuild_active_list(runtime);
    if (active == SIZE_MAX) return -1;

    for (i = 0; i < runtime->config.max_peers; ++i) {
        peer_runtime_slot *slot = &runtime->slots[i];
        int poll_result;
        if (!slot->active) continue;
        poll_result = ps5tc_peer_coordinator_poll_connection(
            &slot->coordinator,
            runtime->receive_buffers + i * runtime->config.receive_capacity,
            runtime->config.receive_capacity);
        if (poll_result > 0) {
            if (frames > INT_MAX - poll_result) return -1;
            frames += poll_result;
        } else if (poll_result < 0) {
            close_slot(runtime, slot, now_ms, 1);
        }
    }

    active = rebuild_active_list(runtime);
    if (active == SIZE_MAX) return -1;
    if (active > 0) {
        for (i = 0; i < runtime->config.max_requests_per_pump; ++i) {
            result = ps5tc_peer_group_request_next(
                runtime->active_peers, active, runtime->session_scratch,
                runtime->config.max_peers);
            if (result < 0) return -1;
            if (result == 0) break;
            ++requests;
        }
    }

    stats->known_peers = runtime->pool.count;
    for (i = 0; i < runtime->config.max_peers; ++i)
        if (runtime->slots[i].active && runtime->slots[i].inbound)
            ++stats->known_peers;
    stats->connected_peers = active;
    stats->frames_processed = frames;
    stats->requests_sent = requests;
    return 0;
}
