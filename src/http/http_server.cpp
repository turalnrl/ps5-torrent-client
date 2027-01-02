#include "http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <utility>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace ps5tc::http {
namespace {
using json = nlohmann::json;
constexpr std::size_t kMaxBody = 17U * 1024U * 1024U;
constexpr std::size_t kMaxHeader = 16U * 1024U;

struct Request {
    std::string method;
    std::string target;
    std::string body;
    std::string content_type;
    std::string authorization;
};

struct Response {
    int status{200};
    std::string content_type{"application/json; charset=utf-8"};
    std::string body;
};

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool send_all(int fd, const std::string& data) {
    std::size_t offset = 0;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    while (offset < data.size()) {
        const auto count = ::send(fd, data.data() + offset, data.size() - offset, flags);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}

bool parse_content_length(const std::string& value, std::size_t& out) {
    if (value.empty()) return false;
    std::size_t parsed = 0;
    for (const unsigned char ch : value) {
        if (ch < '0' || ch > '9') return false;
        const auto digit = static_cast<std::size_t>(ch - '0');
        if (parsed > (kMaxBody - digit) / 10U) return false;
        parsed = parsed * 10U + digit;
    }
    out = parsed;
    return true;
}

bool read_request(int fd, Request& request) {
    std::string raw;
    char buffer[8192];
    auto header_end = std::string::npos;
    while ((header_end = raw.find("\r\n\r\n")) == std::string::npos) {
        const auto count = ::recv(fd, buffer, sizeof(buffer), 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0 || raw.size() + static_cast<std::size_t>(count) > kMaxHeader) return false;
        raw.append(buffer, static_cast<std::size_t>(count));
    }

    std::istringstream headers(raw.substr(0, header_end));
    std::string line;
    if (!std::getline(headers, line)) return false;
    std::istringstream first(trim(line));
    std::string version;
    if (!(first >> request.method >> request.target >> version) || version.rfind("HTTP/", 0) != 0) return false;

    std::size_t content_length = 0;
    bool saw_content_length = false;
    while (std::getline(headers, line)) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const auto name = lower(trim(line.substr(0, colon)));
        const auto value = trim(line.substr(colon + 1));
        if (name == "content-length") {
            if (saw_content_length) return false;
            saw_content_length = true;
            if (!parse_content_length(value, content_length)) return false;
        } else if (name == "transfer-encoding" && lower(value) != "identity") {
            return false;
        } else if (name == "content-type") request.content_type = value;
        else if (name == "authorization") request.authorization = value;
    }
    if (content_length > kMaxBody) return false;

    request.body = raw.substr(header_end + 4);
    while (request.body.size() < content_length) {
        const auto count = ::recv(fd, buffer, std::min(sizeof(buffer), content_length - request.body.size()), 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        request.body.append(buffer, static_cast<std::size_t>(count));
    }
    if (request.body.size() > content_length) request.body.resize(content_length);
    return true;
}

std::string status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Error";
    }
}

std::string response_wire(const Response& response) {
    std::ostringstream out;
    out << "HTTP/1.1 " << response.status << ' ' << status_text(response.status) << "\r\n"
        << "Content-Type: " << response.content_type << "\r\n"
        << "Content-Length: " << response.body.size() << "\r\n"
        << "Cache-Control: no-store\r\n"
        << "X-Content-Type-Options: nosniff\r\n"
        << "X-Frame-Options: DENY\r\n"
        << "Content-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; object-src 'none'; base-uri 'self'\r\n"
        << "Connection: close\r\n\r\n";
    return out.str() + response.body;
}

Response json_response(int status, json payload) {
    return Response{status, "application/json; charset=utf-8", payload.dump()};
}

std::string state_name(torrent::TorrentState state) {
    switch (state) {
        case torrent::TorrentState::queued: return "queued";
        case torrent::TorrentState::checking: return "checking";
        case torrent::TorrentState::downloading: return "downloading";
        case torrent::TorrentState::seeding: return "seeding";
        case torrent::TorrentState::paused: return "paused";
        case torrent::TorrentState::completed: return "completed";
        case torrent::TorrentState::error: return "error";
    }
    return "error";
}

json torrent_json(const torrent::TorrentInfo& item) {
    return {
        {"id", item.id}, {"name", item.name}, {"state", state_name(item.state)},
        {"percent", static_cast<int>(item.progress * 100.0)},
        {"downloaded_bytes", item.downloaded_bytes}, {"total_bytes", item.total_bytes},
        {"download_rate_bps", item.download_rate_bps}, {"upload_rate_bps", item.upload_rate_bps},
        {"error", item.error_message}, {"warning", item.warning_message}
    };
}

std::string safe_static_path(const std::string& target) {
    const auto query = target.find('?');
    const auto path = target.substr(0, query);
    if (path == "/" || path == "/src/ui/" || path == "/src/ui") return "index.html";
    if (path == "/src/ui/index.html") return "index.html";
    if (path == "/src/ui/app.js") return "app.js";
    if (path == "/src/ui/styles.css") return "styles.css";
    if (path == "/src/ui/mock-data.js") return "mock-data.js";
    if (path == "/locales/az.json") return "../locales/az.json";
    return {};
}

std::string mime_type(const std::string& path) {
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".html") return "text/html; charset=utf-8";
    if (path.size() >= 3 && path.substr(path.size() - 3) == ".js") return "text/javascript; charset=utf-8";
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".css") return "text/css; charset=utf-8";
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".json") return "application/json; charset=utf-8";
    return "application/octet-stream";
}

Response static_response(const Request& request, const HttpServerConfig& config) {
    if (request.method != "GET") return json_response(405, {{"error", "method_not_allowed"}});
    const auto relative = safe_static_path(request.target);
    if (relative.empty()) return json_response(404, {{"error", "not_found"}});
    const auto path = relative.rfind("../", 0) == 0
        ? config.locale_file
        : config.ui_directory + "/" + relative;
    std::ifstream file(path, std::ios::binary);
    if (!file) return json_response(404, {{"error", "static_file_not_found"}});
    std::string body((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return Response{200, mime_type(relative), std::move(body)};
}

bool is_loopback_bind(const std::string& address) {
    in_addr parsed{};
    return ::inet_pton(AF_INET, address.c_str(), &parsed) == 1 &&
           (ntohl(parsed.s_addr) >> 24U) == 127U;
}

bool authorized(const Request& request, const HttpServerConfig& config) {
    if (config.bearer_token.empty()) return true;
    const std::string expected = "Bearer " + config.bearer_token;
    if (request.authorization.size() != expected.size()) return false;
    unsigned char difference = 0;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        difference |= static_cast<unsigned char>(request.authorization[i]) ^
                      static_cast<unsigned char>(expected[i]);
    }
    return difference == 0;
}

std::string multipart_file(const Request& request, std::string& filename) {
    const auto marker = lower(request.content_type).find("boundary=");
    if (marker == std::string::npos) return {};
    const auto boundary_start = marker + 9;
    auto boundary = trim(request.content_type.substr(boundary_start));
    if (!boundary.empty() && boundary.front() == '"' && boundary.back() == '"')
        boundary = boundary.substr(1, boundary.size() - 2);
    const auto first = request.body.find("--" + boundary);
    if (first == std::string::npos) return {};
    const auto header_start = request.body.find("\r\n", first);
    if (header_start == std::string::npos) return {};
    const auto data_start = request.body.find("\r\n\r\n", header_start);
    if (data_start == std::string::npos) return {};
    const auto headers = request.body.substr(header_start + 2, data_start - header_start - 2);
    const auto disposition = lower(headers).find("content-disposition:");
    if (disposition == std::string::npos) return {};
    const auto name_pos = headers.find("filename=");
    if (name_pos != std::string::npos) {
        auto value = trim(headers.substr(name_pos + 9));
        if (!value.empty() && value.front() == '"') {
            const auto end = value.find('"', 1);
            if (end != std::string::npos) filename = value.substr(1, end - 1);
        }
    }
    const auto payload_start = data_start + 4;
    const auto payload_end = request.body.find("\r\n--" + boundary, payload_start);
    if (payload_end == std::string::npos || filename.empty()) return {};
    return request.body.substr(payload_start, payload_end - payload_start);
}

Response handle_api(const Request& request, torrent::TorrentManager& manager,
                    const HttpServerConfig& config) {
    if (!authorized(request, config)) return json_response(401, {{"error", "unauthorized"}});
    if (request.method == "GET" && request.target == "/api/health")
        return json_response(200, {{"ok", true}, {"service", "ps5-torrent-client"}});
    if (request.method == "GET" && request.target == "/api/torrents") {
        const auto result = manager.list();
        if (!result.success) return json_response(503, {{"error", result.error_message}});
        json torrents = json::array();
        for (const auto& item : result.torrents) torrents.push_back(torrent_json(item));
        return json_response(200, {{"torrents", torrents}});
    }
    if (request.method == "POST" && request.target == "/api/torrents/magnet") {
        try {
            const auto payload = json::parse(request.body);
            const auto magnet = payload.value("magnet_uri", std::string{});
            const auto result = manager.add_magnet(magnet, config.download_directory);
            if (!result.success) return json_response(400, {{"error", result.error_message}});
            return json_response(201, {{"id", result.torrent_id}});
        } catch (const std::exception& error) {
            return json_response(400, {{"error", error.what()}});
        }
    }
    if (request.method == "POST" && request.target == "/api/torrents/file") {
        std::string filename;
        const auto bytes = multipart_file(request, filename);
        if (bytes.empty() || filename.size() < 8 ||
            filename.substr(filename.size() - 8) != ".torrent")
            return json_response(400, {{"error", "invalid_torrent_file"}});
        if (bytes.size() > 16U * 1024U * 1024U)
            return json_response(413, {{"error", "torrent_file_too_large"}});
        char temporary[] = "/tmp/ps5tc-upload-XXXXXX";
        const int fd = mkstemp(temporary);
        if (fd < 0) return json_response(500, {{"error", "temporary_file_failed"}});
        std::size_t written = 0;
        while (written < bytes.size()) {
            const auto count = ::write(fd, bytes.data() + written, bytes.size() - written);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) { ::close(fd); ::unlink(temporary); return json_response(500, {{"error", "temporary_file_write_failed"}}); }
            written += static_cast<std::size_t>(count);
        }
        ::close(fd);
        const auto result = manager.add_torrent_file(temporary, config.download_directory);
        ::unlink(temporary);
        if (!result.success) return json_response(400, {{"error", result.error_message}});
        return json_response(201, {{"id", result.torrent_id}});
    }

    const std::string prefix = "/api/torrents/";
    if (request.method == "POST" && request.target.rfind(prefix, 0) == 0) {
        const auto rest = request.target.substr(prefix.size());
        const auto slash = rest.find('/');
        if (slash == std::string::npos) return json_response(404, {{"error", "not_found"}});
        const auto id = rest.substr(0, slash);
        const auto action = rest.substr(slash + 1);
        if (id.empty() || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
            return json_response(400, {{"error", "invalid_torrent_id"}});
        if (action == "pause" && manager.pause(id)) return json_response(200, {{"ok", true}});
        if (action == "resume" && manager.resume(id)) return json_response(200, {{"ok", true}});
        if (action == "remove") {
            bool delete_data = false;
            try { if (!request.body.empty()) delete_data = json::parse(request.body).value("delete_data", false); }
            catch (...) { return json_response(400, {{"error", "invalid_json"}}); }
            if (manager.remove(id, delete_data)) return json_response(200, {{"ok", true}});
        }
        return json_response(400, {{"error", "torrent_action_failed"}});
    }
    return json_response(404, {{"error", "not_found"}});
}
} // namespace

HttpServer::HttpServer(torrent::TorrentManager& manager, HttpServerConfig config)
    : manager_(manager), config_(std::move(config)) {
    if (!is_loopback_bind(config_.bind_address) && config_.bearer_token.size() < 32) {
        throw std::invalid_argument("PS5TC_HTTP_TOKEN must contain at least 32 characters for non-loopback binds");
    }
}

int HttpServer::run() {
    listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) throw std::runtime_error("Unable to create HTTP socket");
    int reuse = 1;
    (void)::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config_.port);
    if (::inet_pton(AF_INET, config_.bind_address.c_str(), &address.sin_addr) != 1) {
        ::close(listen_fd_); listen_fd_ = -1;
        throw std::runtime_error("Invalid HTTP bind address");
    }
    if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        ::listen(listen_fd_, config_.backlog) != 0) {
        const auto message = std::string("Unable to bind HTTP server: ") + std::strerror(errno);
        ::close(listen_fd_); listen_fd_ = -1;
        throw std::runtime_error(message);
    }

    while (!stopping_.load()) {
        const int client = ::accept(listen_fd_, nullptr, nullptr);
        if (client < 0) {
            if (errno == EINTR) continue;
            if (stopping_.load()) break;
            continue;
        }
        if (stopping_.load()) { (void)::close(client); break; }
        timeval timeout{10, 0};
#ifdef SO_NOSIGPIPE
        int no_sigpipe = 1;
        (void)::setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE,
                           &no_sigpipe, sizeof(no_sigpipe));
#endif
        (void)::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        (void)::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        Request request;
        Response response;
        if (!read_request(client, request)) {
            response = json_response(400, {{"error", "invalid_http_request"}});
        } else if (request.target.rfind("/api/", 0) == 0) {
            response = handle_api(request, manager_, config_);
        } else {
            response = static_response(request, config_);
        }
        (void)send_all(client, response_wire(response));
        (void)::close(client);
    }
    if (listen_fd_ >= 0) { ::close(listen_fd_); listen_fd_ = -1; }
    return 0;
}

void HttpServer::stop() {
    stopping_.store(true);
    const int wake = ::socket(AF_INET, SOCK_STREAM, 0);
    if (wake < 0) return;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(config_.port);
    const char* host = config_.bind_address == "0.0.0.0" ? "127.0.0.1" : config_.bind_address.c_str();
    if (::inet_pton(AF_INET, host, &address.sin_addr) == 1)
        (void)::connect(wake, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    (void)::close(wake);
}

} // namespace ps5tc::http
