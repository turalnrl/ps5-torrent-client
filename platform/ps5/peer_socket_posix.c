#include "peer_socket_posix.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

typedef struct ps5tc_posix_socket {
    int fd;
    size_t handshake_received;
} ps5tc_posix_socket;

static void *ps5tc_posix_connect(void *context, const char *ipv4,
                                uint16_t port, uint32_t timeout_ms)
{
    struct sockaddr_in address;
    struct pollfd writable;
    ps5tc_posix_socket *handle;
    int flags;
    int result;
    int socket_error = 0;
    struct timeval io_timeout;
    socklen_t error_length = sizeof(socket_error);
    (void)context;

    if (ipv4 == NULL || ipv4[0] == '\0' || port == 0 || timeout_ms == 0)
        return NULL;

    handle = (ps5tc_posix_socket *)malloc(sizeof(*handle));
    if (handle == NULL)
        return NULL;
    handle->fd = socket(AF_INET, SOCK_STREAM, 0);
    handle->handshake_received = 0;
    if (handle->fd < 0) {
        free(handle);
        return NULL;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, ipv4, &address.sin_addr) != 1)
        goto fail;

    flags = fcntl(handle->fd, F_GETFL, 0);
    if (flags < 0 || fcntl(handle->fd, F_SETFL, flags | O_NONBLOCK) < 0)
        goto fail;

    result = connect(handle->fd, (struct sockaddr *)&address,
                     sizeof(address));
    if (result < 0 && errno != EINPROGRESS)
        goto fail;

    if (result < 0) {
        int timeout = timeout_ms > (uint32_t)INT_MAX
                          ? INT_MAX : (int)timeout_ms;
        writable.fd = handle->fd;
        writable.events = POLLOUT;
        writable.revents = 0;
        do {
            result = poll(&writable, 1, timeout);
        } while (result < 0 && errno == EINTR);
        if (result <= 0 || (writable.revents & (POLLERR | POLLHUP | POLLNVAL)))
            goto fail;
        if (getsockopt(handle->fd, SOL_SOCKET, SO_ERROR, &socket_error,
                       &error_length) != 0 || socket_error != 0)
            goto fail;
    }

    /* Keep the descriptor blocking for complete-buffer sends. Receive uses
       MSG_DONTWAIT so the peer-group pump can poll without stalling. */
    if (fcntl(handle->fd, F_SETFL, flags) < 0)
        goto fail;

    /* Bound the blocking handshake read and send path by the caller's timeout. */
    io_timeout.tv_sec = (time_t)(timeout_ms / 1000U);
    io_timeout.tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U);
    if (setsockopt(handle->fd, SOL_SOCKET, SO_RCVTIMEO, &io_timeout,
                   sizeof(io_timeout)) != 0 ||
        setsockopt(handle->fd, SOL_SOCKET, SO_SNDTIMEO, &io_timeout,
                   sizeof(io_timeout)) != 0)
        goto fail;
#ifdef SO_NOSIGPIPE
    {
        int enabled = 1;
        (void)setsockopt(handle->fd, SOL_SOCKET, SO_NOSIGPIPE,
                         &enabled, sizeof(enabled));
    }
#endif
    return handle;

fail:
    close(handle->fd);
    free(handle);
    return NULL;
}

static ptrdiff_t ps5tc_posix_send(void *context, void *socket_handle,
                                 const uint8_t *data, size_t size)
{
    ps5tc_posix_socket *handle = (ps5tc_posix_socket *)socket_handle;
    ssize_t sent;
    int flags = 0;
    (void)context;

    if (handle == NULL || handle->fd < 0 || (data == NULL && size != 0))
        return -1;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    do {
        sent = send(handle->fd, data, size, flags);
    } while (sent < 0 && errno == EINTR);
    return (ptrdiff_t)sent;
}

static ptrdiff_t ps5tc_posix_receive(void *context, void *socket_handle,
                                    uint8_t *data, size_t capacity)
{
    ps5tc_posix_socket *handle = (ps5tc_posix_socket *)socket_handle;
    ssize_t received;
    int flags = 0;
    (void)context;

    if (handle == NULL || handle->fd < 0 || data == NULL || capacity == 0)
        return -1;
    /*
     * peer_connection_open uses this callback to read the fixed-size
     * handshake. Keep that initial read blocking; switch to nonblocking
     * reads immediately after all handshake bytes have been consumed so
     * the coordinator's multi-peer polling loop never stalls.
     */
    if (handle->handshake_received < PS5TC_PEER_HANDSHAKE_SIZE) {
        size_t remaining = PS5TC_PEER_HANDSHAKE_SIZE -
                           handle->handshake_received;
        if (capacity > remaining)
            capacity = remaining;
    } else {
#ifdef MSG_DONTWAIT
        flags |= MSG_DONTWAIT;
#else
        return -1;
#endif
    }
    do {
        received = recv(handle->fd, data, capacity, flags);
    } while (received < 0 && errno == EINTR);
    if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        return -2;
    if (received > 0 &&
        handle->handshake_received < PS5TC_PEER_HANDSHAKE_SIZE) {
        handle->handshake_received += (size_t)received;
    }
    return (ptrdiff_t)received;
}

static void ps5tc_posix_close(void *context, void *socket_handle)
{
    ps5tc_posix_socket *handle = (ps5tc_posix_socket *)socket_handle;
    (void)context;
    if (handle == NULL)
        return;
    if (handle->fd >= 0)
        (void)close(handle->fd);
    free(handle);
}


typedef struct ps5tc_posix_listener {
    int fd;
} ps5tc_posix_listener;

static void *ps5tc_posix_open_listener(void *context, uint16_t port,
                                       uint32_t backlog) {
    struct sockaddr_in address;
    ps5tc_posix_listener *listener;
    int flags;
    int reuse = 1;
    (void)context;
    if (port == 0 || backlog == 0) return NULL;
    listener = (ps5tc_posix_listener *)malloc(sizeof(*listener));
    if (!listener) return NULL;
    listener->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listener->fd < 0) {
        free(listener);
        return NULL;
    }
    (void)setsockopt(listener->fd, SOL_SOCKET, SO_REUSEADDR,
                     &reuse, sizeof(reuse));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    if (bind(listener->fd, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(listener->fd, backlog > (uint32_t)INT_MAX
                                ? INT_MAX : (int)backlog) != 0)
        goto fail;
    flags = fcntl(listener->fd, F_GETFL, 0);
    if (flags < 0 || fcntl(listener->fd, F_SETFL, flags | O_NONBLOCK) < 0)
        goto fail;
    return listener;
fail:
    close(listener->fd);
    free(listener);
    return NULL;
}

static int ps5tc_posix_accept_peer(void *context, void *listener_handle,
                                   void **accepted_socket, char ipv4[16],
                                   uint16_t *port, uint32_t timeout_ms) {
    ps5tc_posix_listener *listener = (ps5tc_posix_listener *)listener_handle;
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    ps5tc_posix_socket *handle;
    struct timeval io_timeout;
    int fd;
    (void)context;
    if (!listener || listener->fd < 0 || !accepted_socket || !ipv4 ||
        !port || timeout_ms == 0)
        return -1;
    *accepted_socket = NULL;
    fd = accept(listener->fd, (struct sockaddr *)&address, &address_length);
    if (fd < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return 0;
        return -1;
    }
    handle = (ps5tc_posix_socket *)malloc(sizeof(*handle));
    if (!handle) {
        close(fd);
        return -1;
    }
    handle->fd = fd;
    handle->handshake_received = 0;
    io_timeout.tv_sec = (time_t)(timeout_ms / 1000U);
    io_timeout.tv_usec = (suseconds_t)((timeout_ms % 1000U) * 1000U);
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &io_timeout,
                   sizeof(io_timeout)) != 0 ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &io_timeout,
                   sizeof(io_timeout)) != 0 ||
        inet_ntop(AF_INET, &address.sin_addr, ipv4, 16) == NULL) {
        ps5tc_posix_close(NULL, handle);
        return -1;
    }
#ifdef SO_NOSIGPIPE
    {
        int enabled = 1;
        (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
    }
#endif
    *port = ntohs(address.sin_port);
    *accepted_socket = handle;
    return 1;
}

static void ps5tc_posix_close_listener(void *context, void *listener_handle) {
    ps5tc_posix_listener *listener = (ps5tc_posix_listener *)listener_handle;
    (void)context;
    if (!listener) return;
    if (listener->fd >= 0) close(listener->fd);
    free(listener);
}

int ps5tc_ps5_peer_socket_ops_init(ps5tc_peer_socket_ops *ops)
{
    if (ops == NULL)
        return -1;
    memset(ops, 0, sizeof(*ops));
    ops->connect_peer = ps5tc_posix_connect;
    ops->send_bytes = ps5tc_posix_send;
    ops->recv_bytes = ps5tc_posix_receive;
    ops->close_peer = ps5tc_posix_close;
    return 0;
}

int ps5tc_ps5_peer_listener_ops_init(ps5tc_peer_listener_ops *ops) {
    if (!ops) return -1;
    memset(ops, 0, sizeof(*ops));
    ops->open_listener = ps5tc_posix_open_listener;
    ops->accept_peer = ps5tc_posix_accept_peer;
    ops->close_listener = ps5tc_posix_close_listener;
    return 0;
}
