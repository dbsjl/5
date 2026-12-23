#include "hls_byte_source.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned calls;
    bool cancelled;
    bool fail_segment;
    bool cancel_during_read;
    RvHlsVirtualSource *source;
} Fake;
static bool read_fake(void *opaque, const char *url, uint64_t offset,
                      uint64_t resource_length, void *dst, size_t length)
{
    Fake *fake = opaque;
    fake->calls++;
    assert(resource_length == 0);
    if (fake->cancel_during_read)
        rv_hls_virtual_source_cancel(fake->source);
    if (fake->fail_segment && strcmp(url, "seg1") == 0) return false;
    unsigned char seed = (unsigned char) url[strlen(url) - 1];
    for (size_t i = 0; i < length; i++)
        ((unsigned char *) dst)[i] = (unsigned char) (seed + offset + i);
    return true;
}
static void cancel_fake(void *opaque) { ((Fake *) opaque)->cancelled = true; }

int main(void)
{
    RvHlsByteLayout layout;
    RvHlsVirtualSource source;
    Fake fake = {0};
    RvHlsByteSource resource = {&fake, read_fake, cancel_fake};
    unsigned char bytes[16] = {0};

    rv_hls_byte_layout_init(&layout);
    assert(rv_hls_byte_layout_append(&layout, "init0", 0, 0, 4));
    assert(rv_hls_byte_layout_append(&layout, "seg1", 0, 0, 5));
    assert(rv_hls_virtual_source_init(&source, &layout, &resource));
    assert(rv_hls_virtual_source_size(&source) == 9);

    /* Reject externally corrupted layouts before copying them into a source. */
    RvHlsByteLayout invalid_layout = layout;
    invalid_layout.spans[1].virtual_offset++;
    RvHlsVirtualSource invalid_source;
    assert(!rv_hls_virtual_source_init(
        &invalid_source, &invalid_layout, &resource));
    invalid_layout = layout;
    invalid_layout.spans[0].url[0] = '\0';
    assert(!rv_hls_virtual_source_init(
        &invalid_source, &invalid_layout, &resource));
    invalid_layout = layout;
    invalid_layout.size++;
    assert(!rv_hls_virtual_source_init(
        &invalid_source, &invalid_layout, &resource));
    invalid_layout = layout;
    invalid_layout.count = RV_HLS_BYTE_LAYOUT_MAX_ENTRIES + 1u;
    assert(!rv_hls_virtual_source_init(
        &invalid_source, &invalid_layout, &resource));
    invalid_layout = layout;
    memset(invalid_layout.spans[0].url, 'x',
           sizeof(invalid_layout.spans[0].url));
    assert(!rv_hls_virtual_source_init(
        &invalid_source, &invalid_layout, &resource));
    assert(rv_hls_virtual_source_read_at(&source, 2, bytes, 6) == 6);
    assert(fake.calls == 2);
    assert(bytes[0] == (unsigned char) ('0' + 2));
    assert(bytes[1] == (unsigned char) ('0' + 3));
    assert(bytes[2] == (unsigned char) ('1'));
    assert(bytes[5] == (unsigned char) ('1' + 3));
    /* A failed later resource preserves the already-read prefix, allowing
       read_at callers to retry from the first unavailable byte. */
    fake.fail_segment = true;
    assert(rv_hls_virtual_source_read_at(&source, 0, bytes, 9) == 4);
    /* Failure before any byte is available is reported as an error, not EOF. */
    assert(rv_hls_virtual_source_read_at(&source, 4, bytes, 1) == -1);
    fake.fail_segment = false;
    assert(rv_hls_virtual_source_read_at(&source, 8, bytes, 8) == 1);
    assert(rv_hls_virtual_source_read_at(&source, 9, bytes, 1) == 0);
    assert(rv_hls_virtual_source_read_at(&source, -1, bytes, 1) == -1);
    rv_hls_virtual_source_cancel(&source);
    assert(fake.cancelled);
    assert(rv_hls_virtual_source_read_at(&source, 0, bytes, 1) == -1);

    /* Cancellation may arrive while a resource callback is in flight. The
       completed prefix is returned, and no subsequent span is requested. */
    RvHlsVirtualSource cancelling_source;
    Fake cancelling_fake = {.cancel_during_read = true,
                            .source = &cancelling_source};
    RvHlsByteSource cancelling_resource = {
        &cancelling_fake, read_fake, cancel_fake
    };
    assert(rv_hls_virtual_source_init(
        &cancelling_source, &layout, &cancelling_resource));
    assert(rv_hls_virtual_source_read_at(
        &cancelling_source, 0, bytes, 9) == 4);
    assert(cancelling_fake.cancelled);
    assert(cancelling_fake.calls == 1);
    /* Repeated cancellation is idempotent and never calls the resource
       cancellation hook more than once. */
    rv_hls_virtual_source_cancel(&cancelling_source);
    assert(cancelling_fake.calls == 1);
    assert(rv_hls_virtual_source_read_at(
        &cancelling_source, 0, bytes, 1) == -1);
    assert(cancelling_fake.calls == 1);
    puts("HLS virtual byte source tests passed");
    return 0;
}
