#ifndef RV_HLS_MANIFEST_H
#define RV_HLS_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RV_HLS_URL_CAPACITY 2048

typedef enum {
    RV_HLS_PLAYLIST_INVALID = 0,
    RV_HLS_PLAYLIST_MASTER,
    RV_HLS_PLAYLIST_MEDIA
} RvHlsPlaylistKind;

typedef struct {
    RvHlsPlaylistKind kind;
    uint64_t media_sequence;
    uint32_t target_duration_ms;
    size_t variants;
    size_t segments;
    bool end_list;
    bool has_map;
} RvHlsManifestInfo;

typedef struct {
    bool (*variant)(void *opaque, const char *url, uint32_t bandwidth,
                    uint32_t average_bandwidth, unsigned width,
                    unsigned height, const char *codecs);
    bool (*map)(void *opaque, const char *url, uint64_t range_length,
                uint64_t range_offset, bool has_range);
    bool (*segment)(void *opaque, const char *url, uint64_t sequence,
                    uint32_t duration_ms, uint64_t range_length,
                    uint64_t range_offset, bool has_range,
                    bool discontinuity);
} RvHlsManifestCallbacks;

/* Parses one UTF-8 HLS playlist. Relative references are resolved against
 * base_url. Callbacks run synchronously and may stop parsing by returning
 * false. No playlist-sized allocation is made; line and URL storage are
 * bounded. Returns 0 on success and -1 for malformed/unsupported input. */
int rv_hls_manifest_parse(const char *data, size_t length,
                          const char *base_url,
                          const RvHlsManifestCallbacks *callbacks,
                          void *opaque, RvHlsManifestInfo *info,
                          char *error, size_t error_size);

#endif
