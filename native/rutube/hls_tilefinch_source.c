#include "hls_tilefinch_source.h"

#include "hls_manifest.h"
#include "hls_range_request.h"
#include "tilefinch/fetch.h"
#include "tilefinch/user_agent.h"
#include "tilefinch/url.h"

#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

#define RV_HLS_PLAYLIST_TIMEOUT_US UINT64_C(35000000)
#define RV_HLS_RANGE_TIMEOUT_US UINT64_C(5000000)
#define RV_HLS_LAYOUT_TIMEOUT_US UINT64_C(20000000)
#define RV_HLS_VARIANT_MAX_BANDWIDTH 1800000u

typedef struct {
    char url[RV_HLS_URL_CAPACITY];
    uint32_t bandwidth;
    unsigned width;
    unsigned height;
    bool selected;
} RvHlsVariantChoice;

typedef struct {
    Budget *budget;
    BrowserSession *session;
    const char *user_agent;
    const char *document_url;
    TilefinchRequestMode mode;
    TilefinchCredentialsMode credentials;
} RvHlsFetchContext;

typedef struct {
    RvHlsFetchContext *fetch;
    RvHlsByteLayout *layout;
    uint64_t duration_ms;
    uint64_t deadline_us;
    bool unsupported_discontinuity;
    char error[128];
} RvHlsLayoutBuilder;

static void rv_hls_error(char *out, size_t size, const char *message)
{
    if (out != NULL && size != 0)
        snprintf(out, size, "%s", message != NULL ? message : "HLS error");
}

static bool rv_hls_range_redirect_supported(const char *value)
{
    TilefinchUrl url;
    return tilefinch_url_parse(value, &url)
        && (url.scheme == TILEFINCH_URL_SCHEME_HTTP
            || url.scheme == TILEFINCH_URL_SCHEME_HTTPS);
}

static bool rv_hls_prepare_request(
    RvHlsFetchContext *context, const char *url,
    const FetchRequest *transport, FetchRequest *stream_request,
    FetchPreparedPageRequest *prepared)
{
    if (context == NULL || context->session == NULL || url == NULL
        || transport == NULL || stream_request == NULL || prepared == NULL)
        return false;
    TilefinchRequestContext authority = {
        .target_url = url,
        .initiator_url = context->document_url,
        .top_level_url = context->document_url,
        .method = "GET",
        .mode = context->mode,
        .credentials = context->credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    FetchRequestValidationError validation_error;
    if (!fetch_prepare_page_request_context(
            &authority, context->document_url, NULL, context->session, NULL,
            context->session->content_blocker, transport, prepared,
            &validation_error))
        return false;
    const FetchRequest *authorized = fetch_prepared_page_request(prepared);
    if (authorized == NULL) return false;
    *stream_request = *authorized;
    stream_request->redirect_url_validator = rv_hls_range_redirect_supported;
    stream_request->redirect_same_origin_only = true;
    stream_request->page_context = NULL;
    stream_request->content_security_policy = NULL;
    stream_request->content_blocker = NULL;
    stream_request->cookie_session = NULL;
    stream_request->cookie_context = NULL;
    stream_request->prepared_page_version = 0;
    return true;
}

static bool rv_hls_response_admitted(
    RvHlsFetchContext *context, const char *url,
    const FetchResult *response)
{
    if (context == NULL || response == NULL) return false;
    TilefinchRequestContext authority = {
        .target_url = url,
        .initiator_url = context->document_url,
        .top_level_url = context->document_url,
        .method = "GET",
        .mode = context->mode,
        .credentials = context->credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    TilefinchResourceGrant grant;
    TilefinchResourceDeniedReason denied;
    return response->status_code >= 200 && response->status_code < 300
        && fetch_resource_grant_create(
            response, &authority,
            context->mode == TILEFINCH_REQUEST_MODE_CORS,
            true, false, &grant, &denied);
}

static void rv_hls_apply_response_cookies(
    RvHlsFetchContext *context, const char *url, FetchResult *response)
{
    if (context == NULL || context->session == NULL || response == NULL)
        return;
    TilefinchRequestContext cookie_context = {
        .target_url = url,
        .initiator_url = context->document_url,
        .top_level_url = context->document_url,
        .method = "GET",
        .mode = context->mode,
        .credentials = context->credentials,
        .destination = TILEFINCH_DESTINATION_MEDIA
    };
    for (size_t i = 0; i < response->set_cookie_count; i++) {
        cookie_context.target_url = fetch_set_cookie_url(
            response, i, response->effective_url);
        (void) browser_session_cookie_set_http_context(
            context->session, &cookie_context, response->set_cookies[i]);
    }
}

static bool rv_hls_playlist_fetch(
    RvHlsFetchContext *context, const char *url,
    char *destination, size_t capacity, size_t *body_length,
    char *error, size_t error_size)
{
    if (body_length != NULL) *body_length = 0;
    if (error != NULL && error_size != 0) error[0] = '\0';
    if (context == NULL || destination == NULL || capacity == 0
        || body_length == NULL)
        return false;

    FetchRequest transport = {
        .allow_http_errors = true,
        .accept = "application/vnd.apple.mpegurl,application/x-mpegURL,text/plain;q=0.9,*/*;q=0.5",
        .user_agent = context->user_agent,
        .connect_timeout_ms = 3000,
        .redirect_same_origin_only = true
    };
    FetchPreparedPageRequest prepared;
    FetchRequest stream_request;
    if (!rv_hls_prepare_request(context, url, &transport,
                                &stream_request, &prepared)) {
        rv_hls_error(error, error_size, "HLS request rejected by request policy");
        return false;
    }

    FetchBackgroundEnqueueStatus enqueue_status =
        FETCH_BACKGROUND_ENQUEUE_UNAVAILABLE;
    uint64_t id =
        fetch_background_transport_enqueue_media_stream_sized_diagnosed(
            url, &stream_request, capacity, 30000, 8192, &enqueue_status);
    if (id == 0) {
        if (error != NULL && error_size != 0)
            snprintf(error, error_size,
                     "HLS transport enqueue failed (status=%d)",
                     (int) enqueue_status);
        return false;
    }

    uint64_t started = sceKernelGetSystemTimeWide();
    size_t used = 0;
    bool headers_seen = false;
    bool ok = false;

    for (;;) {
        FetchBackgroundProgress progress = {0};
        if (!fetch_background_transport_progress(id, &progress))
            break;

        if (!headers_seen) {
            FetchResult *headers = fetch_result_create(context->budget);
            if (headers == NULL) break;
            bool available =
                fetch_background_transport_take_headers(id, headers);
            if (available) {
                headers_seen = true;
                bool admitted = rv_hls_response_admitted(
                    context, url, headers);
                if (!admitted && error != NULL && error_size != 0)
                    snprintf(error, error_size,
                             "HLS response rejected (HTTP %ld)",
                             headers->status_code);
                fetch_result_free(headers);
                if (!admitted) break;
            } else {
                fetch_result_free(headers);
                if (progress.complete) break;
            }
        }

        if (used == capacity && progress.available_body_bytes != 0)
            break;
        if (headers_seen && used < capacity) {
            size_t received = 0;
            if (fetch_background_transport_take_chunk(
                    id, (unsigned char *) destination + used,
                    capacity - used, &received)) {
                if (received == 0 || received > capacity - used)
                    break;
                used += received;
            }
        }

        if (progress.complete) {
            FetchResult *result = fetch_result_create(context->budget);
            if (result == NULL) break;
            bool success = headers_seen
                && fetch_background_transport_take_fetch_result_consumed(
                    id, context->budget, result, used);
            ok = success && result->status_code >= 200
                && result->status_code < 300
                && result->received_body_bytes == used && used >= 7
                && result->error[0] == '\0'
                && memcmp(destination, "#EXTM3U", 7) == 0;
            if (!ok) {
                if (success && error != NULL && error_size != 0)
                    snprintf(error, error_size,
                             "HLS fetch failed (HTTP %ld, transport=%ld, timeout=%d): %.96s",
                             result->status_code, result->transport_code,
                             result->timed_out ? 1 : 0,
                             result->error[0] ? result->error : "invalid or incomplete playlist body");
                else if (!success)
                    rv_hls_error(error, error_size,
                                 "HLS transport result could not be collected");
            }
            if (success) rv_hls_apply_response_cookies(context, url, result);
            fetch_result_free(result);
            break;
        }

        if (sceKernelGetSystemTimeWide() - started
            > RV_HLS_PLAYLIST_TIMEOUT_US)
            break;
        fetch_background_transport_wait(1);
        fetch_background_transport_cooperate(sceKernelGetSystemTimeWide());
    }

    if (!ok) {
        if (error == NULL || error_size == 0 || error[0] == '\0')
            rv_hls_error(error, error_size,
                         "HLS playlist request timed out or stalled");
        (void) fetch_background_transport_cancel(
            id, "RuTube HLS playlist fetch failed");
    } else
        *body_length = used;
    return ok;
}

static bool rv_hls_range_probe(
    RvHlsFetchContext *context, const char *url, uint64_t deadline_us,
    uint64_t *resource_length)
{
    if (resource_length != NULL) *resource_length = 0;
    if (context == NULL || url == NULL || resource_length == NULL)
        return false;

    FetchBackgroundEnqueueStatus status =
        FETCH_BACKGROUND_ENQUEUE_UNAVAILABLE;
    uint64_t id = rv_hls_tilefinch_enqueue_range(
        context->budget, context->session, context->session->content_blocker,
        context->user_agent, context->document_url, url,
        context->mode, context->credentials, 0, 1, 1, 1, &status);
    if (id == 0) return false;

    RvHlsRangeTransfer transfer;
    unsigned char byte = 0;
    unsigned char scratch[1];
    RvHlsTilefinchAuthority authority = {
        .budget = context->budget,
        .session = context->session,
        .document_url = context->document_url,
        .resource_url = url,
        .mode = context->mode,
        .credentials = context->credentials
    };
    uint64_t started = sceKernelGetSystemTimeWide();
    if (!rv_hls_range_transfer_init(&transfer, 0, 1, 1)) {
        (void) fetch_background_transport_cancel(id, "invalid HLS probe");
        return false;
    }

    bool complete = false;
    while (sceKernelGetSystemTimeWide() - started
               <= RV_HLS_RANGE_TIMEOUT_US
           && sceKernelGetSystemTimeWide() <= deadline_us) {
        size_t received = 0;
        RvHlsTilefinchRangePoll poll = rv_hls_tilefinch_range_poll(
            id, &authority, &transfer, &byte, sizeof(byte),
            scratch, sizeof(scratch), &received);
        if (poll == RV_HLS_TILEFINCH_RANGE_COMPLETE) {
            complete = true;
            break;
        }
        if (poll == RV_HLS_TILEFINCH_RANGE_ERROR)
            break;
        fetch_background_transport_wait(1);
        fetch_background_transport_cooperate(sceKernelGetSystemTimeWide());
    }
    if (!complete) {
        (void) fetch_background_transport_cancel(id, "HLS resource probe failed");
        return false;
    }
    if (transfer.resource_length == 0)
        return false;
    *resource_length = transfer.resource_length;
    return true;
}

static bool rv_hls_resource_length(
    RvHlsLayoutBuilder *builder, const char *url, uint64_t *length)
{
    for (size_t i = 0; i < builder->layout->count; i++) {
        const RvHlsByteSpan *span = &builder->layout->spans[i];
        if (strcmp(span->url, url) == 0 && span->resource_length != 0) {
            *length = span->resource_length;
            return true;
        }
    }
    if (sceKernelGetSystemTimeWide() > builder->deadline_us) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS preparation time limit reached at entry %u",
                 (unsigned) builder->layout->count + 1u);
        return false;
    }
    return rv_hls_range_probe(builder->fetch, url,
                              builder->deadline_us, length);
}

static bool rv_hls_layout_append(
    RvHlsLayoutBuilder *builder, const char *url,
    uint64_t range_length, uint64_t range_offset, bool has_range)
{
    if (builder == NULL || builder->layout == NULL || url == NULL)
        return false;
    if (builder->layout->count >= RV_HLS_BYTE_LAYOUT_MAX_ENTRIES) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS playlist exceeds %u media entries",
                 (unsigned) RV_HLS_BYTE_LAYOUT_MAX_ENTRIES);
        return false;
    }

    uint64_t resource_length = 0;
    if (!rv_hls_resource_length(builder, url, &resource_length)) {
        if (builder->error[0] == '\0')
            snprintf(builder->error, sizeof(builder->error),
                     "could not determine HLS resource length at entry %u",
                     (unsigned) builder->layout->count + 1u);
        return false;
    }
    uint64_t offset = has_range ? range_offset : 0;
    uint64_t length = has_range ? range_length : resource_length;
    if (offset > resource_length || length == 0
        || length > resource_length - offset) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS byte range outside resource (offset=%llu length=%llu size=%llu)",
                 (unsigned long long) offset,
                 (unsigned long long) length,
                 (unsigned long long) resource_length);
        return false;
    }
    if (!rv_hls_byte_layout_append(builder->layout, url,
                                   resource_length, offset, length)) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS byte layout rejected resource (URL or capacity limit)");
        return false;
    }
    return true;
}

static bool rv_hls_master_has_external_audio(
    const char *playlist, size_t length)
{
    size_t offset = 0;
    while (offset < length) {
        size_t end = offset;
        while (end < length && playlist[end] != '\n' && playlist[end] != '\r')
            end++;
        size_t line_length = end - offset;
        if (line_length >= 14
            && memcmp(playlist + offset, "#EXT-X-MEDIA:", 13) == 0) {
            char line[RV_HLS_URL_CAPACITY];
            if (line_length >= sizeof(line)) return true;
            memcpy(line, playlist + offset, line_length);
            line[line_length] = '\0';
            bool audio = strstr(line, "TYPE=AUDIO") != NULL
                || strstr(line, "TYPE=\"AUDIO\"") != NULL;
            if (audio && strstr(line, "URI=") != NULL)
                return true;
        }
        offset = end;
        while (offset < length
               && (playlist[offset] == '\n' || playlist[offset] == '\r'))
            offset++;
    }
    return false;
}

static bool rv_hls_variant_callback(
    void *opaque, const char *url, uint32_t bandwidth,
    uint32_t average_bandwidth, unsigned width, unsigned height,
    const char *codecs)
{
    (void) average_bandwidth;
    RvHlsVariantChoice *choice = opaque;
    bool h264 = codecs == NULL || codecs[0] == '\0'
        || strstr(codecs, "avc1") != NULL
        || strstr(codecs, "avc3") != NULL;
    if (!h264) return true;

    uint32_t rate = bandwidth == 0 ? UINT32_MAX : bandwidth;
    bool fits = (width == 0 || width <= 480)
        && (height == 0 || height <= 360)
        && rate <= RV_HLS_VARIANT_MAX_BANDWIDTH;
    bool current_fits = choice->selected
        && (choice->width == 0 || choice->width <= 480)
        && (choice->height == 0 || choice->height <= 360)
        && choice->bandwidth <= RV_HLS_VARIANT_MAX_BANDWIDTH;

    if (!choice->selected
        || (fits && (!current_fits || rate > choice->bandwidth))
        || (!fits && !current_fits && rate < choice->bandwidth)) {
        snprintf(choice->url, sizeof(choice->url), "%s", url);
        choice->bandwidth = rate;
        choice->width = width;
        choice->height = height;
        choice->selected = true;
    }
    return true;
}

static bool rv_hls_map_callback(
    void *opaque, const char *url, uint64_t range_length,
    uint64_t range_offset, bool has_range)
{
    return rv_hls_layout_append(
        opaque, url, range_length, range_offset, has_range);
}

static bool rv_hls_segment_callback(
    void *opaque, const char *url, uint64_t sequence,
    uint32_t duration_ms, uint64_t range_length, uint64_t range_offset,
    bool has_range, bool discontinuity)
{
    (void) sequence;
    RvHlsLayoutBuilder *builder = opaque;
    if (discontinuity) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS discontinuities are not supported yet");
        builder->unsupported_discontinuity = true;
        return false;
    }
    if (!rv_hls_layout_append(
            builder, url, range_length, range_offset, has_range))
        return false;
    if (duration_ms > UINT64_MAX - builder->duration_ms) {
        snprintf(builder->error, sizeof(builder->error),
                 "HLS duration overflow");
        return false;
    }
    builder->duration_ms += duration_ms;
    return true;
}

bool rv_hls_tilefinch_open_vod(
    Budget *budget, BrowserSession *session, const char *user_agent,
    const char *document_url, const char *playlist_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials,
    RvHlsByteLayout *layout, int64_t *duration_ms,
    char *error, size_t error_size)
{
    if (layout != NULL) rv_hls_byte_layout_init(layout);
    if (duration_ms != NULL) *duration_ms = 0;
    if (error != NULL && error_size != 0) error[0] = '\0';
    if (budget == NULL || session == NULL || user_agent == NULL
        || document_url == NULL || playlist_url == NULL || layout == NULL
        || duration_ms == NULL
        || strlen(document_url) >= RV_HLS_URL_CAPACITY
        || strlen(playlist_url) >= RV_HLS_URL_CAPACITY) {
        rv_hls_error(error, error_size, "invalid HLS open arguments");
        return false;
    }

    RvHlsFetchContext fetch = {
        .budget = budget, .session = session, .user_agent = user_agent,
        .document_url = document_url, .mode = mode, .credentials = credentials
    };
    char *playlist = budget_malloc_category(
        budget, BUDGET_CATEGORY_RESOURCE, RV_HLS_TILEFINCH_PLAYLIST_LIMIT);
    if (playlist == NULL) {
        rv_hls_error(error, error_size, "not enough memory for HLS playlist");
        return false;
    }

    char active_url[RV_HLS_URL_CAPACITY];
    snprintf(active_url, sizeof(active_url), "%s", playlist_url);
    bool ok = false;
    size_t playlist_length = 0;
    RvHlsManifestInfo info = {0};
    RvHlsVariantChoice variant = {0};
    RvHlsManifestCallbacks master_callbacks = {
        .variant = rv_hls_variant_callback
    };

    int parsed = -1;
    for (unsigned depth = 0; depth < 3; depth++) {
        if (!rv_hls_playlist_fetch(
                &fetch, active_url, playlist,
                RV_HLS_TILEFINCH_PLAYLIST_LIMIT, &playlist_length,
                error, error_size)) {
            goto done;
        }
        memset(&info, 0, sizeof(info));
        memset(&variant, 0, sizeof(variant));
        parsed = rv_hls_manifest_parse(
            playlist, playlist_length, active_url,
            &master_callbacks, &variant, &info, error, error_size);
        if (parsed < 0) goto done;
        if (info.kind != RV_HLS_PLAYLIST_MASTER) break;
        if (rv_hls_master_has_external_audio(playlist, playlist_length)) {
            rv_hls_error(error, error_size,
                         "separate HLS audio renditions are not supported");
            goto done;
        }
        if (!variant.selected || variant.url[0] == '\0') {
            rv_hls_error(error, error_size, "no PSP-compatible HLS variant");
            goto done;
        }
        snprintf(active_url, sizeof(active_url), "%s", variant.url);
        if (depth == 2) {
            rv_hls_error(error, error_size, "HLS master nesting is too deep");
            goto done;
        }
    }

    if (info.kind != RV_HLS_PLAYLIST_MEDIA) {
        rv_hls_error(error, error_size, "HLS media playlist not found");
        goto done;
    }

    rv_hls_byte_layout_init(layout);
    RvHlsLayoutBuilder builder = {
        .fetch = &fetch, .layout = layout,
        .deadline_us = sceKernelGetSystemTimeWide()
                     + RV_HLS_LAYOUT_TIMEOUT_US
    };
    RvHlsManifestCallbacks media_callbacks = {
        .map = rv_hls_map_callback,
        .segment = rv_hls_segment_callback
    };
    parsed = rv_hls_manifest_parse(
        playlist, playlist_length, active_url, &media_callbacks,
        &builder, &info, error, error_size);
    if (parsed < 0 || builder.unsupported_discontinuity
        || info.kind != RV_HLS_PLAYLIST_MEDIA || info.segments == 0
        || !info.end_list || builder.duration_ms == 0
        || builder.duration_ms > INT64_MAX
        || !rv_hls_byte_layout_is_valid(layout)
        || layout->size == 0 || layout->size > INT64_MAX) {
        if (builder.error[0] != '\0')
            rv_hls_error(error, error_size, builder.error);
        else if (error == NULL || error_size == 0 || error[0] == '\0')
            rv_hls_error(error, error_size,
                         "invalid or live HLS media playlist");
        goto done;
    }

    *duration_ms = (int64_t) builder.duration_ms;
    ok = true;

done:
    budget_free(budget, playlist);
    if (!ok) rv_hls_byte_layout_init(layout);
    return ok;
}

bool rv_hls_tilefinch_source_init(
    RvHlsTilefinchSource *source, Budget *budget, BrowserSession *session,
    const char *user_agent, const char *document_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials)
{
    if (source == NULL || budget == NULL || session == NULL
        || user_agent == NULL || document_url == NULL
        || strlen(document_url) >= sizeof(source->document_url))
        return false;
    memset(source, 0, sizeof(*source));
    source->budget = budget;
    source->session = session;
    source->user_agent = user_agent;
    memcpy(source->document_url, document_url, strlen(document_url) + 1);
    source->mode = mode;
    source->credentials = credentials;
    return true;
}

static RvHlsTilefinchRead *rv_hls_read_claim(RvHlsTilefinchSource *source)
{
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        unsigned expected = RV_HLS_READ_FREE;
        if (__atomic_compare_exchange_n(
                &source->reads[i].state, &expected, RV_HLS_READ_FILLING,
                false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            return &source->reads[i];
    }
    return NULL;
}

static uint64_t rv_hls_read_request_id(const RvHlsTilefinchRead *read)
{
    int interrupt_state = sceKernelCpuSuspendIntr();
    uint64_t id = read->request_id;
    sceKernelCpuResumeIntr(interrupt_state);
    return id;
}

static void rv_hls_read_set_request_id(
    RvHlsTilefinchRead *read, uint64_t request_id)
{
    int interrupt_state = sceKernelCpuSuspendIntr();
    read->request_id = request_id;
    sceKernelCpuResumeIntr(interrupt_state);
}

static void rv_hls_read_release(RvHlsTilefinchRead *read)
{
    rv_hls_read_set_request_id(read, 0);
    read->destination = NULL;
    read->length = 0;
    read->url[0] = '\0';
    __atomic_store_n(&read->state, RV_HLS_READ_FREE, __ATOMIC_RELEASE);
}

bool rv_hls_tilefinch_source_read_resource(
    void *opaque, const char *url, uint64_t resource_offset,
    uint64_t resource_length, void *destination, size_t length)
{
    RvHlsTilefinchSource *source = opaque;
    if (source == NULL || url == NULL || (length != 0 && destination == NULL)
        || strlen(url) >= RV_HLS_BYTE_LAYOUT_URL_CAPACITY)
        return false;
    if (length == 0) return true;

    size_t copied = 0;
    while (copied < length) {
        if (__atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0
            || __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) != 0
            || (uint64_t) copied > UINT64_MAX - resource_offset)
            return false;
        size_t amount = length - copied;
        if (amount > RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES)
            amount = RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES;

        RvHlsTilefinchRead *read = NULL;
        while (read == NULL
               && __atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) == 0
               && __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) == 0) {
            read = rv_hls_read_claim(source);
            if (read == NULL) sceKernelDelayThread(1000);
        }
        if (read == NULL) return false;

        memcpy(read->url, url, strlen(url) + 1);
        read->offset = resource_offset + copied;
        read->resource_length = resource_length;
        read->length = amount;
        read->destination = (unsigned char *) destination + copied;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        if (__atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0
            || __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) != 0) {
            __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                             __ATOMIC_RELEASE);
        } else {
            __atomic_store_n(&read->state, RV_HLS_READ_QUEUED,
                             __ATOMIC_RELEASE);
        }

        unsigned state;
        do {
            state = __atomic_load_n(&read->state, __ATOMIC_ACQUIRE);
            if (state == RV_HLS_READ_FAILED) {
                rv_hls_read_release(read);
                return false;
            }
            if (state != RV_HLS_READ_DONE) sceKernelDelayThread(1000);
        } while (state != RV_HLS_READ_DONE);

        rv_hls_read_release(read);
        copied += amount;
    }
    return true;
}

void rv_hls_tilefinch_source_pump(RvHlsTilefinchSource *source)
{
    if (source == NULL) return;
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        RvHlsTilefinchRead *read = &source->reads[i];
        unsigned state = __atomic_load_n(&read->state, __ATOMIC_ACQUIRE);
        if (state == RV_HLS_READ_QUEUED) {
            if (__atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0
                || __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) != 0) {
                __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                                 __ATOMIC_RELEASE);
                continue;
            }
            if (!rv_hls_range_transfer_init(
                    &read->transfer, read->offset, read->length,
                    read->length)) {
                __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                                 __ATOMIC_RELEASE);
                continue;
            }
            FetchBackgroundEnqueueStatus status =
                FETCH_BACKGROUND_ENQUEUE_UNAVAILABLE;
            uint64_t id = rv_hls_tilefinch_enqueue_range(
                source->budget, source->session,
                source->session->content_blocker, source->user_agent,
                source->document_url, read->url, source->mode,
                source->credentials, read->offset, read->length,
                read->length, RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES, &status);
            if (id == 0) {
                if (status == FETCH_BACKGROUND_ENQUEUE_SATURATED
                    || status == FETCH_BACKGROUND_ENQUEUE_ADMISSION_CLOSED)
                    continue;
                __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                                 __ATOMIC_RELEASE);
                continue;
            }
            rv_hls_read_set_request_id(read, id);
            unsigned queued = RV_HLS_READ_QUEUED;
            if (!__atomic_compare_exchange_n(
                    &read->state, &queued, RV_HLS_READ_ACTIVE, false,
                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                (void) fetch_background_transport_cancel(
                    id, "HLS read cancelled during admission");
                continue;
            }
            state = RV_HLS_READ_ACTIVE;
        }

        if (state == RV_HLS_READ_ACTIVE) {
            uint64_t id = rv_hls_read_request_id(read);
            if (id == 0
                || __atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0
                || __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) != 0) {
                if (id != 0)
                    (void) fetch_background_transport_cancel(
                        id, "HLS byte source interrupted");
                __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                                 __ATOMIC_RELEASE);
                continue;
            }
            size_t received = 0;
            RvHlsTilefinchAuthority authority = {
                .budget = source->budget,
                .session = source->session,
                .document_url = source->document_url,
                .resource_url = read->url,
                .expected_resource_length = read->resource_length,
                .mode = source->mode,
                .credentials = source->credentials
            };
            RvHlsTilefinchRangePoll poll = rv_hls_tilefinch_range_poll(
                id, &authority, &read->transfer, read->destination,
                read->length, read->scratch, sizeof(read->scratch), &received);
            if (poll == RV_HLS_TILEFINCH_RANGE_COMPLETE) {
                unsigned completed_state =
                    (__atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0
                     || __atomic_load_n(&source->interrupted, __ATOMIC_ACQUIRE) != 0)
                    ? RV_HLS_READ_FAILED : RV_HLS_READ_DONE;
                unsigned active = RV_HLS_READ_ACTIVE;
                (void) __atomic_compare_exchange_n(
                    &read->state, &active, completed_state, false,
                    __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
            } else if (poll == RV_HLS_TILEFINCH_RANGE_ERROR) {
                (void) fetch_background_transport_cancel(
                    id, "HLS byte range read failed");
                __atomic_store_n(&read->state, RV_HLS_READ_FAILED,
                                 __ATOMIC_RELEASE);
            }
        }
    }
}

void rv_hls_tilefinch_source_cancel(void *opaque)
{
    RvHlsTilefinchSource *source = opaque;
    if (source == NULL) return;
    __atomic_store_n(&source->cancelled, 1, __ATOMIC_RELEASE);
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        RvHlsTilefinchRead *read = &source->reads[i];
        uint64_t id = rv_hls_read_request_id(read);
        if (id != 0)
            (void) fetch_background_transport_cancel(
                id, "HLS byte source cancelled");
        /* The main-thread pump owns slot retirement; waking a blocked
           reader here could let it reuse the slot while the pump is polling. */
    }
}

void rv_hls_tilefinch_source_interrupt(void *opaque, int interrupted)
{
    RvHlsTilefinchSource *source = opaque;
    if (source == NULL) return;
    __atomic_store_n(&source->interrupted, interrupted != 0,
                     __ATOMIC_RELEASE);
    if (!interrupted) return;
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        RvHlsTilefinchRead *read = &source->reads[i];
        uint64_t id = rv_hls_read_request_id(read);
        if (id != 0)
            (void) fetch_background_transport_cancel(
                id, "HLS byte source seek interrupt");
        /* The main-thread pump retires interrupted slots after its current
           transport operation has returned. */
    }
}
