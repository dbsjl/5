#ifndef RV_HLS_RANGE_TRANSFER_H
#define RV_HLS_RANGE_TRANSFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t offset;
    size_t expected;
    size_t received;
    uint64_t resource_length;
    bool headers_validated;
    bool failed;
} RvHlsRangeTransfer;

/* Initializes a bounded transfer. The destination capacity must cover length. */
bool rv_hls_range_transfer_init(RvHlsRangeTransfer *transfer,
                                uint64_t offset, size_t length,
                                size_t destination_capacity);
/* Produces the exact HTTP Range field for this transfer. */
bool rv_hls_range_transfer_header(const RvHlsRangeTransfer *transfer,
                                  char *destination, size_t capacity);
/* Must be called before body bytes are accepted. */
bool rv_hls_range_transfer_headers(RvHlsRangeTransfer *transfer,
                                   long status_code,
                                   const char *content_range,
                                   const char *content_length);
/* Appends one body chunk without allowing overrun or post-failure writes. */
bool rv_hls_range_transfer_append(RvHlsRangeTransfer *transfer,
                                  void *destination,
                                  const void *chunk, size_t length);
/* True only after validated headers and exactly the requested body arrived. */
bool rv_hls_range_transfer_complete(const RvHlsRangeTransfer *transfer);

#endif
