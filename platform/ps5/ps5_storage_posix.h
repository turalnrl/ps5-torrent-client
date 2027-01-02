#ifndef PS5TC_PS5_STORAGE_POSIX_H
#define PS5TC_PS5_STORAGE_POSIX_H

#include "storage_write.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_ps5_storage {
    int root_fd;
    int active;
} ps5tc_ps5_storage;

/*
 * Opens a trusted, pre-created download root directory. The root's final
 * path component must not be a symlink. The storage object may be zeroed
 * before first use; an active object must not be copied.
 */
int ps5tc_ps5_storage_open(ps5tc_ps5_storage *storage,
                           const char *root_directory);

/* Closes the root directory handle; safe for an inactive initialized object. */
void ps5tc_ps5_storage_close(ps5tc_ps5_storage *storage);

/*
 * Storage callback for ps5tc_piece_pipeline_init / ps5tc_storage_write_range.
 * Resolves each relative path component beneath the pre-opened root using
 * openat + O_NOFOLLOW, creates missing parent directories, rejects symlinks
 * and non-regular final files, and completes positional writes.
 */
int ps5tc_ps5_storage_read_at(void *context, const char *relative_path,
                              uint64_t offset, uint8_t *data, size_t length);

int ps5tc_ps5_storage_write_at(void *context, const char *relative_path,
                               uint64_t offset, const uint8_t *data,
                               size_t length);

#ifdef __cplusplus
}
#endif

#endif
