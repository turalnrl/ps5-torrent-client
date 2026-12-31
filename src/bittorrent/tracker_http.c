#include "tracker_http.h"

#include <stdio.h>
#include <string.h>

static int append_text(char *out, size_t cap, size_t *used, const char *text) {
    size_t n = strlen(text);
    if (n >= cap - *used) return -1;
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
        if (cap - *used <= sizeof(triplet)) return -1;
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
    char numeric[128];
    const char *separator;
    const char *event_text = NULL;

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

    if (snprintf(numeric, sizeof(numeric),
                 "&port=%u&uploaded=%llu&downloaded=%llu&left=%llu&compact=1&numwant=50",
                 (unsigned)port, (unsigned long long)uploaded,
                 (unsigned long long)downloaded, (unsigned long long)left) < 0 ||
        append_text(out, out_capacity, &used, numeric) != 0)
        return -1;

    switch (event) {
        case PS5TC_TRACKER_EVENT_STARTED: event_text = "started"; break;
        case PS5TC_TRACKER_EVENT_COMPLETED: event_text = "completed"; break;
        case PS5TC_TRACKER_EVENT_STOPPED: event_text = "stopped"; break;
        default: break;
    }
    if (event_text) {
        if (append_text(out, out_capacity, &used, "&event=") != 0 ||
            append_text(out, out_capacity, &used, event_text) != 0)
            return -1;
    }
    return 0;
}
