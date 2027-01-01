#include "tracker_http.h"

#include <stdio.h>
#include <string.h>

static int append_text(char *out, size_t cap, size_t *used, const char *text) {
    size_t n = strlen(text);
    if (*used >= cap || n >= cap - *used) return -1;
    memcpy(out + *used, text, n);
    *used += n;
    out[*used] = '\0';
    return 0;
}

static int append_encoded(char *out, size_t cap, size_t *used,
                          const uint8_t *bytes, size_t count) {
    static const char hex[] = "0123456789ABCDEF";
    size_t i;
    for (i = 0; i < count; ++i) {
        char triplet[3] = {'%', hex[bytes[i] >> 4], hex[bytes[i] & 15]};
        if (*used >= cap || cap - *used <= sizeof(triplet)) return -1;
        memcpy(out + *used, triplet, sizeof(triplet));
        *used += sizeof(triplet);
        out[*used] = '\0';
    }
    return 0;
}

int ps5tc_tracker_http_build_announce_url(
    const char *announce_url, const uint8_t info_hash[20],
    const uint8_t peer_id[PS5TC_TRACKER_PEER_ID_SIZE], uint16_t port,
    uint64_t uploaded, uint64_t downloaded, uint64_t left,
    ps5tc_tracker_event event, char *out, size_t out_capacity) {
    size_t used = 0;
    char numeric[160];
    const char *separator;
    const char *event_text = NULL;
    int n;

    if (!announce_url || !info_hash || !peer_id || !out || out_capacity == 0 ||
        port == 0 || (strncmp(announce_url, "http://", 7) != 0 &&
                      strncmp(announce_url, "https://", 8) != 0) ||
        strchr(announce_url, '#') != NULL ||
        event < PS5TC_TRACKER_EVENT_NONE || event > PS5TC_TRACKER_EVENT_STOPPED)
        return -1;

    out[0] = '\0';
    if (append_text(out, out_capacity, &used, announce_url) != 0) return -1;
    separator = strchr(announce_url, '?') ? "&" : "?";
    if (append_text(out, out_capacity, &used, separator) != 0 ||
        append_text(out, out_capacity, &used, "info_hash=") != 0 ||
        append_encoded(out, out_capacity, &used, info_hash, 20) != 0 ||
        append_text(out, out_capacity, &used, "&peer_id=") != 0 ||
        append_encoded(out, out_capacity, &used, peer_id, 20) != 0)
        return -1;

    n = snprintf(numeric, sizeof(numeric),
                 "&port=%u&uploaded=%llu&downloaded=%llu&left=%llu&compact=1&numwant=50",
                 (unsigned)port, (unsigned long long)uploaded,
                 (unsigned long long)downloaded, (unsigned long long)left);
    if (n < 0 || (size_t)n >= sizeof(numeric) ||
        append_text(out, out_capacity, &used, numeric) != 0) return -1;

    switch (event) {
        case PS5TC_TRACKER_EVENT_STARTED: event_text = "started"; break;
        case PS5TC_TRACKER_EVENT_COMPLETED: event_text = "completed"; break;
        case PS5TC_TRACKER_EVENT_STOPPED: event_text = "stopped"; break;
        default: break;
    }
    if (event_text &&
        (append_text(out, out_capacity, &used, "&event=") != 0 ||
         append_text(out, out_capacity, &used, event_text) != 0)) return -1;
    return 0;
}

typedef struct bstr { const uint8_t *ptr; size_t len; } bstr;

static int parse_uint(const uint8_t *p, size_t n, uint64_t *value) {
    size_t i;
    uint64_t v = 0;
    if (!n || (n > 1 && p[0] == '0')) return -1;
    for (i = 0; i < n; ++i) {
        unsigned d;
        if (p[i] < '0' || p[i] > '9') return -1;
        d = (unsigned)(p[i] - '0');
        if (v > (UINT64_MAX - d) / 10) return -1;
        v = v * 10 + d;
    }
    *value = v;
    return 0;
}

static int parse_string(const uint8_t *p, size_t end, size_t *pos, bstr *out) {
    size_t start = *pos, len = 0, i;
    if (start >= end || p[start] < '0' || p[start] > '9') return -1;
    i = start;
    while (i < end && p[i] >= '0' && p[i] <= '9') {
        unsigned d = (unsigned)(p[i] - '0');
        if (len > (SIZE_MAX - d) / 10) return -1;
        len = len * 10 + d;
        ++i;
    }
    if (i >= end || p[i] != ':' || (i - start > 1 && p[start] == '0')) return -1;
    ++i;
    if (len > end - i) return -1;
    out->ptr = p + i;
    out->len = len;
    *pos = i + len;
    return 0;
}

static int skip_value(const uint8_t *p, size_t end, size_t *pos, unsigned depth) {
    uint8_t c;
    if (*pos >= end || depth > 32) return -1;
    c = p[*pos];
    if (c >= '0' && c <= '9') {
        bstr s;
        return parse_string(p, end, pos, &s);
    }
    if (c == 'i') {
        size_t i = ++*pos;
        while (*pos < end && p[*pos] != 'e') ++*pos;
        if (*pos >= end || *pos == i) return -1;
        ++*pos;
        return 0;
    }
    if (c == 'l' || c == 'd') {
        uint8_t close = 'e';
        ++*pos;
        while (*pos < end && p[*pos] != close) {
            if (c == 'd') {
                bstr key;
                if (parse_string(p, end, pos, &key) != 0) return -1;
            }
            if (skip_value(p, end, pos, depth + 1) != 0) return -1;
        }
        if (*pos >= end) return -1;
        ++*pos;
        return 0;
    }
    return -1;
}

static int copy_failure(const bstr *s, char *out, size_t cap) {
    size_t n;
    if (!out || cap == 0) return 0;
    n = s->len < cap - 1 ? s->len : cap - 1;
    if (n) memcpy(out, s->ptr, n);
    out[n] = '\0';
    return 0;
}

int ps5tc_tracker_http_parse_response(
    const uint8_t *data, size_t size, ps5tc_tracker_peer *peers,
    size_t peer_capacity, ps5tc_tracker_response *response,
    char *failure_reason, size_t failure_reason_capacity) {
    size_t pos = 1, count = 0;
    int have_interval = 0, have_peers = 0, have_failure = 0;
    bstr peer_blob = {NULL, 0};
    ps5tc_tracker_response parsed = {0, 0, 0, 0, 0};
    if (!data || size < 2 || data[0] != 'd' || !response ||
        (!peers && peer_capacity != 0)) return -1;
    if (failure_reason && failure_reason_capacity) failure_reason[0] = '\0';

    while (pos < size && data[pos] != 'e') {
        bstr key, value;
        size_t value_pos;
        uint64_t number;
        if (parse_string(data, size, &pos, &key) != 0) return -1;
        value_pos = pos;
        if (key.len == 14 && memcmp(key.ptr, "failure reason", 14) == 0) {
            if (parse_string(data, size, &pos, &value) != 0) return -1;
            copy_failure(&value, failure_reason, failure_reason_capacity);
            have_failure = 1;
        } else if ((key.len == 8 && memcmp(key.ptr, "interval", 8) == 0) ||
                   (key.len == 12 && memcmp(key.ptr, "min interval", 12) == 0) ||
                   (key.len == 8 && memcmp(key.ptr, "complete", 8) == 0) ||
                   (key.len == 10 && memcmp(key.ptr, "incomplete", 10) == 0)) {
            size_t start;
            if (pos >= size || data[pos] != 'i') return -1;
            start = ++pos;
            while (pos < size && data[pos] != 'e') ++pos;
            if (pos >= size || parse_uint(data + start, pos - start, &number) != 0 ||
                number > UINT32_MAX) return -1;
            ++pos;
            if (key.len == 8 && memcmp(key.ptr, "interval", 8) == 0) {
                parsed.interval = (uint32_t)number; have_interval = 1;
            } else if (key.len == 12) parsed.min_interval = (uint32_t)number;
            else if (key.len == 8) parsed.complete = (uint32_t)number;
            else parsed.incomplete = (uint32_t)number;
        } else if (key.len == 5 && memcmp(key.ptr, "peers", 5) == 0) {
            if (parse_string(data, size, &pos, &peer_blob) != 0 ||
                peer_blob.len % 6 != 0) return -1;
            have_peers = 1;
        } else {
            if (skip_value(data, size, &pos, 0) != 0) return -1;
        }
        if (pos <= value_pos) return -1;
    }
    if (pos >= size || data[pos] != 'e' || pos + 1 != size) return -1;
    if (have_failure) return -2;
    if (!have_interval || !have_peers) return -1;
    count = peer_blob.len / 6;
    if (count > peer_capacity) return -1;
    if (count && !peers) return -1;
    parsed.peer_count = 0;
    for (pos = 0; pos < count; ++pos) {
        size_t off = pos * 6;
        ps5tc_tracker_peer *peer;
        /* Port 0 is unusable: skip that peer, keep the rest. */
        if (peer_blob.ptr[off + 4] == 0 && peer_blob.ptr[off + 5] == 0) continue;
        peer = &peers[parsed.peer_count++];
        peer->ip[0] = peer_blob.ptr[off];
        peer->ip[1] = peer_blob.ptr[off + 1];
        peer->ip[2] = peer_blob.ptr[off + 2];
        peer->ip[3] = peer_blob.ptr[off + 3];
        peer->port = (uint16_t)(((uint16_t)peer_blob.ptr[off + 4] << 8) |
                                peer_blob.ptr[off + 5]);
    }
    *response = parsed;
    return 0;
}
