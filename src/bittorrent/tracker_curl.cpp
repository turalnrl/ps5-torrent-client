#include "tracker_curl.h"

#include <curl/curl.h>

#include <cstring>
#include <limits>
#include <mutex>

namespace {
std::once_flag curl_init_once;
CURLcode curl_init_result = CURLE_FAILED_INIT;

struct response_sink {
    uint8_t *body;
    size_t capacity;
    size_t used;
    bool overflow;
};

void initialize_curl() {
    curl_init_result = curl_global_init(CURL_GLOBAL_DEFAULT);
}

size_t write_body(char *data, size_t size, size_t count, void *context) {
    auto *sink = static_cast<response_sink *>(context);
    if (!sink || (size != 0 && count > std::numeric_limits<size_t>::max() / size))
        return 0;
    const size_t bytes = size * count;
    if (bytes > sink->capacity - sink->used) {
        sink->overflow = true;
        return 0;
    }
    if (bytes != 0)
        std::memcpy(sink->body + sink->used, data, bytes);
    sink->used += bytes;
    return bytes;
}
} // namespace

extern "C" int ps5tc_curl_http_get(
    void *context, const char *url, uint32_t timeout_ms,
    uint8_t *body, size_t body_capacity,
    size_t *body_size, unsigned *status_code) {
    (void)context;
    if (!url || !*url || timeout_ms == 0 || !body || body_capacity == 0 ||
        !body_size || !status_code)
        return -1;

    std::call_once(curl_init_once, initialize_curl);
    if (curl_init_result != CURLE_OK) return -1;

    CURL *curl = curl_easy_init();
    if (!curl) return -1;

    response_sink sink{body, body_capacity, 0, false};
    CURLcode result = CURLE_OK;
    long response_code = 0;

#define PS5TC_CURL_SET(option, value) \
    do { if (curl_easy_setopt(curl, option, value) != CURLE_OK) result = CURLE_FAILED_INIT; } while (0)

    PS5TC_CURL_SET(CURLOPT_URL, url);
    PS5TC_CURL_SET(CURLOPT_HTTPGET, 1L);
    PS5TC_CURL_SET(CURLOPT_WRITEFUNCTION, write_body);
    PS5TC_CURL_SET(CURLOPT_WRITEDATA, &sink);
    PS5TC_CURL_SET(CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeout_ms));
    PS5TC_CURL_SET(CURLOPT_TIMEOUT_MS, static_cast<long>(timeout_ms));
    PS5TC_CURL_SET(CURLOPT_FOLLOWLOCATION, 1L);
    PS5TC_CURL_SET(CURLOPT_MAXREDIRS, 5L);
#if LIBCURL_VERSION_NUM >= 0x075500
    PS5TC_CURL_SET(CURLOPT_PROTOCOLS_STR, "http,https");
    PS5TC_CURL_SET(CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    PS5TC_CURL_SET(CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
    PS5TC_CURL_SET(CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    PS5TC_CURL_SET(CURLOPT_NOSIGNAL, 1L);
    PS5TC_CURL_SET(CURLOPT_USERAGENT, "PS5TC/0.2");
    PS5TC_CURL_SET(CURLOPT_SSL_VERIFYPEER, 1L);
    PS5TC_CURL_SET(CURLOPT_SSL_VERIFYHOST, 2L);
#undef PS5TC_CURL_SET

    if (result == CURLE_OK)
        result = curl_easy_perform(curl);
    if (result == CURLE_OK)
        result = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);

    curl_easy_cleanup(curl);
    if (result != CURLE_OK || sink.overflow || response_code < 0 ||
        static_cast<unsigned long>(response_code) > std::numeric_limits<unsigned>::max())
        return -1;

    *body_size = sink.used;
    *status_code = static_cast<unsigned>(response_code);
    return 0;
}
