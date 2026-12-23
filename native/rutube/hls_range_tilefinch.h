#ifndef RV_HLS_RANGE_TILEFINCH_H
#define RV_HLS_RANGE_TILEFINCH_H

#include "hls_range_transfer.h"
#include "tilefinch/fetch.h"
#include "tilefinch/request_context.h"

struct BrowserSession;

#include <stdbool.h>
#include <stddef.h>

uint64_t rv_hls_tilefinch_enqueue_range(
    Budget *budget, struct BrowserSession *session,
    const char *document_url, const char *resource_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials,
    uint64_t offset, size_t length,
    size_t maximum_response_bytes, size_t publication_bytes,
    FetchBackgroundEnqueueStatus *status);

/* Validates final response headers and body chunks against the requested range. */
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
