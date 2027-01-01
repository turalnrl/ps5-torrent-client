#pragma once

#include "torrent_manager.hpp"
#include "transmission_rpc_client.hpp"

namespace ps5tc::torrent {

class TransmissionEngine final : public ITorrentEngine {
public:
    explicit TransmissionEngine(TransmissionRpcConfig config);

    AddTorrentResult add_magnet(const std::string& magnet_uri,
                                const std::string& download_directory) override;
    AddTorrentResult add_torrent_file(const std::string& file_path,
                                      const std::string& download_directory) override;
    bool pause(const std::string& torrent_id) override;
    bool resume(const std::string& torrent_id) override;
    bool remove(const std::string& torrent_id, bool delete_data) override;
    std::vector<TorrentInfo> list() const override;

private:
    AddTorrentResult add_result(const nlohmann::json& response) const;
    mutable TransmissionRpcClient rpc_;
};

} // namespace ps5tc::torrent
