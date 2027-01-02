#include "metadata_assembler.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    uint8_t buffer[32], bitmap[PS5TC_METADATA_BITMAP_SIZE];
    const uint8_t hash[20] = {
        0x2a,0xae,0x6c,0x35,0xc9,0x4f,0xcf,0xb4,0x15,0xdb,
        0xe9,0x5f,0x40,0x8b,0x9c,0xe9,0x1e,0xe8,0x46,0xed
    };
    static const uint8_t block[] = "hello world";
    ps5tc_metadata_assembler a;

    assert(ps5tc_metadata_assembler_init(&a, buffer, sizeof(buffer),
        bitmap, sizeof(bitmap), sizeof(block) - 1, hash) == 0);
    assert(ps5tc_metadata_assembler_verify(&a) == -1);
    assert(ps5tc_metadata_assembler_add(&a, 0, block, sizeof(block) - 2) == -1);
    assert(ps5tc_metadata_assembler_add(&a, 1, block, sizeof(block) - 1) == -1);
    assert(ps5tc_metadata_assembler_add(&a, 0, block, sizeof(block) - 1) == 0);
    assert(ps5tc_metadata_assembler_add(&a, 0, block, sizeof(block) - 1) == 1);
    assert(ps5tc_metadata_assembler_verify(&a) == 0);

    {
        uint8_t wrong[20] = {0};
        assert(ps5tc_metadata_assembler_init(&a, buffer, sizeof(buffer),
            bitmap, sizeof(bitmap), sizeof(block) - 1, wrong) == 0);
        assert(ps5tc_metadata_assembler_add(&a, 0, block, sizeof(block) - 1) == 0);
        assert(ps5tc_metadata_assembler_verify(&a) == -1);
    }
    assert(ps5tc_metadata_assembler_init(&a, buffer, 2, bitmap, sizeof(bitmap),
        sizeof(block) - 1, hash) == -1);
    return 0;
}
