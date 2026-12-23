#ifndef RV_HLS_TILEFINCH_SOURCE_H
#define RV_HLS_TILEFINCH_SOURCE_H

#include "hls_range_tilefinch.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RV_HLS_TILEFINCH_SOURCE_REQUESTS 4u
#define RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES (48u * 1024u)
#define RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES (8u * 1024u)

typedef struct {
    volatile unsigned state;
    volatile uint64_t request_id;
} RvHlsTilefinchRequestSlot;

typedef struct {
    Budget *budget;
    struct BrowserSession *session;
    struct ContentBlocker *content_blocker;
    const char *user_agent;
    const char *document_url;
    TilefinchRequestMode mode;
    TilefinchCredentialsMode credentials;
    volatile int cancelled;
    RvHlsTilefinchRequestSlot requests[RV_HLS_TILEFINCH_SOURCE_REQUESTS];
} RvHlsTilefinchSource;

bool rv_hls_tilefinch_source_init(
    RvHlsTilefinchSource *source, Budget *budget,
    struct BrowserSession *session, struct ContentBlocker *content_blocker,
    const char *user_agent, const char *document_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials);

/* Compatible with RvHlsByteSource.read_resource and .cancel. */
bool rv_hls_tilefinch_source_read_resource(
    void *opaque, const char *url, uint64_t resource_offset,
    void *destination, size_t length);
void rv_hls_tilefinch_source_cancel(void *opaque);

#endif
