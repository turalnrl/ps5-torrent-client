#include "torrent/transmission_engine.hpp"

#include <cassert>
#include <string>

using namespace ps5tc::torrent;

int main() {
    const auto normal = map_transmission_torrent_info({
        {"hash_string", "0123456789abcdef0123456789abcdef01234567"},
        {"name", "normal"},
        {"status", 4},
        {"error", 0},
        {"percent_done", 0.25},
        {"error_string", ""}
    });
    assert(normal.state == TorrentState::downloading);
    assert(normal.error_message.empty());
    assert(normal.warning_message.empty());

    const auto warning = map_transmission_torrent_info({
        {"hash_string", "0123456789abcdef0123456789abcdef01234567"},
        {"name", "tracker-warning"},
        {"status", 4},
        {"error", 1},
        {"percent_done", 0.25},
        {"error_string", "Tracker returned a warning"}
    });
    assert(warning.state == TorrentState::downloading);
    assert(warning.error_message.empty());
    assert(warning.warning_message == "Tracker returned a warning");

    const auto tracker_error = map_transmission_torrent_info({
        {"hash_string", "0123456789abcdef0123456789abcdef01234567"},
        {"name", "tracker-error"},
        {"status", 4},
        {"error", 2},
        {"percent_done", 0.25},
        {"error_string", "Tracker announce failed"}
    });
    assert(tracker_error.state == TorrentState::error);
    assert(tracker_error.error_message == "Tracker announce failed");
    assert(tracker_error.warning_message.empty());

    const auto local_error = map_transmission_torrent_info({
        {"hash_string", "0123456789abcdef0123456789abcdef01234567"},
        {"name", "local-error"},
        {"status", 4},
        {"error", 3},
        {"percent_done", 0.25},
        {"error_string", "Local storage error"}
    });
    assert(local_error.state == TorrentState::error);
    assert(local_error.error_message == "Local storage error");
    assert(local_error.warning_message.empty());

    return 0;
}
