#include "hls_manifest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tilefinch/url.h"

#define RV_HLS_LINE_CAPACITY 2048u

typedef struct {
    uint64_t length;
    uint64_t offset;
    bool present;
    bool explicit_offset;
} ByteRange;

static void set_error(char *out, size_t size, const char *message)
{
    if (out != NULL && size != 0) snprintf(out, size, "%s", message);
}

static bool parse_u64(const char *s, uint64_t *value)
{
    if (s == NULL || *s == '\0') return false;
    uint64_t n = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return false;
        unsigned digit = (unsigned) (*s - '0');
        if (n > (UINT64_MAX - digit) / 10u) return false;
        n = n * 10u + digit;
    }
    *value = n;
    return true;
}

static bool parse_range(const char *s, ByteRange *range)
{
    char *end = NULL;
    if (s == NULL || range == NULL || *s == '\0') return false;
    const char *digits = s;
    while (*digits >= '0' && *digits <= '9') ++digits;
    if (digits == s || (*digits != '\0' && *digits != '@')) return false;
    unsigned long long length = strtoull(s, &end, 10);
    if (end != digits || length == 0) return false;
    uint64_t offset = 0;
    range->explicit_offset = *end == '@';
    if (*end == '@') {
        uint64_t parsed;
        if (!parse_u64(end + 1, &parsed)) return false;
        offset = parsed;
    } else if (*end != '\0') {
        return false;
    }
    range->length = (uint64_t) length;
    range->offset = offset;
    range->present = true;
    return true;
}

static bool attribute(const char *line, const char *name,
                      char *out, size_t out_size)
{
    size_t name_len = strlen(name);
    const char *p = line;
    while ((p = strstr(p, name)) != NULL) {
        if ((p == line || p[-1] == ',' || p[-1] == ':')
            && p[name_len] == '=') {
            p += name_len + 1;
            bool quoted = *p == '"';
            if (quoted) ++p;
            size_t n = 0;
            while (p[n] && (quoted ? p[n] != '"' : p[n] != ',')) ++n;
            if (n + 1 > out_size) return false;
            memcpy(out, p, n);
            out[n] = '\0';
            return true;
        }
        p += name_len;
    }
    return false;
}

static uint32_t attribute_u32(const char *line, const char *name)
{
    char value[32];
    uint64_t parsed;
    return attribute(line, name, value, sizeof(value))
        && parse_u64(value, &parsed) && parsed <= UINT32_MAX
        ? (uint32_t) parsed : 0;
}

static bool resolve_uri(const char *base, const char *reference,
                        char out[RV_HLS_URL_CAPACITY])
{
    return reference[0] != '\0'
        && tilefinch_url_resolve(base, reference, out, RV_HLS_URL_CAPACITY);
}

int rv_hls_manifest_parse(const char *data, size_t length,
                          const char *base_url,
                          const RvHlsManifestCallbacks *callbacks,
                          void *opaque, RvHlsManifestInfo *info,
                          char *error, size_t error_size)
{
    if (info != NULL) memset(info, 0, sizeof(*info));
    if (data == NULL || base_url == NULL || info == NULL
        || length < 7 || memcmp(data, "#EXTM3U", 7) != 0) {
        set_error(error, error_size, "not an HLS playlist");
        return -1;
    }

    char line[RV_HLS_LINE_CAPACITY];
    bool expect_variant_uri = false;
    uint32_t pending_bandwidth = 0, pending_average = 0;
    unsigned pending_width = 0, pending_height = 0;
    char pending_codecs[256] = "";
    uint64_t sequence = 0;
    uint32_t duration_ms = 0;
    uint64_t previous_range_end = 0;
    bool previous_range_valid = false;
    char previous_range_url[RV_HLS_URL_CAPACITY] = "";
    bool discontinuity = false;
    ByteRange pending_range = {0};
    size_t at = 0;

    while (at < length) {
        size_t n = 0;
        while (at < length && data[at] != '\n') {
            if (n + 1 >= sizeof(line)) {
                set_error(error, error_size, "HLS line too long");
                return -1;
            }
            if (data[at] != '\r') line[n++] = data[at];
            ++at;
        }
        if (at < length && data[at] == '\n') ++at;
        line[n] = '\0';
        size_t first = 0;
        while (line[first] == ' ' || line[first] == '\t') ++first;
        while (n > first && (line[n - 1] == ' ' || line[n - 1] == '\t'))
            line[--n] = '\0';
        if (first != 0) memmove(line, line + first, n - first + 1);
        if (n == first) continue;

        if (expect_variant_uri && line[0] != '#') {
            char url[RV_HLS_URL_CAPACITY];
            if (!resolve_uri(base_url, line, url)) {
                set_error(error, error_size, "invalid variant URI");
                return -1;
            }
            if (callbacks != NULL && callbacks->variant != NULL
                && !callbacks->variant(opaque, url, pending_bandwidth,
                                       pending_average, pending_width,
                                       pending_height, pending_codecs))
                return 1;
            info->variants++;
            expect_variant_uri = false;
            continue;
        }

        if (strncmp(line, "#EXT-X-STREAM-INF:", 18) == 0) {
            char resolution[32] = "";
            pending_bandwidth = attribute_u32(line, "BANDWIDTH");
            pending_average = attribute_u32(line, "AVERAGE-BANDWIDTH");
            pending_width = pending_height = 0;
            pending_codecs[0] = '\0';
            (void) attribute(line, "CODECS", pending_codecs,
                             sizeof(pending_codecs));
            if (attribute(line, "RESOLUTION", resolution, sizeof(resolution)))
                (void) sscanf(resolution, "%ux%u", &pending_width, &pending_height);
            expect_variant_uri = true;
            info->kind = RV_HLS_PLAYLIST_MASTER;
        } else if (strncmp(line, "#EXT-X-MEDIA-SEQUENCE:", 22) == 0) {
            if (!parse_u64(line + 22, &sequence)) {
                set_error(error, error_size, "invalid media sequence");
                return -1;
            }
            info->media_sequence = sequence;
        } else if (strncmp(line, "#EXT-X-TARGETDURATION:", 22) == 0) {
            uint64_t seconds;
            if (!parse_u64(line + 22, &seconds) || seconds > UINT32_MAX / 1000u) {
                set_error(error, error_size, "invalid target duration");
                return -1;
            }
            info->target_duration_ms = (uint32_t) seconds * 1000u;
        } else if (strncmp(line, "#EXTINF:", 8) == 0) {
            char *end = NULL;
            double seconds = strtod(line + 8, &end);
            if (end == line + 8 || !(seconds >= 0.0 && seconds <= 86400.0)) {
                set_error(error, error_size, "invalid segment duration");
                return -1;
            }
            duration_ms = (uint32_t) (seconds * 1000.0 + 0.5);
        } else if (strncmp(line, "#EXT-X-BYTERANGE:", 17) == 0) {
            if (!parse_range(line + 17, &pending_range)) {
                set_error(error, error_size, "invalid byte range");
                return -1;
            }
            if (strchr(line + 17, '@') == NULL) {
                if (!previous_range_valid) {
                    set_error(error, error_size, "implicit byte range without predecessor");
                    return -1;
                }
                pending_range.offset = previous_range_end;
            }
        } else if (strncmp(line, "#EXT-X-KEY:", 11) == 0
                   || strncmp(line, "#EXT-X-SESSION-KEY:", 19) == 0) {
            char method[32];
            if (!attribute(line, "METHOD", method, sizeof(method))
                || strcmp(method, "NONE") != 0) {
                set_error(error, error_size, "encrypted HLS is not supported");
                return -1;
            }
        } else if (strncmp(line, "#EXT-X-MAP:", 11) == 0) {
            char uri[RV_HLS_LINE_CAPACITY];
            char url[RV_HLS_URL_CAPACITY];
            ByteRange map_range = {0};
            char range_text[64];
            if (!attribute(line, "URI", uri, sizeof(uri))
                || !resolve_uri(base_url, uri, url)) {
                set_error(error, error_size, "invalid initialization map URI");
                return -1;
            }
            if (attribute(line, "BYTERANGE", range_text, sizeof(range_text))
                && !parse_range(range_text, &map_range)) {
                set_error(error, error_size, "invalid map byte range");
                return -1;
            }
            if (callbacks != NULL && callbacks->map != NULL
                && !callbacks->map(opaque, url, map_range.length,
                                   map_range.offset, map_range.present))
                return 1;
            info->has_map = true;
        } else if (strcmp(line, "#EXT-X-DISCONTINUITY") == 0) {
            discontinuity = true;
        } else if (strcmp(line, "#EXT-X-ENDLIST") == 0) {
            info->end_list = true;
        } else if (line[0] != '#') {
            char url[RV_HLS_URL_CAPACITY];
            if (info->kind == RV_HLS_PLAYLIST_INVALID)
                info->kind = RV_HLS_PLAYLIST_MEDIA;
            if (info->kind != RV_HLS_PLAYLIST_MEDIA
                || !resolve_uri(base_url, line, url)) {
                set_error(error, error_size, "invalid media segment URI");
                return -1;
            }
            if (pending_range.present && !pending_range.explicit_offset
                && (!previous_range_valid || strcmp(url, previous_range_url) != 0)) {
                set_error(error, error_size, "implicit byte range changed resource");
                return -1;
            }
            if (pending_range.present
                && pending_range.offset > UINT64_MAX - pending_range.length) {
                set_error(error, error_size, "byte range overflows resource offset");
                return -1;
            }
            if (callbacks != NULL && callbacks->segment != NULL
                && !callbacks->segment(opaque, url, sequence, duration_ms,
                                       pending_range.length, pending_range.offset,
                                       pending_range.present, discontinuity))
                return 1;
            info->segments++;
            if (pending_range.present) {
                previous_range_end = pending_range.offset + pending_range.length;
                previous_range_valid = previous_range_end >= pending_range.offset;
                snprintf(previous_range_url, sizeof(previous_range_url), "%s", url);
            } else {
                previous_range_valid = false;
                previous_range_url[0] = '\0';
            }
            pending_range.present = false;
            duration_ms = 0;
            discontinuity = false;
            sequence++;
        }
    }

    if (expect_variant_uri) {
        set_error(error, error_size, "variant URI missing");
        return -1;
    }
    if (info->kind == RV_HLS_PLAYLIST_INVALID) {
        set_error(error, error_size, "empty HLS playlist");
        return -1;
    }
    if (info->kind == RV_HLS_PLAYLIST_MEDIA && info->segments == 0) {
        set_error(error, error_size, "media playlist has no segments");
        return -1;
    }
    set_error(error, error_size, "");
    return 0;
}
