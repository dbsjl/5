#ifndef RV_HLS_TILEFINCH_SOURCE_H
#define RV_HLS_TILEFINCH_SOURCE_H

#include "hls_byte_source.h"
#include "hls_range_tilefinch.h"
#include "tilefinch/session.h"

#define RV_HLS_TILEFINCH_SOURCE_REQUESTS 4u
#define RV_HLS_TILEFINCH_SOURCE_RANGE_BYTES (48u * 1024u)
#define RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES (8u * 1024u)
#define RV_HLS_TILEFINCH_PLAYLIST_LIMIT (256u * 1024u)

typedef enum {
    RV_HLS_READ_FREE = 0,
    RV_HLS_READ_FILLING,
    RV_HLS_READ_QUEUED,
    RV_HLS_READ_ACTIVE,
    RV_HLS_READ_DONE,
    RV_HLS_READ_FAILED
} RvHlsTilefinchReadState;

typedef struct {
    volatile unsigned state;
    volatile uint64_t request_id;
    char url[RV_HLS_BYTE_LAYOUT_URL_CAPACITY];
    uint64_t offset;
    uint64_t resource_length;
    size_t length;
    void *destination;
    RvHlsRangeTransfer transfer;
    unsigned char scratch[RV_HLS_TILEFINCH_SOURCE_CHUNK_BYTES];
} RvHlsTilefinchRead;

typedef struct {
    Budget *budget;
    BrowserSession *session;
    const char *user_agent;
    char document_url[RV_HLS_BYTE_LAYOUT_URL_CAPACITY];
    TilefinchRequestMode mode;
    TilefinchCredentialsMode credentials;
    volatile int cancelled;
    volatile int interrupted;
    RvHlsTilefinchRead reads[RV_HLS_TILEFINCH_SOURCE_REQUESTS];
} RvHlsTilefinchSource;

/* Fetches a finite VOD HLS playlist, selects a PSP-compatible variant and
 * builds a validated virtual byte layout. Live playlists are rejected. */
bool rv_hls_tilefinch_open_vod(
    Budget *budget, BrowserSession *session, const char *user_agent,
    const char *document_url, const char *playlist_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials,
    RvHlsByteLayout *layout, int64_t *duration_ms,
    char *error, size_t error_size);

bool rv_hls_tilefinch_source_init(
    RvHlsTilefinchSource *source, Budget *budget, BrowserSession *session,
    const char *user_agent, const char *document_url,
    TilefinchRequestMode mode, TilefinchCredentialsMode credentials);

/* Browser/main-thread service pump. Call frequently while decoder reads block,
 * including after cancellation, until all source callbacks have returned. */
void rv_hls_tilefinch_source_pump(RvHlsTilefinchSource *source);

/* Compatible with RvHlsByteSource.read_resource and .cancel. cancel is
 * nonblocking; the owner must continue pumping to retire queued reads. */
bool rv_hls_tilefinch_source_read_resource(
    void *opaque, const char *url, uint64_t resource_offset,
    uint64_t resource_length, void *destination, size_t length);
void rv_hls_tilefinch_source_cancel(void *opaque);
void rv_hls_tilefinch_source_interrupt(void *opaque, int interrupted);

#endif
