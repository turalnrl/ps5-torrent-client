#include "peer_message.h"

static uint32_t read_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void write_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

int ps5tc_peer_message_parse(const uint8_t *data, size_t size,
                             ps5tc_peer_message_view *out) {
    uint32_t length;
    uint8_t id;
    if (!data || !out || size < 4) return -1;
    length = read_u32(data);
    if (length > PS5TC_PEER_MESSAGE_MAX_SIZE || (size_t)length != size - 4)
        return -1;
    out->payload = NULL;
    out->payload_size = 0;
    out->id = 0;
    out->keep_alive = length == 0;
    if (length == 0) return 0;
    if (length < 1) return -1;
    id = data[4];
    out->id = id;
    out->payload = data + 5;
    out->payload_size = length - 1;

    switch (id) {
    case PS5TC_PEER_CHOKE:
    case PS5TC_PEER_UNCHOKE:
    case PS5TC_PEER_INTERESTED:
    case PS5TC_PEER_NOT_INTERESTED:
        return length == 1 ? 0 : -1;
    case PS5TC_PEER_HAVE:
        return length == 5 ? 0 : -1;
    case PS5TC_PEER_BITFIELD:
        return length >= 2 ? 0 : -1;
    case PS5TC_PEER_REQUEST:
    case PS5TC_PEER_CANCEL:
        return length == 13 ? 0 : -1;
    case PS5TC_PEER_PIECE:
        return length >= 10 ? 0 : -1;
    case PS5TC_PEER_EXTENDED:
        return length >= 2 ? 0 : -1;
    default:
        return -2; /* Unknown extension/message ID. */
    }
}

int ps5tc_peer_message_encode_control(uint8_t id, uint8_t *out,
                                      size_t capacity, size_t *written) {
    if (!out || !written || capacity < 5 ||
        id > PS5TC_PEER_NOT_INTERESTED) return -1;
    write_u32(out, 1);
    out[4] = id;
    *written = 5;
    return 0;
}

int ps5tc_peer_message_encode_have(uint8_t id, uint32_t piece_index,
                                   uint8_t *out, size_t capacity,
                                   size_t *written) {
    if (!out || !written || capacity < 9 || id != PS5TC_PEER_HAVE)
        return -1;
    write_u32(out, 5);
    out[4] = id;
    write_u32(out + 5, piece_index);
    *written = 9;
    return 0;
}

int ps5tc_peer_message_encode_request(uint8_t id, uint32_t piece_index,
                                      uint32_t begin, uint32_t length,
                                      uint8_t *out, size_t capacity,
                                      size_t *written) {
    if (!out || !written || capacity < 17 ||
        (id != PS5TC_PEER_REQUEST && id != PS5TC_PEER_CANCEL) ||
        length == 0 || length > 16384) return -1;
    write_u32(out, 13);
    out[4] = id;
    write_u32(out + 5, piece_index);
    write_u32(out + 9, begin);
    write_u32(out + 13, length);
    *written = 17;
    return 0;
}

int ps5tc_peer_message_encode_extended(uint8_t extension_id,
                                       const uint8_t *payload,
                                       size_t payload_size,
                                       uint8_t *out, size_t capacity,
                                       size_t *written) {
    size_t frame_payload_size;
    if (!out || !written || (payload_size != 0 && !payload) ||
        payload_size > PS5TC_PEER_MESSAGE_MAX_SIZE - 2u)
        return -1;
    frame_payload_size = payload_size + 2u;
    if (capacity < frame_payload_size + PS5TC_PEER_MESSAGE_HEADER_SIZE)
        return -1;
    write_u32(out, (uint32_t)frame_payload_size);
    out[4] = PS5TC_PEER_EXTENDED;
    out[5] = extension_id;
    if (payload_size != 0) {
        /* Payload may overlap output only if caller provides a separate buffer. */
        for (size_t i = 0; i < payload_size; ++i) out[6 + i] = payload[i];
    }
    *written = frame_payload_size + PS5TC_PEER_MESSAGE_HEADER_SIZE;
    return 0;
}
