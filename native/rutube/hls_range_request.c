#include "hls_range_request.h"

#include "hls_http_range.h"

bool rv_hls_range_request_configure(FetchRequest *request,
                                    char *header_storage,
                                    size_t header_capacity,
                                    uint64_t offset, size_t length)
{
    if (request == NULL || header_storage == NULL
        || !rv_hls_http_range_format(header_storage, header_capacity,
                                     offset, length)) {
        if (header_storage != NULL && header_capacity != 0)
            header_storage[0] = '\0';
        return false;
    }
    request->method = "GET";
    request->extra_headers = header_storage;
    request->allow_http_errors = true;
    request->identity_encoding = true;
    return true;
}
