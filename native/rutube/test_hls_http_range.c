#include "hls_http_range.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    uint64_t total = 0;
    assert(rv_hls_http_range_validate(206, "bytes 100-199/1000", "100",
                                      100, 100, &total));
    assert(total == 1000);
    assert(rv_hls_http_range_validate(206, "bytes 0-15/*", "16",
                                      0, 16, &total));
    assert(total == 0);
    assert(!rv_hls_http_range_validate(200, "bytes 100-199/1000", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 101-200/1000", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-198/1000", "99",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/1000", "99",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/99", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/100", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/1000", "18446744073709551616",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/1000 ", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes +100-199/1000", "100",
                                       100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 100-199/1000, 300-399/1000",
                                       "200", 100, 100, &total));
    assert(!rv_hls_http_range_validate(206, "bytes 0-18446744073709551616/*",
                                       "100", 0, 100, &total));
    /* Inclusive range length must not wrap when last is UINT64_MAX. */
    assert(!rv_hls_http_range_validate(206,
        "bytes 0-18446744073709551615/*", NULL, 0, 1, &total));
    assert(rv_hls_http_range_validate(206,
        "bytes 18446744073709551615-18446744073709551615/*", "1",
        UINT64_MAX, 1, &total));

    char header[64];
    assert(rv_hls_http_range_format(header, sizeof(header), 100, 100));
    assert(strcmp(header, "Range: bytes=100-199") == 0);
    assert(!rv_hls_http_range_format(header, sizeof(header), UINT64_MAX, 2));
    assert(!rv_hls_http_range_format(header, 4, 0, 1));
    puts("HLS HTTP range validation tests passed");
    return 0;
}
