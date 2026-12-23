#include "hls_byte_layout.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The PSP-sized layout is several MiB; keep it off the small host test stack. */
static RvHlsByteLayout full_capacity;
static RvHlsByteLayout layout;
static RvHlsByteLayout corrupted;
static RvHlsByteLayout bounded;
static RvHlsByteLayout bad_resource_length;

int main(void)
{
    RvHlsByteSlice slice;
    rv_hls_byte_layout_init(&layout);

    assert(rv_hls_byte_layout_append(&layout, "https://cdn.test/init.mp4",
                                     4096, 100, 500));
    assert(rv_hls_byte_layout_append(&layout, "https://cdn.test/seg-1.m4s",
                                     0, 0, 1200));
    assert(rv_hls_byte_layout_append(&layout, "https://cdn.test/seg-2.m4s",
                                     900, 200, 700));
    assert(layout.count == 3 && layout.size == 2400);

    assert(rv_hls_byte_layout_map(&layout, 450, 300, &slice));
    assert(slice.span_index == 0 && slice.resource_offset == 550
           && slice.length == 50);
    assert(rv_hls_byte_layout_map(&layout, 650, 100, &slice));
    assert(slice.span_index == 1 && slice.resource_offset == 150
           && slice.length == 100);
    assert(rv_hls_byte_layout_map(&layout, 1800, 1000, &slice));
    assert(slice.span_index == 2 && slice.resource_offset == 300
           && slice.length == 600);

    assert(rv_hls_byte_layout_is_valid(&layout));
    corrupted = layout;
    corrupted.spans[1].virtual_offset++;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    assert(!rv_hls_byte_layout_map(&corrupted, 650, 1, &slice));
    corrupted = layout;
    corrupted.spans[0].resource_offset = UINT64_MAX;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    corrupted.size++;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    corrupted.count = RV_HLS_BYTE_LAYOUT_MAX_ENTRIES + 1u;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    corrupted.size++;
    assert(!rv_hls_byte_layout_append(&corrupted, "https://cdn.test/extra",
                                      0, 0, 1));
    corrupted = layout;
    corrupted.spans[0].length = 0;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    corrupted.spans[0].url[0] = '\0';
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    memset(corrupted.spans[0].url, 'x', sizeof(corrupted.spans[0].url));
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    corrupted = layout;
    corrupted.spans[0].resource_offset = UINT64_MAX - 1u;
    corrupted.spans[0].length = 4;
    assert(!rv_hls_byte_layout_is_valid(&corrupted));
    assert(!rv_hls_byte_layout_map(&layout, 2400, 1, &slice));
    assert(!rv_hls_byte_layout_map(&layout, 0, 0, &slice));
    assert(!rv_hls_byte_layout_append(&layout, "https://cdn.test/bad",
                                      100, 90, 20));
    assert(!rv_hls_byte_layout_append(&layout, "https://cdn.test/bad",
                                      0, 1, 20));
    assert(!rv_hls_byte_layout_append(&layout, "", 0, 0, 10));

    rv_hls_byte_layout_init(&bounded);
    assert(rv_hls_byte_layout_append(
        &bounded, "https://cdn.test/ranged", 100, 10, 20));
    assert(rv_hls_byte_layout_is_valid(&bounded));
    assert(bounded.spans[0].resource_length == 100);
    bad_resource_length = bounded;
    bad_resource_length.spans[0].resource_length = 25;
    assert(!rv_hls_byte_layout_is_valid(&bad_resource_length));

    rv_hls_byte_layout_init(&full_capacity);
    for (size_t i = 0; i < RV_HLS_BYTE_LAYOUT_MAX_ENTRIES; i++) {
        assert(rv_hls_byte_layout_append(
            &full_capacity, "https://cdn.test/segment", 1, 0, 1));
    }
    assert(full_capacity.count == RV_HLS_BYTE_LAYOUT_MAX_ENTRIES);
    assert(rv_hls_byte_layout_is_valid(&full_capacity));
    assert(!rv_hls_byte_layout_append(
        &full_capacity, "https://cdn.test/overflow", 1, 0, 1));

    puts("HLS virtual byte layout tests passed");
    return 0;
}
