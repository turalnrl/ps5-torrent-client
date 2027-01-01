#include "peer_stream.h"

#include <string.h>

static uint32_t read_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

int ps5tc_peer_stream_init(ps5tc_peer_stream *s,
                           uint8_t *buffer, size_t capacity)
{
    if (s == NULL || buffer == NULL ||
        capacity < PS5TC_PEER_STREAM_CAPACITY) {
        return -1;
    }
    s->buffer = buffer;
    s->capacity = capacity;
    s->used = 0;
    s->ready_size = 0;
    return 0;
}

int ps5tc_peer_stream_feed(ps5tc_peer_stream *s,
                           const uint8_t *data, size_t length)
{
    if (s == NULL || s->buffer == NULL || (data == NULL && length != 0) ||
        s->used > s->capacity || length > s->capacity - s->used) {
        return -1;
    }
    if (length != 0) {
        memcpy(s->buffer + s->used, data, length);
        s->used += length;
    }
    return 0;
}

int ps5tc_peer_stream_next(ps5tc_peer_stream *s,
                           ps5tc_peer_message_view *out)
{
    uint32_t payload_length;
    size_t frame_size;
    int result;

    if (s == NULL || s->buffer == NULL || out == NULL) {
        return -1;
    }
    if (s->ready_size != 0) {
        result = ps5tc_peer_message_parse(s->buffer, s->ready_size, out);
        return result == 0 ? 1 : result;
    }
    if (s->used < PS5TC_PEER_MESSAGE_HEADER_SIZE) {
        return 0;
    }
    payload_length = read_u32(s->buffer);
    if (payload_length > PS5TC_PEER_MESSAGE_MAX_SIZE) {
        return -1;
    }
    frame_size = PS5TC_PEER_MESSAGE_HEADER_SIZE + (size_t)payload_length;
    if (s->used < frame_size) {
        return 0;
    }
    result = ps5tc_peer_message_parse(s->buffer, frame_size, out);
    if (result == -1) {
        return -1;
    }
    s->ready_size = frame_size;
    return result == -2 ? -2 : 1;
}

int ps5tc_peer_stream_consume(ps5tc_peer_stream *s)
{
    if (s == NULL || s->buffer == NULL || s->ready_size == 0 ||
        s->ready_size > s->used) {
        return -1;
    }
    s->used -= s->ready_size;
    if (s->used != 0) {
        memmove(s->buffer, s->buffer + s->ready_size, s->used);
    }
    s->ready_size = 0;
    return 0;
}

void ps5tc_peer_stream_reset(ps5tc_peer_stream *s)
{
    if (s == NULL) {
        return;
    }
    s->used = 0;
    s->ready_size = 0;
}
