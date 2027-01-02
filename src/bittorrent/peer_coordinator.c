#include "peer_coordinator.h"

#include <string.h>
#include <limits.h>

static int connection_send(void *context, const uint8_t *data, size_t length)
{
    return ps5tc_peer_connection_send((ps5tc_peer_connection *)context,
                                      data, length);
}


int ps5tc_peer_coordinator_init(ps5tc_peer_coordinator *c,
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
                                void *piece_context)
{
    size_t slots;
    size_t needed_have;

    if (c == NULL || scheduler == NULL || local_have_bitmap == NULL ||
        send == NULL || on_piece == NULL || piece_count == 0 ||
        scheduler->piece_count != piece_count ||
        scheduler->request_owner == NULL || scheduler->blocks_per_piece == 0 ||
        (size_t)piece_count > SIZE_MAX / scheduler->blocks_per_piece) {
        return -1;
    }
    slots = (size_t)piece_count * scheduler->blocks_per_piece;
    needed_have = ((size_t)piece_count + 7U) / 8U;
    if (scheduler->request_owner_capacity < slots ||
        local_have_capacity < needed_have) {
        return -1;
    }

    memset(c, 0, sizeof(*c));
    if (ps5tc_peer_session_init(&c->session, piece_count, peer_bitmap,
                                peer_bitmap_capacity) != 0 ||
        ps5tc_peer_stream_init(&c->stream, stream_buffer,
                               stream_capacity) != 0) {
        return -1;
    }
    c->peer_index = 0;
    c->scheduler = scheduler;
    c->local_have_bitmap = local_have_bitmap;
    c->local_have_capacity = local_have_capacity;
    c->send = send;
    c->send_context = send_context;
    c->on_piece = on_piece;
    c->piece_context = piece_context;
    return 0;
}


int ps5tc_peer_coordinator_send_extension_handshake(
    ps5tc_peer_coordinator *c)
{
    static const uint8_t payload[] = "d1:md11:ut_metadatai1eee";
    uint8_t frame[64];
    size_t written = 0;
    if (!c || !c->send ||
        ps5tc_peer_message_encode_extended(0, payload, sizeof(payload) - 1u,
            frame, sizeof(frame), &written) != 0)
        return -1;
    return c->send(c->send_context, frame, written);
}

int ps5tc_peer_coordinator_set_extended_handler(
    ps5tc_peer_coordinator *c, ps5tc_peer_extended_fn handler, void *context)
{
    if (c == NULL) return -1;
    c->on_extended = handler;
    c->extended_context = context;
    return 0;
}

int ps5tc_peer_coordinator_attach_connection(
    ps5tc_peer_coordinator *c, ps5tc_peer_connection *connection)
{
    if (c == NULL || connection == NULL || !connection->active ||
        connection->socket == NULL) {
        return -1;
    }
    c->connection = connection;
    c->send = connection_send;
    c->send_context = connection;
    return 0;
}

int ps5tc_peer_coordinator_poll_connection(
    ps5tc_peer_coordinator *c, uint8_t *receive_buffer,
    size_t receive_capacity)
{
    ptrdiff_t received;
    size_t available;

    if (c == NULL || c->connection == NULL || receive_buffer == NULL ||
        receive_capacity == 0 || !c->connection->active) {
        return -1;
    }
    if (c->stream.used > c->stream.capacity) {
        return -1;
    }
    available = c->stream.capacity - c->stream.used;
    if (available == 0) {
        return -1;
    }
    if (receive_capacity > available) {
        receive_capacity = available;
    }
    received = ps5tc_peer_connection_receive(c->connection, receive_buffer,
                                             receive_capacity);
    if (received == -2) {
        return 0; /* Nonblocking socket has no data ready yet. */
    }
    if (received <= 0) {
        /* Do not let the group scheduler select a disconnected peer. */
        c->session.peer_choking = 1;
        /* A dead transport must not leave this peer's block reservations stuck. */
        if (ps5tc_request_scheduler_release_peer(c->scheduler,
                                                 c->peer_index) < 0) {
            return -1;
        }
        return received == 0 ? -2 : -1;
    }
    {
        int processed = ps5tc_peer_coordinator_feed(
            c, receive_buffer, (size_t)received);
        if (processed < 0) {
            c->session.peer_choking = 1;
            (void)ps5tc_request_scheduler_release_peer(c->scheduler,
                                                       c->peer_index);
        }
        return processed;
    }
}


int ps5tc_peer_group_poll_connections(
    ps5tc_peer_coordinator *const *peers, size_t peer_count,
    uint8_t *receive_buffers, size_t receive_stride,
    size_t receive_capacity, int *peer_results, size_t results_capacity)
{
    size_t i;
    int total_frames = 0;

    if (peers == NULL || peer_count == 0 || receive_buffers == NULL ||
        receive_stride == 0 || receive_capacity == 0 ||
        receive_capacity > receive_stride || peer_results == NULL ||
        results_capacity < peer_count ||
        peer_count - 1 > SIZE_MAX / receive_stride) {
        return -1;
    }

    for (i = 0; i < peer_count; ++i) {
        int result;
        if (peers[i] == NULL) {
            result = -1;
        } else {
            result = ps5tc_peer_coordinator_poll_connection(
                peers[i], receive_buffers + i * receive_stride,
                receive_capacity);
        }
        peer_results[i] = result;
        if (result > 0) {
            if (total_frames > INT_MAX - result) {
                return -1;
            }
            total_frames += result;
        }
    }
    return total_frames;
}

int ps5tc_peer_coordinator_set_peer_index(ps5tc_peer_coordinator *c,
                                          size_t peer_index)
{
    if (c == NULL || c->scheduler == NULL || peer_index > UINT32_MAX) {
        return -1;
    }
    c->peer_index = peer_index;
    return 0;
}

int ps5tc_peer_coordinator_set_interested(ps5tc_peer_coordinator *c,
                                          int interested)
{
    uint8_t message[5];
    size_t written = 0;
    uint8_t id;

    if (c == NULL || c->send == NULL) {
        return -1;
    }
    interested = interested != 0;
    if (c->session.local_interested == interested) {
        return 0;
    }
    id = interested ? PS5TC_PEER_INTERESTED : PS5TC_PEER_NOT_INTERESTED;
    if (ps5tc_peer_message_encode_control(id, message, sizeof(message),
                                          &written) != 0 ||
        c->send(c->send_context, message, written) != 0) {
        return -1;
    }
    return ps5tc_peer_session_set_local_interest(&c->session, interested);
}

int ps5tc_peer_coordinator_feed(ps5tc_peer_coordinator *c,
                                const uint8_t *data, size_t length)
{
    int processed = 0;

    if (c == NULL || c->scheduler == NULL || c->send == NULL ||
        c->on_piece == NULL ||
        ps5tc_peer_stream_feed(&c->stream, data, length) != 0) {
        return -1;
    }

    for (;;) {
        ps5tc_peer_message_view message;
        ps5tc_peer_event event;
        int next = ps5tc_peer_stream_next(&c->stream, &message);

        if (next == 0) {
            break;
        }
        if (next == -1) {
            return -1;
        }
        if (next == -2) {
            if (ps5tc_peer_stream_consume(&c->stream) != 0) {
                return -1;
            }
            ++processed;
            continue;
        }
        if (ps5tc_peer_session_apply(&c->session, &message, &event) != 0) {
            return -1;
        }

        if (!message.keep_alive && message.id == PS5TC_PEER_CHOKE) {
            if (ps5tc_request_scheduler_release_peer(c->scheduler, c->peer_index) < 0) {
                return -1;
            }
        } else if (event.type == PS5TC_PEER_EVENT_EXTENDED) {
            if (c->on_extended && c->on_extended(c->extended_context,
                    c->peer_index, event.extension_id,
                    event.extension_payload, event.extension_payload_size) != 0)
                return -1;
        } else if (event.type == PS5TC_PEER_EVENT_PIECE) {
            if (ps5tc_request_scheduler_is_requested_by_peer(
                    c->scheduler, c->peer_index, event.piece_index,
                    event.begin, event.block_length) != 1 ||
                c->on_piece(c->piece_context, event.piece_index, event.begin,
                            event.block_data, event.block_length) < 0) {
                return -1;
            }
        }

        if (ps5tc_peer_stream_consume(&c->stream) != 0) {
            return -1;
        }
        ++processed;
    }
    return processed;
}

int ps5tc_peer_coordinator_request_next(ps5tc_peer_coordinator *c)
{
    ps5tc_block_request request;
    uint8_t message[17];
    size_t written = 0;
    int result;

    if (c == NULL || c->scheduler == NULL || c->send == NULL ||
        c->peer_index != 0 || c->session.peer_choking) {
        return c != NULL && c->session.peer_choking ? 0 : -1;
    }
    result = ps5tc_request_scheduler_next(c->scheduler, &c->session, 1,
                                          c->local_have_bitmap,
                                          c->local_have_capacity, &request);
    if (result <= 0) {
        return result;
    }
    if (request.peer_index != 0 ||
        ps5tc_peer_message_encode_request(PS5TC_PEER_REQUEST,
                                          request.piece_index, request.begin,
                                          request.length, message,
                                          sizeof(message), &written) != 0) {
        (void)ps5tc_request_scheduler_release(c->scheduler,
                                              request.piece_index,
                                              request.begin, request.length);
        return -1;
    }
    if (c->send(c->send_context, message, written) != 0) {
        (void)ps5tc_request_scheduler_release(c->scheduler,
                                              request.piece_index,
                                              request.begin, request.length);
        return -1;
    }
    return 1;
}

int ps5tc_peer_group_request_next(ps5tc_peer_coordinator *const *peers,
                                  size_t peer_count,
                                  ps5tc_peer_session *session_scratch,
                                  size_t scratch_capacity)
{
    ps5tc_request_scheduler *scheduler;
    const uint8_t *local_have;
    size_t local_have_capacity;
    ps5tc_block_request request;
    uint8_t message[17];
    size_t written = 0;
    int result;

    if (peers == NULL || peer_count == 0 || peer_count > UINT32_MAX ||
        session_scratch == NULL || scratch_capacity < peer_count ||
        peers[0] == NULL || peers[0]->scheduler == NULL) {
        return -1;
    }

    scheduler = peers[0]->scheduler;
    local_have = peers[0]->local_have_bitmap;
    local_have_capacity = peers[0]->local_have_capacity;

    for (size_t i = 0; i < peer_count; ++i) {
        if (peers[i] == NULL || peers[i]->scheduler != scheduler ||
            peers[i]->peer_index != i || peers[i]->send == NULL ||
            peers[i]->local_have_bitmap != local_have ||
            peers[i]->local_have_capacity != local_have_capacity) {
            return -1;
        }
        session_scratch[i] = peers[i]->session;
    }

    result = ps5tc_request_scheduler_next(scheduler, session_scratch,
                                          peer_count, local_have,
                                          local_have_capacity, &request);
    if (result <= 0) {
        return result;
    }
    if (request.peer_index >= peer_count ||
        ps5tc_peer_message_encode_request(PS5TC_PEER_REQUEST,
                                          request.piece_index, request.begin,
                                          request.length, message,
                                          sizeof(message), &written) != 0) {
        (void)ps5tc_request_scheduler_release(scheduler, request.piece_index,
                                              request.begin, request.length);
        return -1;
    }
    if (peers[request.peer_index]->send(
            peers[request.peer_index]->send_context, message, written) != 0) {
        (void)ps5tc_request_scheduler_release(scheduler, request.piece_index,
                                              request.begin, request.length);
        return -1;
    }
    return 1;
}

