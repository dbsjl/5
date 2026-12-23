#ifndef RV_HLS_HTTP_RANGE_H
#define RV_HLS_HTTP_RANGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Accept only an exact single-range 206 response. The Content-Range grammar
   is "bytes first-last/total" or "bytes first-last/unknown-total". If Content-Length is
   supplied it must equal the requested range length. */
bool rv_hls_http_range_validate(long status_code,
                                const char *content_range,
                                const char *content_length,
                                uint64_t requested_offset,
                                size_t requested_length,
                                uint64_t *resource_length);

/* Formats one bounded Range request field: "Range: bytes=first-last". */
bool rv_hls_http_range_format(char *destination, size_t capacity,
                              uint64_t offset, size_t length);

#endif
