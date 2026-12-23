#ifndef RV_HLS_BYTE_LAYOUT_H
#define RV_HLS_BYTE_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Keep the VOD index bounded for PSP RAM while accepting long RuTube playlists.
 * Each entry is about 2 KiB; 2048 entries reserve roughly 4 MiB. */
#define RV_HLS_BYTE_LAYOUT_MAX_ENTRIES 2048u
#define RV_HLS_BYTE_LAYOUT_URL_CAPACITY 2048u

typedef struct {
    char url[RV_HLS_BYTE_LAYOUT_URL_CAPACITY];
    uint64_t resource_offset;
    uint64_t resource_length;
    uint64_t length;
    uint64_t virtual_offset;
} RvHlsByteSpan;

typedef struct {
    RvHlsByteSpan spans[RV_HLS_BYTE_LAYOUT_MAX_ENTRIES];
    size_t count;
    uint64_t size;
} RvHlsByteLayout;

typedef struct {
    size_t span_index;
    uint64_t resource_offset;
    uint64_t virtual_offset;
    size_t length;
} RvHlsByteSlice;

void rv_hls_byte_layout_init(RvHlsByteLayout *layout);
/* Validates the complete bounded layout before it is shared with readers. */
bool rv_hls_byte_layout_is_valid(const RvHlsByteLayout *layout);
/* Appends a known byte range from a resource. A zero resource_length means
 * the whole resource; resource_offset must then be zero. */
bool rv_hls_byte_layout_append(RvHlsByteLayout *layout, const char *url,
                               uint64_t resource_length,
                               uint64_t resource_offset, uint64_t length);
/* Maps a virtual read to one contiguous resource slice. Reads never cross a
 * resource boundary; callers repeat until the requested byte count is met. */
bool rv_hls_byte_layout_map(const RvHlsByteLayout *layout, uint64_t offset,
                            size_t requested, RvHlsByteSlice *slice);

#endif
