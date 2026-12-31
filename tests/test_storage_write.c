#include "storage_write.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct fake_store {
    char paths[4][64];
    uint64_t offsets[4];
    size_t lengths[4];
    unsigned char bytes[16];
    size_t calls;
    size_t fail_on_call;
} fake_store;

static int fake_write(void *context, const char *path, uint64_t offset,
                      const uint8_t *data, size_t length) {
    fake_store *s = (fake_store *)context;
    size_t call = s->calls++;
    if (call == s->fail_on_call) return -1;
    assert(call < 4);
    (void)snprintf(s->paths[call], sizeof(s->paths[call]), "%s", path);
    s->offsets[call] = offset;
    s->lengths[call] = length;
    assert(length <= sizeof(s->bytes));
    memcpy(s->bytes, data, length);
    return 0;
}

int main(void) {
    const ps5tc_storage_file files[] = {
        {"root/a.bin", 4},
        {"root/b.bin", 5}
    };
    const uint8_t payload[] = {1,2,3,4,5};
    fake_store s;

    memset(&s, 0, sizeof(s));
    s.fail_on_call = (size_t)-1;
    assert(ps5tc_storage_write_range(files, 2, 2, payload, sizeof(payload),
                                     fake_write, &s) == 0);
    assert(s.calls == 2);
    assert(strcmp(s.paths[0], "root/a.bin") == 0);
    assert(s.offsets[0] == 2 && s.lengths[0] == 2);
    assert(strcmp(s.paths[1], "root/b.bin") == 0);
    assert(s.offsets[1] == 0 && s.lengths[1] == 3);

    memset(&s, 0, sizeof(s));
    s.fail_on_call = 0;
    assert(ps5tc_storage_write_range(files, 2, 2, payload, sizeof(payload),
                                     fake_write, &s) == -1);

    memset(&s, 0, sizeof(s));
    s.fail_on_call = 1;
    assert(ps5tc_storage_write_range(files, 2, 2, payload, sizeof(payload),
                                     fake_write, &s) == -2);
    puts("storage write tests passed");
    return 0;
}
