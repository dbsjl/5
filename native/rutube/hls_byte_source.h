#ifndef RV_HLS_BYTE_SOURCE_H
#define RV_HLS_BYTE_SOURCE_H

#include "hls_byte_layout.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    void *opaque;
    /* Must fill the complete requested range or return false. Implementations
       must be safe for concurrent calls from WiliMini audio/video readers.
       cancel() may run concurrently and must interrupt blocked reads promptly;
       it must not wait for read_resource() to return. */
    bool (*read_resource)(void *opaque, const char *url,
                          uint64_t resource_offset, uint64_t resource_length,
                          void *destination, size_t length);
    void (*cancel)(void *opaque);
} RvHlsByteSource;

typedef struct {
    const RvHlsByteLayout *layout; /* owner keeps the validated layout alive */
    RvHlsByteSource resource;
    /* Accessed atomically: cancel may be called from another PSP thread.
       The owner must keep this object and resource opaque alive until all
       read_resource() calls have returned after cancellation. */
    int cancelled;
} RvHlsVirtualSource;

bool rv_hls_virtual_source_init(RvHlsVirtualSource *source,
                                const RvHlsByteLayout *layout,
                                const RvHlsByteSource *resource);
/* Returns zero at virtual EOF, a positive byte count for data copied,
 * and -1 when the first required resource read fails. If a later resource
 * fails after an earlier span was copied, returns that prefix length; the
 * caller can retry from offset + returned_count. */
int rv_hls_virtual_source_read_at(void *opaque, int64_t offset,
                                  void *destination, int bytes);
void rv_hls_virtual_source_cancel(void *opaque);
int64_t rv_hls_virtual_source_size(const RvHlsVirtualSource *source);

#endif
