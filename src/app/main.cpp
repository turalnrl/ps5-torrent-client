#include <cstdlib>
#include <cstdint>
#include <utility>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

#ifdef PS5TC_WITH_HTTP_SERVER
#include "../http/http_server.hpp"
#include "../torrent/transmission_engine.hpp"

namespace {
std::string env_or(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}
std::uint16_t port_or_default() {
    const auto value = env_or("PS5TC_HTTP_PORT", "8080");
    try {
        const auto port = std::stoul(value);
        if (port > 0 && port <= 65535) return static_cast<std::uint16_t>(port);
    } catch (...) {}
    throw std::runtime_error("PS5TC_HTTP_PORT must be between 1 and 65535");
}
}
#endif

int main() {
#ifdef PS5TC_WITH_HTTP_SERVER
    try {
        ps5tc::torrent::TransmissionRpcConfig rpc;
        rpc.endpoint = env_or("PS5TC_RPC_URL", rpc.endpoint);
        rpc.username = env_or("PS5TC_RPC_USERNAME", "");
        rpc.password = env_or("PS5TC_RPC_PASSWORD", "");

        auto engine = std::make_unique<ps5tc::torrent::TransmissionEngine>(rpc);
        ps5tc::torrent::TorrentManager manager(std::move(engine));

        ps5tc::http::HttpServerConfig http;
        http.bind_address = env_or("PS5TC_HTTP_BIND", "127.0.0.1");
        http.port = port_or_default();
        http.bearer_token = env_or("PS5TC_HTTP_TOKEN", "");
        http.ui_directory = env_or("PS5TC_UI_DIR", "src/ui");
        http.locale_file = env_or("PS5TC_LOCALE_FILE", "locales/az.json");
        http.download_directory = env_or("PS5TC_DOWNLOAD_DIR", "/data/ps5tc");

        std::cout << "PS5 Torrent Client HTTP UI: http://" << http.bind_address
                  << ":" << http.port << "/src/ui/" << std::endl;
        std::cout << "Transmission RPC: " << rpc.endpoint << std::endl;
        ps5tc::http::HttpServer server(manager, std::move(http));
        return server.run();
    } catch (const std::exception& error) {
        std::cerr << "Startup failed: " << error.what() << std::endl;
        return 1;
    }
#else
    std::cout << "PS5 Torrent Client - development scaffold\\n";
    std::cout << "Build with PS5TC_WITH_TRANSMISSION_RPC=ON to enable the HTTP UI/API.\\n";
    return 0;
#endif
}
