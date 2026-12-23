#ifndef RV_HLS_RANGE_TILEFINCH_H
#define RV_HLS_RANGE_TILEFINCH_H

#include "hls_range_transfer.h"
#include "tilefinch/fetch.h"

#include <stdbool.h>
#include <stddef.h>

bool rv_hls_tilefinch_range_accept_headers(
    RvHlsRangeTransfer *transfer,
    const FetchBackgroundMediaResponse *response);

bool rv_hls_tilefinch_range_append_chunk(
    RvHlsRangeTransfer *transfer, void *destination,
    const unsigned char *chunk, size_t length);

bool rv_hls_tilefinch_range_complete(
    const RvHlsRangeTransfer *transfer,
    const FetchBackgroundMediaResponse *response);

#endif
