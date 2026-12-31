#ifndef PS5TC_MAGNET_H
#define PS5TC_MAGNET_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PS5TC_MAGNET_NAME_MAX 255
/* Parses a magnet URI containing xt=urn:btih:<hex-or-base32>. */
int ps5tc_magnet_parse(const char *uri, uint8_t info_hash[20],
                       char *display_name, size_t display_name_capacity);
void ps5tc_info_hash_hex(const uint8_t hash[20], char out[41]);
#ifdef __cplusplus
}
#endif
#endif
