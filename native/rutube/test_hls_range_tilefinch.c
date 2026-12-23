#include "hls_range_tilefinch.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    RvHlsRangeTransfer transfer;
    unsigned char destination[4] = {0};
    const unsigned char first[] = {1, 2};
    const unsigned char second[] = {3, 4};
    FetchBackgroundMediaResponse response = {0};

    assert(rv_hls_range_transfer_init(&transfer, 10, 4,
                                      sizeof(destination)));
    response.status_code = 206;
    strcpy(response.content_range, "bytes 10-13/100");
    strcpy(response.content_length, "4");
    assert(rv_hls_tilefinch_range_accept_headers(&transfer, &response));
    assert(rv_hls_tilefinch_range_append_chunk(
        &transfer, destination, first, sizeof(first)));
    assert(rv_hls_tilefinch_range_append_chunk(
        &transfer, destination, second, sizeof(second)));
    response.success = true;
    response.received_body_bytes = 4;
    assert(rv_hls_tilefinch_range_complete(&transfer, &response));
    assert(destination[0] == 1 && destination[3] == 4);

    response.received_body_bytes = 3;
    assert(!rv_hls_tilefinch_range_complete(&transfer, &response));
    response.received_body_bytes = 4;
    response.success = false;
    assert(!rv_hls_tilefinch_range_complete(&transfer, &response));

    puts("Tilefinch HLS Range bridge tests passed");
    return 0;
}
