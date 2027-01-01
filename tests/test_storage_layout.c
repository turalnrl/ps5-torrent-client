#include "storage_layout.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const ps5tc_storage_file files[] = {
        {"bundle/a.bin", 4},
        {"bundle/empty.dat", 0},
        {"bundle/sub/b.bin", 5}
    };
    ps5tc_storage_span spans[2];
    assert(ps5tc_storage_path_is_safe("folder/file.dat"));
    assert(ps5tc_storage_path_is_safe("folder\\sub\\file.dat"));
    assert(!ps5tc_storage_path_is_safe("../escape"));
    assert(!ps5tc_storage_path_is_safe("folder/../escape"));
    assert(!ps5tc_storage_path_is_safe("/absolute"));
    assert(!ps5tc_storage_path_is_safe("C:\\escape"));
    assert(!ps5tc_storage_path_is_safe("folder//file"));
    assert(!ps5tc_storage_path_is_safe("folder/./file"));
    assert(!ps5tc_storage_path_is_safe(""));

    /* Global range [2, 7) crosses from first file to third file. */
    assert(ps5tc_storage_map_range(files, 3, 2, 5, spans, 2) == 2);
    assert(spans[0].file_index == 0 && spans[0].file_offset == 2 &&
           spans[0].length == 2 && spans[0].piece_offset == 0);
    assert(spans[1].file_index == 2 && spans[1].file_offset == 0 &&
           spans[1].length == 3 && spans[1].piece_offset == 2);
    assert(ps5tc_storage_map_range(files, 3, 2, 5, spans, 1) == -1);
    assert(ps5tc_storage_map_range(files, 3, 8, 2, spans, 2) == -1);
    assert(ps5tc_storage_map_range(files, 3, UINT64_MAX - 1, 4, spans, 2) == -1);
    {
        const ps5tc_storage_file bad[] = {{"../bad", 10}};
        assert(ps5tc_storage_map_range(bad, 1, 0, 1, spans, 2) == -1);
    }
    puts("storage layout tests passed");
    return 0;
}
