#include "bittorrent/tracker_curl.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

static void serve_once(int listener, unsigned status, const std::string& body) {
    const int client = ::accept(listener, nullptr, nullptr);
    assert(client >= 0);
    char request[4096];
    (void)::recv(client, request, sizeof(request), 0);
    const std::string reason = status == 200 ? "OK" : "Service Unavailable";
    const std::string header = "HTTP/1.1 " + std::to_string(status) + " " +
        reason + "\r\nContent-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\n\r\n";
    const std::string response = header + body;
    std::size_t sent = 0;
    while (sent < response.size()) {
        const auto count = ::send(client, response.data() + sent,
                                  response.size() - sent, 0);
        if (count <= 0) break;
        sent += static_cast<std::size_t>(count);
    }
    ::close(client);
}

static void run_case(unsigned status, const std::string& response_body,
                     size_t capacity, int expected_result,
                     unsigned expected_status) {
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    assert(listener >= 0);
    int reuse = 1;
    (void)::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    assert(::bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    assert(::listen(listener, 1) == 0);
    socklen_t address_size = sizeof(address);
    assert(::getsockname(listener, reinterpret_cast<sockaddr*>(&address),
                         &address_size) == 0);

    std::thread server([=] { serve_once(listener, status, response_body); });
    const std::string url = "http://127.0.0.1:" +
        std::to_string(ntohs(address.sin_port)) + "/announce";
    uint8_t body[32] = {0};
    size_t body_size = 0;
    unsigned actual_status = 0;
    const int result = ps5tc_curl_http_get(nullptr, url.c_str(), 2000,
        body, capacity, &body_size, &actual_status);
    assert(result == expected_result);
    if (result == 0) {
        assert(actual_status == expected_status);
        assert(body_size == response_body.size());
        assert(std::memcmp(body, response_body.data(), body_size) == 0);
    }
    server.join();
    ::close(listener);
}

int main() {
    run_case(200, "bencoded", 32, 0, 200);
    run_case(503, "unavailable", 32, 0, 503);
    run_case(200, "response-too-large", 4, -1, 0);
    return 0;
}
