#ifndef PS5TC_PEER_STREAM_H
#define PS5TC_PEER_STREAM_H

#include "peer_message.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_PEER_STREAM_CAPACITY (PS5TC_PEER_MESSAGE_MAX_SIZE + 4U)

typedef struct ps5tc_peer_stream {
    uint8_t *buffer;
    size_t capacity;
    size_t used;
    size_t ready_size;
} ps5tc_peer_stream;

/* Caller supplies a buffer large enough for one maximum-sized peer frame. */
int ps5tc_peer_stream_init(ps5tc_peer_stream *stream,
                           uint8_t *buffer, size_t capacity);

/* Appends received TCP bytes. Drain ready frames before the buffer fills. */
int ps5tc_peer_stream_feed(ps5tc_peer_stream *stream,
                           const uint8_t *data, size_t length);

/*
 * Returns 1 when a complete frame is available, 0 when more bytes are needed,
 * -1 for a malformed frame, and -2 for an unknown message ID. The returned
 * payload points into stream->buffer and remains valid until consume/feed.
 * Even an unknown frame is made ready so the caller can skip it with consume.
 */
int ps5tc_peer_stream_next(ps5tc_peer_stream *stream,
                           ps5tc_peer_message_view *out);

/* Removes the frame returned by next(), preserving any following frames. */
int ps5tc_peer_stream_consume(ps5tc_peer_stream *stream);

/* Drops buffered bytes after a fatal framing error. */
void ps5tc_peer_stream_reset(ps5tc_peer_stream *stream);

#ifdef __cplusplus
}
#endif
#endif
