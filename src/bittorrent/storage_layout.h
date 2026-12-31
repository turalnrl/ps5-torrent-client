#ifndef PS5TC_STORAGE_LAYOUT_H
#define PS5TC_STORAGE_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS5TC_STORAGE_PATH_MAX 1024

typedef struct ps5tc_storage_file {
    const char *relative_path;
    uint64_t length;
} ps5tc_storage_file;

typedef struct ps5tc_storage_span {
    size_t file_index;
    uint64_t file_offset;
    uint64_t length;
    uint64_t piece_offset;
} ps5tc_storage_span;

/* Rejects absolute paths, empty/dot/dot-dot components, separators in a
 * component, drive prefixes, control bytes and paths longer than the limit.
 * Both slash styles are treated as separators for validation. */
int ps5tc_storage_path_is_safe(const char *relative_path);

/* Maps a torrent-global byte range to one or more file spans. Returns the
 * required span count, or -1 on invalid layout/range/overflow. If spans is
 * non-NULL and capacity is too small, returns -1 without partial output. */
int ps5tc_storage_map_range(const ps5tc_storage_file *files, size_t file_count,
                            uint64_t global_offset, uint64_t length,
                            ps5tc_storage_span *spans, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
