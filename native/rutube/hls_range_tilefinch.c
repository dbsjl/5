#include "hls_range_tilefinch.h"
#include "hls_range_request.h"

#include "hls_http_range.h"
#include "tilefinch/url.h"
#include "tilefinch/session.h"

#include <string.h>

static bool rv_hls_range_redirect_supported(const char *value)
{
    TilefinchUrl url;
    return tilefinch_url_parse(value, &url)
        && (url.scheme == TILEFINCH_URL_SCHEME_HTTP
            || url.scheme == TILEFINCH_URL_SCHEME_HTTPS);
}

uint64_t rv_hls_tilefinch_enqueue_range(
    Budget *budget, struct BrowserSession *session,
    struct ContentBlocker *content_blocker, const char *user_agent,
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
        .user_agent = user_agent,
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
    FetchPreparedPageRequest *prepared = budget_malloc_category(
        budget, BUDGET_CATEGORY_NAVIGATION, sizeof(*prepared));
    if (prepared == NULL) return 0;
    FetchRequestValidationError validation_error;
    if (!fetch_prepare_page_request_context(
            &authority, document_url, NULL, session, NULL,
            content_blocker, &transport, prepared, &validation_error)) {
        budget_free(budget, prepared);
        return 0;
    }

    const FetchRequest *authorized = fetch_prepared_page_request(prepared);
    if (authorized == NULL) {
        budget_free(budget, prepared);
        return 0;
    }
    FetchRequest stream_request = *authorized;
    /* Keep the range field owned by this stack frame until enqueue copies the
       request. The worker receives the prepared authority and same-origin
       redirect restriction, but no browser-thread pointers. */
    stream_request.extra_headers = range_header;
    stream_request.redirect_url_validator = rv_hls_range_redirect_supported;
    stream_request.redirect_same_origin_only = false;
    stream_request.page_context = NULL;
    stream_request.content_security_policy = NULL;
    stream_request.content_blocker = NULL;
    stream_request.cookie_session = NULL;
    stream_request.cookie_context = NULL;
    stream_request.prepared_page_version = 0;

    uint64_t request_id =
        fetch_background_transport_enqueue_media_stream_sized_diagnosed(
            resource_url, &stream_request, maximum_response_bytes, 30000,
            publication_bytes, status);
    budget_free(budget, prepared);
    return request_id;
}


static bool rv_hls_result_header(
    const FetchResult *result, const char *name,
    char *destination, size_t capacity)
{
    if (result == NULL || name == NULL || destination == NULL
        || capacity == 0)
        return false;
    destination[0] = '\0';
    size_t total = result->response_headers_length;
    if (total == 0) {
        while (total < sizeof(result->response_headers)
               && result->response_headers[total] != '\0')
            total++;
    }
    if (total > sizeof(result->response_headers))
        return false;
    if (total != 0 && result->response_headers[total - 1] == '\0')
        total--;

    size_t name_length = strlen(name);
    const char *cursor = result->response_headers;
    const char *limit = cursor + total;
    bool found = false;
    while (cursor < limit) {
        const char *line_end = memchr(cursor, '\n', (size_t)(limit - cursor));
        if (line_end == NULL) line_end = limit;
        const char *colon = memchr(cursor, ':', (size_t)(line_end - cursor));
        if (colon != NULL && (size_t)(colon - cursor) == name_length) {
            bool matches = true;
            for (size_t i = 0; i < name_length; i++) {
                unsigned char a = (unsigned char) cursor[i];
                unsigned char b = (unsigned char) name[i];
                if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
                if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
                if (a != b) { matches = false; break; }
            }
            if (matches) {
                if (found) return false;
                const char *value = colon + 1;
                while (value < line_end && (*value == ' ' || *value == '\t'))
                    value++;
                const char *value_end = line_end;
                while (value_end > value
                       && (value_end[-1] == '\r' || value_end[-1] == ' '
                           || value_end[-1] == '\t'))
                    value_end--;
                size_t value_length = (size_t)(value_end - value);
                if (value_length == 0 || value_length >= capacity)
                    return false;
                memcpy(destination, value, value_length);
                destination[value_length] = '\0';
                found = true;
            }
        }
        cursor = line_end < limit ? line_end + 1 : limit;
    }
    return found;
}

bool rv_hls_tilefinch_range_accept_headers(
    RvHlsRangeTransfer *transfer,
    const RvHlsTilefinchAuthority *authority,
    const FetchResult *response)
{
    if (transfer == NULL || authority == NULL || response == NULL
        || authority->document_url == NULL || authority->resource_url == NULL)
        return false;

    TilefinchRequestContext request_context = {
        .target_url = authority->resource_url,
        .initiator_url = authority->document_url,
        .top_level_url = authority->document_url,
        .method = "GET",
        .mode = authority->mode,
        .credentials = authority->credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    TilefinchResourceGrant grant;
    TilefinchResourceDeniedReason denied;
    if (response->status_code < 200 || response->status_code >= 300
        || !fetch_resource_grant_create(
            response, &request_context,
            authority->mode == TILEFINCH_REQUEST_MODE_CORS,
            true, false, &grant, &denied))
        return false;

    char content_range[128];
    if (!rv_hls_result_header(
            response, "Content-Range", content_range, sizeof(content_range))
        || !rv_hls_range_transfer_headers(
            transfer, response->status_code, content_range, NULL))
        return false;
    return authority->expected_resource_length == 0
        || transfer->resource_length == authority->expected_resource_length;
}

bool rv_hls_tilefinch_range_append_chunk(
    RvHlsRangeTransfer *transfer, void *destination,
    const unsigned char *chunk, size_t length)
{
    return rv_hls_range_transfer_append(
        transfer, destination, chunk, length);
}

static void rv_hls_range_apply_cookies(
    const RvHlsTilefinchAuthority *authority, FetchResult *result)
{
    if (authority == NULL || authority->session == NULL || result == NULL)
        return;
    TilefinchRequestContext cookie_context = {
        .target_url = authority->resource_url,
        .initiator_url = authority->document_url,
        .top_level_url = authority->document_url,
        .method = "GET",
        .mode = authority->mode,
        .credentials = authority->credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    for (size_t i = 0; i < result->set_cookie_count; i++) {
        cookie_context.target_url = fetch_set_cookie_url(
            result, i, result->effective_url);
        (void) browser_session_cookie_set_http_context(
            authority->session, &cookie_context, result->set_cookies[i]);
    }
}

bool rv_hls_tilefinch_range_complete(
    const RvHlsRangeTransfer *transfer,
    const FetchResult *response, bool transport_success)
{
    if (!transport_success || transfer == NULL || response == NULL
        || response->status_code != 206
        || response->received_body_bytes != transfer->expected
        || !rv_hls_range_transfer_complete(transfer))
        return false;
    char content_range[128];
    uint64_t final_resource_length = 0;
    if (!rv_hls_result_header(
            response, "Content-Range", content_range, sizeof(content_range))
        || !rv_hls_http_range_validate(
            response->status_code, content_range, NULL,
            transfer->offset, transfer->expected, &final_resource_length))
        return false;
    return transfer->resource_length == 0
        || final_resource_length == transfer->resource_length;
}

RvHlsTilefinchRangePoll rv_hls_tilefinch_range_poll(
    uint64_t request_id, const RvHlsTilefinchAuthority *authority,
    RvHlsRangeTransfer *transfer, void *destination,
    size_t destination_capacity, unsigned char *scratch,
    size_t scratch_capacity, size_t *length)
{
    if (length != NULL) *length = 0;
    if (request_id == 0 || authority == NULL || authority->budget == NULL
        || authority->session == NULL || authority->document_url == NULL
        || authority->resource_url == NULL || transfer == NULL
        || destination == NULL || scratch == NULL || scratch_capacity == 0
        || length == NULL || transfer->failed
        || transfer->received > transfer->expected
        || destination_capacity < transfer->expected)
        return RV_HLS_TILEFINCH_RANGE_ERROR;

    FetchBackgroundProgress progress = {0};
    if (!fetch_background_transport_progress(request_id, &progress)) {
        transfer->failed = true;
        return RV_HLS_TILEFINCH_RANGE_ERROR;
    }

    if (!transfer->headers_validated) {
        FetchResult *headers = fetch_result_create(authority->budget);
        if (headers == NULL) {
            transfer->failed = true;
            (void) fetch_background_transport_cancel(
                request_id, "HLS response metadata allocation failed");
            return RV_HLS_TILEFINCH_RANGE_ERROR;
        }
        bool available = fetch_background_transport_take_headers(
            request_id, headers);
        if (!available) {
            fetch_result_free(headers);
            if (progress.complete) {
                transfer->failed = true;
                return RV_HLS_TILEFINCH_RANGE_ERROR;
            }
            return RV_HLS_TILEFINCH_RANGE_WAIT;
        }
        bool admitted = rv_hls_tilefinch_range_accept_headers(
            transfer, authority, headers);
        fetch_result_free(headers);
        if (!admitted) {
            transfer->failed = true;
            (void) fetch_background_transport_cancel(
                request_id, "HLS byte range response authority refused");
            return RV_HLS_TILEFINCH_RANGE_ERROR;
        }
    }

    size_t remaining = transfer->expected - transfer->received;
    size_t capacity = scratch_capacity < remaining
        ? scratch_capacity : remaining;
    if (capacity != 0) {
        size_t chunk_length = 0;
        if (fetch_background_transport_take_chunk(
                request_id, scratch, capacity, &chunk_length)) {
            if (chunk_length == 0 || chunk_length > capacity
                || !rv_hls_tilefinch_range_append_chunk(
                    transfer, destination, scratch, chunk_length)) {
                transfer->failed = true;
                (void) fetch_background_transport_cancel(
                    request_id, "HLS byte range body rejected");
                return RV_HLS_TILEFINCH_RANGE_ERROR;
            }
            *length = chunk_length;
            return RV_HLS_TILEFINCH_RANGE_CHUNK;
        }
    }

    if (!progress.complete)
        return RV_HLS_TILEFINCH_RANGE_WAIT;

    FetchResult *result = fetch_result_create(authority->budget);
    if (result == NULL) {
        transfer->failed = true;
        return RV_HLS_TILEFINCH_RANGE_ERROR;
    }
    bool success = fetch_background_transport_take_fetch_result_consumed(
        request_id, authority->budget, result, transfer->received);
    if (success) rv_hls_range_apply_cookies(authority, result);
    bool complete = rv_hls_tilefinch_range_complete(
        transfer, result, success);
    fetch_result_free(result);
    if (!complete) {
        transfer->failed = true;
        return RV_HLS_TILEFINCH_RANGE_ERROR;
    }
    return RV_HLS_TILEFINCH_RANGE_COMPLETE;
}
