#include "metadata_assembler.h"
#include "metainfo.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    uint8_t buffer[128], bitmap[PS5TC_METADATA_BITMAP_SIZE];
    uint8_t torrent[160], info[96], hash[20];
    size_t info_size = 0, torrent_size = 0, written = 0;
    const uint8_t piece_hash[20] = {0};
    ps5tc_metadata_assembler a;
    ps5tc_metainfo parsed;

    /* A minimal v1 info dictionary for a one-byte file. */
    memcpy(info + info_size, "d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:",
           sizeof("d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:") - 1u);
    info_size += sizeof("d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:") - 1u;
    memcpy(info + info_size, piece_hash, sizeof(piece_hash));
    info_size += sizeof(piece_hash);
    info[info_size++] = 'e';
    ps5tc_sha1_digest(info, info_size, hash);

    assert(ps5tc_metadata_assembler_init(&a, buffer, sizeof(buffer),
        bitmap, sizeof(bitmap), (uint32_t)info_size, hash) == 0);
    assert(ps5tc_metadata_assembler_add(&a, 0, info, info_size) == 0);
    assert(ps5tc_metadata_assembler_verify(&a) == 0);
    assert(ps5tc_metadata_assembler_build_torrent(&a, torrent,
        sizeof(torrent), &torrent_size) == 0);
    assert(ps5tc_metainfo_parse(torrent, torrent_size, &parsed) == 0);
    assert(parsed.total_length == 1);
    assert(strcmp(parsed.name, "x") == 0);
    assert(memcmp(parsed.info_hash, hash, sizeof(hash)) == 0);
    assert(ps5tc_metadata_assembler_build_torrent(&a, torrent, 4, &written) == -1);

    {
        uint8_t wrong[20] = {0};
        assert(ps5tc_metadata_assembler_init(&a, buffer, sizeof(buffer),
            bitmap, sizeof(bitmap), sizeof("hello world") - 1, wrong) == 0);
        assert(ps5tc_metadata_assembler_add(&a, 0,
            (const uint8_t *)"hello world", sizeof("hello world") - 1) == 0);
        assert(ps5tc_metadata_assembler_verify(&a) == -1);
    }
    assert(ps5tc_metadata_assembler_init(&a, buffer, 2, bitmap, sizeof(bitmap),
        11, hash) == -1);
    return 0;
}
