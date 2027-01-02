#ifndef PS5TC_METAINFO_H
#define PS5TC_METAINFO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_INFO_HASH_SIZE 20
#define PS5TC_METAINFO_NAME_MAX 255
#define PS5TC_METAINFO_PATH_MAX 1024
#define PS5TC_METAINFO_ANNOUNCE_MAX 2048

typedef struct ps5tc_metainfo {
    uint8_t info_hash[PS5TC_INFO_HASH_SIZE];
    char announce_url[PS5TC_METAINFO_ANNOUNCE_MAX];
    char name[PS5TC_METAINFO_NAME_MAX + 1];
    uint64_t total_length;
    uint64_t piece_length;
    uint64_t piece_count;
    /* Points into the parsed .torrent buffer; that buffer must outlive this struct. */
    const uint8_t *piece_hashes;
    int is_multi_file;
    size_t file_count;
    /* Multi-file list points into the original torrent buffer. */
    const uint8_t *file_list_data;
    size_t file_list_size;
} ps5tc_metainfo;

/* Parses a BitTorrent v1 .torrent file. Returns 0 on success, -1 on invalid input. */
int ps5tc_metainfo_parse(const uint8_t *data, size_t size, ps5tc_metainfo *out);

/* Returns the number of files represented by this torrent (one for single-file). */
size_t ps5tc_metainfo_file_count(const ps5tc_metainfo *info);

/* Copies a safe torrent-relative path and file length into caller-owned outputs. */
int ps5tc_metainfo_file(const ps5tc_metainfo *info, size_t file_index,
                        char *relative_path, size_t path_capacity,
                        uint64_t *file_length);

/* Copies the 20-byte SHA-1 hash for a piece; returns -1 for an invalid index. */
int ps5tc_metainfo_piece_hash(const ps5tc_metainfo *info, uint64_t piece_index,
                              uint8_t out[PS5TC_INFO_HASH_SIZE]);

/* Computes a SHA-1 digest. */
void ps5tc_sha1_digest(const uint8_t *data, size_t size, uint8_t out[PS5TC_INFO_HASH_SIZE]);

/* Converts a 20-byte info-hash to its 40-character lowercase hexadecimal form. */
void ps5tc_info_hash_hex(const uint8_t hash[PS5TC_INFO_HASH_SIZE], char out[41]);

#ifdef __cplusplus
}
#endif
#endif
