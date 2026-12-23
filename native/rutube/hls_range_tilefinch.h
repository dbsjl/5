#ifndef RV_HLS_RANGE_TILEFINCH_H
#define RV_HLS_RANGE_TILEFINCH_H

#include "hls_range_transfer.h"
#include "tilefinch/fetch.h"
#include "tilefinch/request_context.h"

struct BrowserSession;

typedef struct {
    Budget *budget;
    struct BrowserSession *session;
    const char *document_url;
    const char *resource_url;
    uint64_t expected_resource_length;
    TilefinchRequestMode mode;
    TilefinchCredentialsMode credentials;
} RvHlsTilefinchAuthority;

#include <stdbool.h>
#include <stddef.h>

uint64_t rv_hls_tilefinch_enqueue_range(
    Budget *budget, struct BrowserSession *session,
    struct ContentBlocker *content_blocker, const char *user_agent,
    const char *document_url, const char *resource_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials,
    uint64_t offset, size_t length,
    size_t maximum_response_bytes, size_t publication_bytes,
    FetchBackgroundEnqueueStatus *status);

/* Validates final response headers and body chunks against the requested range. */
typedef enum {
    RV_HLS_TILEFINCH_RANGE_WAIT = 0,
    RV_HLS_TILEFINCH_RANGE_CHUNK,
    RV_HLS_TILEFINCH_RANGE_COMPLETE,
    RV_HLS_TILEFINCH_RANGE_ERROR
} RvHlsTilefinchRangePoll;

/* One bounded pump: at most one header publication, one body chunk, or one
 * completion retirement. scratch is caller-owned and may be reused. */
RvHlsTilefinchRangePoll rv_hls_tilefinch_range_poll(
    uint64_t request_id, const RvHlsTilefinchAuthority *authority,
    RvHlsRangeTransfer *transfer, void *destination,
    size_t destination_capacity, unsigned char *scratch,
    size_t scratch_capacity, size_t *length);

bool rv_hls_tilefinch_range_accept_headers(
    RvHlsRangeTransfer *transfer,
    const RvHlsTilefinchAuthority *authority,
    const FetchResult *response);

bool rv_hls_tilefinch_range_append_chunk(
    RvHlsRangeTransfer *transfer, void *destination,
    const unsigned char *chunk, size_t length);

bool rv_hls_tilefinch_range_complete(
    const RvHlsRangeTransfer *transfer,
    const FetchResult *response, bool transport_success);

#endif
