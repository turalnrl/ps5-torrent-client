#include "peer_pool.h"

#include <string.h>

static int same_endpoint(const ps5tc_tracker_peer *a,
                         const ps5tc_tracker_peer *b) {
    return a->port == b->port && memcmp(a->ip, b->ip, sizeof(a->ip)) == 0;
}

int ps5tc_peer_pool_init(ps5tc_peer_pool *pool,
                         ps5tc_peer_pool_entry *entries,
                         size_t capacity,
                         uint32_t max_attempts,
                         uint32_t initial_backoff_ms,
                         uint32_t max_backoff_ms) {
    if (!pool || (!entries && capacity != 0) || capacity == 0 ||
        max_attempts == 0 || initial_backoff_ms == 0 ||
        max_backoff_ms < initial_backoff_ms) return -1;
    memset(pool, 0, sizeof(*pool));
    memset(entries, 0, capacity * sizeof(*entries));
    pool->entries = entries;
    pool->capacity = capacity;
    pool->max_attempts = max_attempts;
    pool->initial_backoff_ms = initial_backoff_ms;
    pool->max_backoff_ms = max_backoff_ms;
    return 0;
}

int ps5tc_peer_pool_add(ps5tc_peer_pool *pool,
                        const ps5tc_tracker_peer *peers,
                        size_t peer_count) {
    size_t i, j;
    int added = 0;
    if (!pool || !pool->entries || (!peers && peer_count != 0)) return -1;
    for (i = 0; i < peer_count; ++i) {
        int duplicate = 0;
        if (peers[i].port == 0) continue;
        for (j = 0; j < pool->count; ++j) {
            if (same_endpoint(&pool->entries[j].endpoint, &peers[i])) {
                duplicate = 1;
                break;
            }
        }
        if (duplicate) continue;
        if (pool->count == pool->capacity) break;
        pool->entries[pool->count].endpoint = peers[i];
        pool->entries[pool->count].state = PS5TC_PEER_POOL_DISCOVERED;
        pool->entries[pool->count].attempts = 0;
        pool->entries[pool->count].retry_at_ms = 0;
        ++pool->count;
        ++added;
    }
    return added;
}

int ps5tc_peer_pool_next(ps5tc_peer_pool *pool, uint64_t now_ms,
                         size_t *entry_index,
                         ps5tc_tracker_peer *endpoint) {
    size_t i;
    if (!pool || !pool->entries || !entry_index || !endpoint) return -1;
    for (i = 0; i < pool->count; ++i) {
        ps5tc_peer_pool_entry *entry = &pool->entries[i];
        if (entry->state != PS5TC_PEER_POOL_DISCOVERED &&
            !(entry->state == PS5TC_PEER_POOL_BACKOFF &&
              now_ms >= entry->retry_at_ms)) continue;
        if (entry->attempts >= pool->max_attempts) {
            entry->state = PS5TC_PEER_POOL_EXHAUSTED;
            continue;
        }
        entry->state = PS5TC_PEER_POOL_CONNECTING;
        *entry_index = i;
        *endpoint = entry->endpoint;
        return 1;
    }
    return 0;
}

int ps5tc_peer_pool_mark_connected(ps5tc_peer_pool *pool, size_t entry_index) {
    if (!pool || !pool->entries || entry_index >= pool->count ||
        pool->entries[entry_index].state != PS5TC_PEER_POOL_CONNECTING)
        return -1;
    pool->entries[entry_index].state = PS5TC_PEER_POOL_CONNECTED;
    pool->entries[entry_index].retry_at_ms = 0;
    return 0;
}

int ps5tc_peer_pool_mark_failed(ps5tc_peer_pool *pool, size_t entry_index,
                                uint64_t now_ms) {
    ps5tc_peer_pool_entry *entry;
    uint64_t delay;
    uint32_t i;
    if (!pool || !pool->entries || entry_index >= pool->count ||
        (pool->entries[entry_index].state != PS5TC_PEER_POOL_CONNECTING &&
         pool->entries[entry_index].state != PS5TC_PEER_POOL_CONNECTED))
        return -1;
    entry = &pool->entries[entry_index];
    ++entry->attempts;
    if (entry->attempts >= pool->max_attempts) {
        entry->state = PS5TC_PEER_POOL_EXHAUSTED;
        entry->retry_at_ms = 0;
        return 0;
    }
    delay = pool->initial_backoff_ms;
    for (i = 1; i < entry->attempts && delay < pool->max_backoff_ms; ++i) {
        delay = delay > pool->max_backoff_ms / 2
            ? pool->max_backoff_ms : delay * 2;
    }
    if (delay > pool->max_backoff_ms) delay = pool->max_backoff_ms;
    entry->retry_at_ms = now_ms > UINT64_MAX - delay
        ? UINT64_MAX : now_ms + delay;
    entry->state = PS5TC_PEER_POOL_BACKOFF;
    return 0;
}

const ps5tc_peer_pool_entry *ps5tc_peer_pool_get(const ps5tc_peer_pool *pool,
                                                 size_t entry_index) {
    if (!pool || !pool->entries || entry_index >= pool->count) return NULL;
    return &pool->entries[entry_index];
}
