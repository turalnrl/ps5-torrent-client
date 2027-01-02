#ifndef PS5TC_PEER_POOL_H
#define PS5TC_PEER_POOL_H

#include "tracker_http.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ps5tc_peer_pool_state {
    PS5TC_PEER_POOL_DISCOVERED = 0,
    PS5TC_PEER_POOL_CONNECTING,
    PS5TC_PEER_POOL_CONNECTED,
    PS5TC_PEER_POOL_BACKOFF,
    PS5TC_PEER_POOL_EXHAUSTED
} ps5tc_peer_pool_state;

typedef struct ps5tc_peer_pool_entry {
    ps5tc_tracker_peer endpoint;
    ps5tc_peer_pool_state state;
    uint32_t attempts;
    uint64_t retry_at_ms;
} ps5tc_peer_pool_entry;

typedef struct ps5tc_peer_pool {
    ps5tc_peer_pool_entry *entries;
    size_t count;
    size_t capacity;
    uint32_t max_attempts;
    uint32_t initial_backoff_ms;
    uint32_t max_backoff_ms;
} ps5tc_peer_pool;

/* Caller owns entries storage for the lifetime of the pool. */
int ps5tc_peer_pool_init(ps5tc_peer_pool *pool,
                        ps5tc_peer_pool_entry *entries,
                        size_t capacity,
                        uint32_t max_attempts,
                        uint32_t initial_backoff_ms,
                        uint32_t max_backoff_ms);

/* Adds valid compact IPv4 endpoints; duplicates are ignored. Returns added count. */
int ps5tc_peer_pool_add(ps5tc_peer_pool *pool,
                        const ps5tc_tracker_peer *peers,
                        size_t peer_count);

/* Selects the first eligible endpoint and atomically marks it CONNECTING. */
int ps5tc_peer_pool_next(ps5tc_peer_pool *pool, uint64_t now_ms,
                         size_t *entry_index,
                         ps5tc_tracker_peer *endpoint);

/* Marks a successful handshake. Only CONNECTING entries can transition. */
int ps5tc_peer_pool_mark_connected(ps5tc_peer_pool *pool, size_t entry_index);

/* Records a failed connect or disconnect and schedules bounded exponential backoff. */
int ps5tc_peer_pool_mark_failed(ps5tc_peer_pool *pool, size_t entry_index,
                                uint64_t now_ms);

/* Returns a read-only entry; NULL for an invalid index. */
const ps5tc_peer_pool_entry *ps5tc_peer_pool_get(const ps5tc_peer_pool *pool,
                                                 size_t entry_index);

#ifdef __cplusplus
}
#endif
#endif
