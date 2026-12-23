#include "hls_http_range.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static bool parse_u64(const char **cursor, uint64_t *value)
{
    const char *p = *cursor;
    if (*p < '0' || *p > '9') return false;
    uint64_t result = 0;
    do {
        unsigned digit = (unsigned) (*p - '0');
        if (result > (UINT64_MAX - digit) / 10u) return false;
        result = result * 10u + digit;
        p++;
    } while (*p >= '0' && *p <= '9');
    *cursor = p;
    *value = result;
    return true;
}

static bool parse_content_length(const char *text, uint64_t *length)
{
    if (text == NULL || text[0] == '\0') return false;
    const char *p = text;
    return parse_u64(&p, length) && *p == '\0';
}

bool rv_hls_http_range_validate(long status_code,
                                const char *content_range,
                                const char *content_length,
                                uint64_t requested_offset,
                                size_t requested_length,
                                uint64_t *resource_length)
{
    if (resource_length != NULL) *resource_length = 0;
    if (status_code != 206 || content_range == NULL
        || requested_length == 0
        || (uint64_t) requested_length - 1u > UINT64_MAX - requested_offset)
        return false;

    const char *p = content_range;
    if (strncmp(p, "bytes ", 6u) != 0) return false;
    p += 6;
    uint64_t first = 0, last = 0, total = 0;
    if (!parse_u64(&p, &first) || *p != '-') return false;
    p++;
    if (!parse_u64(&p, &last) || *p != '/') return false;
    p++;
    bool total_known = *p != '*';
    if (total_known) {
        if (!parse_u64(&p, &total)) return false;
    } else {
        p++;
    }
    if (*p != '\0' || first != requested_offset || last < first
        || last - first != (uint64_t) requested_length - 1u
        || (total_known && (total == 0 || last >= total))) return false;

    if (content_length != NULL && content_length[0] != '\0') {
        uint64_t length = 0;
        if (!parse_content_length(content_length, &length)
            || length != (uint64_t) requested_length) return false;
    }
    if (resource_length != NULL && total_known) *resource_length = total;
    return true;
}


bool rv_hls_http_range_format(char *destination, size_t capacity,
                              uint64_t offset, size_t length)
{
    if (destination == NULL || capacity == 0 || length == 0
        || (uint64_t) length - 1u > UINT64_MAX - offset) return false;
    int written = snprintf(destination, capacity, "Range: bytes=%" PRIu64
                           "-%" PRIu64, offset,
                           offset + (uint64_t) length - 1u);
    if (written < 0 || (size_t) written >= capacity) {
        destination[0] = '\0';
        return false;
    }
    return true;
}
