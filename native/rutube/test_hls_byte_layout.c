#include "hls_byte_layout.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    RvHlsByteLayout layout;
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

    assert(!rv_hls_byte_layout_map(&layout, 2400, 1, &slice));
    assert(!rv_hls_byte_layout_map(&layout, 0, 0, &slice));
    assert(!rv_hls_byte_layout_append(&layout, "https://cdn.test/bad",
                                      100, 90, 20));
    assert(!rv_hls_byte_layout_append(&layout, "https://cdn.test/bad",
                                      0, 1, 20));
    assert(!rv_hls_byte_layout_append(&layout, "", 0, 0, 10));

    puts("HLS virtual byte layout tests passed");
    return 0;
}
