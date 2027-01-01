#include "peer_transport.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct fake_peer {
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t outgoing[PS5TC_PEER_HANDSHAKE_SIZE];
    size_t sent;
    size_t received;
    int closed;
    int fail_connect;
    int fail_send;
    int eof_receive;
} fake_peer;

static void *fake_connect(void *ctx, const char *ip, uint16_t port, uint32_t timeout) {
    fake_peer *f = (fake_peer *)ctx;
    assert(strcmp(ip, "127.0.0.1") == 0);
    assert(port == 6881);
    assert(timeout == 1500);
    return f->fail_connect ? NULL : f;
}
static ptrdiff_t fake_send(void *ctx, void *socket, const uint8_t *data, size_t size) {
    fake_peer *f = (fake_peer *)ctx;
    assert(socket == f);
    if (f->fail_send) return -1;
    if (size > 7) size = 7; /* force partial writes */
    memcpy(f->outgoing + f->sent, data, size);
    f->sent += size;
    return (ptrdiff_t)size;
}
static ptrdiff_t fake_recv(void *ctx, void *socket, uint8_t *data, size_t cap) {
    fake_peer *f = (fake_peer *)ctx;
    assert(socket == f);
    if (f->eof_receive) return 0;
    if (cap > 5) cap = 5; /* force partial reads */
    if (cap > sizeof(f->incoming) - f->received)
        cap = sizeof(f->incoming) - f->received;
    memcpy(data, f->incoming + f->received, cap);
    f->received += cap;
    return (ptrdiff_t)cap;
}
static void fake_close(void *ctx, void *socket) {
    fake_peer *f = (fake_peer *)ctx;
    assert(socket == f);
    f->closed++;
}

int main(void) {
    fake_peer f;
    ps5tc_peer_socket_ops ops;
    uint8_t hash[20], local_id[20], remote_id[20], reserved[8];
    uint8_t expected_remote[20], expected_reserved[8] = {1,2,3,4,5,6,7,8};
    size_t i;

    memset(&f, 0, sizeof(f));
    for (i = 0; i < 20; ++i) {
        hash[i] = (uint8_t)i;
        local_id[i] = (uint8_t)(40 + i);
        expected_remote[i] = (uint8_t)(90 + i);
    }
    assert(ps5tc_peer_handshake_build(hash, expected_remote,
                                      expected_reserved, f.incoming) == 0);
    ops.context = &f;
    ops.connect_peer = fake_connect;
    ops.send_bytes = fake_send;
    ops.recv_bytes = fake_recv;
    ops.close_peer = fake_close;

    assert(ps5tc_peer_handshake_exchange(&ops, "127.0.0.1", 6881, 1500,
        hash, local_id, reserved, remote_id) == 0);
    assert(f.sent == PS5TC_PEER_HANDSHAKE_SIZE);
    assert(f.received == PS5TC_PEER_HANDSHAKE_SIZE);
    assert(f.closed == 1);
    assert(memcmp(f.outgoing + 28, hash, 20) == 0);
    assert(memcmp(f.outgoing + 48, local_id, 20) == 0);
    assert(memcmp(reserved, expected_reserved, 8) == 0);
    assert(memcmp(remote_id, expected_remote, 20) == 0);

    memset(&f, 0, sizeof(f));
    f.fail_connect = 1;
    assert(ps5tc_peer_handshake_exchange(&ops, "127.0.0.1", 6881, 1500,
        hash, local_id, reserved, remote_id) == -2);
    assert(f.closed == 0);

    memset(&f, 0, sizeof(f));
    f.eof_receive = 1;
    assert(ps5tc_peer_handshake_exchange(&ops, "127.0.0.1", 6881, 1500,
        hash, local_id, reserved, remote_id) == -3);
    assert(f.closed == 1);

    memset(&f, 0, sizeof(f));
    assert(ps5tc_peer_handshake_exchange(&ops, "", 6881, 1500,
        hash, local_id, reserved, remote_id) == -1);
    return 0;
}
