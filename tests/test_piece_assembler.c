#include "piece_assembler.h"
#include "metainfo.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    static const uint8_t content[] = {'a','b','c'};
    static const uint8_t expected[20] = {
        0xA9,0x99,0x3E,0x36,0x47,0x06,0x81,0x6A,0xBA,0x3E,
        0x25,0x71,0x78,0x50,0xC2,0x6C,0x9C,0xD0,0xD8,0x9D
    };
    uint8_t buffer[3], bitmap[1];
    ps5tc_piece_assembler a;

    assert(ps5tc_piece_assembler_init(&a, buffer, sizeof(buffer), bitmap,
                                      sizeof(bitmap), 3, 2, expected) == 0);
    /* Out-of-order arrival: final short block first. */
    assert(ps5tc_piece_assembler_add_block(&a, 2, content + 2, 1) == 0);
    assert(ps5tc_piece_assembler_add_block(&a, 2, content + 2, 1) == -1);
    assert(ps5tc_piece_assembler_add_block(&a, 0, content, 2) == 1);
    assert(memcmp(buffer, content, sizeof(content)) == 0);

    assert(ps5tc_piece_assembler_init(&a, buffer, sizeof(buffer), bitmap,
                                      sizeof(bitmap), 3, 2, expected) == 0);
    {
        const uint8_t bad[] = {'x','y'};
        assert(ps5tc_piece_assembler_add_block(&a, 0, bad, 2) == 0);
        assert(ps5tc_piece_assembler_add_block(&a, 2, content + 2, 1) == -2);
        /* Hash failure resets block tracking and permits a clean retry. */
        assert(ps5tc_piece_assembler_add_block(&a, 0, content, 2) == 0);
        assert(ps5tc_piece_assembler_add_block(&a, 2, content + 2, 1) == 1);
    }
    assert(ps5tc_piece_assembler_init(&a, buffer, sizeof(buffer), bitmap,
                                      sizeof(bitmap), 3, 2, expected) == 0);
    assert(ps5tc_piece_assembler_add_block(&a, 1, content, 1) == -1);
    assert(ps5tc_piece_assembler_add_block(&a, 0, content, 1) == -1);
    puts("piece assembler tests passed");
    return 0;
}
