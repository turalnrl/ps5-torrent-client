#include "platform/ps5/tracker_http_posix.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct server_args {
    int listener;
    const char *response;
    int request_ok;
} server_args;

static void *serve_once(void *opaque) {
    server_args *args = (server_args *)opaque;
    const int client = accept(args->listener, NULL, NULL);
    char request[4096];
    size_t used = 0;
    assert(client >= 0);
    while (used + 1 < sizeof(request)) {
        ssize_t count = recv(client, request + used, sizeof(request) - used - 1, 0);
        if (count <= 0) break;
        used += (size_t)count;
        request[used] = '\0';
        if (strstr(request, "\r\n\r\n")) break;
    }
    args->request_ok = strstr(request, "GET /announce?x=1 HTTP/1.1") != NULL;
    {
        size_t length = strlen(args->response);
        size_t sent = 0;
        while (sent < length) {
            ssize_t count = send(client, args->response + sent, length - sent, 0);
            if (count <= 0) break;
            sent += (size_t)count;
        }
    }
    close(client);
    return NULL;
}

static void run_case(const char *response, size_t capacity,
                     int expected_result, unsigned expected_status,
                     const char *expected_body) {
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address;
    socklen_t address_size = sizeof(address);
    pthread_t thread;
    server_args args;
    uint8_t body[32] = {0};
    size_t body_size = 0;
    unsigned status = 0;
    char url[128];
    int result;
    assert(listener >= 0);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    assert(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    assert(listen(listener, 1) == 0);
    assert(getsockname(listener, (struct sockaddr *)&address, &address_size) == 0);

    args.listener = listener;
    args.response = response;
    args.request_ok = 0;
    assert(pthread_create(&thread, NULL, serve_once, &args) == 0);
    (void)snprintf(url, sizeof(url), "http://127.0.0.1:%u/announce?x=1",
                   (unsigned)ntohs(address.sin_port));
    result = ps5tc_ps5_http_get(NULL, url, 2000, body, capacity,
                                &body_size, &status);
    assert(result == expected_result);
    if (result == 0) {
        assert(status == expected_status);
        assert(expected_body != NULL);
        assert(body_size == strlen(expected_body));
        assert(memcmp(body, expected_body, body_size) == 0);
    }
    assert(pthread_join(thread, NULL) == 0);
    assert(args.request_ok == 1);
    close(listener);
}

int main(void) {
    run_case("HTTP/1.1 200 OK\r\nContent-Length: 8\r\nConnection: close\r\n\r\nbencoded",
             32, 0, 200, "bencoded");
    run_case("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
             "4\r\nbenc\r\n4\r\noded\r\n0\r\n\r\n",
             32, 0, 200, "bencoded");
    run_case("HTTP/1.1 503 Service Unavailable\r\nContent-Length: 11\r\n"
             "Connection: close\r\n\r\nunavailable",
             32, 0, 503, "unavailable");
    run_case("HTTP/1.1 200 OK\r\nContent-Length: 17\r\nConnection: close\r\n\r\n"
             "response-too-large",
             4, -1, 0, NULL);
    {
        uint8_t body[8];
        size_t body_size = 0;
        unsigned status = 0;
        assert(ps5tc_ps5_http_get(NULL, "https://tracker.example/announce",
            1000, body, sizeof(body), &body_size, &status) == -2);
    }
    return 0;
}
