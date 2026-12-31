#include "torrent/torrent_manager.hpp"

#include <cassert>
#include <memory>
#include <string>
#include <vector>

using namespace ps5tc::torrent;

class FakeEngine final : public ITorrentEngine {
public:
    AddTorrentResult add_magnet(const std::string&, const std::string&) override {
        return {true, "magnet-1", {}};
    }
    AddTorrentResult add_torrent_file(const std::string&, const std::string&) override {
        return {true, "file-1", {}};
    }
    bool pause(const std::string& id) override { return id == "magnet-1"; }
    bool resume(const std::string& id) override { return id == "magnet-1"; }
    bool remove(const std::string& id, bool) override { return id == "magnet-1"; }
    std::vector<TorrentInfo> list() const override {
        return {TorrentInfo{"magnet-1", "Example", TorrentState::downloading, 0.25}};
    }
};

int main() {
    TorrentManager manager(std::make_unique<FakeEngine>());

    const auto valid = manager.add_magnet(
        "magnet:?xt=urn:btih:0123456789012345678901234567890123456789",
        "/data/downloads");
    assert(valid.success);
    assert(valid.torrent_id == "magnet-1");

    const auto invalid = manager.add_magnet("https://example.com/file", "/data");
    assert(!invalid.success);

    const auto missing_path = manager.add_torrent_file("", "/data");
    assert(!missing_path.success);

    assert(manager.pause("magnet-1"));
    assert(manager.resume("magnet-1"));
    assert(manager.remove("magnet-1", false));
    assert(manager.list().size() == 1);

    TorrentManager empty_manager(nullptr);
    assert(!empty_manager.add_magnet("magnet:?xt=urn:btih:x", "/data").success);
    assert(empty_manager.list().empty());

    return 0;
}
