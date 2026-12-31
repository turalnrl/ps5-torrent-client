#pragma once

#include <cstdint>
#include <mutex>
#include <string>

#include <nlohmann/json.hpp>

namespace ps5tc::torrent {

struct TransmissionRpcConfig {
    std::string endpoint{"http://127.0.0.1:9091/transmission/rpc"};
    std::string username;
    std::string password;
    long timeout_ms{10000};
};

class TransmissionRpcClient {
public:
    explicit TransmissionRpcClient(TransmissionRpcConfig config);

    // Calls the Transmission 4.1+ JSON-RPC 2.0 endpoint.
    // Throws std::runtime_error on transport, HTTP, or JSON-RPC errors.
    nlohmann::json call(const std::string& method,
                        const nlohmann::json& params = nlohmann::json::object());

    nlohmann::json add_magnet(const std::string& magnet_uri,
                              const std::string& download_directory);
    nlohmann::json add_torrent_file(const std::string& file_path,
                                    const std::string& download_directory);
    nlohmann::json list_torrents();
    nlohmann::json start_torrent(const std::string& id);
    nlohmann::json stop_torrent(const std::string& id);
    nlohmann::json remove_torrent(const std::string& id, bool delete_local_data);

private:
    struct HttpResponse {
        long status_code{0};
        std::string body;
        std::string transmission_session_id;
    };

    HttpResponse post_json(const std::string& payload,
                           const std::string& session_id) const;
    std::string perform_call(const std::string& payload);

    TransmissionRpcConfig config_;
    std::string session_id_;
    std::mutex mutex_;
    std::uint64_t next_request_id_{1};
};

} // namespace ps5tc::torrent
