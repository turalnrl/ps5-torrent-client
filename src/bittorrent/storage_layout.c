#include "storage_layout.h"

#include <limits.h>

static int is_separator(char c) { return c == '/' || c == '\\'; }

int ps5tc_storage_path_is_safe(const char *path) {
    size_t n = 0, component_start = 0, i;
    if (!path || !path[0] || is_separator(path[0])) return 0;
    while (path[n]) {
        unsigned char ch = (unsigned char)path[n];
        if (n >= PS5TC_STORAGE_PATH_MAX || ch < 0x20 || ch == 0x7f || ch == ':') return 0;
        ++n;
    }
    if (n == 0 || n > PS5TC_STORAGE_PATH_MAX) return 0;
    if (n >= 2 && ((path[0] >= 'A' && path[0] <= 'Z') ||
                   (path[0] >= 'a' && path[0] <= 'z')) && path[1] == ':') return 0;
    for (i = 0; i <= n; ++i) {
        if (i == n || is_separator(path[i])) {
            size_t component_length = i - component_start;
            if (component_length == 0 ||
                (component_length == 1 && path[component_start] == '.') ||
                (component_length == 2 && path[component_start] == '.' &&
                 path[component_start + 1] == '.')) return 0;
            component_start = i + 1;
        }
    }
    return 1;
}

int ps5tc_storage_map_range(const ps5tc_storage_file *files, size_t file_count,
                            uint64_t global_offset, uint64_t length,
                            ps5tc_storage_span *spans, size_t capacity) {
    uint64_t total = 0, end, cursor;
    size_t i, needed = 0;
    if (!files || file_count == 0 || length == 0 || UINT64_MAX - global_offset < length)
        return -1;
    end = global_offset + length;
    for (i = 0; i < file_count; ++i) {
        if (!ps5tc_storage_path_is_safe(files[i].relative_path) ||
            UINT64_MAX - total < files[i].length) return -1;
        total += files[i].length;
    }
    if (end > total) return -1;

    cursor = 0;
    for (i = 0; i < file_count; ++i) {
        uint64_t file_end = cursor + files[i].length;
        uint64_t overlap_start = global_offset > cursor ? global_offset : cursor;
        uint64_t overlap_end = end < file_end ? end : file_end;
        if (overlap_start < overlap_end) ++needed;
        cursor = file_end;
    }
    if (needed > (size_t)INT_MAX || (spans && needed > capacity)) return -1;
    if (spans) {
        size_t out_index = 0;
        cursor = 0;
        for (i = 0; i < file_count; ++i) {
            uint64_t file_end = cursor + files[i].length;
            uint64_t overlap_start = global_offset > cursor ? global_offset : cursor;
            uint64_t overlap_end = end < file_end ? end : file_end;
            if (overlap_start < overlap_end) {
                spans[out_index].file_index = i;
                spans[out_index].file_offset = overlap_start - cursor;
                spans[out_index].length = overlap_end - overlap_start;
                spans[out_index].piece_offset = overlap_start - global_offset;
                ++out_index;
            }
            cursor = file_end;
        }
    }
    return (int)needed;
}
