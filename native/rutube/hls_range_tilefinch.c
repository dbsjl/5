#include "hls_range_tilefinch.h"

#include "hls_http_range.h"
#include "tilefinch/navigation.h"
#include "tilefinch/user_agent.h"
#include "tilefinch/url.h"

#include <string.h>

static bool rv_hls_range_redirect_supported(const char *value)
{
    TilefinchUrl url;
    return tilefinch_url_parse(value, &url)
        && (url.scheme == TILEFINCH_URL_SCHEME_HTTP
            || url.scheme == TILEFINCH_URL_SCHEME_HTTPS);
}

uint64_t rv_hls_tilefinch_enqueue_range(
    Budget *budget, BrowserSession *session,
    const char *document_url, const char *resource_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials,
    uint64_t offset, size_t length,
    size_t maximum_response_bytes, size_t publication_bytes,
    FetchBackgroundEnqueueStatus *status)
{
    if (status != NULL) *status = FETCH_BACKGROUND_ENQUEUE_UNAVAILABLE;
    if (budget == NULL || session == NULL || document_url == NULL
        || resource_url == NULL || length == 0
        || maximum_response_bytes < length)
        return 0;

    char range_header[64];
    FetchRequest transport = {
        .allow_http_errors = true,
        .user_agent = TILEFINCH_BROWSER_USER_AGENT,
        .connect_timeout_ms = 3000,
        .redirect_same_origin_only = true
    };
    if (!rv_hls_range_request_configure(
            &transport, range_header, sizeof(range_header), offset, length))
        return 0;

    TilefinchRequestContext authority = {
        .target_url = resource_url,
        .initiator_url = document_url,
        .top_level_url = document_url,
        .method = "GET",
        .mode = mode,
        .credentials = credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    FetchPreparedPageRequest prepared;
    FetchRequestValidationError validation_error;
    if (!fetch_prepare_page_request_context(
            &authority, document_url, NULL, session, NULL,
            session->content_blocker, &transport, &prepared,
            &validation_error))
        return 0;

    const FetchRequest *authorized = fetch_prepared_page_request(&prepared);
    if (authorized == NULL) return 0;
    FetchRequest stream_request = *authorized;
    /* Keep the range field owned by this stack frame until enqueue copies the
       request. The worker receives the prepared authority and same-origin
       redirect restriction, but no browser-thread pointers. */
    stream_request.extra_headers = range_header;
    stream_request.redirect_url_validator = rv_hls_range_redirect_supported;
    stream_request.redirect_same_origin_only = true;
    stream_request.page_context = NULL;
    stream_request.content_security_policy = NULL;
    stream_request.content_blocker = NULL;
    stream_request.cookie_session = NULL;
    stream_request.cookie_context = NULL;
    stream_request.prepared_page_version = 0;

    return fetch_background_transport_enqueue_media_stream_sized_diagnosed(
        resource_url, &stream_request, maximum_response_bytes, 30000,
        publication_bytes, status);
}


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
