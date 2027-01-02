#ifndef PS5TC_STORAGE_WRITE_H
#define PS5TC_STORAGE_WRITE_H

#include "storage_layout.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Platform callback contract:
 * - relative_path is validated as a torrent-relative path.
 * - offset and length identify a bounded write within that file.
 * - the implementation MUST resolve paths beneath a pre-opened trusted root,
 *   reject symlink/reparse-point traversal, and perform complete positional
 *   writes (or return non-zero).
 * - it must not trust the path merely because the portable validator accepted it.
 */
typedef int (*ps5tc_storage_read_at_fn)(void *context,
                                        const char *relative_path,
                                        uint64_t offset,
                                        uint8_t *data,
                                        size_t length);

typedef int (*ps5tc_storage_write_at_fn)(void *context,
                                         const char *relative_path,
                                         uint64_t offset,
                                         const uint8_t *data,
                                         size_t length);

/*
 * Writes a piece's byte range into the torrent's ordered file layout.
 * Returns 0 on success, -1 if validation fails before writing, and -2 if a
 * callback fails after at least one file span may already have been written.
 * A callback failure can leave a partial write; callers should retry the
 * entire verified piece or use a transactional/temp-file strategy.
 */
/* Reads a torrent-global byte range across one or more files. */
int ps5tc_storage_read_range(const ps5tc_storage_file *files, size_t file_count,
                             uint64_t global_offset,
                             uint8_t *data, size_t length,
                             ps5tc_storage_read_at_fn read_at,
                             void *context);

int ps5tc_storage_write_range(const ps5tc_storage_file *files, size_t file_count,
                              uint64_t global_offset,
                              const uint8_t *data, size_t length,
                              ps5tc_storage_write_at_fn write_at,
                              void *context);

#ifdef __cplusplus
}
#endif
#endif
