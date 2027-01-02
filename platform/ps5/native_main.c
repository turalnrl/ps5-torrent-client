/*
 * PS5 native torrent download probe.
 *
 * Place a BitTorrent v1 .torrent file at /data/ps5tc/input.torrent, launch
 * this ELF through the supported native-title loader, and watch the PS5
 * notification/log for progress. Only plain HTTP trackers are supported by
 * the current POSIX tracker adapter; HTTPS-only announce URLs fail clearly.
 */
#ifdef PS5TC_NATIVE_ENTRY_TEST
int ps5tc_native_entry_probe(void) {
    return 0;
}
#else

#include "download_session.h"
#include "peer_socket_posix.h"
#include "ps5_storage_posix.h"
#include "tracker_http_posix.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TORRENT_FILE "/data/ps5tc/input.torrent"
#define DOWNLOAD_ROOT "/data/ps5tc/downloads"
#define LISTEN_PORT 6881U
#define MAX_TRACKER_PEERS 512U
#define TRACKER_TIMEOUT_MS 10000U
#define TRACKER_RESPONSE_CAPACITY (1024U * 1024U)

static volatile sig_atomic_t stop_requested = 0;

static void request_stop(int signal_number) {
    (void)signal_number;
    stop_requested = 1;
}

typedef struct notify_request {
    char reserved[45];
    char message[3075];
} notify_request_t;

extern int sceKernelSendNotificationRequest(int, notify_request_t *,
                                             size_t, int);

static void notify(const char *message) {
    notify_request_t request;
    memset(&request, 0, sizeof(request));
    (void)snprintf(request.message, sizeof(request.message), "%s", message);
    (void)sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
    (void)printf("%s\n", message);
}

static uint64_t monotonic_ms(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U;
}

static int ensure_directory(const char *path) {
    if (mkdir(path, 0777) == 0 || errno == EEXIST) return 0;
    return -1;
}

static int read_torrent(uint8_t **data, size_t *size) {
    struct stat st;
    int fd;
    uint8_t *buffer;
    size_t offset = 0;
    if (!data || !size) return -1;
    *data = NULL;
    *size = 0;
    fd = open(TORRENT_FILE, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > 16 * 1024 * 1024) {
        if (fd >= 0) close(fd);
        return -1;
    }
    buffer = (uint8_t *)malloc((size_t)st.st_size);
    if (!buffer) {
        close(fd);
        return -1;
    }
    while (offset < (size_t)st.st_size) {
        ssize_t count = read(fd, buffer + offset, (size_t)st.st_size - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            free(buffer);
            close(fd);
            return -1;
        }
        offset += (size_t)count;
    }
    close(fd);
    *data = buffer;
    *size = offset;
    return 0;
}

static int make_peer_id(uint8_t peer_id[PS5TC_PEER_ID_SIZE]) {
    static const uint8_t prefix[9] = {'-', 'P', 'S', '5', 'T', 'C', '0', '1', '-'};
    size_t offset = sizeof(prefix);
    int fd;
    if (!peer_id) return -1;
    memcpy(peer_id, prefix, sizeof(prefix));
    fd = open("/dev/urandom", O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return -1;
    while (offset < PS5TC_PEER_ID_SIZE) {
        ssize_t count = read(fd, peer_id + offset,
                             PS5TC_PEER_ID_SIZE - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            close(fd);
            memset(peer_id, 0, PS5TC_PEER_ID_SIZE);
            return -1;
        }
        offset += (size_t)count;
    }
    close(fd);
    return 0;
}

static int announce(ps5tc_download_session *session,
                    const ps5tc_metainfo *meta,
                    ps5tc_tracker_event event,
                    uint64_t now_ms, uint64_t *next_announce_ms) {
    uint8_t *body = (uint8_t *)malloc(TRACKER_RESPONSE_CAPACITY);
    ps5tc_tracker_peer *peers = (ps5tc_tracker_peer *)calloc(
        MAX_TRACKER_PEERS, sizeof(ps5tc_tracker_peer));
    ps5tc_tracker_response response;
    char failure[PS5TC_TRACKER_MAX_FAILURE_REASON + 1];
    int added;
    failure[0] = '\0';
    if (!body || !peers) {
        free(body);
        free(peers);
        return -1;
    }
    added = ps5tc_download_session_announce(
        session, ps5tc_ps5_http_get, NULL, TRACKER_TIMEOUT_MS,
        meta->announce_url, LISTEN_PORT, event, body,
        TRACKER_RESPONSE_CAPACITY, peers, MAX_TRACKER_PEERS,
        &response, failure, sizeof(failure));
    free(body);
    free(peers);
    if (added < 0) {
        if (failure[0] == '\0')
            (void)snprintf(failure, sizeof(failure), "Tracker announce failed (%d)", added);
        notify(failure);
        return -1;
    }
    {
        uint32_t interval = response.interval;
        if (response.min_interval > interval) interval = response.min_interval;
        if (interval < 60U) interval = 60U;
        *next_announce_ms = now_ms + (uint64_t)interval * 1000U;
    }
    {
        char message[128];
        (void)snprintf(message, sizeof(message),
                       "Tracker: %lu peers added; %lu available",
                       (unsigned long)added,
                       (unsigned long)response.peer_count);
        notify(message);
    }
    return 0;
}

int main(void) {
    uint8_t *torrent_data = NULL;
    size_t torrent_size = 0;
    uint8_t peer_id[PS5TC_PEER_ID_SIZE];
    ps5tc_peer_socket_ops socket_ops;
    ps5tc_peer_listener_ops listener_ops;
    ps5tc_ps5_storage storage = {-1, 0};
    ps5tc_download_session *session = NULL;
    ps5tc_download_session_config config;
    ps5tc_download_progress progress;
    const ps5tc_metainfo *meta = NULL;
    int tracker_started = 0;
    int tracker_completed = 0;
    uint64_t next_announce_ms = 0;
    uint64_t last_report_ms = 0;
    int exit_code = 1;

    (void)signal(SIGINT, request_stop);
    (void)signal(SIGTERM, request_stop);
    if (ensure_directory("/data/ps5tc") != 0 ||
        ensure_directory(DOWNLOAD_ROOT) != 0) {
        notify("PS5TC: cannot create /data/ps5tc/downloads");
        goto cleanup;
    }
    if (read_torrent(&torrent_data, &torrent_size) != 0) {
        notify("PS5TC: put a valid .torrent at /data/ps5tc/input.torrent");
        goto cleanup;
    }
    if (ps5tc_ps5_peer_socket_ops_init(&socket_ops) != 0 ||
        ps5tc_ps5_peer_listener_ops_init(&listener_ops) != 0 ||
        ps5tc_ps5_storage_open(&storage, DOWNLOAD_ROOT) != 0) {
        notify("PS5TC: network or storage adapter initialization failed");
        goto cleanup;
    }

    if (make_peer_id(peer_id) != 0) {
        notify("PS5TC: secure random source unavailable");
        goto cleanup;
    }
    memset(&config, 0, sizeof(config));
    config.block_size = 16U * 1024U;
    config.peer_runtime.max_peers = 16;
    config.peer_runtime.listen_port = LISTEN_PORT;
    config.peer_runtime.connect_timeout_ms = 5000;
    config.peer_runtime.max_connect_attempts = 5;
    config.peer_runtime.initial_backoff_ms = 1000;
    config.peer_runtime.max_backoff_ms = 30000;
    config.peer_runtime.max_requests_per_pump = 16;
    config.peer_runtime.receive_capacity = 16384;

    if (ps5tc_download_session_create(&session, torrent_data, torrent_size,
            peer_id, &socket_ops, &listener_ops,
            ps5tc_ps5_storage_read_at, ps5tc_ps5_storage_write_at,
            &storage, &config) != 0) {
        notify("PS5TC: invalid torrent or download session initialization failed");
        goto cleanup;
    }
    free(torrent_data);
    torrent_data = NULL;
    meta = ps5tc_download_session_metainfo(session);
    if (!meta || meta->announce_url[0] == '\0') {
        notify("PS5TC: torrent has no primary announce URL");
        goto cleanup;
    }
    notify("PS5TC: native download session started");
    if (announce(session, meta, PS5TC_TRACKER_EVENT_STARTED,
                 monotonic_ms(), &next_announce_ms) != 0)
        goto cleanup;
    tracker_started = 1;

    for (;;) {
        uint64_t now = monotonic_ms();
        if (stop_requested) {
            notify("PS5TC: graceful stop requested");
            exit_code = 0;
            break;
        }
        if (ps5tc_download_session_pump(session, now, &progress) != 0) {
            notify("PS5TC: download pump failed");
            goto cleanup;
        }
        if (progress.complete) {
            if (announce(session, meta, PS5TC_TRACKER_EVENT_COMPLETED,
                         now, &next_announce_ms) == 0)
                tracker_completed = 1;
            notify("PS5TC: torrent download complete");
            exit_code = 0;
            break;
        }
        if (now >= next_announce_ms &&
            announce(session, meta, PS5TC_TRACKER_EVENT_NONE,
                     now, &next_announce_ms) != 0)
            goto cleanup;
        if (now - last_report_ms >= 30000U) {
            char message[160];
            (void)snprintf(message, sizeof(message),
                "PS5TC: %lu/%lu pieces, %llu/%llu bytes, %lu peers",
                (unsigned long)progress.completed_pieces,
                (unsigned long)progress.total_pieces,
                (unsigned long long)progress.verified_bytes,
                (unsigned long long)progress.total_bytes,
                (unsigned long)progress.connected_peers);
            notify(message);
            last_report_ms = now;
        }
        {
            struct timespec delay = {0, 100000000L};
            (void)nanosleep(&delay, NULL);
        }
    }

cleanup:
    if (session && meta && tracker_started && !tracker_completed) {
        uint64_t ignored_next_announce = 0;
        (void)announce(session, meta, PS5TC_TRACKER_EVENT_STOPPED,
                       monotonic_ms(), &ignored_next_announce);
    }
    ps5tc_download_session_destroy(session);
    ps5tc_ps5_storage_close(&storage);
    free(torrent_data);
    return exit_code;
}

#endif /* PS5TC_NATIVE_ENTRY_TEST */
