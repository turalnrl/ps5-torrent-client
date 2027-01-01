#include "transmission_rpc_client.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ps5tc::torrent {
namespace {

struct CurlGlobal {
    CurlGlobal() {
        const auto code = curl_global_init(CURL_GLOBAL_DEFAULT);
        if (code != CURLE_OK) {
            throw std::runtime_error("Unable to initialize libcurl");
        }
    }
    ~CurlGlobal() { curl_global_cleanup(); }
};

void ensure_curl_initialized() {
    static CurlGlobal global;
    (void)global;
}

std::size_t write_body(char* data, std::size_t size, std::size_t count, void* user_data) {
    const auto bytes = size * count;
    auto* output = static_cast<std::string*>(user_data);
    output->append(data, bytes);
    return bytes;
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::size_t read_header(char* data, std::size_t size, std::size_t count, void* user_data) {
    const auto bytes = size * count;
    std::string line(data, bytes);
    const auto separator = line.find(':');
    if (separator != std::string::npos) {
        auto name = line.substr(0, separator);
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name == "x-transmission-session-id") {
            auto* session_id = static_cast<std::string*>(user_data);
            *session_id = trim(line.substr(separator + 1));
        }
    }
    return bytes;
}

std::string base64_encode(const std::string& input) {
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string output;
    output.reserve(((input.size() + 2) / 3) * 4);

    std::size_t i = 0;
    while (i + 2 < input.size()) {
        const auto a = static_cast<unsigned char>(input[i++]);
        const auto b = static_cast<unsigned char>(input[i++]);
        const auto c = static_cast<unsigned char>(input[i++]);
        output.push_back(alphabet[a >> 2]);
        output.push_back(alphabet[((a & 0x03U) << 4) | (b >> 4)]);
        output.push_back(alphabet[((b & 0x0FU) << 2) | (c >> 6)]);
        output.push_back(alphabet[c & 0x3FU]);
    }

    const auto remaining = input.size() - i;
    if (remaining == 1) {
        const auto a = static_cast<unsigned char>(input[i]);
        output.push_back(alphabet[a >> 2]);
        output.push_back(alphabet[(a & 0x03U) << 4]);
        output.append("==");
    } else if (remaining == 2) {
        const auto a = static_cast<unsigned char>(input[i]);
        const auto b = static_cast<unsigned char>(input[i + 1]);
        output.push_back(alphabet[a >> 2]);
        output.push_back(alphabet[((a & 0x03U) << 4) | (b >> 4)]);
        output.push_back(alphabet[(b & 0x0FU) << 2]);
        output.push_back('=');
    }
    return output;
}

} // namespace

TransmissionRpcClient::TransmissionRpcClient(TransmissionRpcConfig config)
    : config_(std::move(config)) {
    if (config_.endpoint.empty()) {
        throw std::invalid_argument("Transmission RPC endpoint must not be empty");
    }
    if (config_.timeout_ms <= 0) {
        throw std::invalid_argument("Transmission RPC timeout must be positive");
    }
}

TransmissionRpcClient::HttpResponse TransmissionRpcClient::post_json(
    const std::string& payload, const std::string& session_id) const {
    ensure_curl_initialized();

    CURL* handle = curl_easy_init();
    if (!handle) throw std::runtime_error("Unable to create HTTP request");

    HttpResponse response;
    curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    if (!session_id.empty()) {
        const auto header = "X-Transmission-Session-Id: " + session_id;
        headers = curl_slist_append(headers, header.c_str());
    }

    curl_easy_setopt(handle, CURLOPT_URL, config_.endpoint.c_str());
    curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(handle, CURLOPT_POST, 1L);
    curl_easy_setopt(handle, CURLOPT_POSTFIELDS, payload.data());
    curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE_LARGE,
                     static_cast<curl_off_t>(payload.size()));
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, write_body);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, read_header);
    curl_easy_setopt(handle, CURLOPT_HEADERDATA, &response.transmission_session_id);
    curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, config_.timeout_ms);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, config_.timeout_ms);
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
    // CURLOPT_PROTOCOLS is deprecated in libcurl 7.85.0 and newer.
    curl_easy_setopt(handle, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(handle, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif

    if (!config_.username.empty()) {
        const auto credentials = config_.username + ":" + config_.password;
        curl_easy_setopt(handle, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
        curl_easy_setopt(handle, CURLOPT_USERPWD, credentials.c_str());
    }

    const auto curl_code = curl_easy_perform(handle);
    if (curl_code == CURLE_OK) {
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &response.status_code);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(handle);

    if (curl_code != CURLE_OK) {
        throw std::runtime_error(std::string("Transmission RPC network error: ") +
                                 curl_easy_strerror(curl_code));
    }
    return response;
}

std::string TransmissionRpcClient::perform_call(const std::string& payload) {
    auto response = post_json(payload, session_id_);

    // Transmission rotates/requires this header and responds with HTTP 409
    // until the client retries with the supplied session identifier.
    if (response.status_code == 409 && !response.transmission_session_id.empty()) {
        session_id_ = response.transmission_session_id;
        response = post_json(payload, session_id_);
    }

    if (response.status_code < 200 || response.status_code >= 300) {
        throw std::runtime_error("Transmission RPC returned HTTP " +
                                 std::to_string(response.status_code));
    }
    return response.body;
}

nlohmann::json TransmissionRpcClient::call(
    const std::string& method, const nlohmann::json& params) {
    if (method.empty()) throw std::invalid_argument("RPC method must not be empty");
    if (!params.is_object()) throw std::invalid_argument("RPC params must be a JSON object");

    std::lock_guard<std::mutex> lock(mutex_);
    const auto request_id = next_request_id_++;
    const nlohmann::json request = {
        {"jsonrpc", "2.0"},
        {"method", method},
        {"params", params},
        {"id", request_id}
    };

    const auto body = perform_call(request.dump());
    nlohmann::json response;
    try {
        response = nlohmann::json::parse(body);
    } catch (const nlohmann::json::exception&) {
        throw std::runtime_error("Transmission RPC returned invalid JSON");
    }

    if (response.contains("error") && !response["error"].is_null()) {
        const auto error = response["error"];
        throw std::runtime_error("Transmission RPC error: " + error.dump());
    }
    if (!response.contains("result")) {
        throw std::runtime_error("Transmission RPC response has no result field");
    }
    return response["result"];
}

nlohmann::json TransmissionRpcClient::add_magnet(
    const std::string& magnet_uri, const std::string& download_directory) {
    if (magnet_uri.rfind("magnet:?", 0) != 0) {
        throw std::invalid_argument("Invalid magnet URI");
    }
    if (download_directory.empty()) {
        throw std::invalid_argument("Download directory must not be empty");
    }
    return call("torrent_add", {
        {"filename", magnet_uri},
        {"download_dir", download_directory}
    });
}

nlohmann::json TransmissionRpcClient::add_torrent_file(
    const std::string& file_path, const std::string& download_directory) {
    if (file_path.empty() || download_directory.empty()) {
        throw std::invalid_argument("Torrent file and download directory are required");
    }

    std::ifstream file(file_path, std::ios::binary);
    if (!file) throw std::runtime_error("Unable to open .torrent file");

    constexpr std::streamoff max_torrent_file_size = 16LL * 1024LL * 1024LL;
    file.seekg(0, std::ios::end);
    const auto file_size = static_cast<std::streamoff>(file.tellg());
    if (file_size <= 0 || file_size > max_torrent_file_size) {
        throw std::runtime_error(".torrent file is empty or exceeds 16 MiB");
    }
    file.seekg(0, std::ios::beg);

    std::string contents(static_cast<std::size_t>(file_size), '\0');
    file.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!file) throw std::runtime_error("Unable to read complete .torrent file");

    return call("torrent_add", {
        {"metainfo", base64_encode(contents)},
        {"download_dir", download_directory}
    });
}

nlohmann::json TransmissionRpcClient::list_torrents() {
    return call("torrent_get", {
        {"fields", {
            "id", "name", "hash_string", "status", "percent_done",
            "total_size", "downloaded_ever", "rate_download", "rate_upload",
            "error", "error_string", "eta"
        }}
    });
}

nlohmann::json TransmissionRpcClient::start_torrent(const std::string& id) {
    return call("torrent_start", {{"ids", {id}}});
}

nlohmann::json TransmissionRpcClient::stop_torrent(const std::string& id) {
    return call("torrent_stop", {{"ids", {id}}});
}

nlohmann::json TransmissionRpcClient::remove_torrent(
    const std::string& id, bool delete_local_data) {
    return call("torrent_remove", {
        {"ids", {id}},
        {"delete_local_data", delete_local_data}
    });
}

} // namespace ps5tc::torrent
