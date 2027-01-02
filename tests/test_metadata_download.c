#include "metadata_download.h"
#include "metainfo.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    uint8_t metadata[96], storage[96], bitmap[PS5TC_METADATA_BITMAP_SIZE];
    uint8_t hash[20], block[96];
    ps5tc_metadata_assembler assembler;
    ps5tc_metadata_download download;
    ps5tc_ut_metadata_message response;
    uint32_t piece = 99;
    size_t n = 0;

    memcpy(metadata + n, "d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:",
           sizeof("d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:") - 1u);
    n = sizeof("d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:") - 1u;
    memset(metadata + n, 0, 20); n += 20;
    metadata[n++] = 'e';
    ps5tc_sha1_digest(metadata, n, hash);
    assert(ps5tc_metadata_assembler_init(&assembler, storage, sizeof(storage),
        bitmap, sizeof(bitmap), (uint32_t)n, hash) == 0);
    assert(ps5tc_metadata_download_init(&download, &assembler, 2, 1000) == 0);

    assert(ps5tc_metadata_download_next(&download, 100, &piece) == 1 && piece == 0);
    assert(ps5tc_metadata_download_next(&download, 200, &piece) == 0);
    assert(ps5tc_metadata_download_next(&download, 1100, &piece) == 1 && piece == 0);
    assert(ps5tc_metadata_download_next(&download, 2100, &piece) == -1);

    /* A fresh state exercises successful response and hash verification. */
    assert(ps5tc_metadata_assembler_init(&assembler, storage, sizeof(storage),
        bitmap, sizeof(bitmap), (uint32_t)n, hash) == 0);
    assert(ps5tc_metadata_download_init(&download, &assembler, 3, 1000) == 0);
    assert(ps5tc_metadata_download_next(&download, 0, &piece) == 1 && piece == 0);
    memcpy(block, metadata, n);
    response.type = PS5TC_UT_METADATA_DATA;
    response.piece = 0;
    response.block = block;
    response.block_size = n;
    assert(ps5tc_metadata_download_apply(&download, &response) == 0);
    assert(download.complete == 1);
    assert(ps5tc_metadata_download_received(&download) == 1);
    assert(ps5tc_metadata_download_next(&download, 1, &piece) == 0);

    /* Explicit rejection is terminal when no alternate peer is available. */
    assert(ps5tc_metadata_assembler_init(&assembler, storage, sizeof(storage),
        bitmap, sizeof(bitmap), (uint32_t)n, hash) == 0);
    assert(ps5tc_metadata_download_init(&download, &assembler, 2, 1000) == 0);
    assert(ps5tc_metadata_download_next(&download, 0, &piece) == 1);
    response.type = PS5TC_UT_METADATA_REJECT;
    response.block = NULL; response.block_size = 0;
    assert(ps5tc_metadata_download_apply(&download, &response) == 0);
    assert(ps5tc_metadata_download_next(&download, 1, &piece) == -1);
    return 0;
}
