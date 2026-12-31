#include "transmission_engine.hpp"

#include <algorithm>
#include <exception>
#include <string>
#include <utility>

namespace ps5tc::torrent {
namespace {

std::string string_field(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

std::uint64_t unsigned_field(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) return 0;
    const auto value = it->get<std::int64_t>();
    return value > 0 ? static_cast<std::uint64_t>(value) : 0;
}

double number_field(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) return 0.0;
    return std::clamp(it->get<double>(), 0.0, 1.0);
}

TorrentState map_state(const nlohmann::json& torrent) {
    if (unsigned_field(torrent, "error") != 0) return TorrentState::error;

    switch (unsigned_field(torrent, "status")) {
        case 0:
            return number_field(torrent, "percent_done") >= 1.0
                ? TorrentState::completed : TorrentState::paused;
        case 1:
        case 2:
            return TorrentState::checking;
        case 3:
        case 5:
            return TorrentState::queued;
        case 4:
            return TorrentState::downloading;
        case 6:
            return TorrentState::seeding;
        default:
            return TorrentState::error;
    }
}

AddTorrentResult exception_result(const std::exception& error) {
    return AddTorrentResult{false, {}, error.what()};
}

} // namespace

TransmissionEngine::TransmissionEngine(TransmissionRpcConfig config)
    : rpc_(std::move(config)) {}

AddTorrentResult TransmissionEngine::add_result(const nlohmann::json& response) const {
    for (const auto* key : {"torrent_added", "torrent_duplicate"}) {
        const auto it = response.find(key);
        if (it != response.end() && it->is_object()) {
            auto hash = string_field(*it, "hash_string");
            if (hash.empty() && it->contains("id") && (*it)["id"].is_number_integer()) {
                hash = std::to_string((*it)["id"].get<std::int64_t>());
            }
            if (!hash.empty()) return AddTorrentResult{true, hash, {}};
        }
    }
    return AddTorrentResult{false, {}, "Transmission did not return a torrent identifier"};
}

AddTorrentResult TransmissionEngine::add_magnet(
    const std::string& magnet_uri, const std::string& download_directory) {
    try {
        return add_result(rpc_.add_magnet(magnet_uri, download_directory));
    } catch (const std::exception& error) {
        return exception_result(error);
    }
}

AddTorrentResult TransmissionEngine::add_torrent_file(
    const std::string& file_path, const std::string& download_directory) {
    try {
        return add_result(rpc_.add_torrent_file(file_path, download_directory));
    } catch (const std::exception& error) {
        return exception_result(error);
    }
}

bool TransmissionEngine::pause(const std::string& torrent_id) {
    try {
        rpc_.stop_torrent(torrent_id);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool TransmissionEngine::resume(const std::string& torrent_id) {
    try {
        rpc_.start_torrent(torrent_id);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool TransmissionEngine::remove(const std::string& torrent_id, bool delete_data) {
    try {
        rpc_.remove_torrent(torrent_id, delete_data);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<TorrentInfo> TransmissionEngine::list() const {
    const auto response = rpc_.list_torrents();
    const auto it = response.find("torrents");
    if (it == response.end() || !it->is_array()) return {};

    std::vector<TorrentInfo> torrents;
    torrents.reserve(it->size());
    for (const auto& item : *it) {
        TorrentInfo info;
        info.id = string_field(item, "hash_string");
        if (info.id.empty() && item.contains("id") && item["id"].is_number_integer()) {
            info.id = std::to_string(item["id"].get<std::int64_t>());
        }
        info.name = string_field(item, "name");
        info.state = map_state(item);
        info.progress = number_field(item, "percent_done");
        info.downloaded_bytes = unsigned_field(item, "downloaded_ever");
        info.total_bytes = unsigned_field(item, "total_size");
        info.download_rate_bps = unsigned_field(item, "rate_download");
        info.upload_rate_bps = unsigned_field(item, "rate_upload");
        info.error_message = string_field(item, "error_string");
        torrents.push_back(std::move(info));
    }
    return torrents;
}

} // namespace ps5tc::torrent
