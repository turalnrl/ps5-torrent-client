#define _XOPEN_SOURCE 700
#include "ps5_storage_posix.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    char base[] = "/tmp/ps5tc-storage-XXXXXX";
    char root[512], outside[512], file_path[512], link_path[512], escape_path[512];
    ps5tc_ps5_storage storage = {0, 0};
    const uint8_t payload[] = {'h', 'e', 'l', 'l', 'o'};
    uint8_t actual[7];
    uint8_t readback[sizeof(payload)];
    int fd;

    assert(mkdtemp(base) != NULL);
    assert(snprintf(root, sizeof(root), "%s/root", base) > 0);
    assert(snprintf(outside, sizeof(outside), "%s/outside", base) > 0);
    assert(mkdir(root, 0700) == 0);
    assert(mkdir(outside, 0700) == 0);
    assert(snprintf(file_path, sizeof(file_path), "%s/sub/file.bin", root) > 0);
    assert(snprintf(link_path, sizeof(link_path), "%s/link", root) > 0);
    assert(snprintf(escape_path, sizeof(escape_path), "%s/escaped.bin", outside) > 0);
    assert(symlink(outside, link_path) == 0);

    assert(ps5tc_ps5_storage_open(&storage, root) == 0);
    assert(ps5tc_ps5_storage_write_at(&storage, "sub/file.bin", 2,
                                      payload, sizeof(payload)) == 0);
    fd = open(file_path, O_RDONLY);
    assert(fd >= 0);
    memset(actual, 0xff, sizeof(actual));
    assert(read(fd, actual, sizeof(actual)) == (ssize_t)sizeof(actual));
    assert(close(fd) == 0);
    assert(actual[0] == 0 && actual[1] == 0);
    assert(memcmp(actual + 2, payload, sizeof(payload)) == 0);
    assert(ps5tc_ps5_storage_read_at(&storage, "sub/file.bin", 2,
                                     readback, sizeof(readback)) == 0);
    assert(memcmp(readback, payload, sizeof(payload)) == 0);
    assert(ps5tc_ps5_storage_read_at(&storage, "link/escaped.bin", 0,
                                     readback, sizeof(readback)) == -1);
    assert(ps5tc_ps5_storage_read_at(&storage, "../escaped.bin", 0,
                                     readback, sizeof(readback)) == -1);

    assert(ps5tc_ps5_storage_write_at(&storage, "../escaped.bin", 0,
                                      payload, sizeof(payload)) == -1);
    assert(ps5tc_ps5_storage_write_at(&storage, "/absolute.bin", 0,
                                      payload, sizeof(payload)) == -1);
    assert(ps5tc_ps5_storage_write_at(&storage, "link/escaped.bin", 0,
                                      payload, sizeof(payload)) == -1);
    assert(access(escape_path, F_OK) != 0 && errno == ENOENT);

    ps5tc_ps5_storage_close(&storage);
    assert(storage.active == 0);
    assert(ps5tc_ps5_storage_write_at(&storage, "sub/file.bin", 0,
                                      payload, sizeof(payload)) == -1);
    assert(ps5tc_ps5_storage_read_at(&storage, "sub/file.bin", 0,
                                     readback, sizeof(readback)) == -1);

    unlink(file_path);
    {
        char subdir[512];
        assert(snprintf(subdir, sizeof(subdir), "%s/sub", root) > 0);
        assert(rmdir(subdir) == 0);
    }
    unlink(link_path);
    assert(rmdir(root) == 0);
    rmdir(outside);
    unlink(escape_path);
    rmdir(base);
    puts("PS5 POSIX storage adapter tests passed");
    return 0;
}
