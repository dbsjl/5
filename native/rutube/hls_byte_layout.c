#include "hls_byte_layout.h"

#include <string.h>

void rv_hls_byte_layout_init(RvHlsByteLayout *layout)
{
    if (layout != NULL) memset(layout, 0, sizeof(*layout));
}

bool rv_hls_byte_layout_is_valid(const RvHlsByteLayout *layout)
{
    if (layout == NULL || layout->count > RV_HLS_BYTE_LAYOUT_MAX_ENTRIES)
        return false;
    uint64_t expected_offset = 0;
    for (size_t i = 0; i < layout->count; i++) {
        const RvHlsByteSpan *span = &layout->spans[i];
        if (span->url[0] == '\0'
            || memchr(span->url, '\0', sizeof(span->url)) == NULL
            || span->length == 0
            || span->virtual_offset != expected_offset
            || span->length > UINT64_MAX - expected_offset
            || span->resource_offset > UINT64_MAX - span->length
            || (span->resource_length == 0
                ? span->resource_offset != 0
                : (span->resource_offset > span->resource_length
                   || span->length > span->resource_length - span->resource_offset)))
            return false;
        expected_offset += span->length;
    }
    return expected_offset == layout->size;
}

bool rv_hls_byte_layout_append(RvHlsByteLayout *layout, const char *url,
                               uint64_t resource_length,
                               uint64_t resource_offset, uint64_t length)
{
    if (!rv_hls_byte_layout_is_valid(layout) || url == NULL
        || url[0] == '\0' || length == 0
        || layout->count >= RV_HLS_BYTE_LAYOUT_MAX_ENTRIES
        || strlen(url) >= RV_HLS_BYTE_LAYOUT_URL_CAPACITY
        || resource_offset > UINT64_MAX - length
        || layout->size > UINT64_MAX - length) return false;
    if (resource_length == 0) {
        if (resource_offset != 0) return false;
    } else if (resource_offset > resource_length
               || length > resource_length - resource_offset) {
        return false;
    }

    RvHlsByteSpan *span = &layout->spans[layout->count];
    memcpy(span->url, url, strlen(url) + 1);
    span->resource_offset = resource_offset;
    span->resource_length = resource_length;
    span->length = length;
    span->virtual_offset = layout->size;
    layout->size += length;
    layout->count++;
    return true;
}

bool rv_hls_byte_layout_map(const RvHlsByteLayout *layout, uint64_t offset,
                            size_t requested, RvHlsByteSlice *slice)
{
    if (!rv_hls_byte_layout_is_valid(layout) || slice == NULL
        || requested == 0 || offset >= layout->size) return false;

    for (size_t i = 0; i < layout->count; i++) {
        const RvHlsByteSpan *span = &layout->spans[i];
        if (offset < span->virtual_offset
            || offset - span->virtual_offset >= span->length) continue;
        uint64_t within = offset - span->virtual_offset;
        uint64_t available = span->length - within;
        size_t amount = available < requested ? (size_t) available : requested;
        slice->span_index = i;
        slice->resource_offset = span->resource_offset + within;
        slice->virtual_offset = offset;
        slice->length = amount;
        return true;
    }
    return false;
}
