#include "hls_range_tilefinch.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned chunk_index;
static bool headers_taken;
static bool final_taken;

bool fetch_background_transport_progress(uint64_t id, FetchBackgroundProgress *p)
{
    assert(id == 7);
    memset(p, 0, sizeof(*p));
    p->complete = chunk_index >= 2;
    return true;
}
bool fetch_background_transport_take_media_headers(uint64_t id, FetchBackgroundMediaResponse *r)
{
    assert(id == 7);
    if (headers_taken) return false;
    headers_taken = true;
    r->status_code = 206;
    strcpy(r->content_range, "bytes 10-13/100");
    strcpy(r->content_length, "4");
    return true;
}
bool fetch_background_transport_take_chunk(uint64_t id, unsigned char *dst, size_t cap, size_t *n)
{
    static const unsigned char chunks[2][2] = {{1, 2}, {3, 4}};
    assert(id == 7);
    if (chunk_index >= 2) return false;
    assert(cap >= 2);
    memcpy(dst, chunks[chunk_index], 2);
    *n = 2;
    chunk_index++;
    return true;
}
bool fetch_background_transport_take_media_result_consumed(uint64_t id, FetchBackgroundMediaResponse *r, size_t consumed)
{
    assert(id == 7 && consumed == 4 && !final_taken);
    final_taken = true;
    r->success = true;
    r->status_code = 206;
    r->received_body_bytes = 4;
    strcpy(r->content_range, "bytes 10-13/100");
    strcpy(r->content_length, "4");
    return true;
}
bool fetch_background_transport_cancel(uint64_t id, const char *reason)
{
    assert(id == 7 && reason != NULL);
    return true;
}
int main(void)
{
    RvHlsRangeTransfer transfer;
    unsigned char destination[4] = {0}, scratch[8];
    size_t length = 0;
    FetchBackgroundMediaResponse response = {0};
    assert(rv_hls_range_transfer_init(&transfer, 10, 4, sizeof(destination)));
    assert(rv_hls_tilefinch_range_poll(7, &transfer, destination, sizeof(destination), scratch, sizeof(scratch), &length, &response) == RV_HLS_TILEFINCH_RANGE_CHUNK);
    assert(length == 2 && transfer.received == 2);
    assert(rv_hls_tilefinch_range_poll(7, &transfer, destination, sizeof(destination), scratch, sizeof(scratch), &length, &response) == RV_HLS_TILEFINCH_RANGE_CHUNK);
    assert(length == 2 && transfer.received == 4);
    assert(rv_hls_tilefinch_range_poll(7, &transfer, destination, sizeof(destination), scratch, sizeof(scratch), &length, &response) == RV_HLS_TILEFINCH_RANGE_COMPLETE);
    assert(final_taken);
    assert(destination[0] == 1 && destination[1] == 2 && destination[2] == 3 && destination[3] == 4);
    puts("Tilefinch HLS Range pump tests passed");
    return 0;
}
