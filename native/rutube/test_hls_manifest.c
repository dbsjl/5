#include "hls_manifest.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Keep the parser test independent of the full PSP URL/transport runtime. */
bool tilefinch_url_resolve(const char *base, const char *reference,
                           char *output, size_t output_size)
{
    if (strstr(reference, "://") != NULL) {
        if (strlen(reference) + 1 > output_size) return false;
        strcpy(output, reference);
        return true;
    }
    const char *scheme = strstr(base, "://");
    if (scheme == NULL) return false;
    const char *path = strchr(scheme + 3, '/');
    size_t origin = path == NULL ? strlen(base) : (size_t) (path - base);
    size_t prefix = 0;
    if (reference[0] == '/') {
        prefix = origin;
    } else {
        const char *slash = strrchr(base, '/');
        prefix = slash == NULL ? strlen(base) : (size_t) (slash - base + 1);
    }
    if (prefix + strlen(reference) + 1 > output_size) return false;
    memcpy(output, base, prefix);
    strcpy(output + prefix, reference);
    return true;
}

typedef struct {
    unsigned variants;
    unsigned maps;
    unsigned segments;
    uint64_t last_sequence;
    uint64_t last_range_offset;
    uint32_t last_duration;
} Counts;

static bool on_variant(void *opaque, const char *url, uint32_t bandwidth,
                       uint32_t average, unsigned width, unsigned height,
                       const char *codecs)
{
    Counts *c = opaque;
    assert(strstr(url, "https://cdn.example/") == url);
    assert(bandwidth == 900000);
    assert(average == 800000);
    assert(width == 640 && height == 360);
    assert(strcmp(codecs, "avc1.4d401e,mp4a.40.2") == 0);
    c->variants++;
    return true;
}

static bool on_map(void *opaque, const char *url, uint64_t length,
                   uint64_t offset, bool has_range)
{
    Counts *c = opaque;
    assert(strstr(url, "/init.mp4") != NULL);
    assert(has_range && length == 64 && offset == 0);
    c->maps++;
    return true;
}

static bool on_segment(void *opaque, const char *url, uint64_t sequence,
                       uint32_t duration, uint64_t length, uint64_t offset,
                       bool has_range, bool discontinuity)
{
    Counts *c = opaque;
    assert(strstr(url, "https://cdn.example/") == url);
    assert(!discontinuity);
    c->segments++;
    c->last_sequence = sequence;
    c->last_duration = duration;
    if (has_range) c->last_range_offset = offset;
    if (c->segments == 1) assert(length == 100 && offset == 0);
    if (c->segments == 2) assert(length == 100 && offset == 100);
    return true;
}

int main(void)
{
    const char *master =
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=900000,AVERAGE-BANDWIDTH=800000,"
        "RESOLUTION=640x360,CODECS=\"avc1.4d401e,mp4a.40.2\"\n"
        "video/index.m3u8\n";
    const char *media =
        "#EXTM3U\n"
        "#EXT-X-MEDIA-SEQUENCE:7\n"
        "#EXT-X-MAP:URI=\"init.mp4\",BYTERANGE=\"64@0\"\n"
        "#EXTINF:4.25,\n"
        "#EXT-X-BYTERANGE:100@0\n"
        "media.mp4\n"
        "#EXTINF:4.0,\n"
        "#EXT-X-BYTERANGE:100\n"
        "media.mp4\n"
        "#EXT-X-ENDLIST\n";
    const char *encrypted =
        "#EXTM3U\n#EXT-X-KEY:METHOD=AES-128,URI=\"key.bin\"\n"
        "#EXTINF:4,\nsegment.ts\n";
    const char *encrypted_session =
        "#EXTM3U\n#EXT-X-SESSION-KEY:METHOD=AES-128,URI=\"key.bin\"\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=900000\nvideo.m3u8\n";
    const char *overflow_range =
        "#EXTM3U\n#EXTINF:1,\n"
        "#EXT-X-BYTERANGE:2@18446744073709551615\nsegment.mp4\n";

    RvHlsManifestInfo info;
    Counts counts = {0};
    RvHlsManifestCallbacks callbacks = {
        .variant = on_variant, .map = on_map, .segment = on_segment
    };
    char error[128];

    assert(rv_hls_manifest_parse(master, strlen(master),
        "https://cdn.example/master.m3u8", &callbacks, &counts,
        &info, error, sizeof(error)) == 0);
    assert(info.kind == RV_HLS_PLAYLIST_MASTER && info.variants == 1);
    assert(counts.variants == 1);

    memset(&counts, 0, sizeof(counts));
    assert(rv_hls_manifest_parse(media, strlen(media),
        "https://cdn.example/path/list.m3u8", &callbacks, &counts,
        &info, error, sizeof(error)) == 0);
    assert(info.kind == RV_HLS_PLAYLIST_MEDIA && info.end_list);
    assert(info.media_sequence == 7 && info.segments == 2 && info.has_map);
    assert(counts.maps == 1 && counts.segments == 2);
    assert(counts.last_sequence == 8 && counts.last_duration == 4000);
    assert(counts.last_range_offset == 100);

    assert(rv_hls_manifest_parse(encrypted, strlen(encrypted),
        "https://cdn.example/list.m3u8", &callbacks, &counts,
        &info, error, sizeof(error)) == -1);
    assert(strstr(error, "encrypted") != NULL);
    assert(rv_hls_manifest_parse(encrypted_session, strlen(encrypted_session),
        "https://cdn.example/master.m3u8", &callbacks, &counts,
        &info, error, sizeof(error)) == -1);
    assert(strstr(error, "encrypted") != NULL);

    assert(rv_hls_manifest_parse(overflow_range, strlen(overflow_range),
        "https://cdn.example/list.m3u8", NULL, NULL,
        &info, error, sizeof(error)) == -1);
    assert(strstr(error, "overflows") != NULL);

    puts("HLS manifest parser tests passed");
    return 0;
}
