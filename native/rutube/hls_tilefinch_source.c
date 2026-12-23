#include "hls_tilefinch_source.h"

#include "tilefinch/fetch.h"

#include <string.h>

static bool rv_hls_tilefinch_cancelled(const RvHlsTilefinchSource *source)
{
    return source == NULL
        || __atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0;
}

static RvHlsTilefinchRequestSlot *rv_hls_tilefinch_claim_slot(
    RvHlsTilefinchSource *source)
{
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        unsigned expected = 0;
        if (__atomic_compare_exchange_n(
                &source->requests[i].state, &expected, 1u, false,
                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            __atomic_store_n(&source->requests[i].request_id, 0,
                             __ATOMIC_RELEASE);
            return &source->requests[i];
        }
    }
    return NULL;
}

static void rv_hls_tilefinch_release_slot(RvHlsTilefinchRequestSlot *slot)
{
    if (slot == NULL) return;
    __atomic_store_n(&slot->request_id, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&slot->state, 0u, __ATOMIC_RELEASE);
}

bool rv_hls_tilefinch_source_init(
    RvHlsTilefinchSource *source, Budget *budget,
    struct BrowserSession *session, struct ContentBlocker *content_blocker,
    const char *user_agent, const char *document_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials)
{
    if (source == NULL || budget == NULL || session == NULL
        || user_agent == NULL || document_url == NULL)
        return false;
    memset(source, 0, sizeof(*source));
    source->budget = budget;
    source->session = session;
    source->content_blocker = content_blocker;
    source->user_agent = user_agent;
    source->document_url = document_url;
    source->mode = mode;
    source->credentials = credentials;
    return true;
}

bool rv_hls_tilefinch_source_read_resource(
    void *opaque, const char *url, uint64_t resource_offset,
    void *destination, size_t length)
{
    RvHlsTilefinchSource *source = opaque;
    if (source == NULL || url == NULL || destination == NULL)
        return false;
    if (length == 0) return true;

    size_t copied = 0;
    while (copied < length) {
        if (rv_hls_tilefinch_cancelled(source)
            || (uint64_t)copied > UINT64_MAX - resource_offset)
            return false;

        size_t request_length = length - copied;
        if (request_length > RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES)
            request_length = RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES;

        RvHlsTilefinchRequestSlot *slot = NULL;
        while (slot == NULL && !rv_hls_tilefinch_cancelled(source)) {
            slot = rv_hls_tilefinch_claim_slot(source);
            if (slot == NULL) fetch_background_transport_wait(1);
        }
        if (slot == NULL) return false;

        FetchBackgroundEnqueueStatus enqueue_status =
            FETCH_BACKGROUND_ENQUEUE_UNAVAILABLE;
        uint64_t id = rv_hls_tilefinch_enqueue_range(
            source->budget, source->session, source->content_blocker,
            source->user_agent, source->document_url, url,
            source->mode, source->credentials,
            resource_offset + copied, request_length,
            request_length, RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES,
            &enqueue_status);
        if (id == 0) {
            rv_hls_tilefinch_release_slot(slot);
            if (enqueue_status == FETCH_BACKGROUND_ENQUEUE_SATURATED
                || enqueue_status == FETCH_BACKGROUND_ENQUEUE_ADMISSION_CLOSED) {
                fetch_background_transport_wait(2);
                continue;
            }
            return false;
        }

        __atomic_store_n(&slot->request_id, id, __ATOMIC_RELEASE);
        __atomic_store_n(&slot->state, 2u, __ATOMIC_RELEASE);
        if (rv_hls_tilefinch_cancelled(source)) {
            (void)fetch_background_transport_cancel(
                id, "HLS virtual source cancelled");
            rv_hls_tilefinch_release_slot(slot);
            return false;
        }

        RvHlsRangeTransfer transfer;
        bool transfer_ok = rv_hls_range_transfer_init(
            &transfer, resource_offset + copied, request_length,
            request_length);
        unsigned char scratch[RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES];
        FetchBackgroundMediaResponse response = {0};
        bool complete = false;
        if (transfer_ok) {
            while (!rv_hls_tilefinch_cancelled(source)) {
                size_t received = 0;
                RvHlsTilefinchRangePoll result =
                    rv_hls_tilefinch_range_poll(
                        id, &transfer, (unsigned char *)destination + copied,
                        request_length, scratch, sizeof(scratch),
                        &received, &response);
                if (result == RV_HLS_TILEFINCH_RANGE_COMPLETE) {
                    complete = true;
                    break;
                }
                if (result == RV_HLS_TILEFINCH_RANGE_ERROR) break;
                if (result == RV_HLS_TILEFINCH_RANGE_WAIT)
                    fetch_background_transport_wait(2);
            }
        }

        if (!complete && rv_hls_tilefinch_cancelled(source))
            (void)fetch_background_transport_cancel(
                id, "HLS virtual source cancelled");
        rv_hls_tilefinch_release_slot(slot);
        if (!complete) return false;
        copied += request_length;
    }
    return true;
}

void rv_hls_tilefinch_source_cancel(void *opaque)
{
    RvHlsTilefinchSource *source = opaque;
    if (source == NULL) return;
    __atomic_store_n(&source->cancelled, 1, __ATOMIC_RELEASE);
    for (size_t i = 0; i < RV_HLS_TILEFINCH_SOURCE_REQUESTS; i++) {
        uint64_t id = __atomic_load_n(
            &source->requests[i].request_id, __ATOMIC_ACQUIRE);
        if (id != 0)
            (void)fetch_background_transport_cancel(
                id, "HLS virtual source cancelled");
    }
}
