#ifndef PS5TC_METAINFO_H
#define PS5TC_METAINFO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_INFO_HASH_SIZE 20
#define PS5TC_METAINFO_NAME_MAX 255

typedef struct ps5tc_metainfo {
    uint8_t info_hash[PS5TC_INFO_HASH_SIZE];
    char name[PS5TC_METAINFO_NAME_MAX + 1];
    uint64_t total_length;
    uint64_t piece_length;
    uint64_t piece_count;
    int is_multi_file;
} ps5tc_metainfo;

/* Parses a BitTorrent v1 .torrent file. Returns 0 on success, -1 on invalid input. */
int ps5tc_metainfo_parse(const uint8_t *data, size_t size, ps5tc_metainfo *out);

/* Converts a 20-byte info-hash to its 40-character lowercase hexadecimal form. */
void ps5tc_info_hash_hex(const uint8_t hash[PS5TC_INFO_HASH_SIZE], char out[41]);

#ifdef __cplusplus
}
#endif
#endif
