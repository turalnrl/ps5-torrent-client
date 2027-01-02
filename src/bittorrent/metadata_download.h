#ifndef PS5TC_METADATA_DOWNLOAD_H
#define PS5TC_METADATA_DOWNLOAD_H

#include "metadata_assembler.h"
#include "peer_extension.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps5tc_metadata_download {
    ps5tc_metadata_assembler *assembler;
    uint8_t in_flight[PS5TC_METADATA_MAX_BLOCKS];
    uint8_t rejected[PS5TC_METADATA_MAX_BLOCKS];
    uint8_t attempts[PS5TC_METADATA_MAX_BLOCKS];
    uint64_t deadlines_ms[PS5TC_METADATA_MAX_BLOCKS];
    uint32_t next_piece;
    uint32_t max_attempts;
    uint32_t request_timeout_ms;
    int complete;
    int failed;
} ps5tc_metadata_download;

/* State is caller-owned; assembler must outlive it. */
int ps5tc_metadata_download_init(ps5tc_metadata_download *download,
                                 ps5tc_metadata_assembler *assembler,
                                 uint32_t max_attempts,
                                 uint32_t request_timeout_ms);

/* Returns 1 with a piece to request, 0 if all blocks arrived, -1 if exhausted/invalid. */
int ps5tc_metadata_download_next(ps5tc_metadata_download *download,
                                 uint64_t now_ms, uint32_t *piece);

/* Applies a parsed ut_metadata response. 0 accepted, 1 duplicate, -1 invalid/fatal. */
int ps5tc_metadata_download_apply(ps5tc_metadata_download *download,
                                  const ps5tc_ut_metadata_message *message);

/* Number of blocks currently received. */
uint32_t ps5tc_metadata_download_received(const ps5tc_metadata_download *download);

#ifdef __cplusplus
}
#endif
#endif
