#include "tracker_http_posix.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define PS5TC_HTTP_HEADER_LIMIT 16384U
#define PS5TC_HTTP_CHUNK_OVERHEAD 65536U
#define PS5TC_HTTP_URL_LIMIT 4096U
#define PS5TC_HTTP_HOST_LIMIT 255U

static int wait_socket(int fd, short events, uint32_t timeout_ms) {
    struct pollfd descriptor;
    int result;
    descriptor.fd = fd;
    descriptor.events = events;
    descriptor.revents = 0;
    do {
        result = poll(&descriptor, 1,
                      timeout_ms > (uint32_t)INT_MAX ? INT_MAX : (int)timeout_ms);
    } while (result < 0 && errno == EINTR);
    if (result <= 0) return -1;
    if (descriptor.revents & POLLNVAL) return -1;
    if (descriptor.revents & POLLERR) {
        int error = 0;
        socklen_t length = sizeof(error);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) != 0 ||
            error != 0)
            return -1;
    }
    if ((descriptor.revents & events) == 0 &&
        (descriptor.revents & POLLHUP) == 0)
        return -1;
    return 0;
}

static int parse_http_url(const char *url, char *host, size_t host_capacity,
                          char *path, size_t path_capacity,
                          uint16_t *port) {
    const char *authority;
    const char *end;
    const char *colon = NULL;
    size_t host_length;
    size_t path_length;
    unsigned long parsed_port = 80;
    char *port_end = NULL;
    const char *cursor;

    if (!url || strncmp(url, "http://", 7) != 0) return -1;
    authority = url + 7;
    end = authority;
    while (*end && *end != '/' && *end != '?' && *end != '#') ++end;
    if (end == authority || (size_t)(end - authority) >= host_capacity ||
        memchr(authority, '@', (size_t)(end - authority)) ||
        memchr(authority, '[', (size_t)(end - authority)) ||
        memchr(authority, ']', (size_t)(end - authority)))
        return -1;

    for (cursor = authority; cursor < end; ++cursor) {
        if (*cursor == ':') {
            if (colon) return -1;
            colon = cursor;
        }
        if ((unsigned char)*cursor <= 0x20 || (unsigned char)*cursor >= 0x7f)
            return -1;
    }

    host_length = colon ? (size_t)(colon - authority)
                        : (size_t)(end - authority);
    if (host_length == 0 || host_length > PS5TC_HTTP_HOST_LIMIT ||
        host_length + 1 > host_capacity)
        return -1;
    memcpy(host, authority, host_length);
    host[host_length] = '\0';

    if (colon) {
        char port_text[8];
        size_t port_length = (size_t)(end - colon - 1);
        if (port_length == 0 || port_length >= sizeof(port_text)) return -1;
        memcpy(port_text, colon + 1, port_length);
        port_text[port_length] = '\0';
        errno = 0;
        parsed_port = strtoul(port_text, &port_end, 10);
        if (errno || !port_end || *port_end || parsed_port == 0 ||
            parsed_port > 65535)
            return -1;
    }

    if (*end == '?') {
        const char *fragment = strchr(end, '#');
        path_length = fragment ? (size_t)(fragment - end) : strlen(end);
        if (path_length + 2 > path_capacity) return -1;
        path[0] = '/';
        memcpy(path + 1, end, path_length);
        path[path_length + 1] = '\0';
    } else if (*end == '/') {
        const char *fragment = strchr(end, '#');
        path_length = fragment ? (size_t)(fragment - end) : strlen(end);
        if (path_length == 0 || path_length + 1 > path_capacity) return -1;
        memcpy(path, end, path_length);
        path[path_length] = '\0';
    } else {
        if (path_capacity < 2) return -1;
        memcpy(path, "/", 2);
    }
    if (strchr(path, '\r') || strchr(path, '\n')) return -1;
    *port = (uint16_t)parsed_port;
    return 0;
}

static int connect_http_host(const char *host, uint16_t port,
                             uint32_t timeout_ms) {
    struct addrinfo hints;
    struct addrinfo *addresses = NULL;
    struct addrinfo *address;
    char service[8];
    int connected = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    (void)snprintf(service, sizeof(service), "%u", (unsigned)port);
    if (getaddrinfo(host, service, &hints, &addresses) != 0)
        return -1;

    for (address = addresses; address; address = address->ai_next) {
        int fd = socket(address->ai_family, address->ai_socktype,
                        address->ai_protocol);
        int flags;
        int result;
        int socket_error = 0;
        socklen_t error_length = sizeof(socket_error);
        if (fd < 0) continue;
        flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            close(fd);
            continue;
        }
        result = connect(fd, address->ai_addr, address->ai_addrlen);
        if (result < 0 && errno != EINPROGRESS) {
            close(fd);
            continue;
        }
        if (result < 0 &&
            (wait_socket(fd, POLLOUT, timeout_ms) != 0 ||
             getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error,
                        &error_length) != 0 || socket_error != 0)) {
            close(fd);
            continue;
        }
        connected = fd;
        break;
    }
    freeaddrinfo(addresses);
    return connected;
}

static int send_request(int fd, const char *request, size_t length,
                        uint32_t timeout_ms) {
    size_t sent = 0;
    while (sent < length) {
        ssize_t count;
        int flags = 0;
        if (wait_socket(fd, POLLOUT, timeout_ms) != 0) return -1;
#ifdef MSG_NOSIGNAL
        flags |= MSG_NOSIGNAL;
#endif
        count = send(fd, request + sent, length - sent, flags);
        if (count < 0 && (errno == EINTR || errno == EAGAIN ||
                          errno == EWOULDBLOCK))
            continue;
        if (count <= 0) return -1;
        sent += (size_t)count;
    }
    return 0;
}

static int read_response(int fd, uint8_t *raw, size_t capacity,
                         size_t *used, uint32_t timeout_ms) {
    *used = 0;
    for (;;) {
        ssize_t count;
        if (*used == capacity) return -1;
        if (wait_socket(fd, POLLIN, timeout_ms) != 0) return -1;
        count = recv(fd, raw + *used, capacity - *used, 0);
        if (count < 0 && (errno == EINTR || errno == EAGAIN ||
                          errno == EWOULDBLOCK))
            continue;
        if (count < 0) return -1;
        if (count == 0) return 0;
        *used += (size_t)count;
    }
}

static int decode_chunked(const uint8_t *raw, size_t raw_size, size_t offset,
                          uint8_t *body, size_t capacity, size_t *body_size) {
    size_t used = 0;
    while (offset < raw_size) {
        size_t line_end = offset;
        size_t digits;
        char size_text[32];
        char *end = NULL;
        unsigned long long chunk_size;
        while (line_end + 1 < raw_size &&
               !(raw[line_end] == '\r' && raw[line_end + 1] == '\n'))
            ++line_end;
        if (line_end + 1 >= raw_size) return -1;
        digits = line_end - offset;
        {
            size_t i;
            for (i = 0; i < digits; ++i)
                if (raw[offset + i] == ';') { digits = i; break; }
        }
        if (digits == 0 || digits >= sizeof(size_text)) return -1;
        memcpy(size_text, raw + offset, digits);
        size_text[digits] = '\0';
        errno = 0;
        chunk_size = strtoull(size_text, &end, 16);
        if (errno || !end || *end) return -1;
        offset = line_end + 2;
        if (chunk_size == 0) {
            *body_size = used;
            return 0;
        }
        if (chunk_size > capacity - used ||
            chunk_size > raw_size - offset ||
            raw_size - offset - (size_t)chunk_size < 2)
            return -1;
        memcpy(body + used, raw + offset, (size_t)chunk_size);
        used += (size_t)chunk_size;
        offset += (size_t)chunk_size;
        if (raw[offset] != '\r' || raw[offset + 1] != '\n') return -1;
        offset += 2;
    }
    return -1;
}

int ps5tc_ps5_http_get(void *context, const char *url, uint32_t timeout_ms,
                       uint8_t *body, size_t body_capacity,
                       size_t *body_size, unsigned *status_code) {
    char host[PS5TC_HTTP_HOST_LIMIT + 1];
    char path[PS5TC_HTTP_URL_LIMIT];
    char request[PS5TC_HTTP_URL_LIMIT + PS5TC_HTTP_HOST_LIMIT + 256];
    char *header_end;
    char *line;
    size_t request_length;
    size_t raw_capacity;
    size_t raw_size = 0;
    size_t body_offset;
    size_t content_length = 0;
    int have_content_length = 0;
    int chunked = 0;
    int fd = -1;
    uint16_t port;
    uint8_t *raw = NULL;
    unsigned status = 0;
    int result = -1;
    (void)context;

    if (!url || !body || body_capacity == 0 || !body_size ||
        !status_code || timeout_ms == 0)
        return -1;
    if (strncmp(url, "https://", 8) == 0) return -2;
    if (strlen(url) >= PS5TC_HTTP_URL_LIMIT ||
        parse_http_url(url, host, sizeof(host), path, sizeof(path), &port) != 0)
        return -1;

    if (port == 80) {
        if (snprintf(request, sizeof(request),
                "GET %s HTTP/1.1\r\nHost: %s\r\n"
                "User-Agent: PS5TC/0.2\r\nAccept: */*\r\n"
                "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                path, host) < 0)
            return -1;
    } else {
        if (snprintf(request, sizeof(request),
                "GET %s HTTP/1.1\r\nHost: %s:%u\r\n"
                "User-Agent: PS5TC/0.2\r\nAccept: */*\r\n"
                "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                path, host, (unsigned)port) < 0)
            return -1;
    }
    request_length = strlen(request);
    if (body_capacity > SIZE_MAX - PS5TC_HTTP_HEADER_LIMIT -
                        PS5TC_HTTP_CHUNK_OVERHEAD - 1U)
        return -1;
    raw_capacity = body_capacity + PS5TC_HTTP_HEADER_LIMIT +
                   PS5TC_HTTP_CHUNK_OVERHEAD;
    raw = (uint8_t *)malloc(raw_capacity + 1);
    if (!raw) return -1;

    fd = connect_http_host(host, port, timeout_ms);
    if (fd < 0) goto cleanup;
#ifdef SO_NOSIGPIPE
    {
        int enabled = 1;
        (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
    }
#endif
    if (send_request(fd, request, request_length, timeout_ms) != 0 ||
        read_response(fd, raw, raw_capacity, &raw_size, timeout_ms) != 0)
        goto cleanup;
    raw[raw_size] = '\0';

    header_end = strstr((char *)raw, "\r\n\r\n");
    if (!header_end || (size_t)(header_end - (char *)raw) > PS5TC_HTTP_HEADER_LIMIT)
        goto cleanup;
    if (sscanf((char *)raw, "HTTP/%*u.%*u %u", &status) != 1 ||
        status < 100 || status > 599)
        goto cleanup;

    line = strstr((char *)raw, "\r\n");
    if (!line) goto cleanup;
    line += 2;
    while (line < header_end) {
        char *line_end = strstr(line, "\r\n");
        char *next_line;
        char *colon;
        char *value;
        char *value_end;
        if (!line_end || line_end > header_end) goto cleanup;
        next_line = line_end + 2;
        *line_end = '\0';
        colon = (char *)memchr(line, ':', (size_t)(line_end - line));
        if (!colon) goto cleanup;
        *colon = '\0';
        value = colon + 1;
        while (*value == ' ' || *value == '\t') ++value;
        value_end = line_end;
        while (value_end > value &&
               (value_end[-1] == ' ' || value_end[-1] == '\t'))
            *--value_end = '\0';
        if (strcasecmp(line, "Content-Length") == 0) {
            char *end = NULL;
            unsigned long long parsed;
            if (have_content_length) goto cleanup;
            errno = 0;
            parsed = strtoull(value, &end, 10);
            if (errno || !end || *end || parsed > SIZE_MAX) goto cleanup;
            content_length = (size_t)parsed;
            have_content_length = 1;
        } else if (strcasecmp(line, "Transfer-Encoding") == 0) {
            if (strcasecmp(value, "chunked") != 0 || chunked) goto cleanup;
            chunked = 1;
        }
        line = next_line;
    }
    if (chunked && have_content_length) goto cleanup;

    body_offset = (size_t)(header_end - (char *)raw) + 4;
    if (body_offset > raw_size) goto cleanup;
    if (chunked) {
        if (decode_chunked(raw, raw_size, body_offset, body,
                           body_capacity, body_size) != 0)
            goto cleanup;
    } else if (have_content_length) {
        if (content_length > body_capacity ||
            raw_size - body_offset < content_length)
            goto cleanup;
        memcpy(body, raw + body_offset, content_length);
        *body_size = content_length;
    } else {
        size_t available = raw_size - body_offset;
        if (available > body_capacity) goto cleanup;
        memcpy(body, raw + body_offset, available);
        *body_size = available;
    }
    *status_code = status;
    result = 0;

cleanup:
    if (fd >= 0) close(fd);
    free(raw);
    return result;
}
