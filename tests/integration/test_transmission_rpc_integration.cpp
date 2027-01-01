#include "torrent/transmission_engine.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace ps5tc::torrent;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::string env_or(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}

} // namespace

int main() {
    const auto endpoint = env_or("PS5TC_TRANSMISSION_RPC_URL",
                                 "http://127.0.0.1:9091/transmission/rpc");
    const auto username = env_or("PS5TC_TRANSMISSION_RPC_USERNAME", "");
    const auto password = env_or("PS5TC_TRANSMISSION_RPC_PASSWORD", "");

    const auto work_dir = std::filesystem::temp_directory_path() /
        ("ps5tc-transmission-it-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto download_dir = work_dir / "downloads";
    std::filesystem::create_directories(download_dir);

    try {
        TransmissionRpcConfig config;
        config.endpoint = endpoint;
        config.username = username;
        config.password = password;
        config.timeout_ms = 5000;
        TransmissionEngine engine(config);

        // A syntactically valid BTIH with no trackers/peers is sufficient for
        // testing the daemon's RPC lifecycle without external network reliance.
        const std::string hash = "0123456789abcdef0123456789abcdef01234567";
        const auto magnet = "magnet:?xt=urn:btih:" + hash + "&dn=ps5tc-rpc-integration";
        const auto added = engine.add_magnet(magnet, download_dir.string());
        require(added.success, "torrent_add failed: " + added.error_message);
        require(added.torrent_id == hash, "torrent_add returned an unexpected hash");

        auto listed = engine.list();
        require(listed.success, "torrent_get failed: " + listed.error_message);
        require(listed.torrents.size() == 1, "added torrent was not listed");
        require(listed.torrents.front().id == hash, "listed torrent hash did not match");

        require(engine.pause(hash), "torrent_stop failed");
        require(engine.resume(hash), "torrent_start failed");
        require(engine.remove(hash, false), "torrent_remove failed");

        listed = engine.list();
        require(listed.success, "torrent_get after remove failed: " + listed.error_message);
        require(listed.torrents.empty(), "removed torrent is still listed");

        // Verify transport failures are returned as list errors, not empty lists.
        TransmissionRpcConfig unreachable_config = config;
        unreachable_config.endpoint = env_or(
            "PS5TC_TRANSMISSION_UNREACHABLE_URL",
            "http://127.0.0.1:1/transmission/rpc");
        unreachable_config.timeout_ms = 1000;
        TransmissionEngine unreachable(unreachable_config);
        const auto failed_list = unreachable.list();
        require(!failed_list.success && !failed_list.error_message.empty(),
                "unreachable daemon was not reported as an RPC error");

        std::filesystem::remove_all(work_dir);
        std::cout << "Transmission RPC integration lifecycle passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::filesystem::remove_all(work_dir);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
