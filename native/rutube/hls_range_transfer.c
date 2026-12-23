#include "hls_range_transfer.h"

#include "hls_http_range.h"

#include <string.h>

bool rv_hls_range_transfer_init(RvHlsRangeTransfer *transfer,
                                uint64_t offset, size_t length,
                                size_t destination_capacity)
{
    if (transfer == NULL || length == 0 || length > destination_capacity
        || (uint64_t) length - 1u > UINT64_MAX - offset) return false;
    *transfer = (RvHlsRangeTransfer) {
        .offset = offset,
        .expected = length
    };
    return true;
}

bool rv_hls_range_transfer_header(const RvHlsRangeTransfer *transfer,
                                  char *destination, size_t capacity)
{
    return transfer != NULL && !transfer->failed
        && rv_hls_http_range_format(destination, capacity,
                                    transfer->offset, transfer->expected);
}

bool rv_hls_range_transfer_headers(RvHlsRangeTransfer *transfer,
                                   long status_code,
                                   const char *content_range,
                                   const char *content_length)
{
    if (transfer == NULL || transfer->failed) return false;
    /* A second header publication for one request is ambiguous. Fail the
       transfer closed rather than leaving the first response admissible. */
    if (transfer->headers_validated) {
        transfer->failed = true;
        return false;
    }
    uint64_t resource_length = 0;
    if (!rv_hls_http_range_validate(status_code, content_range, content_length,
                                    transfer->offset, transfer->expected,
                                    &resource_length)) {
        transfer->failed = true;
        return false;
    }
    transfer->resource_length = resource_length;
    transfer->headers_validated = true;
    return true;
}

bool rv_hls_range_transfer_append(RvHlsRangeTransfer *transfer,
                                  void *destination,
                                  const void *chunk, size_t length)
{
    if (transfer == NULL || transfer->failed || !transfer->headers_validated
        || destination == NULL || (length != 0 && chunk == NULL)
        || transfer->received > transfer->expected
        || length > transfer->expected - transfer->received) {
        if (transfer != NULL) transfer->failed = true;
        return false;
    }
    if (length != 0)
        memcpy((unsigned char *) destination + transfer->received, chunk, length);
    transfer->received += length;
    return true;
}

bool rv_hls_range_transfer_complete(const RvHlsRangeTransfer *transfer)
{
    return transfer != NULL && !transfer->failed
        && transfer->headers_validated
        && transfer->received == transfer->expected;
}
