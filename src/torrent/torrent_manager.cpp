#include "torrent_manager.hpp"

#include <utility>

namespace ps5tc::torrent {
namespace {

bool has_text(const std::string& value) {
    return !value.empty() && value.find_first_not_of(" \t\r\n") != std::string::npos;
}

AddTorrentResult failure(const std::string& message) {
    return AddTorrentResult{false, {}, message};
}

} // namespace

TorrentManager::TorrentManager(std::unique_ptr<ITorrentEngine> engine)
    : engine_(std::move(engine)) {}

AddTorrentResult TorrentManager::add_magnet(
    const std::string& magnet_uri,
    const std::string& download_directory) {
    if (!engine_) return failure("Torrent engine is not initialized");
    if (magnet_uri.rfind("magnet:?", 0) != 0) return failure("Invalid magnet URI");
    if (!has_text(download_directory)) return failure("Download directory is empty");
    return engine_->add_magnet(magnet_uri, download_directory);
}

AddTorrentResult TorrentManager::add_torrent_file(
    const std::string& file_path,
    const std::string& download_directory) {
    if (!engine_) return failure("Torrent engine is not initialized");
    if (!has_text(file_path)) return failure("Torrent file path is empty");
    if (!has_text(download_directory)) return failure("Download directory is empty");
    return engine_->add_torrent_file(file_path, download_directory);
}

bool TorrentManager::pause(const std::string& torrent_id) {
    return engine_ && has_text(torrent_id) && engine_->pause(torrent_id);
}

bool TorrentManager::resume(const std::string& torrent_id) {
    return engine_ && has_text(torrent_id) && engine_->resume(torrent_id);
}

bool TorrentManager::remove(const std::string& torrent_id, bool delete_data) {
    return engine_ && has_text(torrent_id) && engine_->remove(torrent_id, delete_data);
}

ListTorrentsResult TorrentManager::list() const {
    if (!engine_) return ListTorrentsResult{false, {}, "Torrent engine is not initialized"};
    return engine_->list();
}

} // namespace ps5tc::torrent
