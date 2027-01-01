#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ps5tc::torrent {

enum class TorrentState {
    queued,
    checking,
    downloading,
    seeding,
    paused,
    completed,
    error
};

struct TorrentInfo {
    std::string id;
    std::string name;
    TorrentState state{TorrentState::queued};
    double progress{0.0}; // 0.0 to 1.0
    std::uint64_t downloaded_bytes{0};
    std::uint64_t total_bytes{0};
    std::uint64_t download_rate_bps{0};
    std::uint64_t upload_rate_bps{0};
    std::string error_message;
    std::string warning_message; // non-fatal tracker warning
};

// Distinguishes an empty torrent list from an engine/RPC failure.
struct ListTorrentsResult {
    bool success{false};
    std::vector<TorrentInfo> torrents;
    std::string error_message;
};

struct AddTorrentResult {
    bool success{false};
    std::string torrent_id;
    std::string error_message;
};

class ITorrentEngine {
public:
    virtual ~ITorrentEngine() = default;

    virtual AddTorrentResult add_magnet(
        const std::string& magnet_uri,
        const std::string& download_directory) = 0;

    virtual AddTorrentResult add_torrent_file(
        const std::string& file_path,
        const std::string& download_directory) = 0;

    virtual bool pause(const std::string& torrent_id) = 0;
    virtual bool resume(const std::string& torrent_id) = 0;
    virtual bool remove(const std::string& torrent_id, bool delete_data) = 0;
    virtual ListTorrentsResult list() const = 0;
};

class TorrentManager {
public:
    explicit TorrentManager(std::unique_ptr<ITorrentEngine> engine);

    AddTorrentResult add_magnet(
        const std::string& magnet_uri,
        const std::string& download_directory);

    AddTorrentResult add_torrent_file(
        const std::string& file_path,
        const std::string& download_directory);

    bool pause(const std::string& torrent_id);
    bool resume(const std::string& torrent_id);
    bool remove(const std::string& torrent_id, bool delete_data);
    ListTorrentsResult list() const;

private:
    std::unique_ptr<ITorrentEngine> engine_;
};

} // namespace ps5tc::torrent
