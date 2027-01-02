#pragma once

#include "../torrent/torrent_manager.hpp"

#include <atomic>
#include <cstdint>
#include <string>

namespace ps5tc::http {

struct HttpServerConfig {
    std::string bind_address{"127.0.0.1"};
    std::uint16_t port{8080};
    std::string ui_directory{"src/ui"};
    std::string locale_file{"locales/az.json"};
    std::string bearer_token;
    std::string download_directory{"/data/ps5tc"};
    int backlog{16};
};

class HttpServer {
public:
    HttpServer(torrent::TorrentManager& manager, HttpServerConfig config);
    int run();
    void stop();

private:
    torrent::TorrentManager& manager_;
    HttpServerConfig config_;
    int listen_fd_{-1};
    std::atomic<bool> stopping_{false};
};

} // namespace ps5tc::http
