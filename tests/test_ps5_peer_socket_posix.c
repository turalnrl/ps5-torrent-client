#include "peer_socket_posix.h"

#include <arpa/inet.h>
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef struct server_context {
    int listener;
    uint8_t info_hash[20];
    uint8_t peer_id[PS5TC_PEER_ID_SIZE];
    int result;
} server_context;

static int read_exact(int fd, uint8_t *buffer, size_t length)
{
    size_t offset = 0;
    while (offset < length) {
        ssize_t n = recv(fd, buffer + offset, length - offset, 0);
        if (n <= 0) return -1;
        offset += (size_t)n;
    }
    return 0;
}

static int write_exact(int fd, const uint8_t *buffer, size_t length)
{
    size_t offset = 0;
    while (offset < length) {
        ssize_t n = send(fd, buffer + offset, length - offset, 0);
        if (n <= 0) return -1;
        offset += (size_t)n;
    }
    return 0;
}

static void *serve_peer(void *opaque)
{
    server_context *context = (server_context *)opaque;
    uint8_t incoming[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t outgoing[PS5TC_PEER_HANDSHAKE_SIZE];
    uint8_t remote_reserved[8];
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE];
    uint8_t response[4];
    int client = accept(context->listener, NULL, NULL);
    if (client < 0) {
        context->result = -1;
        return NULL;
    }
    if (read_exact(client, incoming, sizeof(incoming)) != 0 ||
        ps5tc_peer_handshake_parse(incoming, sizeof(incoming),
            context->info_hash, remote_reserved, remote_peer_id) != 0 ||
        ps5tc_peer_handshake_build(context->info_hash, context->peer_id,
            NULL, outgoing) != 0 ||
        write_exact(client, outgoing, sizeof(outgoing)) != 0 ||
        read_exact(client, response, sizeof(response)) != 0 ||
        memcmp(response, "pong", 4) != 0 ||
        write_exact(client, (const uint8_t *)"data", 4) != 0) {
        context->result = -1;
    } else {
        context->result = 0;
    }
    close(client);
    return NULL;
}

int main(void)
{
    server_context server;
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    pthread_t thread;
    ps5tc_peer_socket_ops ops;
    ps5tc_peer_connection connection = {0};
    uint8_t local_peer_id[PS5TC_PEER_ID_SIZE] = {0};
    uint8_t remote_reserved[8];
    uint8_t remote_peer_id[PS5TC_PEER_ID_SIZE];
    uint8_t buffer[16];
    ptrdiff_t received = -2;
    unsigned int attempts;

    memset(&server, 0, sizeof(server));
    memset(server.info_hash, 0x41, sizeof(server.info_hash));
    memset(server.peer_id, 0x42, sizeof(server.peer_id));
    memset(local_peer_id, 0x43, sizeof(local_peer_id));

    server.listener = socket(AF_INET, SOCK_STREAM, 0);
    assert(server.listener >= 0);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    assert(bind(server.listener, (struct sockaddr *)&address,
                sizeof(address)) == 0);
    assert(listen(server.listener, 1) == 0);
    assert(getsockname(server.listener, (struct sockaddr *)&address,
                       &address_length) == 0);
    assert(pthread_create(&thread, NULL, serve_peer, &server) == 0);

    assert(ps5tc_ps5_peer_socket_ops_init(&ops) == 0);
    assert(ps5tc_peer_connection_open(&connection, &ops, "not-an-ip",
        ntohs(address.sin_port), 2000, server.info_hash, local_peer_id,
        remote_reserved, remote_peer_id) == -2);
    assert(ps5tc_peer_connection_open(&connection, &ops, "127.0.0.1",
        ntohs(address.sin_port), 2000, server.info_hash, local_peer_id,
        remote_reserved, remote_peer_id) == 0);
    assert(connection.active == 1);
    assert(memcmp(remote_peer_id, server.peer_id, sizeof(remote_peer_id)) == 0);
    /* The server waits for pong, so no post-handshake bytes are available. */
    assert(ps5tc_peer_connection_receive(&connection, buffer,
                                         sizeof(buffer)) == -2);

    assert(ps5tc_peer_connection_send(&connection,
        (const uint8_t *)"pong", 4) == 0);
    for (attempts = 0; attempts < 200 && received == -2; ++attempts) {
        received = ps5tc_peer_connection_receive(&connection, buffer,
                                                  sizeof(buffer));
        if (received == -2) {
            const struct timespec pause = {0, 1000000L};
            nanosleep(&pause, NULL);
        }
    }
    assert(received == 4);
    assert(memcmp(buffer, "data", 4) == 0);

    ps5tc_peer_connection_close(&connection);
    assert(connection.active == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(server.result == 0);
    close(server.listener);

    puts("PS5 POSIX peer socket adapter tests passed");
    return 0;
}
