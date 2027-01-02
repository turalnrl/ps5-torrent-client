/*
 * PS5 native adapter smoke test.
 *
 * Exercises the POSIX TCP adapter against a loopback server and the rooted
 * filesystem adapter against a dedicated writable directory. This is not a
 * BitTorrent download test and does not validate firmware compatibility until
 * the ELF is actually launched on the target console.
 */
#include "peer_socket_posix.h"
#include "ps5_storage_posix.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef PS5TC_SMOKE_ROOT
#define PS5TC_SMOKE_ROOT "/data/ps5tc"
#endif

typedef struct notify_request {
    char reserved[45];
    char message[3075];
} notify_request_t;

extern int sceKernelSendNotificationRequest(int, notify_request_t *,
                                             size_t, int);

static void report(const char *message)
{
    notify_request_t request;
    memset(&request, 0, sizeof(request));
    (void)snprintf(request.message, sizeof(request.message), "%s", message);
    (void)sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    (void)printf("%s\n", message);
}

static int send_all(int fd, const unsigned char *data, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(fd, data + sent, length - sent, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int receive_all(int fd, unsigned char *data, size_t length)
{
    size_t received = 0;
    while (received < length) {
        ssize_t n = recv(fd, data + received, length - received, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return -1;
        received += (size_t)n;
    }
    return 0;
}

static void short_pause(void)
{
    struct timespec delay;
    delay.tv_sec = 0;
    delay.tv_nsec = 10000000L;
    (void)nanosleep(&delay, NULL);
}

static int test_tcp_adapter(void)
{
    static const unsigned char request[] = "PS5TC-TCP-PING";
    static const unsigned char reply[] = "PS5TC-TCP-PONG";
    unsigned char handshake[68];
    unsigned char received_handshake[68];
    unsigned char received_request[sizeof(request) - 1];
    unsigned char received_reply[sizeof(reply) - 1];
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    ps5tc_peer_socket_ops ops;
    void *peer = NULL;
    int listener = -1;
    int accepted = -1;
    int result = -1;
    ptrdiff_t count;
    size_t total;
    unsigned int attempt;

    memset(handshake, 0x5a, sizeof(handshake));
    memset(received_handshake, 0, sizeof(received_handshake));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        goto cleanup;
    address.sin_port = 0;
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(listener, 1) != 0 ||
        getsockname(listener, (struct sockaddr *)&address,
                    &address_length) != 0)
        goto cleanup;

    if (ps5tc_ps5_peer_socket_ops_init(&ops) != 0)
        goto cleanup;
    peer = ops.connect_peer(ops.context, "127.0.0.1",
                            ntohs(address.sin_port), 3000);
    if (peer == NULL)
        goto cleanup;

    accepted = accept(listener, NULL, NULL);
    if (accepted < 0)
        goto cleanup;

    if (send_all(accepted, handshake, sizeof(handshake)) != 0)
        goto cleanup;

    total = 0;
    while (total < sizeof(received_handshake)) {
        count = ops.recv_bytes(ops.context, peer,
                               received_handshake + total,
                               sizeof(received_handshake) - total);
        if (count <= 0)
            goto cleanup;
        total += (size_t)count;
    }
    if (memcmp(handshake, received_handshake, sizeof(handshake)) != 0)
        goto cleanup;

    count = ops.send_bytes(ops.context, peer, request, sizeof(request) - 1);
    if (count != (ptrdiff_t)(sizeof(request) - 1))
        goto cleanup;
    if (receive_all(accepted, received_request, sizeof(received_request)) != 0 ||
        memcmp(request, received_request, sizeof(request) - 1) != 0)
        goto cleanup;

    if (send_all(accepted, reply, sizeof(reply) - 1) != 0)
        goto cleanup;
    for (attempt = 0; attempt < 250; ++attempt) {
        count = ops.recv_bytes(ops.context, peer, received_reply,
                               sizeof(received_reply));
        if (count == (ptrdiff_t)sizeof(received_reply))
            break;
        if (count != -2)
            goto cleanup;
        short_pause();
    }
    if (attempt == 250 ||
        memcmp(reply, received_reply, sizeof(reply) - 1) != 0)
        goto cleanup;

    /* An idle established peer must report would-block, not stall the pump. */
    count = ops.recv_bytes(ops.context, peer, received_reply,
                           sizeof(received_reply));
    if (count != -2)
        goto cleanup;

    result = 0;

cleanup:
    if (peer != NULL)
        ops.close_peer(ops.context, peer);
    if (accepted >= 0)
        (void)close(accepted);
    if (listener >= 0)
        (void)close(listener);
    return result;
}

static int test_listener_adapter(void)
{
    ps5tc_peer_listener_ops ops;
    void *listener;
    if (ps5tc_ps5_peer_listener_ops_init(&ops) != 0)
        return -1;
    listener = ops.open_listener(ops.context, 51413, 4);
    if (listener == NULL)
        return -1;
    ops.close_listener(ops.context, listener);
    return 0;
}

static char storage_error[96] = "unknown";
static int storage_errno = 0;

static int storage_fail(const char *stage)
{
    (void)snprintf(storage_error, sizeof(storage_error), "%s", stage);
    storage_errno = errno;
    return -1;
}

static int test_storage_adapter(void)
{
    static const unsigned char payload[] = "PS5TC-FILESYSTEM-OK";
    unsigned char readback[sizeof(payload) - 1];
    char root_link[512];
    char file_path[512];
    ps5tc_ps5_storage storage = {-1, 0};
    int fd = -1;
    int result = -1;
    ssize_t bytes;

    if (mkdir(PS5TC_SMOKE_ROOT, 0777) != 0 && errno != EEXIST)
        return storage_fail("MKDIR_ROOT");
    if (ps5tc_ps5_storage_open(&storage, PS5TC_SMOKE_ROOT) != 0)
        return storage_fail("OPEN_ROOT");

    if (ps5tc_ps5_storage_write_at(&storage, "smoke/result.bin", 0,
                                   payload, sizeof(payload) - 1) != 0) {
        (void)storage_fail("WRITE_FILE");
        goto cleanup;
    }

    (void)snprintf(file_path, sizeof(file_path), "%s/smoke/result.bin",
                   PS5TC_SMOKE_ROOT);
    fd = open(file_path, O_RDONLY);
    if (fd < 0) {
        (void)storage_fail("OPEN_READBACK");
        goto cleanup;
    }
    bytes = read(fd, readback, sizeof(readback));
    (void)close(fd);
    fd = -1;
    if (bytes != (ssize_t)sizeof(readback) ||
        memcmp(payload, readback, sizeof(readback)) != 0) {
        if (bytes < 0)
            (void)storage_fail("READBACK");
        else
            (void)storage_fail("VERIFY_READBACK");
        goto cleanup;
    }

    (void)snprintf(root_link, sizeof(root_link), "%s/smoke-link",
                   PS5TC_SMOKE_ROOT);
    (void)unlink(root_link);
    if (symlink("smoke", root_link) != 0) {
        (void)storage_fail("CREATE_SYMLINK");
        goto cleanup;
    }
    if (ps5tc_ps5_storage_write_at(&storage, "smoke-link/blocked.bin", 0,
                                   payload, sizeof(payload) - 1) == 0) {
        (void)unlink(root_link);
        errno = 0;
        (void)storage_fail("SYMLINK_NOT_BLOCKED");
        goto cleanup;
    }
    (void)unlink(root_link);
    result = 0;
    (void)snprintf(storage_error, sizeof(storage_error), "PASS");
    storage_errno = 0;

cleanup:
    if (fd >= 0)
        (void)close(fd);
    ps5tc_ps5_storage_close(&storage);
    return result;
}

int main(void)
{
    int tcp_ok;
    int storage_ok;
    int listener_ok;
    char summary[256];

    tcp_ok = test_tcp_adapter() == 0;
    listener_ok = test_listener_adapter() == 0;
    storage_ok = test_storage_adapter() == 0;

    (void)snprintf(summary, sizeof(summary),
                   "PS5TC: TCP %s | Listener %s | Storage %s (%s, errno=%d)",
                   tcp_ok ? "PASS" : "FAIL",
                   listener_ok ? "PASS" : "FAIL",
                   storage_ok ? "PASS" : "FAIL",
                   storage_error, storage_errno);
    report(summary);
    return (tcp_ok && listener_ok && storage_ok) ? 0 : 1;
}
