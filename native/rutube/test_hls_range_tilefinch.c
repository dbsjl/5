#include "hls_range_tilefinch.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned chunk_index;
static bool headers_taken;
static bool final_taken;

FetchResult *fetch_result_create(Budget *budget)
{
    (void) budget;
    return calloc(1, sizeof(FetchResult));
}
void fetch_result_free(FetchResult *result) { free(result); }

bool fetch_background_transport_progress(uint64_t id, FetchBackgroundProgress *p)
{
    assert(id == 7);
    memset(p, 0, sizeof(*p));
    p->complete = chunk_index >= 2;
    return true;
}
bool fetch_background_transport_take_headers(uint64_t id, FetchResult *r)
{
    assert(id == 7);
    if (headers_taken) return false;
    headers_taken = true;
    r->status_code = 206;
    strcpy(r->response_headers, "Content-Range: bytes 10-13/100\r\n");
    r->response_headers_length = strlen(r->response_headers);
    return true;
}
bool fetch_resource_grant_create(
    const FetchResult *result, const TilefinchRequestContext *context,
    bool cors_validated, bool mime_matches_destination,
    bool require_strict_mime, TilefinchResourceGrant *grant,
    TilefinchResourceDeniedReason *denied)
{
    (void) result;
    (void) grant;
    (void) denied;
    assert(context != NULL);
    assert(context->method != NULL && strcmp(context->method, "GET") == 0);
    assert(context->destination == TILEFINCH_DESTINATION_MEDIA);
    assert(!cors_validated);
    assert(mime_matches_destination);
    assert(!require_strict_mime);
    return true;
}
bool fetch_background_transport_take_chunk(
    uint64_t id, unsigned char *destination, size_t capacity, size_t *length)
{
    static const unsigned char chunks[2][2] = {{1, 2}, {3, 4}};
    assert(id == 7);
    if (chunk_index >= 2) return false;
    assert(capacity >= 2);
    memcpy(destination, chunks[chunk_index], 2);
    *length = 2;
    chunk_index++;
    return true;
}
bool fetch_background_transport_take_fetch_result_consumed(
    uint64_t id, Budget *budget, FetchResult *result, size_t consumed)
{
    (void) budget;
    assert(id == 7 && consumed == 4 && !final_taken);
    final_taken = true;
    result->status_code = 206;
    result->received_body_bytes = 4;
    strcpy(result->response_headers, "Content-Range: bytes 10-13/100\r\n");
    result->response_headers_length = strlen(result->response_headers);
    return true;
}
bool browser_session_cookie_set_http_context(
    struct BrowserSession *session, const TilefinchRequestContext *context,
    const char *cookie)
{
    (void) session;
    (void) context;
    (void) cookie;
    return true;
}
bool fetch_background_transport_cancel(uint64_t id, const char *reason)
{
    assert(id == 7 && reason != NULL);
    return true;
}

int main(void)
{
    Budget budget = {0};
    RvHlsTilefinchAuthority authority = {
        .budget = &budget,
        .session = (struct BrowserSession *) 1,
        .document_url = "https://rutube.ru/video/example/",
        .resource_url = "https://cdn.example/segment.ts",
        .expected_resource_length = 100,
        .mode = TILEFINCH_REQUEST_MODE_NO_CORS,
        .credentials = TILEFINCH_CREDENTIALS_OMIT
    };
    RvHlsRangeTransfer transfer;
    unsigned char destination[4] = {0}, scratch[8];
    size_t length = 0;
    assert(rv_hls_range_transfer_init(&transfer, 10, 4, sizeof(destination)));
    assert(rv_hls_tilefinch_range_poll(
        7, &authority, &transfer, destination, sizeof(destination),
        scratch, sizeof(scratch), &length) == RV_HLS_TILEFINCH_RANGE_CHUNK);
    assert(length == 2 && transfer.received == 2);
    assert(rv_hls_tilefinch_range_poll(
        7, &authority, &transfer, destination, sizeof(destination),
        scratch, sizeof(scratch), &length) == RV_HLS_TILEFINCH_RANGE_CHUNK);
    assert(length == 2 && transfer.received == 4);
    assert(rv_hls_tilefinch_range_poll(
        7, &authority, &transfer, destination, sizeof(destination),
        scratch, sizeof(scratch), &length) == RV_HLS_TILEFINCH_RANGE_COMPLETE);
    assert(final_taken);
    assert(destination[0] == 1 && destination[1] == 2
           && destination[2] == 3 && destination[3] == 4);
    puts("Tilefinch HLS Range pump tests passed");
    return 0;
}
