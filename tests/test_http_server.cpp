#include "../src/http/http_server.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

namespace {
using namespace ps5tc::torrent;
using json = nlohmann::json;

class FakeEngine final : public ITorrentEngine {
public:
    AddTorrentResult add_magnet(const std::string& magnet, const std::string&) override {
        return magnet.rfind("magnet:?", 0) == 0
            ? AddTorrentResult{true, hash, {}}
            : AddTorrentResult{false, {}, "invalid magnet"};
    }
    AddTorrentResult add_torrent_file(const std::string&, const std::string&) override {
        return AddTorrentResult{true, hash, {}};
    }
    bool pause(const std::string& id) override { return id == hash; }
    bool resume(const std::string& id) override { return id == hash; }
    bool remove(const std::string& id, bool) override { return id == hash; }
    ListTorrentsResult list() const override {
        TorrentInfo item;
        item.id = hash;
        item.name = "fixture.torrent";
        item.state = TorrentState::downloading;
        item.progress = 0.25;
        item.total_bytes = 4096;
        item.downloaded_bytes = 1024;
        return {true, {item}, {}};
    }
    static constexpr const char* hash =
        "0123456789abcdef0123456789abcdef01234567";
};

std::uint16_t unused_port() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    assert(fd >= 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    assert(::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    socklen_t size = sizeof(address);
    assert(::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &size) == 0);
    const auto port = ntohs(address.sin_port);
    ::close(fd);
    return port;
}

std::string request(std::uint16_t port, const std::string& method,
                    const std::string& path, const std::string& body = {},
                    const std::string& token = {},
                    const std::string& content_type = "application/json") {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return {};
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    (void)::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return {};
    }
    std::string wire = method + " " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n";
    if (!token.empty()) wire += "Authorization: Bearer " + token + "\r\n";
    if (!body.empty()) wire += "Content-Type: " + content_type + "\r\n";
    wire += "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    std::size_t sent = 0;
    while (sent < wire.size()) {
        const auto count = ::send(fd, wire.data() + sent, wire.size() - sent, 0);
        if (count <= 0) { ::close(fd); return {}; }
        sent += static_cast<std::size_t>(count);
    }
    std::string response;
    char buffer[4096];
    for (;;) {
        const auto count = ::recv(fd, buffer, sizeof(buffer), 0);
        if (count <= 0) break;
        response.append(buffer, static_cast<std::size_t>(count));
    }
    ::close(fd);
    return response;
}
void reset_after_request(std::uint16_t port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    (void)::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
        const std::string wire =
            "GET /api/health HTTP/1.1\\r\\nHost: localhost\\r\\n"
            "Authorization: Bearer local-test-token\\r\\n"
            "Content-Length: 0\\r\\n\\r\\n";
        (void)::send(fd, wire.data(), wire.size(), 0);
        linger reset{1, 0};
        (void)::setsockopt(fd, SOL_SOCKET, SO_LINGER, &reset, sizeof(reset));
    }
    ::close(fd);
}

std::string raw_request(std::uint16_t port, const std::string& wire) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return {};
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    (void)::inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return {};
    }
    std::size_t sent = 0;
    while (sent < wire.size()) {
        const auto count = ::send(fd, wire.data() + sent, wire.size() - sent, 0);
        if (count <= 0) { ::close(fd); return {}; }
        sent += static_cast<std::size_t>(count);
    }
    std::string response;
    char buffer[1024];
    for (;;) {
        const auto count = ::recv(fd, buffer, sizeof(buffer), 0);
        if (count <= 0) break;
        response.append(buffer, static_cast<std::size_t>(count));
    }
    ::close(fd);
    return response;
}
} // namespace

int main() {
    const auto port = unused_port();
    auto engine = std::make_unique<FakeEngine>();
    TorrentManager manager(std::move(engine));
    ps5tc::http::HttpServerConfig lan_config;
    lan_config.port = unused_port();
    lan_config.bind_address = "0.0.0.0";
    lan_config.bearer_token.clear();
    bool rejected_unauthenticated_lan_bind = false;
    try {
        ps5tc::http::HttpServer lan_server(manager, lan_config);
        (void)lan_server.run();
    } catch (const std::invalid_argument&) {
        rejected_unauthenticated_lan_bind = true;
    }
    assert(rejected_unauthenticated_lan_bind);

    lan_config.bearer_token = "short-token";
    bool rejected_weak_lan_token = false;
    try {
        ps5tc::http::HttpServer weak_lan_server(manager, lan_config);
        (void)weak_lan_server.run();
    } catch (const std::invalid_argument&) {
        rejected_weak_lan_token = true;
    }
    assert(rejected_weak_lan_token);

    lan_config.bearer_token = std::string(32, 'x');
    ps5tc::http::HttpServer strong_lan_server(manager, lan_config);

    ps5tc::http::HttpServerConfig config;
    config.port = port;
    config.ui_directory = "../src/ui";
    config.locale_file = "../locales/az.json";
    config.bearer_token = "local-test-token";
    ps5tc::http::HttpServer server(manager, config);
    std::thread worker([&server] { (void)server.run(); });

    std::string unauthorized;
    for (int attempt = 0; attempt < 50 && unauthorized.empty(); ++attempt) {
        unauthorized = request(port, "GET", "/api/health");
        if (unauthorized.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    assert(unauthorized.find("401 Unauthorized") != std::string::npos);
    const auto malformed_length = raw_request(port,
        "POST /api/health HTTP/1.1\r\nHost: localhost\r\n"
        "Authorization: Bearer local-test-token\r\n"
        "Content-Length: 3junk\r\n\r\n{}");
    assert(malformed_length.find("400 Bad Request") != std::string::npos);
    const auto signed_length = raw_request(port,
        "POST /api/health HTTP/1.1\r\nHost: localhost\r\n"
        "Authorization: Bearer local-test-token\r\n"
        "Content-Length: +2\r\n\r\n{}");
    assert(signed_length.find("400 Bad Request") != std::string::npos);
    const auto duplicate_length = raw_request(port,
        "POST /api/health HTTP/1.1\r\nHost: localhost\r\n"
        "Authorization: Bearer local-test-token\r\n"
        "Content-Length: 2\r\nContent-Length: 2\r\n\r\n{}");
    assert(duplicate_length.find("400 Bad Request") != std::string::npos);
    const auto oversized_length = raw_request(port,
        "POST /api/health HTTP/1.1\r\nHost: localhost\r\n"
        "Authorization: Bearer local-test-token\r\n"
        "Content-Length: 999999999999999999999999\r\n\r\n");
    assert(oversized_length.find("400 Bad Request") != std::string::npos);
    reset_after_request(port);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto health = request(port, "GET", "/api/health", {}, "local-test-token");
    assert(health.find("200 OK") != std::string::npos);

    const auto list = request(port, "GET", "/api/torrents", {}, "local-test-token");
    assert(list.find("200 OK") != std::string::npos);
    assert(list.find(FakeEngine::hash) != std::string::npos);

    const auto add = request(port, "POST", "/api/torrents/magnet",
        R"({"magnet_uri":"magnet:?xt=urn:btih:0123456789abcdef0123456789abcdef01234567"})",
        "local-test-token");
    assert(add.find("201 Created") != std::string::npos);
    const std::string boundary = "ps5tc-test-boundary";
    const std::string multipart =
        "--" + boundary + "\r\n"
        "Content-Disposition: form-data; name=\"torrent\"; filename=\"fixture.torrent\"\r\n"
        "Content-Type: application/x-bittorrent\r\n\r\n"
        "bencoded fixture bytes\r\n--" + boundary + "--\r\n";
    const auto uploaded = request(port, "POST", "/api/torrents/file", multipart,
                                  "local-test-token", "multipart/form-data; boundary=" + boundary);
    assert(uploaded.find("201 Created") != std::string::npos);

    const auto static_ui = request(port, "GET", "/src/ui/index.html");
    assert(static_ui.find("200 OK") != std::string::npos);
    assert(static_ui.find("PS5 TORRENT") != std::string::npos);

    const std::string base = std::string("/api/torrents/") + FakeEngine::hash + "/";
    assert(request(port, "POST", base + "pause", "{}", "local-test-token").find("200 OK") != std::string::npos);
    assert(request(port, "POST", base + "resume", "{}", "local-test-token").find("200 OK") != std::string::npos);
    assert(request(port, "POST", base + "remove", R"({"delete_data":false})",
                   "local-test-token").find("200 OK") != std::string::npos);

    server.stop();
    worker.join();
    return 0;
}
