/* First PS5 test payload: notification, write a file, serve a page. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef DATA_DIR
#define DATA_DIR "/data/ps5tc"
#endif
#define PORT 8090

typedef struct notify_request {
    char reserved[45];
    char message[3075];
} notify_request_t;

int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);

static void notify(const char *text) {
    notify_request_t request;
    memset(&request, 0, sizeof(request));
    snprintf(request.message, sizeof(request.message), "%s", text);
    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}

static int write_test_file(void) {
    FILE *file;
    int ok;
    mkdir(DATA_DIR, 0777);
    file = fopen(DATA_DIR "/test.txt", "w");
    if (!file) return 0;
    ok = fputs("PS5TC test\n", file) >= 0;
    return fclose(file) == 0 && ok;
}

int main(void) {
    struct sockaddr_in address;
    int server, yes = 1, running = 1;
    const int file_ok = write_test_file();

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(PORT);
    server = socket(AF_INET, SOCK_STREAM, 0);
    if (server >= 0) setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (server < 0 || bind(server, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(server, 4) != 0) {
        notify("PS5TC: server acilmadi (port 8090)");
        return 1;
    }
    notify(file_ok ? "PS5TC: fayl yazildi, port 8090" : "PS5TC: fayl YAZILMADI, port 8090");

    while (running) {
        char request[1024], body[512], response[768];
        const struct timeval timeout = {5, 0};
        int client = accept(server, NULL, NULL);
        ssize_t n;
        if (client < 0) break;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        n = recv(client, request, sizeof(request) - 1, 0);
        if (n > 0) {
            request[n] = '\0';
            if (strncmp(request, "GET /stop ", 10) == 0) running = 0;
            snprintf(body, sizeof(body),
                     "<meta charset=utf-8><meta name=viewport content=\"width=device-width\">"
                     "<h2>PS5TC işləyir</h2><p>Fayl: %s</p><p>%s</p>",
                     file_ok ? "yazıldı" : "yazılmadı",
                     running ? "<a href=/stop>Dayandır</a>" : "Dayandırıldı");
            snprintf(response, sizeof(response),
                     "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                     strlen(body), body);
            send(client, response, strlen(response), MSG_NOSIGNAL);
        }
        close(client);
    }
    close(server);
    notify("PS5TC dayandi");
    return 0;
}
