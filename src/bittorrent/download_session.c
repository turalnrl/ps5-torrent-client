#include "download_session.h"

#include "piece_assembler.h"
#include "piece_pipeline.h"
#include "peer_stream.h"
#include "request_scheduler.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct active_piece {
    ps5tc_piece_pipeline pipeline;
    ps5tc_piece_assembler assembler;
    uint8_t *buffer;
    uint8_t *bitmap;
} active_piece;

struct ps5tc_download_session {
    uint8_t *torrent_data;
    ps5tc_metainfo metainfo;
    uint8_t local_peer_id[PS5TC_PEER_ID_SIZE];
    ps5tc_storage_file *files;
    char *file_paths;
    size_t file_count;
    ps5tc_storage_read_at_fn read_at;
    ps5tc_storage_write_at_fn write_at;
    void *write_context;

    ps5tc_request_scheduler scheduler;
    uint8_t *requested_bitmap;
    uint8_t *completed_bitmap;
    uint32_t *request_owners;
    uint8_t *local_have_bitmap;
    size_t local_have_size;

    active_piece *active_pieces;
    ps5tc_piece_pipeline **pipeline_slots;
    ps5tc_piece_pipeline_group pipeline_group;

    ps5tc_peer_runtime *peer_runtime;
    ps5tc_download_session_config config;
    uint64_t downloaded_bytes;
};

static int checked_multiply(size_t a, size_t b, size_t *out) {
    if (!out || (a != 0 && b > SIZE_MAX / a)) return -1;
    *out = a * b;
    return 0;
}

static int piece_is_present(const ps5tc_download_session *session,
                            uint32_t piece_index) {
    return (session->local_have_bitmap[piece_index / 8U] &
            (uint8_t)(0x80U >> (piece_index % 8U))) != 0;
}

static void free_active_piece(ps5tc_download_session *session,
                              uint32_t piece_index) {
    active_piece *piece;
    if (!session || piece_index >= session->metainfo.piece_count) return;
    piece = &session->active_pieces[piece_index];
    session->pipeline_slots[piece_index] = NULL;
    free(piece->buffer);
    free(piece->bitmap);
    memset(piece, 0, sizeof(*piece));
}

static int create_piece_pipeline(ps5tc_download_session *session,
                                 uint32_t piece_index) {
    active_piece *active;
    uint64_t offset, piece_size;
    size_t block_count, bitmap_size;
    const uint8_t *expected_hash;

    if (!session || piece_index >= session->metainfo.piece_count ||
        piece_is_present(session, piece_index))
        return -1;
    if (session->pipeline_slots[piece_index])
        return 0;

    offset = (uint64_t)piece_index * session->metainfo.piece_length;
    if (offset >= session->metainfo.total_length) return -1;
    piece_size = session->metainfo.total_length - offset;
    if (piece_size > session->metainfo.piece_length)
        piece_size = session->metainfo.piece_length;
    if (piece_size == 0 || piece_size > SIZE_MAX) return -1;

    block_count = 1U + ((size_t)piece_size - 1U) / session->config.block_size;
    bitmap_size = 1U + (block_count - 1U) / 8U;
    active = &session->active_pieces[piece_index];
    active->buffer = (uint8_t *)malloc((size_t)piece_size);
    active->bitmap = (uint8_t *)calloc(bitmap_size, 1);
    if (!active->buffer || !active->bitmap) {
        free(active->buffer);
        free(active->bitmap);
        memset(active, 0, sizeof(*active));
        return -1;
    }

    expected_hash = session->metainfo.piece_hashes + (size_t)piece_index * 20U;
    if (ps5tc_piece_assembler_init(&active->assembler, active->buffer,
            (size_t)piece_size, active->bitmap, bitmap_size,
            (size_t)piece_size, session->config.block_size,
            expected_hash) != 0 ||
        ps5tc_piece_pipeline_init(&active->pipeline, &session->scheduler,
            &active->assembler, piece_index, session->files,
            session->file_count, session->local_have_bitmap,
            session->local_have_size, session->write_at,
            session->write_context) != 0) {
        free(active->buffer);
        free(active->bitmap);
        memset(active, 0, sizeof(*active));
        return -1;
    }

    session->pipeline_slots[piece_index] = &active->pipeline;
    return 0;
}

static int verify_existing_pieces(ps5tc_download_session *session) {
    uint32_t piece;
    if (!session || !session->read_at) return 0;
    for (piece = 0; piece < session->metainfo.piece_count; ++piece) {
        uint64_t offset = (uint64_t)piece * session->metainfo.piece_length;
        uint64_t piece_size64 = session->metainfo.total_length - offset;
        size_t piece_size, blocks, bitmap_size, begin;
        uint8_t *buffer, *bitmap, *block_buffer;
        ps5tc_piece_assembler assembler;
        const uint8_t *expected_hash;
        int result = 0;

        if (piece_size64 > session->metainfo.piece_length)
            piece_size64 = session->metainfo.piece_length;
        if (piece_size64 == 0 || piece_size64 > SIZE_MAX) return -1;
        piece_size = (size_t)piece_size64;
        blocks = 1U + (piece_size - 1U) / session->config.block_size;
        bitmap_size = 1U + (blocks - 1U) / 8U;
        buffer = (uint8_t *)malloc(piece_size);
        bitmap = (uint8_t *)calloc(bitmap_size, 1);
        block_buffer = (uint8_t *)malloc(session->config.block_size);
        if (!buffer || !bitmap || !block_buffer) {
            free(buffer);
            free(bitmap);
            free(block_buffer);
            return -1;
        }
        if (ps5tc_storage_read_range(session->files, session->file_count,
                offset, buffer, piece_size, session->read_at,
                session->write_context) != 0) {
            free(buffer);
            free(bitmap);
            free(block_buffer);
            continue;
        }
        expected_hash = session->metainfo.piece_hashes + (size_t)piece * 20U;
        if (ps5tc_piece_assembler_init(&assembler, buffer, piece_size,
                bitmap, bitmap_size, piece_size, session->config.block_size,
                expected_hash) != 0) {
            free(buffer);
            free(bitmap);
            free(block_buffer);
            return -1;
        }
        for (begin = 0; begin < piece_size; begin += session->config.block_size) {
            size_t length = piece_size - begin;
            if (length > session->config.block_size)
                length = session->config.block_size;
            memcpy(block_buffer, buffer + begin, length);
            result = ps5tc_piece_assembler_add_block(
                &assembler, (uint32_t)begin, block_buffer, (uint32_t)length);
            if (result < 0) break;
        }
        if (result == 1) {
            session->local_have_bitmap[piece / 8U] |=
                (uint8_t)(0x80U >> (piece % 8U));
        }
        free(buffer);
        free(bitmap);
        free(block_buffer);
    }
    return 0;
}

static int on_peer_piece(void *context, uint32_t piece_index, uint32_t begin,
                         const uint8_t *data, uint32_t length) {
    ps5tc_download_session *session = (ps5tc_download_session *)context;
    int result;
    if (!session || piece_index >= session->metainfo.piece_count) return -1;
    if (piece_is_present(session, piece_index)) return -1;
    if (create_piece_pipeline(session, piece_index) != 0) return -1;

    result = ps5tc_piece_pipeline_peer_callback(
        &session->pipeline_group, piece_index, begin, data, length);
    if (result < 0) return -1;
    if (UINT64_MAX - session->downloaded_bytes < length)
        session->downloaded_bytes = UINT64_MAX;
    else
        session->downloaded_bytes += length;
    /* A successful storage commit marks local_have; its transient buffers can
       then be released. A failed commit leaves verified bytes for retry. */
    if (piece_is_present(session, piece_index))
        free_active_piece(session, piece_index);
    return 0;
}

static int retry_piece_commits(ps5tc_download_session *session) {
    size_t committed = 0, pending = 0, i;
    int result = ps5tc_piece_pipeline_group_retry_commits(
        &session->pipeline_group, &committed, &pending);
    if (result < 0) return -1;
    for (i = 0; i < session->metainfo.piece_count; ++i) {
        if (session->pipeline_slots[i] && piece_is_present(session, (uint32_t)i))
            free_active_piece(session, (uint32_t)i);
    }
    return pending == 0 ? 0 : 1;
}

void ps5tc_download_session_destroy(ps5tc_download_session *session) {
    size_t i;
    if (!session) return;
    ps5tc_peer_runtime_destroy(session->peer_runtime);
    if (session->active_pieces) {
        for (i = 0; i < session->metainfo.piece_count; ++i) {
            free(session->active_pieces[i].buffer);
            free(session->active_pieces[i].bitmap);
        }
    }
    free(session->torrent_data);
    free(session->files);
    free(session->file_paths);
    free(session->requested_bitmap);
    free(session->completed_bitmap);
    free(session->request_owners);
    free(session->local_have_bitmap);
    free(session->active_pieces);
    free(session->pipeline_slots);
    free(session);
}

int ps5tc_download_session_create(
    ps5tc_download_session **out,
    const uint8_t *torrent_data, size_t torrent_size,
    const uint8_t local_peer_id[PS5TC_PEER_ID_SIZE],
    const ps5tc_peer_socket_ops *socket_ops,
    const ps5tc_peer_listener_ops *listener_ops,
    ps5tc_storage_read_at_fn read_at,
    ps5tc_storage_write_at_fn write_at, void *write_context,
    const ps5tc_download_session_config *config) {
    ps5tc_download_session *session;
    size_t file_path_bytes, slots, bitmap_bytes, local_have_size, owner_bytes;
    uint64_t blocks_per_piece;
    size_t i;
    ps5tc_peer_runtime_config peer_config;

    if (!out) return -1;
    *out = NULL;
    if (!torrent_data || torrent_size == 0 || !local_peer_id || !socket_ops ||
        !write_at || !config || config->block_size > PS5TC_PIECE_BLOCK_MAX ||
        (config->block_size == 0) || config->peer_runtime.max_peers == 0)
        return -1;

    session = (ps5tc_download_session *)calloc(1, sizeof(*session));
    if (!session) return -1;
    session->config = *config;
    memcpy(session->local_peer_id, local_peer_id, sizeof(session->local_peer_id));
    session->read_at = read_at;
    session->write_at = write_at;
    session->write_context = write_context;

    session->torrent_data = (uint8_t *)malloc(torrent_size);
    if (!session->torrent_data) goto fail;
    memcpy(session->torrent_data, torrent_data, torrent_size);
    if (ps5tc_metainfo_parse(session->torrent_data, torrent_size,
                             &session->metainfo) != 0)
        goto fail;

    session->file_count = ps5tc_metainfo_file_count(&session->metainfo);
    if (session->file_count == 0 ||
        checked_multiply(session->file_count, PS5TC_METAINFO_PATH_MAX,
                         &file_path_bytes) != 0)
        goto fail;
    session->files = (ps5tc_storage_file *)calloc(
        session->file_count, sizeof(*session->files));
    session->file_paths = (char *)calloc(file_path_bytes, 1);
    if (!session->files || !session->file_paths) goto fail;
    for (i = 0; i < session->file_count; ++i) {
        uint64_t length = 0;
        char *path = session->file_paths + i * PS5TC_METAINFO_PATH_MAX;
        if (ps5tc_metainfo_file(&session->metainfo, i, path,
                PS5TC_METAINFO_PATH_MAX, &length) != 0)
            goto fail;
        session->files[i].relative_path = path;
        session->files[i].length = length;
    }

    blocks_per_piece = session->metainfo.piece_length / config->block_size;
    if (session->metainfo.piece_length % config->block_size) ++blocks_per_piece;
    if (blocks_per_piece == 0 || blocks_per_piece > UINT32_MAX ||
        (uint64_t)session->metainfo.piece_count >
            (uint64_t)SIZE_MAX / blocks_per_piece)
        goto fail;
    slots = (size_t)((uint64_t)session->metainfo.piece_count * blocks_per_piece);
    if (slots > SIZE_MAX - 7U) goto fail;
    bitmap_bytes = (slots + 7U) / 8U;
    if (checked_multiply(slots, sizeof(uint32_t), &owner_bytes) != 0)
        goto fail;
    local_have_size = ((size_t)session->metainfo.piece_count + 7U) / 8U;

    session->requested_bitmap = (uint8_t *)calloc(bitmap_bytes, 1);
    session->completed_bitmap = (uint8_t *)calloc(bitmap_bytes, 1);
    session->request_owners = (uint32_t *)malloc(owner_bytes);
    session->local_have_bitmap = (uint8_t *)calloc(local_have_size, 1);
    session->active_pieces = (active_piece *)calloc(
        session->metainfo.piece_count, sizeof(*session->active_pieces));
    session->pipeline_slots = (ps5tc_piece_pipeline **)calloc(
        session->metainfo.piece_count, sizeof(*session->pipeline_slots));
    if (!session->requested_bitmap || !session->completed_bitmap ||
        !session->request_owners || !session->local_have_bitmap ||
        !session->active_pieces || !session->pipeline_slots)
        goto fail;
    session->local_have_size = local_have_size;
    session->pipeline_group.pipelines = session->pipeline_slots;
    session->pipeline_group.pipeline_count = session->metainfo.piece_count;

    if (ps5tc_request_scheduler_init(&session->scheduler,
            session->metainfo.piece_count, session->metainfo.piece_length,
            session->metainfo.total_length, config->block_size,
            session->requested_bitmap, session->completed_bitmap,
            bitmap_bytes) != 0 ||
        ps5tc_request_scheduler_set_owner_storage(&session->scheduler,
            session->request_owners, slots) != 0)
        goto fail;

    if (verify_existing_pieces(session) != 0) goto fail;

    peer_config = config->peer_runtime;
    if (peer_config.stream_capacity == 0)
        peer_config.stream_capacity = PS5TC_PEER_STREAM_CAPACITY;
    if (peer_config.receive_capacity == 0)
        peer_config.receive_capacity = 16384;
    if (peer_config.max_requests_per_pump == 0)
        peer_config.max_requests_per_pump = 8;
    if (ps5tc_peer_runtime_create(&session->peer_runtime,
            &session->scheduler, session->local_have_bitmap,
            session->local_have_size, socket_ops, listener_ops,
            session->metainfo.info_hash, local_peer_id,
            on_peer_piece, session, &peer_config) != 0)
        goto fail;

    session->config.peer_runtime = peer_config;
    *out = session;
    return 0;

fail:
    ps5tc_download_session_destroy(session);
    return -1;
}

int ps5tc_download_session_add_peers(ps5tc_download_session *session,
                                     const ps5tc_tracker_peer *peers,
                                     size_t peer_count) {
    if (!session) return -1;
    return ps5tc_peer_runtime_add_peers(session->peer_runtime, peers, peer_count);
}

int ps5tc_download_session_announce(
    ps5tc_download_session *session,
    ps5tc_http_get_fn get, void *http_context, uint32_t timeout_ms,
    const char *announce_url, uint16_t listen_port,
    ps5tc_tracker_event event,
    uint8_t *response_body, size_t response_body_capacity,
    ps5tc_tracker_peer *peers, size_t peer_capacity,
    ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity) {
    uint64_t verified = 0;
    uint64_t left;
    uint32_t piece;
    int result;
    if (!session || !get || !announce_url || !listen_port ||
        session->config.peer_runtime.listen_port != listen_port ||
        !response_body || response_body_capacity == 0 ||
        !peers || peer_capacity == 0 || !response)
        return -1;
    for (piece = 0; piece < session->metainfo.piece_count; ++piece) {
        if (piece_is_present(session, piece)) {
            uint64_t offset = (uint64_t)piece * session->metainfo.piece_length;
            uint64_t length = session->metainfo.total_length - offset;
            if (length > session->metainfo.piece_length)
                length = session->metainfo.piece_length;
            verified += length;
        }
    }
    left = session->metainfo.total_length - verified;
    result = ps5tc_tracker_http_announce(
        get, http_context, timeout_ms, announce_url,
        session->metainfo.info_hash, session->local_peer_id, listen_port,
        0, session->downloaded_bytes, left, event, response_body, response_body_capacity,
        peers, peer_capacity, response, failure_reason,
        failure_reason_capacity);
    if (result != 0) return result;
    return ps5tc_download_session_add_peers(session, peers, response->peer_count);
}

int ps5tc_download_session_pump(ps5tc_download_session *session,
                                uint64_t now_ms,
                                ps5tc_download_progress *progress) {
    ps5tc_peer_runtime_stats stats;
    uint32_t piece;
    int retry_result;
    if (!session || !progress) return -1;
    retry_result = retry_piece_commits(session);
    if (retry_result < 0) return -1;
    if (ps5tc_peer_runtime_pump(session->peer_runtime, now_ms, &stats) != 0)
        return -1;
    retry_result = retry_piece_commits(session);
    if (retry_result < 0) return -1;

    memset(progress, 0, sizeof(*progress));
    progress->total_pieces = session->metainfo.piece_count;
    progress->total_bytes = session->metainfo.total_length;
    progress->downloaded_bytes = session->downloaded_bytes;
    progress->connected_peers = stats.connected_peers;
    progress->known_peers = stats.known_peers;
    for (piece = 0; piece < session->metainfo.piece_count; ++piece) {
        if (piece_is_present(session, piece)) {
            uint64_t offset = (uint64_t)piece * session->metainfo.piece_length;
            uint64_t length = session->metainfo.total_length - offset;
            if (length > session->metainfo.piece_length)
                length = session->metainfo.piece_length;
            ++progress->completed_pieces;
            progress->verified_bytes += length;
        }
    }
    progress->complete = progress->completed_pieces == progress->total_pieces;
    return 0;
}

const ps5tc_metainfo *ps5tc_download_session_metainfo(
    const ps5tc_download_session *session) {
    return session ? &session->metainfo : NULL;
}
