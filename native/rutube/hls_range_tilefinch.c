#include "hls_range_tilefinch.h"

bool rv_hls_tilefinch_range_accept_headers(
    RvHlsRangeTransfer *transfer,
    const FetchBackgroundMediaResponse *response)
{
    if (transfer == NULL || response == NULL)
        return false;
    return rv_hls_range_transfer_headers(
        transfer, response->status_code,
        response->content_range, response->content_length);
}

bool rv_hls_tilefinch_range_append_chunk(
    RvHlsRangeTransfer *transfer, void *destination,
    const unsigned char *chunk, size_t length)
{
    return rv_hls_range_transfer_append(
        transfer, destination, chunk, length);
}

bool rv_hls_tilefinch_range_complete(
    const RvHlsRangeTransfer *transfer,
    const FetchBackgroundMediaResponse *response)
{
    return transfer != NULL && response != NULL
        && response->success
        && response->received_body_bytes == transfer->expected
        && rv_hls_range_transfer_complete(transfer);
}
