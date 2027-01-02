#include "peer_extension.h"

#include <string.h>

#define MAX_DEPTH 16u

typedef struct cursor {
    const uint8_t *p;
    const uint8_t *end;
} cursor;

static int parse_bytes(cursor *c, const uint8_t **value, size_t *length) {
    size_t n = 0;
    const uint8_t *start = c->p;
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') return -1;
    if (*c->p == '0' && c->p + 1 < c->end && c->p[1] >= '0' && c->p[1] <= '9')
        return -1;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        unsigned digit = (unsigned)(*c->p++ - '0');
        if (n > (SIZE_MAX - digit) / 10u) return -1;
        n = n * 10u + digit;
    }
    if (c->p >= c->end || *c->p++ != ':' || n > (size_t)(c->end - c->p))
        return -1;
    if (value) *value = c->p;
    if (length) *length = n;
    c->p += n;
    (void)start;
    return 0;
}

static int parse_integer(cursor *c, int64_t *value) {
    int negative = 0;
    uint64_t n = 0;
    if (c->p >= c->end || *c->p++ != 'i') return -1;
    if (c->p < c->end && *c->p == '-') { negative = 1; ++c->p; }
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') return -1;
    if (*c->p == '0' && c->p + 1 < c->end && c->p[1] == 'e') return -1;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        unsigned digit = (unsigned)(*c->p++ - '0');
        if (n > (UINT64_MAX - digit) / 10u) return -1;
        n = n * 10u + digit;
    }
    if (c->p >= c->end || *c->p++ != 'e') return -1;
    if ((!negative && n > INT64_MAX) || (negative && n > (uint64_t)INT64_MAX + 1u))
        return -1;
    if (value) *value = negative ? -(int64_t)n : (int64_t)n;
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
        ++c->p;
        return 0;
    }
    if (type == 'd') {
        ++c->p;
        while (c->p < c->end && *c->p != 'e') {
            if (parse_bytes(c, NULL, NULL) != 0 ||
                skip_value(c, depth + 1) != 0) return -1;
        }
        if (c->p >= c->end) return -1;
        ++c->p;
        return 0;
    }
    return parse_bytes(c, NULL, NULL);
}

static int key_is(const uint8_t *key, size_t n, const char *literal) {
    size_t expected = strlen(literal);
    return n == expected && memcmp(key, literal, n) == 0;
}

int ps5tc_peer_extension_parse_handshake(
    const uint8_t *data, size_t size,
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
        const uint8_t *key;
        size_t key_len;
        if (parse_bytes(&c, &key, &key_len) != 0) return -1;
        if (previous_key) {
            size_t common = previous_len < key_len ? previous_len : key_len;
            int cmp = memcmp(previous_key, key, common);
            if (cmp > 0 || (cmp == 0 && previous_len >= key_len)) return -1;
        }
        previous_key = key; previous_len = key_len;

        if (key_is(key, key_len, "m")) {
            if (c.p >= c.end || *c.p++ != 'd') return -1;
            const uint8_t *map_prev = NULL;
            size_t map_prev_len = 0;
            while (c.p < c.end && *c.p != 'e') {
                const uint8_t *map_key;
                size_t map_key_len;
                int64_t id;
                if (parse_bytes(&c, &map_key, &map_key_len) != 0) return -1;
                if (map_prev) {
                    size_t common = map_prev_len < map_key_len ? map_prev_len : map_key_len;
                    int cmp = memcmp(map_prev, map_key, common);
                    if (cmp > 0 || (cmp == 0 && map_prev_len >= map_key_len)) return -1;
                }
                map_prev = map_key; map_prev_len = map_key_len;
                if (parse_integer(&c, &id) != 0 || id < 1 || id > 255) return -1;
                if (key_is(map_key, map_key_len, "ut_metadata")) {
                    metadata_id = (uint8_t)id;
                    have_mapping = 1;
                }
            }
            if (c.p >= c.end) return -1;
            ++c.p;
        } else if (key_is(key, key_len, "metadata_size")) {
            int64_t n;
            if (parse_integer(&c, &n) != 0 || n < 1 ||
                n > (int64_t)PS5TC_PEER_METADATA_MAX_SIZE) return -1;
            metadata_size = (uint32_t)n;
            have_size = 1;
        } else if (skip_value(&c, 0) != 0) {
            return -1;
        }
    }
    if (c.p >= c.end || *c.p++ != 'e' || c.p != c.end ||
        !have_mapping || !have_size) return -1;
    out->ut_metadata_id = metadata_id;
    out->metadata_size = metadata_size;
    return 0;
}
