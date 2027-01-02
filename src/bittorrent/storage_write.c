int ps5tc_storage_read_range(const ps5tc_storage_file *files, size_t file_count,
                             uint64_t global_offset,
                             uint8_t *data, size_t length,
                             ps5tc_storage_read_at_fn read_at,
                             void *context) {
    ps5tc_storage_span local[16];
    ps5tc_storage_span *spans = local;
    size_t capacity = sizeof(local) / sizeof(local[0]);
    int count, i;

    if (!files || !data || !length || !read_at) return -1;
    count = ps5tc_storage_map_range(files, file_count, global_offset,
                                    (uint64_t)length, NULL, 0);
    if (count <= 0) return -1;
    if ((size_t)count > capacity) {
        if ((size_t)count > SIZE_MAX / sizeof(*spans)) return -1;
        spans = (ps5tc_storage_span *)malloc((size_t)count * sizeof(*spans));
        if (!spans) return -1;
        capacity = (size_t)count;
    }
    if (ps5tc_storage_map_range(files, file_count, global_offset,
                                (uint64_t)length, spans, capacity) != count) {
        if (spans != local) free(spans);
        return -1;
    }
    for (i = 0; i < count; ++i) {
        const ps5tc_storage_span *span = &spans[i];
        if (read_at(context, files[span->file_index].relative_path,
                    span->file_offset, data + (size_t)span->piece_offset,
                    (size_t)span->length) != 0) {
            if (spans != local) free(spans);
            return -1;
        }
    }
    if (spans != local) free(spans);
    return 0;
}

#include "storage_write.h"

#include <stdlib.h>

int ps5tc_storage_write_range(const ps5tc_storage_file *files, size_t file_count,
                              uint64_t global_offset,
                              const uint8_t *data, size_t length,
                              ps5tc_storage_write_at_fn write_at,
                              void *context) {
    ps5tc_storage_span local[16];
    ps5tc_storage_span *spans = local;
    size_t capacity = sizeof(local) / sizeof(local[0]);
    int count, i, wrote = 0;

    if (!files || !data || !length || !write_at) return -1;
    count = ps5tc_storage_map_range(files, file_count, global_offset,
                                    (uint64_t)length, NULL, 0);
    if (count <= 0) return -1;
    if ((size_t)count > capacity) {
        if ((size_t)count > SIZE_MAX / sizeof(*spans)) return -1;
        spans = (ps5tc_storage_span *)malloc((size_t)count * sizeof(*spans));
        if (!spans) return -1;
        capacity = (size_t)count;
    }
    if (ps5tc_storage_map_range(files, file_count, global_offset,
                                (uint64_t)length, spans, capacity) != count) {
        if (spans != local) free(spans);
        return -1;
    }
    for (i = 0; i < count; ++i) {
        const ps5tc_storage_span *span = &spans[i];
        if (write_at(context, files[span->file_index].relative_path,
                     span->file_offset, data + (size_t)span->piece_offset,
                     (size_t)span->length) != 0) {
            if (spans != local) free(spans);
            return wrote ? -2 : -1;
        }
        wrote = 1;
    }
    if (spans != local) {
        free(spans);
    }
    return 0;
}
