#ifndef RV_HLS_RANGE_REQUEST_H
#define RV_HLS_RANGE_REQUEST_H

#include "tilefinch/fetch.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Configures a Tilefinch request for one exact byte range. The caller owns
 * header_storage and must keep it alive until the transport has copied the
 * request. Other authorization, cookie and redirect policy fields are left
 * untouched for the normal Tilefinch request-preparation path. */
bool rv_hls_range_request_configure(FetchRequest *request,
                                    char *header_storage,
                                    size_t header_capacity,
                                    uint64_t offset, size_t length);

#endif
