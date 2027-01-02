#include "peer_extension.h"

#include <string.h>

#define MAX_DEPTH 16u

typedef struct cursor { const uint8_t *p; const uint8_t *end; } cursor;

static int parse_bytes(cursor *c, const uint8_t **value, size_t *length) {
    size_t n = 0;
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') return -1;
    if (*c->p == '0' && c->p + 1 < c->end && c->p[1] >= '0' && c->p[1] <= '9') return -1;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        unsigned digit = (unsigned)(*c->p++ - '0');
        if (n > (SIZE_MAX - digit) / 10u) return -1;
        n = n * 10u + digit;
    }
    if (c->p >= c->end || *c->p++ != ':' || n > (size_t)(c->end - c->p)) return -1;
    if (value) *value = c->p;
    if (length) *length = n;
    c->p += n;
    return 0;
}

static int parse_integer(cursor *c, int64_t *value) {
    int negative = 0;
    uint64_t n = 0;
    if (c->p >= c->end || *c->p++ != 'i') return -1;
    if (c->p < c->end && *c->p == '-') { negative = 1; ++c->p; }
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') return -1;
    if (*c->p == '0' && c->p + 1 < c->end && c->p[1] == 'e') return -1;
    if (negative && *c->p == '0') return -1;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        unsigned digit = (unsigned)(*c->p++ - '0');
        if (n > (UINT64_MAX - digit) / 10u) return -1;
        n = n * 10u + digit;
    }
    if (c->p >= c->end || *c->p++ != 'e' ||
        (!negative && n > INT64_MAX) || (negative && n > (uint64_t)INT64_MAX + 1u)) return -1;
    if (value) *value = negative ? (n == (uint64_t)INT64_MAX + 1u ? INT64_MIN : -(int64_t)n) : (int64_t)n;
    return 0;
}

static int skip_value(cursor *c, unsigned depth) {
    uint8_t type;
    if (depth > MAX_DEPTH || c->p >= c->end) return -1;
    type = *c->p;
    if (type == 'i') return parse_integer(c, NULL);
    if (type == 'l') {
        ++c->p;
        while (c->p < c->end && *c->p != 'e')
            if (skip_value(c, depth + 1) != 0) return -1;
        if (c->p >= c->end) return -1;
        ++c->p; return 0;
    }
    if (type == 'd') {
        ++c->p;
        while (c->p < c->end && *c->p != 'e')
            if (parse_bytes(c, NULL, NULL) != 0 || skip_value(c, depth + 1) != 0) return -1;
        if (c->p >= c->end) return -1;
        ++c->p; return 0;
    }
    return parse_bytes(c, NULL, NULL);
}

static int key_is(const uint8_t *key, size_t n, const char *literal) {
    size_t expected = strlen(literal);
    return n == expected && memcmp(key, literal, n) == 0;
}

int ps5tc_peer_extension_parse_handshake(const uint8_t *data, size_t size,
                                         ps5tc_peer_extension_handshake *out) {
    cursor c;
    uint8_t metadata_id = 0;
    uint32_t metadata_size = 0;
    int have_mapping = 0, have_size = 0;
    const uint8_t *previous_key = NULL;
    size_t previous_len = 0;
    if (!data || !out || size < 2) return -1;
    c.p = data; c.end = data + size;
    if (*c.p++ != 'd') return -1;
    while (c.p < c.end && *c.p != 'e') {
        const uint8_t *key; size_t key_len;
        if (parse_bytes(&c, &key, &key_len) != 0) return -1;
        if (previous_key) {
            size_t common = previous_len < key_len ? previous_len : key_len;
            int cmp = memcmp(previous_key, key, common);
            if (cmp > 0 || (cmp == 0 && previous_len >= key_len)) return -1;
        }
        previous_key = key; previous_len = key_len;
        if (key_is(key, key_len, "m")) {
            if (c.p >= c.end || *c.p++ != 'd') return -1;
            const uint8_t *prev = NULL; size_t prev_len = 0;
            while (c.p < c.end && *c.p != 'e') {
                const uint8_t *mk; size_t mkl; int64_t id;
                if (parse_bytes(&c, &mk, &mkl) != 0) return -1;
                if (prev) {
                    size_t common = prev_len < mkl ? prev_len : mkl;
                    int cmp = memcmp(prev, mk, common);
                    if (cmp > 0 || (cmp == 0 && prev_len >= mkl)) return -1;
                }
                prev = mk; prev_len = mkl;
                if (parse_integer(&c, &id) != 0 || id < 1 || id > 255) return -1;
                if (key_is(mk, mkl, "ut_metadata")) { metadata_id = (uint8_t)id; have_mapping = 1; }
            }
            if (c.p >= c.end) return -1;
            ++c.p;
        } else if (key_is(key, key_len, "metadata_size")) {
            int64_t n;
            if (parse_integer(&c, &n) != 0 || n < 1 || n > (int64_t)PS5TC_PEER_METADATA_MAX_SIZE) return -1;
            metadata_size = (uint32_t)n; have_size = 1;
        } else if (skip_value(&c, 0) != 0) return -1;
    }
    if (c.p >= c.end || *c.p++ != 'e' || c.p != c.end || !have_mapping || !have_size) return -1;
    out->ut_metadata_id = metadata_id; out->metadata_size = metadata_size;
    return 0;
}

int ps5tc_ut_metadata_parse(const uint8_t *data, size_t size,
                            ps5tc_ut_metadata_message *out) {
    cursor c;
    int64_t type, piece;
    const uint8_t *prev = NULL;
    size_t prev_len = 0;
    int have_type = 0, have_piece = 0;
    if (!data || !out || size < 2 || *data != 'd') return -1;
    c.p = data + 1; c.end = data + size;
    while (c.p < c.end && *c.p != 'e') {
        const uint8_t *key; size_t key_len;
        if (parse_bytes(&c, &key, &key_len) != 0) return -1;
        if (prev) {
            size_t common = prev_len < key_len ? prev_len : key_len;
            int cmp = memcmp(prev, key, common);
            if (cmp > 0 || (cmp == 0 && prev_len >= key_len)) return -1;
        }
        prev = key; prev_len = key_len;
        if (key_is(key, key_len, "msg_type")) {
            if (parse_integer(&c, &type) != 0 || type < 0 || type > 2) return -1;
            have_type = 1;
        } else if (key_is(key, key_len, "piece")) {
            if (parse_integer(&c, &piece) != 0 || piece < 0 || piece > UINT32_MAX) return -1;
            have_piece = 1;
        } else if (skip_value(&c, 0) != 0) return -1;
    }
    if (c.p >= c.end || *c.p++ != 'e' || !have_type || !have_piece) return -1;
    out->type = (ps5tc_ut_metadata_type)type;
    out->piece = (uint32_t)piece;
    out->block = NULL; out->block_size = 0;
    if (out->type == PS5TC_UT_METADATA_DATA) {
        size_t remaining = (size_t)(c.end - c.p);
        if (remaining == 0 || remaining > PS5TC_PEER_METADATA_BLOCK_SIZE) return -1;
        out->block = c.p; out->block_size = remaining;
    } else if (c.p != c.end) return -1;
    return 0;
}

int ps5tc_ut_metadata_encode_control(ps5tc_ut_metadata_type type, uint32_t piece,
                                     uint8_t *out, size_t capacity, size_t *written) {
    static const uint8_t prefix_request[] = "d8:msg_typei0e5:piecei";
    static const uint8_t prefix_reject[] = "d8:msg_typei2e5:piecei";
    const uint8_t *prefix;
    size_t prefix_size, digits = 1;
    char number[10];
    uint32_t n = piece;
    size_t total, i;
    if (!out || !written || (type != PS5TC_UT_METADATA_REQUEST && type != PS5TC_UT_METADATA_REJECT)) return -1;
    prefix = type == PS5TC_UT_METADATA_REQUEST ? prefix_request : prefix_reject;
    prefix_size = type == PS5TC_UT_METADATA_REQUEST ? sizeof(prefix_request) - 1 : sizeof(prefix_reject) - 1;
    while (n >= 10) { ++digits; n /= 10; }
    n = piece;
    for (i = digits; i > 0; --i) { number[i - 1] = (char)('0' + n % 10); n /= 10; }
    total = prefix_size + digits + 2;
    if (capacity < total) return -1;
    memcpy(out, prefix, prefix_size);
    memcpy(out + prefix_size, number, digits);
    out[prefix_size + digits] = 'e'; out[prefix_size + digits + 1] = 'e';
    *written = total;
    return 0;
}
