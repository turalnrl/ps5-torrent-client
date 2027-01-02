#include "peer_pool.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    ps5tc_peer_pool pool;
    ps5tc_peer_pool_entry entries[3];
    ps5tc_tracker_peer discovered[4] = {
        {{10, 0, 0, 1}, 6881},
        {{10, 0, 0, 2}, 6882},
        {{10, 0, 0, 1}, 6881},
        {{10, 0, 0, 3}, 0}
    };
    ps5tc_tracker_peer selected;
    size_t index = 99;

    assert(ps5tc_peer_pool_init(&pool, entries, 3, 3, 100, 400) == 0);
    assert(ps5tc_peer_pool_add(&pool, discovered, 4) == 2);
    assert(pool.count == 2);
    assert(ps5tc_peer_pool_add(&pool, discovered, 2) == 0);

    assert(ps5tc_peer_pool_next(&pool, 0, &index, &selected) == 1);
    assert(index == 0 && selected.port == 6881);
    assert(ps5tc_peer_pool_mark_connected(&pool, index) == 0);
    assert(ps5tc_peer_pool_mark_connected(&pool, index) == -1);

    assert(ps5tc_peer_pool_next(&pool, 0, &index, &selected) == 1);
    assert(index == 1 && selected.port == 6882);
    assert(ps5tc_peer_pool_mark_failed(&pool, index, 1000) == 0);
    assert(ps5tc_peer_pool_get(&pool, index)->state == PS5TC_PEER_POOL_BACKOFF);
    assert(ps5tc_peer_pool_next(&pool, 1099, &index, &selected) == 0);
    assert(ps5tc_peer_pool_next(&pool, 1100, &index, &selected) == 1);
    assert(index == 1);
    assert(ps5tc_peer_pool_mark_failed(&pool, index, 1100) == 0);
    assert(ps5tc_peer_pool_next(&pool, 1299, &index, &selected) == 0);
    assert(ps5tc_peer_pool_next(&pool, 1300, &index, &selected) == 1);
    assert(ps5tc_peer_pool_mark_failed(&pool, index, 1300) == 0);
    assert(ps5tc_peer_pool_get(&pool, index)->state == PS5TC_PEER_POOL_EXHAUSTED);
    assert(ps5tc_peer_pool_next(&pool, UINT64_MAX, &index, &selected) == 0);

    assert(ps5tc_peer_pool_get(&pool, 99) == NULL);
    assert(ps5tc_peer_pool_init(&pool, entries, 3, 0, 100, 400) == -1);
    {
        ps5tc_peer_pool reconnect_pool;
        ps5tc_peer_pool_entry reconnect_entry[1];
        ps5tc_tracker_peer endpoint = {{192, 0, 2, 1}, 51413};
        assert(ps5tc_peer_pool_init(&reconnect_pool, reconnect_entry, 1,
                                    2, 50, 200) == 0);
        assert(ps5tc_peer_pool_add(&reconnect_pool, &endpoint, 1) == 1);
        assert(ps5tc_peer_pool_next(&reconnect_pool, 0, &index, &selected) == 1);
        assert(ps5tc_peer_pool_mark_connected(&reconnect_pool, index) == 0);
        assert(ps5tc_peer_pool_mark_failed(&reconnect_pool, index, 100) == 0);
        assert(ps5tc_peer_pool_get(&reconnect_pool, index)->state == PS5TC_PEER_POOL_BACKOFF);
        assert(ps5tc_peer_pool_next(&reconnect_pool, 149, &index, &selected) == 0);
        assert(ps5tc_peer_pool_next(&reconnect_pool, 150, &index, &selected) == 1);
    }

    puts("peer pool tests passed");
    return 0;
}
