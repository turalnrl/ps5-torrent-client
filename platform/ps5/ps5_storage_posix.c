#include "ps5_storage_posix.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef O_NOFOLLOW
#error "PS5 storage adapter requires O_NOFOLLOW to prevent symlink traversal"
#endif

static int valid_component(const char *component)
{
    const unsigned char *p = (const unsigned char *)component;
    if (component == NULL || component[0] == '\0' ||
        strcmp(component, ".") == 0 || strcmp(component, "..") == 0)
        return 0;
    while (*p != '\0') {
        if (*p < 0x20 || *p == 0x7f || *p == '\\')
            return 0;
        ++p;
    }
    return 1;
}

int ps5tc_ps5_storage_open(ps5tc_ps5_storage *storage,
                           const char *root_directory)
{
    struct stat info;
    int fd;
    if (storage == NULL || root_directory == NULL ||
        root_directory[0] == '\0' || storage->active)
        return -1;

    fd = open(root_directory, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return -1;
    if (fstat(fd, &info) != 0 || !S_ISDIR(info.st_mode)) {
        (void)close(fd);
        return -1;
    }
    storage->root_fd = fd;
    storage->active = 1;
    return 0;
}

void ps5tc_ps5_storage_close(ps5tc_ps5_storage *storage)
{
    if (storage == NULL)
        return;
    if (storage->active && storage->root_fd >= 0)
        (void)close(storage->root_fd);
    storage->root_fd = -1;
    storage->active = 0;
}

static int open_parent_directory(int root_fd, char *path, char **leaf, int create_missing)
{
    int current = dup(root_fd);
    char *component = path;
    char *slash;

    if (current < 0)
        return -1;
    while ((slash = strchr(component, '/')) != NULL) {
        int next;
        *slash = '\0';
        if (!valid_component(component)) {
            (void)close(current);
            return -1;
        }
        next = openat(current, component, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        if (next < 0 && errno == ENOENT && create_missing) {
            if (mkdirat(current, component, 0777) != 0 && errno != EEXIST) {
                (void)close(current);
                return -1;
            }
            next = openat(current, component, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        }
        if (next < 0) {
            (void)close(current);
            return -1;
        }
        {
            struct stat info;
            if (fstat(next, &info) != 0 || !S_ISDIR(info.st_mode)) {
                (void)close(next);
                (void)close(current);
                return -1;
            }
        }
        (void)close(current);
        current = next;
        component = slash + 1;
    }
    if (!valid_component(component)) {
        (void)close(current);
        return -1;
    }
    *leaf = component;
    return current;
}

int ps5tc_ps5_storage_write_at(void *context, const char *relative_path,
                               uint64_t offset, const uint8_t *data,
                               size_t length)
{
    ps5tc_ps5_storage *storage = (ps5tc_ps5_storage *)context;
    char path[4096];
    size_t path_length = 0;
    char *leaf = NULL;
    int parent_fd;
    int file_fd;
    struct stat info;
    size_t written = 0;

    if (storage == NULL || !storage->active || storage->root_fd < 0 ||
        relative_path == NULL || data == NULL || length == 0 ||
        offset > (uint64_t)INT64_MAX ||
        (uint64_t)length > (uint64_t)INT64_MAX - offset)
        return -1;

    while (relative_path[path_length] != '\0') {
        if (path_length + 1 >= sizeof(path))
            return -1;
        path[path_length] = relative_path[path_length];
        ++path_length;
    }
    if (path_length == 0 || path[0] == '/')
        return -1;
    path[path_length] = '\0';

    parent_fd = open_parent_directory(storage->root_fd, path, &leaf, 1);
    if (parent_fd < 0)
        return -1;

    file_fd = openat(parent_fd, leaf, O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0666);
    (void)close(parent_fd);
    if (file_fd < 0)
        return -1;
    if (fstat(file_fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        (void)close(file_fd);
        return -1;
    }

    while (written < length) {
        ssize_t n = pwrite(file_fd, data + written, length - written,
                           (off_t)(offset + (uint64_t)written));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            (void)close(file_fd);
            return -1;
        }
        written += (size_t)n;
    }
    (void)close(file_fd);
    return 0;
}

int ps5tc_ps5_storage_read_at(void *context, const char *relative_path,
                              uint64_t offset, uint8_t *data, size_t length)
{
    ps5tc_ps5_storage *storage = (ps5tc_ps5_storage *)context;
    char path[4096];
    size_t path_length = 0;
    char *leaf = NULL;
    int parent_fd;
    int file_fd;
    struct stat info;
    size_t received = 0;

    if (storage == NULL || !storage->active || storage->root_fd < 0 ||
        relative_path == NULL || data == NULL || length == 0 ||
        offset > (uint64_t)INT64_MAX ||
        (uint64_t)length > (uint64_t)INT64_MAX - offset)
        return -1;

    while (relative_path[path_length] != '\0') {
        if (path_length + 1 >= sizeof(path)) return -1;
        path[path_length] = relative_path[path_length];
        ++path_length;
    }
    if (path_length == 0 || path[0] == '/') return -1;
    path[path_length] = '\0';

    parent_fd = open_parent_directory(storage->root_fd, path, &leaf, 0);
    if (parent_fd < 0) return -1;
    file_fd = openat(parent_fd, leaf, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    (void)close(parent_fd);
    if (file_fd < 0) return -1;
    if (fstat(file_fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        (void)close(file_fd);
        return -1;
    }

    while (received < length) {
        ssize_t count = pread(file_fd, data + received, length - received,
                              (off_t)(offset + (uint64_t)received));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            (void)close(file_fd);
            return -1;
        }
        received += (size_t)count;
    }
    (void)close(file_fd);
    return 0;
}

