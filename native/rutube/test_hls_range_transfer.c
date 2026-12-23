#include "hls_range_transfer.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    RvHlsRangeTransfer transfer;
    unsigned char output[8] = {0};
    const unsigned char first[] = {1, 2, 3};
    const unsigned char second[] = {4, 5, 6, 7};

    assert(rv_hls_range_transfer_init(&transfer, 20, 7, sizeof(output)));
    char header[48];
    assert(rv_hls_range_transfer_header(&transfer, header, sizeof(header)));
    assert(strcmp(header, "Range: bytes=20-26") == 0);
    assert(rv_hls_range_transfer_headers(&transfer, 206, "bytes 20-26/100", "7"));
    assert(rv_hls_range_transfer_append(&transfer, output, first, sizeof(first)));
    assert(!rv_hls_range_transfer_complete(&transfer));
    assert(rv_hls_range_transfer_append(&transfer, output, second, sizeof(second)));
    assert(rv_hls_range_transfer_complete(&transfer));
    assert(memcmp(output, "\1\2\3\4\5\6\7", 7) == 0);

    /* A duplicate header publication makes the response ambiguous and
       permanently closes the transfer before more body bytes are accepted. */
    assert(!rv_hls_range_transfer_headers(
        &transfer, 206, "bytes 20-26/100", "7"));
    assert(transfer.failed);
    assert(!rv_hls_range_transfer_complete(&transfer));

    assert(rv_hls_range_transfer_init(&transfer, 0, 4, sizeof(output)));
    assert(!rv_hls_range_transfer_headers(&transfer, 200, NULL, "4"));
    assert(transfer.failed);
    assert(!rv_hls_range_transfer_append(&transfer, output, first, 1));

    /* Duplicate headers are rejected even before the first body fragment. */
    assert(rv_hls_range_transfer_init(&transfer, 0, 4, sizeof(output)));
    assert(rv_hls_range_transfer_headers(
        &transfer, 206, "bytes 0-3/8", "4"));
    assert(!rv_hls_range_transfer_headers(
        &transfer, 206, "bytes 0-3/8", "4"));
    assert(transfer.failed);
    assert(!rv_hls_range_transfer_append(&transfer, output, first, 1));

    assert(rv_hls_range_transfer_init(&transfer, 0, 4, sizeof(output)));
    assert(rv_hls_range_transfer_headers(&transfer, 206, "bytes 0-3/8", "4"));
    assert(!rv_hls_range_transfer_append(&transfer, output, first, 5));
    assert(transfer.failed);
    assert(!rv_hls_range_transfer_complete(&transfer));

    /* Public state is defensively checked before subtracting received bytes;
       a corrupted counter must not turn the remaining-capacity check into
       unsigned underflow and an out-of-bounds copy. */
    assert(rv_hls_range_transfer_init(&transfer, 0, 4, sizeof(output)));
    assert(rv_hls_range_transfer_headers(&transfer, 206, "bytes 0-3/8", "4"));
    transfer.received = 5;
    assert(!rv_hls_range_transfer_append(&transfer, output, first, 1));
    assert(transfer.failed);

    assert(!rv_hls_range_transfer_init(&transfer, 0, 9, sizeof(output)));

    /* The final representable byte is a valid one-byte range, but no
       multi-byte range may wrap its inclusive end offset. */
    assert(rv_hls_range_transfer_init(&transfer, UINT64_MAX, 1,
                                      sizeof(output)));
    assert(rv_hls_range_transfer_headers(
        &transfer, 206,
        "bytes 18446744073709551615-18446744073709551615/*", "1"));
    assert(rv_hls_range_transfer_append(&transfer, output, first, 1));
    assert(rv_hls_range_transfer_complete(&transfer));
    assert(!rv_hls_range_transfer_init(&transfer, UINT64_MAX, 2,
                                       sizeof(output)));

    puts("HLS range transfer tests passed");
    return 0;
}
