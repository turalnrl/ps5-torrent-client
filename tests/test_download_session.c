#include "download_session.h"
#include "peer_stream.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct fake_socket {
    uint8_t incoming[512];
    size_t incoming_size;
    size_t received;
    uint8_t outgoing[512];
    size_t sent;
    int closed;
    int listener_closed;
} fake_socket;

typedef struct memory_store {
    uint8_t bytes[4];
    uint8_t first[2];
    uint8_t second[2];
} memory_store;

static void *fake_connect(void *context, const char *ip, uint16_t port,
                          uint32_t timeout_ms) {
    fake_socket *socket = (fake_socket *)context;
    assert(strcmp(ip, "198.51.100.5") == 0);
    assert(port == 51413 && timeout_ms == 1000);
    return socket;
}

static void *fake_open_listener(void *context, uint16_t port,
                                uint32_t backlog) {
    assert(port == 6881 && backlog > 0);
    return context;
}

static int fake_accept_peer(void *context, void *listener, void **accepted,
                            char ipv4[16], uint16_t *port,
                            uint32_t timeout_ms) {
    assert(context == listener && accepted && ipv4 && port && timeout_ms == 1000);
    *accepted = NULL;
    return 0;
}

static void fake_close_listener(void *context, void *listener) {
    fake_socket *socket = (fake_socket *)context;
    assert(context == listener);
    ++socket->listener_closed;
}

static ptrdiff_t fake_send(void *context, void *handle,
                           const uint8_t *data, size_t length) {
    fake_socket *socket = (fake_socket *)context;
    assert(handle == socket);
    if (length > sizeof(socket->outgoing) - socket->sent) return -1;
    memcpy(socket->outgoing + socket->sent, data, length);
    socket->sent += length;
    return (ptrdiff_t)length;
}

static ptrdiff_t fake_receive(void *context, void *handle,
                              uint8_t *data, size_t capacity) {
    fake_socket *socket = (fake_socket *)context;
    size_t remaining;
    assert(handle == socket);
    if (socket->received == socket->incoming_size) return -2;
    remaining = socket->incoming_size - socket->received;
    if (capacity > remaining) capacity = remaining;
    memcpy(data, socket->incoming + socket->received, capacity);
    socket->received += capacity;
    return (ptrdiff_t)capacity;
}

static void fake_close(void *context, void *handle) {
    fake_socket *socket = (fake_socket *)context;
    assert(handle == socket);
    ++socket->closed;
}

static int fake_tracker_get(void *context, const char *url,
                            uint32_t timeout_ms, uint8_t *body,
                            size_t body_capacity, size_t *body_size,
                            unsigned *status_code) {
    static const uint8_t prefix[] = "d8:intervali1800e5:peers6:";
    static const uint8_t compact_peer[6] = {198, 51, 100, 5, 0xc8, 0xd5};
    size_t needed = sizeof(prefix) - 1 + sizeof(compact_peer) + 1;
    (void)context;
    assert(strstr(url, "info_hash=") != NULL);
    assert(strstr(url, "peer_id=") != NULL);
    assert(strstr(url, "port=6881") != NULL);
    assert(strstr(url, "event=started") != NULL);
    assert(timeout_ms == 1000 && body_capacity >= needed);
    memcpy(body, prefix, sizeof(prefix) - 1);
    memcpy(body + sizeof(prefix) - 1, compact_peer, sizeof(compact_peer));
    body[needed - 1] = 'e';
    *body_size = needed;
    *status_code = 200;
    return 0;
}

static int read_memory(void *context, const char *path, uint64_t offset,
                       uint8_t *data, size_t length) {
    memory_store *store = (memory_store *)context;
    const uint8_t *source = NULL;
    size_t source_size = 0;
    if (strcmp(path, "payload.bin") == 0) {
        source = store->bytes;
        source_size = sizeof(store->bytes);
    } else if (strcmp(path, "root/a") == 0) {
        source = store->first;
        source_size = sizeof(store->first);
    } else if (strcmp(path, "root/b") == 0) {
        source = store->second;
        source_size = sizeof(store->second);
    } else {
        return -1;
    }
    if (offset > source_size || length > source_size - (size_t)offset)
        return -1;
    memcpy(data, source + (size_t)offset, length);
    return 0;
}

static int write_memory(void *context, const char *path, uint64_t offset,
                        const uint8_t *data, size_t length) {
    memory_store *store = (memory_store *)context;
    uint8_t *target = NULL;
    size_t target_size = 0;
    if (strcmp(path, "payload.bin") == 0) {
        target = store->bytes;
        target_size = sizeof(store->bytes);
    } else if (strcmp(path, "root/a") == 0) {
        target = store->first;
        target_size = sizeof(store->first);
    } else if (strcmp(path, "root/b") == 0) {
        target = store->second;
        target_size = sizeof(store->second);
    } else {
        return -1;
    }
    if (offset > target_size || length > target_size - (size_t)offset)
        return -1;
    memcpy(target + (size_t)offset, data, length);
    return 0;
}

static void append_piece(fake_socket *socket, uint32_t begin,
                         const uint8_t data[2]) {
    uint8_t frame[15] = {
        0, 0, 0, 11, PS5TC_PEER_PIECE,
        0, 0, 0, 0,
        (uint8_t)(begin >> 24), (uint8_t)(begin >> 16),
        (uint8_t)(begin >> 8), (uint8_t)begin,
        data[0], data[1]
    };
    assert(sizeof(frame) <= sizeof(socket->incoming) - socket->incoming_size);
    memcpy(socket->incoming + socket->incoming_size, frame, sizeof(frame));
    socket->incoming_size += sizeof(frame);
}

int main(void) {
    static const uint8_t piece_hash[20] = {
        0x81,0xfe,0x8b,0xfe,0x87,0x57,0x6c,0x3e,0xcb,0x22,
        0x42,0x6f,0x8e,0x57,0x84,0x73,0x82,0x91,0x7a,0xcf
    };
    static const char prefix[] =
        "d4:infod6:lengthi4e4:name11:payload.bin"
        "12:piece lengthi4e6:pieces20:";
    static const char suffix[] = "ee";
    uint8_t torrent[sizeof(prefix) - 1 + sizeof(piece_hash) + sizeof(suffix) - 1];
    fake_socket socket;
    memory_store store = {{0}};
    ps5tc_peer_socket_ops ops;
    ps5tc_peer_listener_ops listener_ops;
    ps5tc_download_session *session = NULL;
    ps5tc_download_session_config config;
    ps5tc_download_progress progress;
    ps5tc_tracker_peer discovered[2];
    ps5tc_tracker_response tracker_response;
    uint8_t tracker_body[256];
    char failure_reason[128];
    uint8_t local_peer_id[PS5TC_PEER_ID_SIZE] = {0};
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE] = {9};
    uint8_t bitfield[] = {0, 0, 0, 2, PS5TC_PEER_BITFIELD, 0x80};
    uint8_t unchoke[] = {0, 0, 0, 1, PS5TC_PEER_UNCHOKE};
    const uint8_t first[2] = {'a', 'b'};
    const uint8_t second[2] = {'c', 'd'};
    const ps5tc_metainfo *meta;

    memcpy(torrent, prefix, sizeof(prefix) - 1);
    memcpy(torrent + sizeof(prefix) - 1, piece_hash, sizeof(piece_hash));
    memcpy(torrent + sizeof(prefix) - 1 + sizeof(piece_hash),
           suffix, sizeof(suffix) - 1);

    memset(&socket, 0, sizeof(socket));
    ops.context = &socket;
    ops.connect_peer = fake_connect;
    ops.send_bytes = fake_send;
    ops.recv_bytes = fake_receive;
    ops.close_peer = fake_close;
    memset(&listener_ops, 0, sizeof(listener_ops));
    listener_ops.context = &socket;
    listener_ops.open_listener = fake_open_listener;
    listener_ops.accept_peer = fake_accept_peer;
    listener_ops.close_listener = fake_close_listener;

    memset(&config, 0, sizeof(config));
    config.block_size = 2;
    config.peer_runtime.max_peers = 1;
    config.peer_runtime.listen_port = 6881;
    config.peer_runtime.connect_timeout_ms = 1000;
    config.peer_runtime.max_connect_attempts = 3;
    config.peer_runtime.initial_backoff_ms = 100;
    config.peer_runtime.max_backoff_ms = 400;
    config.peer_runtime.max_requests_per_pump = 2;
    config.peer_runtime.receive_capacity = 64;

    assert(ps5tc_download_session_create(&session, torrent, sizeof(torrent),
        local_peer_id, &ops, &listener_ops, NULL, write_memory, &store, &config) == 0);
    meta = ps5tc_download_session_metainfo(session);
    assert(meta && meta->total_length == 4 && meta->piece_count == 1);
    assert(ps5tc_peer_handshake_build(meta->info_hash, remote_peer_id, NULL,
                                      socket.incoming) == 0);
    socket.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE;
    assert(ps5tc_download_session_announce(session, fake_tracker_get, NULL,
        1000, "http://tracker.example/announce", 6881,
        PS5TC_TRACKER_EVENT_STARTED, tracker_body, sizeof(tracker_body),
        discovered, 2, &tracker_response, failure_reason,
        sizeof(failure_reason)) == 1);
    assert(tracker_response.peer_count == 1);
    assert(discovered[0].ip[0] == 198 && discovered[0].port == 51413);

    assert(ps5tc_download_session_pump(session, 0, &progress) == 0);
    assert(progress.connected_peers == 1);
    memcpy(socket.incoming + socket.incoming_size, bitfield, sizeof(bitfield));
    socket.incoming_size += sizeof(bitfield);
    memcpy(socket.incoming + socket.incoming_size, unchoke, sizeof(unchoke));
    socket.incoming_size += sizeof(unchoke);
    assert(ps5tc_download_session_pump(session, 10, &progress) == 0);

    append_piece(&socket, 0, first);
    append_piece(&socket, 2, second);
    assert(ps5tc_download_session_pump(session, 20, &progress) == 0);
    assert(progress.complete == 1);
    assert(progress.completed_pieces == 1 && progress.verified_bytes == 4);
    assert(progress.downloaded_bytes == 4);
    assert(memcmp(store.bytes, "abcd", 4) == 0);

    ps5tc_download_session_destroy(session);
    assert(socket.closed == 1 && socket.listener_closed == 1);

    {
        ps5tc_download_session *resume_session = NULL;
        ps5tc_download_progress resume_progress;
        memset(&socket, 0, sizeof(socket));
        memset(&store, 0, sizeof(store));
        memcpy(store.bytes, "abcd", 4);
        assert(ps5tc_download_session_create(&resume_session, torrent,
            sizeof(torrent), local_peer_id, &ops, &listener_ops,
            read_memory, write_memory, &store, &config) == 0);
        assert(ps5tc_download_session_pump(resume_session, 0,
            &resume_progress) == 0);
        assert(resume_progress.complete == 1);
        assert(resume_progress.verified_bytes == 4);
        assert(resume_progress.downloaded_bytes == 0);
        assert(resume_progress.connected_peers == 0);
        ps5tc_download_session_destroy(resume_session);
        assert(socket.listener_closed == 1);
    }

    {
        static const char multi_prefix[] =
            "d4:infod5:filesl"
            "d6:lengthi2e4:pathl1:aee"
            "d6:lengthi2e4:pathl1:beee"
            "4:name4:root12:piece lengthi4e6:pieces20:";
        uint8_t multi_torrent[sizeof(multi_prefix) - 1 +
                              sizeof(piece_hash) + sizeof(suffix) - 1];
        ps5tc_download_session *multi_session = NULL;
        ps5tc_download_progress multi_progress;
        ps5tc_tracker_response multi_tracker_response;
        ps5tc_tracker_peer multi_discovered[2];
        uint8_t multi_body[256];
        char multi_failure[128];
        const ps5tc_metainfo *multi_meta;

        memset(&socket, 0, sizeof(socket));
        memset(&store, 0, sizeof(store));
        memcpy(multi_torrent, multi_prefix, sizeof(multi_prefix) - 1);
        memcpy(multi_torrent + sizeof(multi_prefix) - 1,
               piece_hash, sizeof(piece_hash));
        memcpy(multi_torrent + sizeof(multi_prefix) - 1 + sizeof(piece_hash),
               suffix, sizeof(suffix) - 1);

        assert(ps5tc_download_session_create(&multi_session, multi_torrent,
            sizeof(multi_torrent), local_peer_id, &ops, &listener_ops, NULL, write_memory,
            &store, &config) == 0);
        multi_meta = ps5tc_download_session_metainfo(multi_session);
        assert(multi_meta && multi_meta->is_multi_file == 1);
        assert(ps5tc_metainfo_file_count(multi_meta) == 2);
        assert(ps5tc_peer_handshake_build(multi_meta->info_hash,
            remote_peer_id, NULL, socket.incoming) == 0);
        socket.incoming_size = PS5TC_PEER_HANDSHAKE_SIZE;
        assert(ps5tc_download_session_announce(multi_session,
            fake_tracker_get, NULL, 1000, "http://tracker.example/announce",
            6881, PS5TC_TRACKER_EVENT_STARTED, multi_body,
            sizeof(multi_body), multi_discovered, 2,
            &multi_tracker_response, multi_failure,
            sizeof(multi_failure)) == 1);

        assert(ps5tc_download_session_pump(multi_session, 0,
            &multi_progress) == 0);
        memcpy(socket.incoming + socket.incoming_size,
               bitfield, sizeof(bitfield));
        socket.incoming_size += sizeof(bitfield);
        memcpy(socket.incoming + socket.incoming_size,
               unchoke, sizeof(unchoke));
        socket.incoming_size += sizeof(unchoke);
        assert(ps5tc_download_session_pump(multi_session, 10,
            &multi_progress) == 0);
        append_piece(&socket, 0, first);
        append_piece(&socket, 2, second);
        assert(ps5tc_download_session_pump(multi_session, 20,
            &multi_progress) == 0);
        assert(multi_progress.complete == 1);
        assert(multi_progress.verified_bytes == 4);
        assert(multi_progress.downloaded_bytes == 4);
        assert(memcmp(store.first, "ab", 2) == 0);
        assert(memcmp(store.second, "cd", 2) == 0);
        ps5tc_download_session_destroy(multi_session);
        assert(socket.closed == 1 && socket.listener_closed == 1);
    }
    return 0;
}
