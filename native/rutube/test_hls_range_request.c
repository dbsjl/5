#include "hls_range_request.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    FetchRequest request = {0};
    char header[80];
    assert(rv_hls_range_request_configure(&request, header, sizeof(header),
                                          128, 512));
    assert(strcmp(request.method, "GET") == 0);
    assert(strcmp(request.extra_headers, "Range: bytes=128-639") == 0);
    assert(request.allow_http_errors);
    assert(request.identity_encoding);

    request.method = "POST";
    assert(!rv_hls_range_request_configure(&request, header, 4, 0, 100));
    assert(header[0] == '\0');
    assert(strcmp(request.method, "POST") == 0);
    assert(!rv_hls_range_request_configure(NULL, header, sizeof(header), 0, 1));
    puts("HLS Range request tests passed");
    return 0;
}
