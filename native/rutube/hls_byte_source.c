#include "hls_byte_source.h"

#include <limits.h>
#include <string.h>

static bool rv_hls_source_cancelled(const RvHlsVirtualSource *source)
{
    return __atomic_load_n(&source->cancelled, __ATOMIC_ACQUIRE) != 0;
}

static bool rv_hls_layout_is_valid(const RvHlsByteLayout *layout)
{
    if (layout == NULL || layout->count > RV_HLS_BYTE_LAYOUT_MAX_ENTRIES)
        return false;
    uint64_t expected_offset = 0;
    for (size_t i = 0; i < layout->count; i++) {
        const RvHlsByteSpan *span = &layout->spans[i];
        if (span->url[0] == '\\0'
            || memchr(span->url, '\\0', sizeof(span->url)) == NULL
            || span->length == 0
            || span->virtual_offset != expected_offset
            || span->length > UINT64_MAX - expected_offset)
            return false;
        expected_offset += span->length;
    }
    return expected_offset == layout->size;
}

bool rv_hls_virtual_source_init(RvHlsVirtualSource *source,
                                const RvHlsByteLayout *layout,
                                const RvHlsByteSource *resource)
{
    if (source == NULL || !rv_hls_layout_is_valid(layout)
        || resource == NULL || resource->read_resource == NULL) return false;
    memset(source, 0, sizeof(*source));
    source->layout = *layout;
    source->resource = *resource;
    return true;
}

int rv_hls_virtual_source_read_at(void *opaque, int64_t offset,
                                  void *destination, int bytes)
{
    RvHlsVirtualSource *source = opaque;
    if (source == NULL || offset < 0 || bytes < 0
        || (bytes != 0 && destination == NULL)) return -1;
    if (bytes == 0) return 0;
    if (rv_hls_source_cancelled(source)) return -1;

    uint64_t position = (uint64_t) offset;
    if (position >= source->layout.size) return 0;
    size_t wanted = (uint64_t) bytes > source->layout.size - position
        ? (size_t) (source->layout.size - position) : (size_t) bytes;
    size_t copied = 0;
    while (copied < wanted) {
        RvHlsByteSlice slice;
        if (rv_hls_source_cancelled(source)
            || !rv_hls_byte_layout_map(&source->layout, position + copied,
                                       wanted - copied, &slice)
            || slice.length == 0) return copied == 0 ? -1 : (int) copied;
        const RvHlsByteSpan *span = &source->layout.spans[slice.span_index];
        if (!source->resource.read_resource(
                source->resource.opaque, span->url, slice.resource_offset,
                (unsigned char *) destination + copied, slice.length))
            return copied == 0 ? -1 : (int) copied;
        copied += slice.length;
    }
    return copied > INT_MAX ? INT_MAX : (int) copied;
}

void rv_hls_virtual_source_cancel(void *opaque)
{
    RvHlsVirtualSource *source = opaque;
    if (source == NULL
        || __atomic_exchange_n(&source->cancelled, 1, __ATOMIC_ACQ_REL) != 0)
        return;
    if (source->resource.cancel != NULL)
        source->resource.cancel(source->resource.opaque);
}

int64_t rv_hls_virtual_source_size(const RvHlsVirtualSource *source)
{
    if (source == NULL || source->layout.size > INT64_MAX) return -1;
    return (int64_t) source->layout.size;
}
